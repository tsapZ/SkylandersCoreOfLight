#include "wiiu_figures.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <iterator>
#include <optional>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "error_text.h"
#include "hub_log.h"
#include "language_import.h"
#include "launcher_texts.h"
#include "plain_errors.h"
#include "platform.h"
#include "updates.h"
#include "wua_unpack.h"
#include "zip_extract.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __linux__
#include <sys/prctl.h>
#endif
extern char** environ;
#endif

namespace coreoflight {
namespace fs = std::filesystem;

namespace {

// The package (maintainer/tools/wiiu_tools_package.py, CoreOfLight-WiiU-Tools-3: Python 3.14.10, numpy 2.5.5, scipy
// 1.18.1, ffmpeg n8.1 LGPL, superpatcher v0.2.0 (cd2aa50), imagipatcher v0.2.2 (20a7d11: sets game_heap_extra on
// Imaginators builds that read it, and finds the Windows builds by their "Mods: game heap" log line, since they keep
// the setting's name in the code; v0.2.1 missed them, SkyP4tcher 2026-11-20); 111 MB). A new tool
// version means a new package with a new name, URL and hash here (an unpacked package is never looked at again).
// COREOFLIGHT_WIIU_PACKAGE=<zip> takes a local copy instead of the download (tests); its hash must match all the same.
// The platforms the package exists for (#173: Windows, x86_64 Linux); elsewhere the buttons aren't shown and Start
// says so.
#if defined(_WIN32) || (defined(__linux__) && defined(__x86_64__))
#define COREOFLIGHT_WIIU_SUPPORTED 1
#endif

#ifdef _WIN32
constexpr char kPackageName[] = "CoreOfLight-WiiU-Tools-3";
constexpr char kPackageUrl[] =
    "https://github.com/tsapZ/CoreOfLight-WiiU-Tools/releases/download/v3/CoreOfLight-WiiU-Tools-3.zip";
constexpr char kPackageSha256[] = "cddf3ae1e064ab6eab70f648cba4353b9f585f225cbdb4590741d9ca669ed836";
constexpr char kPackageSize[] = "111 MB";
#else
// Linux x86_64 (#173, the Steam Deck): the same tools and versions, with python-build-standalone's CPython 3.14.10,
// numpy and scipy's manylinux_2_28 wheels and BtbN's static LGPL ffmpeg; 140 MB. The Python finds the
// packages through PYTHONPATH (RunPython), the executables get their x bits back after unpacking.
constexpr char kPackageName[] = "CoreOfLight-WiiU-Tools-3-linux-x86_64";
constexpr char kPackageUrl[] =
    "https://github.com/tsapZ/CoreOfLight-WiiU-Tools/releases/download/v3/CoreOfLight-WiiU-Tools-3-linux-x86_64.zip";
constexpr char kPackageSha256[] = "53ae4102927b788135783df34899fa154e04cdcb8c34d2a385318fbc0611aa95";
constexpr char kPackageSize[] = "140 MB";
#endif

// The tools do the whole job in the game folder themselves (SkyP4tcher's v0.2.0, made for this button, CoL #56):
// `--wiiu <folder> --install <game folder>` converts, copies into rom\archives, sets the .igx files and the .toml
// settings (on SuperChargers the slot sizes, or the exe on builds without them) and keeps everything it replaces in
// <backup>\ with a manifest.json written before each change, so even a cut-short install can be undone; installing
// again undoes the last one first. `--uninstall <game folder>` puts back what is still as the install left it (a file
// an update replaced since stays) and removes the backup. Both print "PROGRESS n/total label" lines.
struct Tool {
  const char* script;  // below the package
  const char* backup;  // the tool's backup folder in the game folder; its manifest.json = installed
  const char* name_en;
  const char* name_de;
};

// A command line argument as the platform passes it (UTF-16 on Windows, the path's bytes elsewhere).
using Arg = fs::path::string_type;
Arg A(std::string_view ascii) { return Arg(ascii.begin(), ascii.end()); }

const Tool& ToolFor(WiiuFigures::Game game) {
  static const Tool kSuperChargers{"superpatcher/superpatcher.py", "superpatcher-backup", "SuperChargers",
                                   "SuperChargers"};
  static const Tool kImaginators{"imagipatcher/imagipatcher.py", "imagipatcher-backup", "Imaginators", "Imaginators"};
  return game == WiiuFigures::Game::kSuperChargers ? kSuperChargers : kImaginators;
}

void SetStep(WiiuFigures::Shared& s, std::string step) {
  std::lock_guard lock(s.mutex);
  s.step = std::move(step);
}

void Finish(WiiuFigures::Shared& s, std::string summary) {
  HubLog("wiiu figures: " + summary);
  {
    std::lock_guard lock(s.mutex);
    s.summary = std::move(summary);
  }
  s.progress = 1.0f;
  s.done = true;
}

fs::path PackageDir() { return LocalAppDataDir() / "CoreOfLight" / "wiiu-tools" / kPackageName; }

// Where a .wua's content/archives is unpacked for the converter (wua_unpack.h, #166). Gone again before a run's summary
// shows; one a closed or crashed launcher left behind goes at the next start or take-out. True when it is gone.
fs::path WuaScratch() { return LocalAppDataDir() / "CoreOfLight" / "wiiu-tools" / ".wua-game"; }
// A scratch folder beside the .wua (WuaScratchFor) is noted here, so the next start or take-out can remove one that a
// closed or crashed run left behind; only a folder of exactly that name is ever removed.
constexpr const char* kBesideName = ".coreoflight-wua-unpack";
fs::path WuaScratchNote() { return LocalAppDataDir() / "CoreOfLight" / "wiiu-tools" / "wua-scratch.txt"; }
bool RemoveWuaScratch() {
  std::error_code ec;
  fs::remove_all(WuaScratch(), ec);
  bool gone = !fs::exists(WuaScratch(), ec);
  std::string noted;
  {
    std::ifstream note(WuaScratchNote());
    std::getline(note, noted);
  }
  if (!noted.empty()) {
    const fs::path beside = PathFromUtf8(noted);
    if (beside.filename() == kBesideName) {
      fs::remove_all(beside, ec);
      gone = gone && !fs::exists(beside, ec);
    }
  }
  if (gone) fs::remove(WuaScratchNote(), ec);
  return gone;
}
// Where a .wua is unpacked: beside it when its drive has more free room than the launcher's folder (#191: 19 GB of
// Imaginators archives, 12 GB free on C:, 225 GB on the .wua's drive), else in the launcher's folder.
fs::path WuaScratchFor(const fs::path& wua) {
  std::error_code ec, ec2;
  const fs::path own = WuaScratch();
  fs::create_directories(own.parent_path(), ec);
  const fs::space_info own_room = fs::space(own.parent_path(), ec);
  const fs::space_info beside_room = fs::space(wua.parent_path(), ec2);
  if (ec2 || (!ec && beside_room.available <= own_room.available)) return own;
  const fs::path beside = wua.parent_path() / kBesideName;
  std::ofstream note(WuaScratchNote(), std::ios::trunc);
  note << PathUtf8(beside) << "\n";
  return beside;
}

// Runs `work` while a second thread moves the progress from `from` by `span` times `part` (0..1) every 200 ms and calls
// `tick` (may be empty) each time; `work`'s result.
template <class Work>
auto WithProgress(WiiuFigures::Shared& s, const std::atomic<float>& part, float from, float span,
                  const std::function<void()>& tick, Work&& work) {
  std::atomic<bool> running{true};
  std::thread watch([&] {
    while (running) {
      s.progress = from + span * part.load();
      if (tick) tick();
      std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }
  });
  auto result = work();
  running = false;
  watch.join();
  return result;
}

// The files the converter's game has and the other one hasn't, besides the one both look for (find_wiiu: Bowser.pak):
// SuperChargers' driver challenge APA4 (superpatcher needs it); Imaginators has none known, the converter tells.
std::vector<std::string> WuaMarkers(WiiuFigures::Game game) {
  if (game == WiiuFigures::Game::kSuperChargers) return {"Bowser.pak", "APA4.pak"};
  return {"Bowser.pak"};
}

// The package unpacked in PackageDir(): there already (its manifest.json), else downloaded (or copied from
// COREOFLIGHT_WIIU_PACKAGE), checked against kPackageSha256 and unpacked. Progress 0..0.3.
bool EnsurePackage(WiiuFigures::Shared& s, bool german, std::string& error) {
  std::error_code ec;
  const fs::path dir = PackageDir();
  if (fs::exists(dir / "manifest.json", ec)) return true;
  const fs::path zip = DownloadsDir() / (std::string(kPackageName) + ".zip");
  fs::create_directories(zip.parent_path(), ec);
  if (FileSha256(zip) != kPackageSha256) {
    SetStep(s, german ? std::string("Lade den Wii-U-Konverter (") + kPackageSize + ", nur einmal)"
                      : std::string(T("Getting the Wii U converter (")) + kPackageSize + T(", once)"));
    const std::string local = EnvVarUtf8("COREOFLIGHT_WIIU_PACKAGE");
    if (!local.empty()) {
      fs::copy_file(PathFromUtf8(local), zip, fs::copy_options::overwrite_existing, ec);
    } else if (Offline()) {
      error = german ? "Offline: Der Wii-U-Konverter wird nicht geladen." : T("Offline: the Wii U converter isn't downloaded.");
      return false;
    } else {
      std::atomic<float> got{0.0f};
      const bool ok =
          WithProgress(s, got, 0.0f, 0.25f, {}, [&] { return DownloadFile(kPackageUrl, zip, &got, nullptr, kPackageSha256); });
      if (!ok) {
        error = german ? "Der Wii-U-Konverter lie\xC3\x9F sich nicht laden (Internet?)."
                       : T("Couldn't download the Wii U converter (internet?).");
        return false;
      }
    }
    if (FileSha256(zip) != kPackageSha256) {
      fs::remove(zip, ec);
      error = german ? "Der Wii-U-Konverter kam besch\xC3\xA4" "digt an." : T("The Wii U converter arrived damaged.");
      return false;
    }
  }
  SetStep(s, german ? "Entpacke den Wii-U-Konverter" : T("Unpacking the Wii U converter"));
  const fs::path unpack = dir.parent_path() / ".unpack";
  fs::remove_all(unpack, ec);
  std::atomic<float> part{0.0f};
  std::string why;
  if (!ExtractZip(zip, unpack, &part, why) || !fs::exists(unpack / kPackageName / "manifest.json", ec)) {
    HubWarn("wiiu figures: unpacking failed: " + why);
    fs::remove_all(unpack, ec);
    error = german ? "Der Wii-U-Konverter lie\xC3\x9F sich nicht entpacken." : T("Couldn't unpack the Wii U converter.");
    return false;
  }
  fs::remove_all(dir, ec);
  std::error_code moved;
  fs::rename(unpack / kPackageName, dir, moved);
  fs::remove_all(unpack, ec);
  if (moved) {
    HubWarn("wiiu figures: moving the unpacked converter failed: " + moved.message());
    error = german ? "Der Wii-U-Konverter lie\xC3\x9F sich nicht ablegen." : T("Couldn't put the Wii U converter in place.");
    return false;
  }
  fs::remove(zip, ec);
#ifndef _WIN32
  // The zip carries the x bits and the unpacker keeps them; set again here all the same (a failure, e.g. a data folder
  // on a noexec mount, is logged: it would show later only as "Python didn't start").
  for (const fs::path& exe : {dir / "python" / "bin" / "python3", dir / "ffmpeg" / "ffmpeg"}) {
    if (!MakeExecutable(exe)) HubWarn("wiiu figures: can't make " + PathUtf8(exe) + " executable");
  }
#endif
  s.progress = 0.3f;
  return true;
}

#ifdef _WIN32
// A command line argument quoted the way CommandLineToArgvW reads it back.
std::wstring Quote(const std::wstring& arg) {
  if (!arg.empty() && arg.find_first_of(L" \t\"") == std::wstring::npos) return arg;
  std::wstring out = L"\"";
  size_t slashes = 0;
  for (wchar_t c : arg) {
    if (c == L'\\') {
      ++slashes;
      continue;
    }
    out.append(c == L'"' ? slashes * 2 + 1 : slashes, L'\\');
    slashes = 0;
    out += c;
  }
  out.append(slashes * 2, L'\\');
  return out + L"\"";
}

// This process's environment for the tool: PATH with the package's ffmpeg first, no PYTHON* settings of the
// player's own Python, its output unbuffered and in UTF-8.
std::wstring ToolEnvironment(const fs::path& ffmpeg_dir) {
  std::vector<std::wstring> vars;
  if (wchar_t* block = GetEnvironmentStringsW()) {
    for (const wchar_t* p = block; *p; p += wcslen(p) + 1) {
      std::wstring v = p;
      std::wstring upper = v;
      std::transform(upper.begin(), upper.end(), upper.begin(), ::towupper);
      if (upper.rfind(L"PYTHON", 0) == 0) continue;
      if (upper.rfind(L"PATH=", 0) == 0) v = L"PATH=" + ffmpeg_dir.wstring() + L";" + v.substr(5);
      vars.push_back(std::move(v));
    }
    FreeEnvironmentStringsW(block);
  }
  vars.push_back(L"PYTHONUNBUFFERED=1");
  vars.push_back(L"PYTHONIOENCODING=utf-8");
  std::sort(vars.begin(), vars.end(), [](const std::wstring& a, const std::wstring& b) { return _wcsicmp(a.c_str(), b.c_str()) < 0; });
  std::wstring env;
  for (const std::wstring& v : vars) env += v + L'\0';
  return env + L'\0';
}

// Runs the package's Python on `args` in the package folder, without a window; every line it prints (output and
// errors) goes to `line`. Its exit code, -1 if it didn't start.
int RunPython(const std::vector<Arg>& args, const std::function<void(const std::string&)>& line) {
  const fs::path dir = PackageDir();
  std::wstring command = Quote((dir / "python" / "python.exe").wstring());
  for (const std::wstring& a : args) command += L" " + Quote(a);
  SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
  HANDLE read = nullptr, write = nullptr;
  if (!CreatePipe(&read, &write, &sa, 0)) return -1;
  SetHandleInformation(read, HANDLE_FLAG_INHERIT, 0);
  HANDLE nul = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);
  STARTUPINFOW si{};
  si.cb = sizeof(si);
  si.dwFlags = STARTF_USESTDHANDLES;
  si.hStdInput = nul;
  si.hStdOutput = write;
  si.hStdError = write;
  PROCESS_INFORMATION pi{};
  std::wstring env = ToolEnvironment(dir / "ffmpeg");
  const std::wstring cwd = dir.wstring();
  // Suspended until it is in the job below, so nothing it starts escapes the job.
  const BOOL started =
      CreateProcessW(nullptr, command.data(), nullptr, nullptr, TRUE,
                     CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT | CREATE_SUSPENDED, env.data(), cwd.c_str(), &si, &pi);
  CloseHandle(write);
  if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
  if (!started) {
    CloseHandle(read);
    return -1;
  }
  // The tool (and the ffmpeg it starts) ends with the launcher: a job that kills its processes when its last handle
  // closes, which this process holds until it exits.
  static HANDLE job = [] {
    HANDLE j = CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (j) SetInformationJobObject(j, JobObjectExtendedLimitInformation, &limits, sizeof(limits));
    return j;
  }();
  if (job) AssignProcessToJobObject(job, pi.hProcess);
  ResumeThread(pi.hThread);
  char buffer[4096];
  DWORD got = 0;
  std::string pending;
  while (ReadFile(read, buffer, sizeof(buffer), &got, nullptr) && got) {
    pending.append(buffer, got);
    size_t at;
    while ((at = pending.find_first_of("\r\n")) != std::string::npos) {
      if (at) line(pending.substr(0, at));
      pending.erase(0, at + 1);
    }
  }
  if (!pending.empty()) line(pending);
  CloseHandle(read);
  WaitForSingleObject(pi.hProcess, INFINITE);
  DWORD code = 1;
  GetExitCodeProcess(pi.hProcess, &code);
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  return int(code);
}
#else
// Runs the package's python3 on `args` in the package folder (#173): its packages through PYTHONPATH, ffmpeg first on
// PATH, no PYTHON* settings of the player's own Python, unbuffered UTF-8 output. Every line it prints (output and
// errors) goes to `line`. Its exit code, -1 if it didn't start. On Linux the tool dies with the launcher (the
// parent-death signal); everything the child does before exec is built here, before the fork.
int RunPython(const std::vector<Arg>& args, const std::function<void(const std::string&)>& line) {
  const fs::path dir = PackageDir();
  const std::string python = (dir / "python" / "bin" / "python3").string();
  const std::string cwd = dir.string();
  std::vector<std::string> argv_s = {python};
  argv_s.insert(argv_s.end(), args.begin(), args.end());
  std::vector<std::string> env_s;
  bool path_set = false;
  for (char** e = environ; e && *e; ++e) {
    std::string v = *e;
    // Not the player's own Python settings, nor libraries the launcher was started with (an AppImage's
    // LD_LIBRARY_PATH, Steam's overlay in LD_PRELOAD): the package brings its own.
    if (v.rfind("PYTHON", 0) == 0 || v.rfind("LD_PRELOAD=", 0) == 0 || v.rfind("LD_LIBRARY_PATH=", 0) == 0) continue;
    if (v.rfind("PATH=", 0) == 0) {
      v = "PATH=" + (dir / "ffmpeg").string() + ":" + v.substr(5);
      path_set = true;
    }
    env_s.push_back(std::move(v));
  }
  if (!path_set) env_s.push_back("PATH=" + (dir / "ffmpeg").string() + ":/usr/bin:/bin");
  env_s.push_back("PYTHONPATH=" + (dir / "site-packages").string());
  env_s.push_back("PYTHONNOUSERSITE=1");
  env_s.push_back("PYTHONUNBUFFERED=1");
  env_s.push_back("PYTHONIOENCODING=utf-8");
  std::vector<char*> argv, envp;
  for (std::string& a : argv_s) argv.push_back(a.data());
  argv.push_back(nullptr);
  for (std::string& v : env_s) envp.push_back(v.data());
  envp.push_back(nullptr);
  // Close-on-exec: a game started from the hub while this runs must not keep the pipe's write end (the read below
  // would wait for that game to end).
  int fds[2];
  if (pipe2(fds, O_CLOEXEC) != 0) return -1;
  const pid_t pid = fork();
  if (pid < 0) {
    close(fds[0]);
    close(fds[1]);
    return -1;
  }
  if (pid == 0) {
#ifdef __linux__
    prctl(PR_SET_PDEATHSIG, SIGKILL);
#endif
    const int nul = open("/dev/null", O_RDONLY | O_CLOEXEC);
    if (nul >= 0) dup2(nul, 0);  // (dup2 leaves 0, 1 and 2 open across the exec)
    dup2(fds[1], 1);
    dup2(fds[1], 2);
    close(fds[0]);
    close(fds[1]);
    if (chdir(cwd.c_str()) != 0) _exit(127);
    execve(python.c_str(), argv.data(), envp.data());
    _exit(127);
  }
  close(fds[1]);
  char buffer[4096];
  std::string pending;
  for (;;) {
    const ssize_t got = read(fds[0], buffer, sizeof(buffer));
    if (got < 0 && errno == EINTR) continue;
    if (got <= 0) break;
    pending.append(buffer, size_t(got));
    size_t at;
    while ((at = pending.find_first_of("\r\n")) != std::string::npos) {
      if (at) line(pending.substr(0, at));
      pending.erase(0, at + 1);
    }
  }
  if (!pending.empty()) line(pending);
  close(fds[0]);
  int status = 0;
  while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
  }
  if (!WIFEXITED(status)) return -2;  // killed by a signal (out of memory, say): not the tool's own failure
  const int code = WEXITSTATUS(status);
  return code == 127 ? -1 : code;  // 127: exec failed (no package Python)
}
#endif

