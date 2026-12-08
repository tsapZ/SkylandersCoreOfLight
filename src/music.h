#pragma once

// The chosen game's title music (music.cpp): a WAV the game recorded for the launcher
// (skylanders-portal title_music.h), looped, faded in when its card is chosen and out when another
// one is, through Windows' MCI (no audio library needed) or SDL's audio on Linux.
//
// All of the playing happens on the player's own thread: opening a file through MCI takes a
// moment, and on the UI thread every card change made the launcher stutter (Core of Light #203).
// The UI only says which file it wants and how loud.

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#ifndef _WIN32
struct SDL_AudioStream;
#endif

namespace coreoflight {

class MusicPlayer {
 public:
  MusicPlayer();
  ~MusicPlayer();
  MusicPlayer(const MusicPlayer&) = delete;
  MusicPlayer& operator=(const MusicPlayer&) = delete;

  // The music to play now: another file fades the current one out first; empty fades out. A new
  // file starts once it has been the wanted one for a moment (moving over the cards opens none).
  void Play(const std::filesystem::path& file);
  // At once, no fade (a game starts).
  void Stop();
  // The hub's "Musik-Lautstärke", 0..1: the loudest the music gets.
  void SetLoudness(float loudness);

 private:
  // The player's thread and what only it touches.
  void Run();
  void Tick(float dt, const std::filesystem::path& wanted, float loudness);
  void Open(const std::filesystem::path& file);
  void Close();
  void SetVolume(float v);

  // Shared with the UI thread, under mutex_.
  std::mutex mutex_;
  std::condition_variable wake_;
  std::filesystem::path wanted_;
  float loudness_ = 0.6f;  // 0..1, the setting
  bool stop_now_ = false;
  bool quit_ = false;
#ifndef _WIN32
  bool audio_ready_ = false;  // SDL's audio started (on the UI thread, as SDL wants its init there)
#endif

  // The player's thread only.
  std::filesystem::path playing_, settling_;
  float settled_for_ = 0.0f;  // seconds settling_ has been the wanted file
  float retry_in_ = 0.0f;     // seconds until a file that didn't open is tried again
  bool logged_open_ = false;  // the first open went into the log
  float applied_loudness_ = 0.6f;
  bool open_ = false;
  float volume_ = 0.0f;       // 0..1, the fade
  float since_check_ = 0.0f;  // seconds since it last asked whether the music still plays
#ifndef _WIN32
  SDL_AudioStream* stream_ = nullptr;
  std::vector<uint8_t> pcm_;
  size_t pcm_offset_ = 0;
  int bytes_per_sec_ = 0;
#endif

  std::thread thread_;  // last: started once everything above is set up
};

}  // namespace coreoflight
