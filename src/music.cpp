#include "music.h"

#include "hub_log.h"
#include "platform.h"

#ifdef _WIN32
#include <windows.h>
#include <mmsystem.h>
#include <objbase.h>
#else
#include <SDL3/SDL.h>
#endif

#include <algorithm>
#include <chrono>
#include <cmath>
#include <string>
#include <utility>

namespace coreoflight {
namespace {

#ifdef _WIN32
constexpr wchar_t kAlias[] = L"coreoflight_title";
bool Mci(const std::wstring& command) { return mciSendStringW(command.c_str(), nullptr, 0, nullptr) == 0; }
#endif
constexpr float kFadeIn = 1.2f, kFadeOut = 0.6f;  // seconds
constexpr float kLevel = 0.7f;                    // not at full loudness behind the menus
// How long a card has to stay chosen before its music opens: moving over the cards opens none.
constexpr float kSettle = 0.4f;
// A file that didn't open is tried again after this long (the game may still be writing it).
constexpr float kRetry = 1.0f;

}  // namespace

MusicPlayer::MusicPlayer() : thread_([this] { Run(); }) {}

// The thread ends after its current step: closing the launcher while a file opens waits for that open (a moment).
MusicPlayer::~MusicPlayer() {
  {
    std::lock_guard lock(mutex_);
    quit_ = true;
  }
  wake_.notify_all();
  if (thread_.joinable()) thread_.join();
}

void MusicPlayer::Play(const std::filesystem::path& file) {
#ifndef _WIN32
  // SDL's audio is started here, on the UI thread, once music is first wanted; the player's
  // thread only opens streams.
  if (!file.empty() && !audio_ready_) {
    audio_ready_ = true;
    if (!(SDL_WasInit(SDL_INIT_AUDIO) & SDL_INIT_AUDIO) && !SDL_InitSubSystem(SDL_INIT_AUDIO)) {
      HubLog(std::string("music: no audio: ") + SDL_GetError());
    }
  }
#endif
  bool changed = false;
  {
    std::lock_guard lock(mutex_);
    if (wanted_ != file) {
      wanted_ = file;
      changed = true;
    }
  }
  if (changed) wake_.notify_all();
}

void MusicPlayer::Stop() {
  {
    std::lock_guard lock(mutex_);
    wanted_.clear();
    stop_now_ = true;
  }
  wake_.notify_all();
}

void MusicPlayer::SetLoudness(float loudness) {
  loudness = std::clamp(loudness, 0.0f, 1.0f);
  std::lock_guard lock(mutex_);
  loudness_ = loudness;
}

void MusicPlayer::Run() {
#ifdef _WIN32
  // MCI's mpegvideo is DirectShow: COM on this thread, and its window messages handled below.
  const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
#endif
  auto last = std::chrono::steady_clock::now();
  std::unique_lock lock(mutex_);
  while (!quit_) {
    // About 60 times a second while music plays or fades; while a card's music waits to open, until its moment
    // (the settle, a retry); rarely otherwise. Play and Stop wake it.
    int wait_ms = 250;
    if (open_ || stop_now_) {
      wait_ms = 15;
    } else if (!wanted_.empty()) {
      const float until = wanted_ == settling_ ? std::max(kSettle - settled_for_, retry_in_) : kSettle;
      wait_ms = std::clamp(int(until * 1000.0f) + 1, 15, 1000);
    }
    wake_.wait_for(lock, std::chrono::milliseconds(wait_ms));
    if (quit_) break;
    const bool stop = std::exchange(stop_now_, false);
    const std::filesystem::path wanted = wanted_;
    const float loudness = loudness_;
    lock.unlock();

    const auto now = std::chrono::steady_clock::now();
    // Up to a second: the settle and retry timers count through the long waits above (fades wake every 15 ms).
    const float dt = std::min(1.0f, std::chrono::duration<float>(now - last).count());
    last = now;
    if (stop) Close();
    Tick(dt, wanted, loudness);
#ifdef _WIN32
    MSG msg;
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
      TranslateMessage(&msg);
      DispatchMessageW(&msg);
    }
#endif
    lock.lock();
  }
  lock.unlock();
  Close();
#ifdef _WIN32
  if (SUCCEEDED(com)) CoUninitialize();
#endif
}

void MusicPlayer::Tick(float dt, const std::filesystem::path& wanted, float loudness) {
  if (loudness != applied_loudness_) {
    applied_loudness_ = loudness;
    if (open_) SetVolume(volume_);  // a change heard at once
  }
  if (wanted != settling_) {
    settling_ = wanted;
    settled_for_ = 0.0f;
    retry_in_ = 0.0f;
  } else {
    settled_for_ += dt;
  }
  if (open_ && playing_ != wanted) {
    // Another (or no) music wanted: out first.
    volume_ = std::max(0.0f, volume_ - dt / kFadeOut);
    SetVolume(volume_);
    if (volume_ <= 0.0f) Close();
    return;
  }
  if (!open_) {
    retry_in_ = std::max(0.0f, retry_in_ - dt);
    if (wanted.empty() || settled_for_ < kSettle || retry_in_ > 0.0f) return;
    const auto start = std::chrono::steady_clock::now();
    std::error_code ec;
    if (std::filesystem::is_regular_file(wanted, ec)) Open(wanted);
    if (!open_) {
      retry_in_ = kRetry;
      return;
    }
    // How long the open took (the UI stood still that long while it ran there, #203): the first one and slow ones.
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start);
    if (!logged_open_ || ms.count() >= 100) {
      logged_open_ = true;
      HubLog("music: " + PathUtf8(wanted.parent_path().filename()) + " opened in " + std::to_string(ms.count()) + " ms");
    }
    return;
  }
  if (volume_ < 1.0f) {
    volume_ = std::min(1.0f, volume_ + dt / kFadeIn);
    SetVolume(volume_);
  }