// The tool's lines in the log and the last one as the step ("PROGRESS 12/40 text" lines, if the tool prints them, set
// the progress between `from` and `to`); the last ones kept for an error message.
struct ToolOutput {
  WiiuFigures::Shared& s;
  float from, to;
  std::vector<std::string> last;
  void operator()(const std::string& text) {
    HubLog("wiiu tool: " + text);
    std::string shown = text;
    if (text.rfind("PROGRESS ", 0) == 0) {
      const int done = std::atoi(text.c_str() + 9);
      const size_t slash = text.find('/');
      const int total = slash == std::string::npos ? 0 : std::atoi(text.c_str() + slash + 1);
      if (total > 0) s.progress = from + (to - from) * std::clamp(float(done) / float(total), 0.0f, 1.0f);
      const size_t space = text.find(' ', 9);
      shown = space == std::string::npos ? std::string() : text.substr(space + 1);
    }
    if (!shown.empty()) SetStep(s, shown.size() > 90 ? shown.substr(0, 87) + "..." : shown);
    last.push_back(text);
    if (last.size() > 4) last.erase(last.begin());
  }
};

// The tool's last line for an error message, short enough for the toast (a missing-files error lists dozens; the
// whole line is in coreoflight.log).
std::string LastLine(const ToolOutput& out) {
  if (out.last.empty()) return {};
  const std::string& line = out.last.back();
  return line.size() > 160 ? line.substr(0, 157) + "..." : line;
}

}  // namespace

bool WiiuFigures::LooksLikeWiiuGame(const fs::path& folder) {
  std::error_code ec;
  return fs::is_directory(folder / "content" / "archives", ec) || fs::is_directory(folder / "archives", ec) ||
         folder.filename() == "archives";
}

const WiiuFigures::Changes::File* WiiuFigures::Changes::Find(const std::string& path) const {
  for (const File& file : files) {
    if (file.path == path) return &file;
  }
  return nullptr;
}

bool WiiuFigures::Changes::Wrote(const std::string& path, const fs::path& file) const {
  const File* changed = Find(path);
  return changed && !changed->new_sha256.empty() && Sha256FileHex(file) == changed->new_sha256;
}

WiiuFigures::Changes WiiuFigures::ChangesIn(const fs::path& rom) {
  Changes changes;
  const fs::path game = rom.parent_path();
  for (WiiuFigures::Game g : {Game::kSuperChargers, Game::kImaginators}) {
    const fs::path backup = game / ToolFor(g).backup;
    std::ifstream in(backup / "manifest.json", std::ios::binary);
    if (!in) continue;
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    ParseWiiuManifest(text, backup, changes.files);
  }
  return changes;
}

bool WiiuFigures::Installed(const fs::path& rom) {
  std::error_code ec;
  const fs::path game = rom.parent_path();
  for (WiiuFigures::Game g : {Game::kSuperChargers, Game::kImaginators}) {
    if (fs::exists(game / ToolFor(g).backup / "manifest.json", ec)) return true;
  }
  return false;
}