#ifdef _WIN32
  // "repeat" doesn't always hold with mpegvideo: the owner heard the title music stop after its
  // ~40 s (2026-10-25). Twice a second: if it stopped, from the start again.
  since_check_ += dt;
  if (since_check_ >= 0.5f) {
    since_check_ = 0.0f;
    wchar_t mode[32] = L"";
    const std::wstring status = std::wstring(L"status ") + kAlias + L" mode";
    if (mciSendStringW(status.c_str(), mode, 32, nullptr) == 0 && std::wstring(mode) == L"stopped") {
      Mci(std::wstring(L"seek ") + kAlias + L" to start");
      Mci(std::wstring(L"play ") + kAlias + L" repeat");
      HubLog("music: played through, from the start again");
    }
  }
#else
  (void)since_check_;
  if (stream_ && !pcm_.empty()) {
    const int target_queued = std::max(4096, bytes_per_sec_ / 2);
    for (;;) {
      const int queued = SDL_GetAudioStreamQueued(stream_);
      if (queued < 0) break;  // the stream is gone or errored: no refill to measure against
      if (queued >= target_queued) break;
      const size_t avail = pcm_.size() - pcm_offset_;
      const size_t chunk = std::min(avail, size_t(bytes_per_sec_ / 4));
      if (chunk == 0) break;  // a zero-byte write would queue nothing and loop forever
      if (!SDL_PutAudioStreamData(stream_, pcm_.data() + pcm_offset_, int(chunk))) break;
      pcm_offset_ = (pcm_offset_ + chunk) % pcm_.size();
    }
  }
#endif
}

void MusicPlayer::Open(const std::filesystem::path& file) {
  Close();
#ifdef _WIN32
  // mpegvideo (DirectShow) plays WAV, loops with "repeat" and has a volume.
  if (!Mci(L"open \"" + file.wstring() + L"\" type mpegvideo alias " + kAlias)) return;
  open_ = true;
  playing_ = file;
  volume_ = 0.0f;
  SetVolume(0.0f);
  Mci(std::wstring(L"play ") + kAlias + L" repeat");
#else
  if (!(SDL_WasInit(SDL_INIT_AUDIO) & SDL_INIT_AUDIO)) return;  // Play started it, or it failed there
  SDL_AudioSpec spec{};
  Uint8* buf = nullptr;
  Uint32 len = 0;
  if (!SDL_LoadWAV(PathUtf8(file).c_str(), &spec, &buf, &len) || !buf || len == 0) {
    if (buf) SDL_free(buf);
    return;
  }
  pcm_.assign(buf, buf + len);
  SDL_free(buf);
  pcm_offset_ = 0;
  bytes_per_sec_ = std::max(1, spec.freq * spec.channels * int(SDL_AUDIO_BYTESIZE(spec.format)));
  stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
  if (!stream_) {
    pcm_.clear();
    return;
  }
  open_ = true;
  playing_ = file;
  volume_ = 0.0f;
  SetVolume(0.0f);
  const size_t initial = std::min(pcm_.size(), size_t(bytes_per_sec_));
  SDL_PutAudioStreamData(stream_, pcm_.data(), int(initial));
  pcm_offset_ = initial % pcm_.size();
  SDL_ResumeAudioStreamDevice(stream_);
#endif
}

void MusicPlayer::Close() {
#ifdef _WIN32
  if (open_) Mci(std::wstring(L"close ") + kAlias);
#else
  if (stream_) {
    SDL_DestroyAudioStream(stream_);
    stream_ = nullptr;
  }
  pcm_.clear();
  pcm_offset_ = 0;
  bytes_per_sec_ = 0;
#endif
  open_ = false;
  playing_.clear();
  volume_ = 0.0f;
  since_check_ = 0.0f;
}

void MusicPlayer::SetVolume(float v) {
  const float loud = v * applied_loudness_;  // the fade times the owner's setting
#ifdef _WIN32
  // MCI's volume is 0..1000; the ear follows its square better than its line.
  const int level = int(std::lround(1000.0f * loud * loud * kLevel));
  Mci(std::wstring(L"setaudio ") + kAlias + L" volume to " + std::to_wstring(level));
#else
  if (stream_) SDL_SetAudioStreamGain(stream_, std::clamp(loud * loud * kLevel, 0.0f, 1.0f));
#endif
}

}  // namespace coreoflight