std::string WiiuFigures::step() const {
  if (!shared_) return {};
  std::lock_guard lock(shared_->mutex);
  return shared_->step;
}

std::string WiiuFigures::TakeSummary() {
  if (!shared_ || !shared_->done) return {};
  std::lock_guard lock(shared_->mutex);
  if (shared_->taken) return {};
  shared_->taken = true;
  return shared_->summary;
}

bool WiiuFigures::Supported() {
#ifdef COREOFLIGHT_WIIU_SUPPORTED
  return true;
#else
  return false;
#endif
}

const char* WiiuFigures::PackageSize() {
#ifdef COREOFLIGHT_WIIU_SUPPORTED
  return kPackageSize;
#else
  return "";
#endif
}

int WiiuFigures::SelfCheck() {
  if (!Supported()) {
    std::printf("the Wii U figures aren't available on this platform\n");
    return 1;
  }
  Shared s;
  std::string error;
  std::printf("package: %s\n", PathUtf8(PackageDir()).c_str());
  if (!EnsurePackage(s, false, error)) {
    std::printf("package FAILED: %s\n", error.c_str());
    return 1;
  }
  std::printf("package ok\n");
  int failed = 0;
  for (Game game : {Game::kSuperChargers, Game::kImaginators}) {
    const Tool& tool = ToolFor(game);
    std::vector<std::string> lines;
    const int code = RunPython({(PackageDir() / tool.script).native(), A("--help")},
                               [&](const std::string& text) { lines.push_back(text); });
    bool usage = false, install = false;
    for (const std::string& l : lines) {
      usage = usage || l.find("usage") != std::string::npos;
      install = install || l.find("--install") != std::string::npos;
    }
    const bool ok = code == 0 && usage && install;
    std::printf("%s: exit %d, %zu lines%s\n", tool.script, code, lines.size(), ok ? ", ok" : ", FAILED");
    if (!ok && !lines.empty()) std::printf("  last: %s\n", lines.back().c_str());
    failed += !ok;
  }
  return failed ? 1 : 0;
}

#ifndef _WIN32
// Core of Light #173 (a player's report, 0.6.0-beta.3 on a Steam Deck): SkyP4tcher's tools want the game's Windows
// name, <game>recompiled.exe, in the game folder. superpatcher stopped with "superchargersrecompiled.exe not found in
// ...: give the Core of Light SuperChargers folder" although the folder was right. Both tools only read that file, to
// see whether the build takes its memory slot sizes from the .toml (the Linux binaries do: superpatcher's
// hero_data_slot_size, imagipatcher's heap marks), and then write the .toml. So while a tool runs, a link with the
// Windows name points at the Linux binary; it goes afterwards, and only a link this made.
class WindowsNameLink {
 public:
  WindowsNameLink(const fs::path& dir, WiiuFigures::Game game) {
    const std::string name =
        game == WiiuFigures::Game::kImaginators ? "imaginatorsrecompiled" : "superchargersrecompiled";
    std::error_code ec;
    if (!fs::is_regular_file(dir / name, ec)) return;
    const fs::path link = dir / (name + ".exe");
    if (fs::symlink_status(link, ec).type() != fs::file_type::not_found) return;  // something there already: leave it
    fs::create_symlink(name, link, ec);  // relative, so the folder can move
    if (ec) {
      HubWarn("wiiu figures: no " + name + ".exe link for the converter: " + ec.message());
      return;
    }
    link_ = link;
  }
  ~WindowsNameLink() {
    std::error_code ec;
    if (!link_.empty() && fs::is_symlink(fs::symlink_status(link_, ec))) fs::remove(link_, ec);
  }
  WindowsNameLink(const WindowsNameLink&) = delete;
  WindowsNameLink& operator=(const WindowsNameLink&) = delete;

 private:
  fs::path link_;
};
#endif

void WiiuFigures::Start(Game game, const fs::path& wiiu, const fs::path& rom, const fs::path& exe_dir, bool german) {
  shared_ = std::make_shared<Shared>();
  std::thread([s = shared_, game, wiiu, rom, exe_dir, german] {
    if (!Supported()) {
      return Finish(*s, german ? "Die Wii-U-Figuren gibt es auf diesem System nicht."
                               : T("The Wii U figures aren't available on this system."));
    }
    const Tool& tool = ToolFor(game);
    // A .wua (Cemu's compressed Wii U game, CoL #166): the game's content/archives unpacked into a scratch folder first
    // (wua_unpack.h), which goes again before the summary shows, also when the tool failed. One an earlier run left
    // behind goes first, before anything can stop this run; if it can't, the tool would read its files: stop.
    if (!RemoveWuaScratch()) {
      return Finish(*s, german ? "Ein alter Zwischenordner l\xC3\xA4sst sich nicht l\xC3\xB6schen (" +
                                     PathUtf8(WuaScratch()) + ")."
                               : T("An old temporary folder can't be removed (") + PathUtf8(WuaScratch()) + ").");
    }
    const fs::path scratch = IsWuaFile(wiiu) ? WuaScratchFor(wiiu) : WuaScratch();
    auto end = [&](std::string summary) {
      RemoveWuaScratch();
      Finish(*s, std::move(summary));
    };
    std::string error;
    if (!EnsurePackage(*s, german, error)) return Finish(*s, error);
    // The title update's own package list back first (ImaginatorsRecomp #19); it gets the new conversion's below.
    if (!UndoWiiuUpdateList(rom)) {
      return end(german ? std::string(tool.name_de) + " l\xC3\xA4sst sich gerade nicht \xC3\xA4ndern (l\xC3\xA4uft es noch?)."
                        : std::string(tool.name_en) + T(" can't be changed right now (is it still running?)."));
    }
    fs::path source = wiiu;
    float tool_from = 0.3f;
    if (IsWuaFile(wiiu)) {
      SetStep(*s, german ? "Entpacke deine .wua" : T("Unpacking your .wua"));
      std::atomic<float> part{0.0f};
      std::atomic<uint64_t> total{0};
      bool sized = false;
      auto size_step = [&] {
        // The size once it is known: some GB, a few minutes.
        if (sized || !total.load()) return;
        sized = true;
        char gb[32];
        std::snprintf(gb, sizeof(gb), "%.1f", double(total.load()) / double(1ull << 30));
        std::string text = gb;
        if (german) std::replace(text.begin(), text.end(), '.', ',');
        SetStep(*s, german ? "Entpacke deine .wua (" + text + " GB, ein paar Minuten)"
                           : T("Unpacking your .wua (") + text + T(" GB, a few minutes)"));
      };
      ErrorText why;
      const bool unpacked = WithProgress(*s, part, 0.3f, 0.15f, size_step, [&] {
        return UnpackWuaArchives(wiiu, scratch, WuaMarkers(game), &part, &total, why);
      });
      if (!unpacked) {
        HubWarn("wiiu figures: " + PathUtf8(wiiu.filename()) + ": " + why.log);
        return end((german ? "Die .wua lie\xC3\x9F sich nicht entpacken. " : T("Couldn't unpack the .wua. ")) + why.In(german));
      }
      HubLog("wiiu figures: " + PathUtf8(wiiu.filename()) + ": content/archives unpacked");
      source = scratch;
      tool_from = 0.45f;
    }
    // Imaginators with another language imported (CoL #124): the earlier pointing of Bowser's and Donkey Kong's texts
    // undone first (the tool leaves a file alone that changed since its install), and the Wii U files of that language
    // kept next to the disc's own, so their texts can show it too.
    std::vector<Arg> args = {(PackageDir() / tool.script).native(), A("--wiiu"), source.native(), A("--install"),
                             exe_dir.native()};
    std::string imported;
    if (game == Game::kImaginators) {
      if (!UndoWiiuText(rom)) {
        return end(german ? "Imaginators l\xC3\xA4sst sich gerade nicht \xC3\xA4ndern (l\xC3\xA4uft es noch?)."
                          : T("Imaginators can't be changed right now (is it still running?)."));
      }
      imported = ImportedLanguage(rom);
      std::vector<std::string> languages = ImaginatorsInstallLanguages(rom);
      if (imported.size() == 2 && !languages.empty() &&
          std::find(languages.begin(), languages.end(), imported) == languages.end()) {
        Arg list = A(imported);
        for (const std::string& l : languages) list += A(",") + A(l);
        args.push_back(A("--languages"));
        args.push_back(list);
        HubLog("Wii U figures: with the imported " + imported + " text");
      } else {
        imported.clear();
      }
    }
    SetStep(*s, german ? "Wandle deine Wii-U-Dateien um (ein paar Minuten)" : T("Converting your Wii U files (a few minutes)"));
    ToolOutput out{*s, tool_from, 0.99f, {}};
#ifndef _WIN32
    const WindowsNameLink windows_name(exe_dir, game);
#endif
    int code = RunPython(args, std::ref(out));
    if (code > 0 && !imported.empty()) {
      // A Wii U game without that language (its files missing): converted as before, with the disc's languages only.
      HubWarn("Wii U figures: not with " + imported + " (" + LastLine(out) + "), again with the disc's languages");
      args.resize(args.size() - 2);
      imported.clear();
      code = RunPython(args, std::ref(out));
    }
    if (code != 0) {
      std::string why = LastLine(out);
      const std::string plain = WiiuToolText(why, german);
      // The converter reads some of the game's archives through others: with only a part of the game's files in the
      // folder it stops on a nonsense offset or a missing file (Core of Light #273, a player who had left files out to
      // save space).
      for (const char* sign : {"struct.error", "FileNotFoundError", "KeyError"}) {
        if (code < 0 || plain != why || why.find(sign) == std::string::npos) continue;
        HubWarn("Wii U figures: " + why);
        why = german ? "In deinem Wii-U-Spiel fehlen wohl Dateien. Nimm das ganze Spiel, am einfachsten die .wua so, wie sie ist. (" +
                           why + ")"
                     : T("Your Wii U game seems to be missing files. Use the complete game; the .wua as it is works best. (") +
                           why + ")";
        break;
      }
      // A stop half way is undone by the take-out button: the tool wrote its manifest before each change.
      return end((german ? "Das ging nicht: " : T("That didn't work: ")) +
                 (code == -2   ? std::string(german ? "Der Konverter wurde beendet (zu wenig Speicher?)."
                                                    : T("The converter was stopped (out of memory?)."))
                  : code < 0 ? std::string(german ? "Python startete nicht." : T("Python didn't start."))
                  : plain != LastLine(out) ? plain
                                           : why));
    }
    if (!imported.empty()) {
      const int texts = PointWiiuTextAtImport(rom);
      HubLog("Wii U figures: " + std::to_string(texts) + " text(s) in " + imported);
    }
    // A title update reads its own package list: it gets the Wii U characters' entries too (ImaginatorsRecomp #19).
    // If that fails (the game running), the next start from here does it.
    const bool update_list = SyncWiiuUpdateList(rom) >= 0;
    end(german ? std::string("Die Wii-U-Figuren sind in ") + tool.name_de + ": im Portal-Men\xC3\xBC unter Nintendo." +
                     (update_list ? "" : " Das Titel-Update bekommt sie beim n\xC3\xA4" "chsten Start von hier.")
               : std::string(T("The Wii U figures are in ")) + tool.name_en + T(": in the portal menu under Nintendo.") +
                     (update_list ? "" : T(" The title update gets them the next time you start the game from here.")));
  }).detach();
}

void WiiuFigures::StartRestore(Game game, const fs::path& rom, const fs::path& exe_dir, bool german) {
  shared_ = std::make_shared<Shared>();
  std::thread([s = shared_, game, rom, exe_dir, german] {
    if (!Supported()) {
      return Finish(*s, german ? "Die Wii-U-Figuren gibt es auf diesem System nicht."
                               : T("The Wii U figures aren't available on this system."));
    }
    const Tool& tool = ToolFor(game);
    RemoveWuaScratch();  // what a closed or crashed .wua run left behind (#166)
    std::string error;
    if (!EnsurePackage(*s, german, error)) return Finish(*s, error);
    // Bowser's and Donkey Kong's texts pointed at the imported language (CoL #124) back first, or the tool would
    // leave their changed files in.
    if (game == Game::kImaginators && !UndoWiiuText(rom)) {
      return Finish(*s, german ? "Imaginators l\xC3\xA4sst sich gerade nicht \xC3\xA4ndern (l\xC3\xA4uft es noch?)."
                               : T("Imaginators can't be changed right now (is it still running?)."));
    }
    // The title update's own package list back too (ImaginatorsRecomp #19): it names the Wii U characters' files.
    if (!UndoWiiuUpdateList(rom)) {
      return Finish(*s, german ? std::string(tool.name_de) + " l\xC3\xA4sst sich gerade nicht \xC3\xA4ndern (l\xC3\xA4uft es noch?)."
                               : std::string(tool.name_en) + T(" can't be changed right now (is it still running?)."));
    }
    SetStep(*s, german ? "Lege die Originaldateien zur\xC3\xBC" "ck" : T("Putting the original files back"));
    ToolOutput out{*s, 0.3f, 0.99f, {}};
    bool kept = false;
    const int code = RunPython({(PackageDir() / tool.script).native(), A("--uninstall"), exe_dir.native()},
                               [&](const std::string& text) {
                                 out(text);
                                 if (text.find("left as it is") != std::string::npos) kept = true;
                               });
    if (code != 0) {
      const std::string why = LastLine(out);
      return Finish(*s, (german ? "Nicht alles lie\xC3\x9F sich zur\xC3\xBC" "cklegen: " : T("Not everything could be put back: ")) +
                            WiiuToolText(why, german));
    }
    // A file an update replaced since the install stays as it is (the tool's report names it).
    Finish(*s, german ? std::string(tool.name_de) + " ist wieder wie vorher." +
                            (kept ? " Was ein Update seitdem ersetzt hat, bleibt so (coreoflight.log)." : "")
                      : std::string(tool.name_en) + T(" is back as it was.") +
                            (kept ? T(" Files an update has replaced since then stay as they are (see coreoflight.log).") : ""));
  }).detach();
}

}  // namespace coreoflight
