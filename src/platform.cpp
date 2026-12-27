#include "platform.h"

#include "portal/system_locale.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#include <shellapi.h>
#include <shlobj.h>
#else
#include <archive.h>
#include <archive_entry.h>
#include <fcntl.h>
#include <openssl/evp.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <array>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <memory>
#include <mutex>
#include <system_error>
#include <thread>
#include <vector>

namespace coreoflight {
namespace fs = std::filesystem;

namespace {

#ifdef _WIN32
std::string WideToUtf8(std::wstring_view w) {
  if (w.empty()) return {};
  const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
  if (n <= 0) return {};
  std::string out(size_t(n), '\0');
  WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), out.data(), n, nullptr, nullptr);
  return out;
}

std::wstring Utf8ToWide(std::string_view s) {
  if (s.empty()) return {};
  const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
  if (n <= 0) return {};
  std::wstring out(size_t(n), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), out.data(), n);
  return out;
}

fs::path KnownWinFolder(REFKNOWNFOLDERID id) {
  PWSTR raw = nullptr;
  fs::path out;
  if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &raw)) && raw) out = raw;
  CoTaskMemFree(raw);
  return out;
}
#else
// Two handles of one process (ShareProcessHandle) share what is known of it: its end is told only once.
struct PosixProcess {
  struct State {
    pid_t pid = -1;
    bool exited = false;
    int exit_code = -1;
  };
  std::shared_ptr<State> state = std::make_shared<State>();
};

std::mutex g_orphan_mutex;
std::vector<pid_t> g_orphan_pids;

void SweepOrphanPids() {
  std::lock_guard lock(g_orphan_mutex);
  for (auto it = g_orphan_pids.begin(); it != g_orphan_pids.end();) {
    int status = 0;
    const pid_t r = waitpid(*it, &status, WNOHANG);
    if (r == *it || (r < 0 && errno == ECHILD)) {
      it = g_orphan_pids.erase(it);
    } else {
      ++it;
    }
  }
}

std::string XdgConfigDir() {
  if (const char* p = std::getenv("XDG_CONFIG_HOME"); p && *p) return p;
  if (const char* h = std::getenv("HOME"); h && *h) return std::string(h) + "/.config";
  return ".";
}

std::string XdgDataHome() {
  if (const char* p = std::getenv("XDG_DATA_HOME"); p && *p) return p;
  if (const char* h = std::getenv("HOME"); h && *h) return std::string(h) + "/.local/share";
  return ".";
}

fs::path ReadXdgUserDir(const char* key, const char* fallback_subdir) {
  if (const char* env = std::getenv(key); env && *env) return PathFromUtf8(env);
  const std::string home = [] {
    const char* h = std::getenv("HOME");
    return h && *h ? std::string(h) : std::string(".");
  }();
  std::ifstream in(XdgConfigDir() + "/user-dirs.dirs");
  const std::string prefix = std::string(key) + "=";
  for (std::string line; std::getline(in, line);) {
    while (!line.empty() && (line[0] == ' ' || line[0] == '\t')) line.erase(line.begin());
    if (!line.starts_with(prefix)) continue;
    std::string val = line.substr(prefix.size());
    while (!val.empty() && (val.back() == '\r' || val.back() == ' ' || val.back() == '\t')) val.pop_back();
    if (val.size() >= 2 && val.front() == '"' && val.back() == '"') {
      val = val.substr(1, val.size() - 2);
    }
    if (val == "$HOME") return PathFromUtf8(home);
    if (val.starts_with("$HOME/")) return PathFromUtf8(home + val.substr(5));
    if (!val.empty() && val[0] == '/') return PathFromUtf8(val);
  }
  return PathFromUtf8(home) / fallback_subdir;
}

std::string UrlEncodePath(const std::string& path) {
  std::string out;
  out.reserve(path.size() + 16);
  for (unsigned char c : path) {
    const bool safe = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
                      c == '/' || c == '-' || c == '_' || c == '.' || c == '~';
    if (safe) {
      out.push_back(char(c));
    } else {
      char hex[4];
      std::snprintf(hex, sizeof(hex), "%%%02X", unsigned(c));
      out += hex;
    }
  }
  return out;
}

#endif

constexpr uint64_t kWindowsEpochDiffSeconds = 11644473600ULL;

}  // namespace

std::string PathUtf8(const fs::path& path) {
  const std::u8string u8 = path.u8string();
  return std::string(u8.begin(), u8.end());
}

fs::path PathFromUtf8(std::string_view utf8) {
  return fs::path(std::u8string(utf8.begin(), utf8.end()));
}

std::string GenericPathUtf8(const fs::path& path) {
  const std::u8string u8 = path.generic_u8string();
  return std::string(u8.begin(), u8.end());
}

fs::path WithPathSuffix(const fs::path& path, std::string_view suffix) {
#ifdef _WIN32
  return fs::path(path.native() + Utf8ToWide(suffix));
#else
  return PathFromUtf8(PathUtf8(path) + std::string(suffix));
#endif
}

bool IsRealToySubpath(const fs::path& path) {
  return GenericPathUtf8(path).find("/real/") != std::string::npos;
}

fs::path SelfExePath() {
#ifdef _WIN32
  std::wstring buf(MAX_PATH, L'\0');
  for (;;) {
    const DWORD n = GetModuleFileNameW(nullptr, buf.data(), DWORD(buf.size()));
    if (n == 0) return {};
    if (n < buf.size()) {
      buf.resize(n);
      return fs::path(buf);
    }
    buf.resize(buf.size() * 2);
  }
#else
  std::error_code ec;
  return fs::read_symlink("/proc/self/exe", ec);
#endif
}

fs::path LocalAppDataDir() {
#ifdef _WIN32
  return KnownWinFolder(FOLDERID_LocalAppData);
#else
  return PathFromUtf8(XdgDataHome());
#endif
}

fs::path DesktopDir() {
#ifdef _WIN32
  return KnownWinFolder(FOLDERID_Desktop);
#else
  return ReadXdgUserDir("XDG_DESKTOP_DIR", "Desktop");
#endif
}

fs::path UserDownloadsDir() {
#ifdef _WIN32
  return KnownWinFolder(FOLDERID_Downloads);
#else
  fs::path d = ReadXdgUserDir("XDG_DOWNLOAD_DIR", "Downloads");
  std::error_code ec;
  return (!d.empty() && fs::is_directory(d, ec)) ? d : fs::path();
#endif
}

fs::path TempDir() {
#ifdef _WIN32
  wchar_t temp[MAX_PATH] = L"";
  GetTempPathW(MAX_PATH, temp);
  return fs::path(temp);
#else
  std::error_code ec;
  fs::path p = fs::temp_directory_path(ec);
  return p.empty() ? fs::path("/tmp") : p;
#endif
}

std::string EnvVarUtf8(const char* name) {
  if (!name) return {};
#ifdef _WIN32
  const std::wstring wname = Utf8ToWide(name);
  const DWORD needed = GetEnvironmentVariableW(wname.c_str(), nullptr, 0);
  if (needed == 0) return {};
  std::wstring buf(needed, L'\0');
  const DWORD written = GetEnvironmentVariableW(wname.c_str(), buf.data(), needed);
  if (written == 0 || written >= needed) return {};
  return WideToUtf8(std::wstring_view(buf.data(), written));
#else
  const char* v = std::getenv(name);
  return v ? std::string(v) : std::string();
#endif
}

std::string CurrentUserName() {
#ifdef _WIN32
  wchar_t buf[256] = L"";
  DWORD n = DWORD(std::size(buf));
  if (GetUserNameW(buf, &n) && n > 1) return WideToUtf8(std::wstring_view(buf, n - 1));
  return EnvVarUtf8("USERNAME");
#else
  if (std::string u = EnvVarUtf8("USER"); !u.empty()) return u;
  return EnvVarUtf8("LOGNAME");
#endif
}

std::string CurrentComputerName() {
#ifdef _WIN32
  wchar_t buf[MAX_COMPUTERNAME_LENGTH + 1] = L"";
  DWORD n = DWORD(std::size(buf));
  if (GetComputerNameW(buf, &n) && n > 0) return WideToUtf8(std::wstring_view(buf, n));
  return EnvVarUtf8("COMPUTERNAME");
#else
  char buf[256] = {};
  if (gethostname(buf, sizeof(buf) - 1) == 0) return buf;
  return {};
#endif
}

std::string CpuModelName() {
#ifdef _WIN32
  wchar_t name[256] = L"";
  DWORD size = sizeof(name);
  if (RegGetValueW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",
                   L"ProcessorNameString", RRF_RT_REG_SZ, nullptr, name, &size) != ERROR_SUCCESS) {
    return {};
  }
  std::string out = WideToUtf8(name);
  while (!out.empty() && out.front() == ' ') out.erase(out.begin());
  while (!out.empty() && out.back() == ' ') out.pop_back();
  return out;
#else
  std::ifstream in("/proc/cpuinfo");
  for (std::string line; std::getline(in, line);) {
    if (!line.starts_with("model name")) continue;
    const size_t colon = line.find(':');
    if (colon == std::string::npos) continue;
    std::string out = line.substr(colon + 1);
    while (!out.empty() && (out.front() == ' ' || out.front() == '\t')) out.erase(out.begin());
    while (!out.empty() && (out.back() == ' ' || out.back() == '\r')) out.pop_back();
    return out;
  }
  return {};
#endif
}

std::string OsVersionSummary() {
#ifdef _WIN32
  return {};
#else
  std::string distro;
  {
    std::ifstream in("/etc/os-release");
    for (std::string line; std::getline(in, line);) {
      if (!line.starts_with("PRETTY_NAME=")) continue;
      distro = line.substr(12);
      if (distro.size() >= 2 && distro.front() == '"' && distro.back() == '"') {
        distro = distro.substr(1, distro.size() - 2);
      }
      break;
    }
  }
  struct utsname u {};
  if (uname(&u) == 0) {
    const std::string kernel = std::string(u.sysname) + " " + u.release + " (" + u.machine + ")";
    return distro.empty() ? kernel : distro + " — " + kernel;
  }
  return distro;
#endif
}

std::string SystemLanguage() {
#ifdef _WIN32
  switch (PRIMARYLANGID(GetUserDefaultUILanguage())) {
    case LANG_GERMAN: return "german";
    case LANG_FRENCH: return "french";
    case LANG_ITALIAN: return "italian";
    case LANG_DUTCH: return "dutch";
    case LANG_SPANISH: return "spanish";
    case LANG_PORTUGUESE: return "portuguese";
    case LANG_POLISH: return "polish";
    case LANG_SWEDISH: return "swedish";
    case LANG_NORWEGIAN: return "norwegian";
    case LANG_DANISH: return "danish";
    case LANG_FINNISH: return "finnish";
    default: return "english";
  }
#else
  // The games' own reading (skylanders-portal system_locale.cpp: LC_ALL, LC_MESSAGES, LANG, "C" and
  // "POSIX" skipped), so the launcher's "auto" and a game's "auto" agree on German (#239). Until
  // 2026-12-13 the launcher read LANGUAGE too and kept "C.utf8" as a language: with LANG=C.UTF-8 and
  // LANGUAGE=de it showed German while a game set to auto started in English.
  if (skylanders::CurrentPosixLocale().language == "pl") return "polish";  // no game has it, so the library's list doesn't either
  return skylanders::PosixSystemLanguage();
#endif
}

uint64_t MonotonicMs() {
#ifdef _WIN32
  return GetTickCount64();
#else
  const auto now = std::chrono::steady_clock::now().time_since_epoch();
  return uint64_t(std::chrono::duration_cast<std::chrono::milliseconds>(now).count());
#endif
}

uint64_t NowFileTimeTicks() {
#ifdef _WIN32
  FILETIME ft = {};
  GetSystemTimeAsFileTime(&ft);
  return (uint64_t(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
#else
  const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
                      std::chrono::system_clock::now().time_since_epoch())
                      .count();
  return uint64_t(ns / 100) + kWindowsEpochDiffSeconds * 10000000ULL;
#endif
}

uint64_t PathFileTimeTicks(const fs::path& path) {
#ifdef _WIN32
  WIN32_FILE_ATTRIBUTE_DATA data = {};
  if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data)) return 0;
  return (uint64_t(data.ftLastWriteTime.dwHighDateTime) << 32) | data.ftLastWriteTime.dwLowDateTime;
#else
  struct stat st {};
  if (::stat(PathUtf8(path).c_str(), &st) != 0) return 0;
  const uint64_t secs = uint64_t(st.st_mtim.tv_sec) + kWindowsEpochDiffSeconds;
  const uint64_t nsec_100 = uint64_t(st.st_mtim.tv_nsec) / 100;
  return secs * 10000000ULL + nsec_100;
#endif
}

LocalDateTime NowLocalDateTime() {
  LocalDateTime out;
#ifdef _WIN32
  SYSTEMTIME t = {};
  GetLocalTime(&t);
  out = {t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, t.wMilliseconds};
#else
  const auto now = std::chrono::system_clock::now();
  const std::time_t secs = std::chrono::system_clock::to_time_t(now);
  const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count() % 1000;
  const std::tm t = ToLocalTm(secs);
  out = {uint16_t(t.tm_year + 1900), uint16_t(t.tm_mon + 1), uint16_t(t.tm_mday),
         uint16_t(t.tm_hour),        uint16_t(t.tm_min),      uint16_t(t.tm_sec),
         uint16_t(ms >= 0 ? ms : 0)};
#endif
  return out;
}

std::tm ToLocalTm(std::time_t t) {
  std::tm out{};
#ifdef _WIN32
  localtime_s(&out, &t);
#else
  localtime_r(&t, &out);
#endif
  return out;
}

bool FileTimeToLocalTm(uint64_t filetime_ticks, std::tm& out) {
  out = {};
  if (filetime_ticks == 0) return false;
#ifdef _WIN32
  FILETIME utc{DWORD(filetime_ticks & 0xFFFFFFFFULL), DWORD(filetime_ticks >> 32)};
  FILETIME local{};
  SYSTEMTIME st{};
  if (!FileTimeToLocalFileTime(&utc, &local) || !FileTimeToSystemTime(&local, &st)) return false;
  out.tm_year = int(st.wYear) - 1900;
  out.tm_mon = int(st.wMonth) - 1;
  out.tm_mday = int(st.wDay);
  out.tm_hour = int(st.wHour);
  out.tm_min = int(st.wMinute);
  out.tm_sec = int(st.wSecond);
  out.tm_wday = int(st.wDayOfWeek);
  return true;
#else
  constexpr uint64_t kEpochTicks = kWindowsEpochDiffSeconds * 10000000ULL;
  if (filetime_ticks < kEpochTicks) return false;
  const std::time_t t = static_cast<std::time_t>((filetime_ticks - kEpochTicks) / 10000000ULL);
  return localtime_r(&t, &out) != nullptr;
#endif
}

std::optional<uint64_t> FreeDiskBytes(fs::path path) {
  std::error_code ec;
  while (!path.empty() && !fs::exists(path, ec)) {
    const fs::path parent = path.parent_path();
    if (parent == path) break;
    path = parent;
  }
#ifdef _WIN32
  ULARGE_INTEGER free_bytes{};
  if (!GetDiskFreeSpaceExW(path.c_str(), &free_bytes, nullptr, nullptr)) return std::nullopt;
  return free_bytes.QuadPart;
#else
  if (path.empty()) path = ".";
  const fs::space_info sp = fs::space(path, ec);
  if (ec || sp.available == static_cast<uintmax_t>(-1)) return std::nullopt;
  return uint64_t(sp.available);
#endif
}

bool MoveReplaceFile(const fs::path& from, const fs::path& to) {
#ifdef _WIN32
  return MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
#else
  std::error_code ec;
  fs::rename(from, to, ec);
  if (!ec) return true;
  if (ec == std::errc::cross_device_link) {
    ec.clear();
    fs::copy_file(from, to, fs::copy_options::overwrite_existing, ec);
    if (!ec) {
      fs::remove(from, ec);
      return !ec;
    }
  }
  return false;
#endif
}

bool MoveFileNewAside(const fs::path& from, const fs::path& to) {
#ifdef _WIN32
  return MoveFileExW(from.c_str(), to.c_str(), 0) != 0;
#else
  std::error_code ec;
  if (fs::exists(to, ec) || ec) return false;
  fs::rename(from, to, ec);
  return !ec;
#endif
}

bool MovePathToTrash(const fs::path& path) {
#ifdef _WIN32
  // SHFileOperation wants the paths ended by two null characters.
  std::wstring from = path.wstring();
  from.push_back(L'\0');
  from.push_back(L'\0');
  SHFILEOPSTRUCTW op = {};
  op.wFunc = FO_DELETE;
  op.pFrom = from.c_str();
  op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI;
  return SHFileOperationW(&op) == 0 && !op.fAnyOperationsAborted;
#else
  std::error_code ec;
  // Move the link itself, not what it points at: resolving the last component would move the
  // target out from under a link that stays behind dangling (Core of Light #104). Only the parent
  // is resolved, so the trash info holds the entry's real absolute path.
  fs::path parent = path.parent_path();
  if (parent.empty()) parent = fs::path(".");
  const fs::path canonical_parent = fs::weakly_canonical(parent, ec);
  if (!ec) {
    parent = canonical_parent;
  } else {
    ec.clear();
    parent = fs::absolute(parent, ec);
    if (ec) return false;
  }
  const fs::path src = parent / path.filename();
  const fs::file_status entry_status = fs::symlink_status(src, ec);
  if (ec || entry_status.type() == fs::file_type::not_found) return false;

  const fs::path trash = PathFromUtf8(XdgDataHome()) / "Trash";
  const fs::path files_dir = trash / "files";
  const fs::path info_dir = trash / "info";
  fs::create_directories(files_dir, ec);
  fs::create_directories(info_dir, ec);
  if (ec) return false;

  std::string base = PathUtf8(path.filename());
  if (base.empty()) base = "item";
  fs::path dest_file;
  fs::path dest_info;
  for (int i = 0; i < 10000; ++i) {
    const std::string name = i == 0 ? base : base + "." + std::to_string(i + 1);
    const fs::path f = files_dir / PathFromUtf8(name);
    const fs::path info = info_dir / PathFromUtf8(name + ".trashinfo");
    if (!fs::exists(f, ec) && !fs::exists(info, ec)) {
      dest_file = f;
      dest_info = info;
      break;
    }
  }
  if (dest_file.empty()) return false;

  const LocalDateTime t = NowLocalDateTime();
  char stamp[32];
  std::snprintf(stamp, sizeof(stamp), "%04u-%02u-%02uT%02u:%02u:%02u", t.year, t.month, t.day, t.hour, t.minute,
                t.second);
  {
    std::ofstream info(dest_info, std::ios::binary | std::ios::trunc);
    info << "[Trash Info]\nPath=" << UrlEncodePath(PathUtf8(src)) << "\nDeletionDate=" << stamp << "\n";
    if (!info) {
      fs::remove(dest_info, ec);
      return false;
    }
  }

  fs::rename(src, dest_file, ec);
  if (!ec) return true;
  if (ec == std::errc::cross_device_link) {
    ec.clear();
    fs::copy(src, dest_file, fs::copy_options::recursive | fs::copy_options::copy_symlinks, ec);
    if (!ec) {
      fs::remove_all(src, ec);
      return !ec;
    }
    fs::remove_all(dest_file, ec);
  }
  fs::remove(dest_info, ec);
  return false;
#endif
}

bool OpenInFileManager(const fs::path& path, bool select_file) {
#ifdef _WIN32
  if (select_file) {
    const std::wstring arg = L"/select,\"" + path.wstring() + L"\"";
    return INT_PTR(ShellExecuteW(nullptr, L"open", L"explorer.exe", arg.c_str(), nullptr, SW_SHOWNORMAL)) > 32;
  }
  return INT_PTR(ShellExecuteW(nullptr, L"open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) > 32;
#else
  std::error_code ec;
  const fs::path target = select_file && !fs::is_directory(path, ec) ? path.parent_path() : path;
  const std::string target_utf8 = PathUtf8(target);
  const pid_t pid = fork();
  if (pid < 0) return false;
  if (pid == 0) {
    setsid();
    const int devnull = open("/dev/null", O_RDWR);
    if (devnull >= 0) {
      dup2(devnull, STDIN_FILENO);
      dup2(devnull, STDOUT_FILENO);
      dup2(devnull, STDERR_FILENO);
      if (devnull > STDERR_FILENO) close(devnull);
    }
    const pid_t grand = fork();
    if (grand == 0) {
      char cmd[] = "xdg-open";
      std::string arg = target_utf8;
      char* argv[] = {cmd, arg.data(), nullptr};
      execvp(cmd, argv);
      _exit(127);
    }
    _exit(0);
  }
  int status = 0;
  while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
  return true;
#endif
}

bool MakeExecutable(const fs::path& path) {
#ifdef _WIN32
  (void)path;
  return true;
#else
  return ::chmod(PathUtf8(path).c_str(), 0755) == 0;
#endif
}

std::string Sha256FileHex(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return {};
  static constexpr char kHex[] = "0123456789abcdef";
#ifdef _WIN32
  BCRYPT_ALG_HANDLE alg = nullptr;
  BCRYPT_HASH_HANDLE hash = nullptr;
  if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0) return {};
  std::array<uint8_t, 32> digest{};
  bool ok = BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0) == 0;
  std::vector<char> buffer(size_t(1) << 20);
  while (ok && in) {
    in.read(buffer.data(), std::streamsize(buffer.size()));
    const auto got = size_t(in.gcount());
    if (got > 0) ok = BCryptHashData(hash, reinterpret_cast<PUCHAR>(buffer.data()), ULONG(got), 0) == 0;
  }
  if (ok) ok = BCryptFinishHash(hash, digest.data(), ULONG(digest.size()), 0) == 0;
  if (hash) BCryptDestroyHash(hash);
  if (alg) BCryptCloseAlgorithmProvider(alg, 0);
#else
  EVP_MD_CTX* ctx = EVP_MD_CTX_new();
  if (!ctx) return {};
  std::array<uint8_t, 32> digest{};
  unsigned int digest_len = 0;
  bool ok = EVP_DigestInit_ex(ctx, EVP_sha256(), nullptr) == 1;
  std::vector<char> buffer(size_t(1) << 20);
  while (ok && in) {
    in.read(buffer.data(), std::streamsize(buffer.size()));
    const auto got = size_t(in.gcount());
    if (got > 0) ok = EVP_DigestUpdate(ctx, buffer.data(), got) == 1;
  }
  if (ok) ok = EVP_DigestFinal_ex(ctx, digest.data(), &digest_len) == 1 && digest_len == digest.size();
  EVP_MD_CTX_free(ctx);
#endif
  if (!ok) return {};
  std::string hex;
  hex.reserve(64);
  for (uint8_t b : digest) {
    hex.push_back(kHex[b >> 4]);
    hex.push_back(kHex[b & 0xF]);
  }
  return hex;
}

bool BinaryContainsString(const fs::path& file, std::string_view needle) {
  if (needle.empty()) return false;
  std::ifstream in(file, std::ios::binary);
  if (!in) return false;
  std::string chunk(size_t(4) << 20, '\0');
  const size_t overlap = needle.size() - 1;
  std::string tail;
  while (in) {
    in.read(chunk.data(), std::streamsize(chunk.size()));
    const size_t got = size_t(in.gcount());
    if (!got) break;
    std::string combined;
    combined.reserve(tail.size() + got);
    combined.append(tail);
    combined.append(chunk.data(), got);
    if (combined.find(needle) != std::string::npos) return true;
    tail = combined.size() > overlap ? combined.substr(combined.size() - overlap) : combined;
  }
  return false;
}

bool ExtractArchive(const fs::path& archive_path, const fs::path& root,
                    const std::function<fs::path(const std::string& rel_path)>& map_dest,
                    std::string& error) {
#ifdef _WIN32
  (void)archive_path;
  (void)root;
  (void)map_dest;
  error = "ExtractArchive helper is only implemented on POSIX";
  return false;
#else
  // Everything written stays below `root`: the member's name is relative with no empty, "." or
  // ".." part, and the destination the mapper returns is checked against the root as well.
  auto member_rel = [](const char* raw, fs::path& out) {
    if (!raw) return false;
    std::string name = raw;
    std::replace(name.begin(), name.end(), '\\', '/');
    while (name.starts_with("./")) name.erase(0, 2);
    if (name.empty() || name.front() == '/' || name.find('\0') != std::string::npos) return false;
    fs::path p;
    for (size_t start = 0; start <= name.size();) {
      const size_t end = name.find('/', start);
      const std::string part = name.substr(start, end == std::string::npos ? std::string::npos : end - start);
      if (part.empty() || part == "." || part == "..") return false;
      p /= PathFromUtf8(part);
      if (end == std::string::npos) break;
      start = end + 1;
    }
    out = p;
    return !out.empty();
  };
  auto inside_root = [](const fs::path& base, const fs::path& p) {
    if (p.empty()) return false;
    const fs::path rel = p.lexically_relative(base);
    if (rel.empty()) return p == base;
    if (rel.is_absolute()) return false;
    for (const fs::path& part : rel) {
      if (part == "..") return false;
    }
    return true;
  };
  std::error_code dir_ec;
  const fs::path abs_root = fs::absolute(root, dir_ec);
  if (root.empty() || dir_ec || fs::is_symlink(fs::symlink_status(abs_root, dir_ec)) ||
      !fs::is_directory(fs::symlink_status(abs_root, dir_ec))) {
    error = "The archive's folder is not a private directory";
    return false;
  }
  // Each parent below the root is made here, one component at a time with 0700, and an existing
  // component has to be a real folder (a link an earlier member left must never be followed).
  auto make_parents = [&](const fs::path& dest) {
    const fs::path rel = dest.parent_path().lexically_relative(abs_root);
    fs::path at = abs_root;
    for (const fs::path& part : rel) {
      if (part.empty() || part == ".") continue;
      if (part == "..") {
        error = "The archive's member would be written outside its folder";
        return false;
      }
      at /= part;
      std::error_code ec;
      const fs::file_status st = fs::symlink_status(at, ec);
      if (ec && ec != std::errc::no_such_file_or_directory) {
        error = "Could not look at " + PathUtf8(at);
        return false;
      }
      if (st.type() != fs::file_type::not_found) {
        if (fs::is_symlink(st) || !fs::is_directory(st)) {
          error = PathUtf8(at) + " is not a folder inside the archive's folder";
          return false;
        }
        continue;
      }
      if (::mkdir(PathUtf8(at).c_str(), 0700) != 0 && errno != EEXIST) {
        error = "Could not create " + PathUtf8(at) + " (" + std::strerror(errno) + ")";
        return false;
      }
    }
    return true;
  };

  struct archive* a = archive_read_new();
  if (!a) {
    error = "Could not allocate archive reader";
    return false;
  }
  archive_read_support_format_all(a);
  archive_read_support_filter_all(a);
  if (archive_read_open_filename(a, PathUtf8(archive_path).c_str(), 16384) != ARCHIVE_OK) {
    error = archive_error_string(a) ? archive_error_string(a) : "Could not open archive";
    archive_read_free(a);
    return false;
  }

  bool ok = true;
  uint64_t total_written = 0, members = 0;
  struct archive_entry* entry = nullptr;
  while (true) {
    const int r = archive_read_next_header(a, &entry);
    if (r == ARCHIVE_EOF) break;
    if (r < ARCHIVE_OK) {
      error = archive_error_string(a) ? archive_error_string(a) : "Corrupt archive header";
      ok = false;
      break;
    }
    if (++members > kArchiveMaxEntries) {
      error = "The archive holds more members than an update may";
      ok = false;
      break;
    }
    const char* raw_name = archive_entry_pathname_utf8(entry);
    if (!raw_name) raw_name = archive_entry_pathname(entry);
    const mode_t type = archive_entry_filetype(entry);
    fs::path rel;
    {
      std::string name = raw_name ? raw_name : "";
      while (!name.empty() && name.back() == '/') name.pop_back();
      // "." or "./" is the archive's own root, nothing to write.
      while (name.starts_with("./")) name.erase(0, 2);
      if (name.empty() || name == ".") {
        archive_read_data_skip(a);
        continue;
      }
      if (!member_rel(name.c_str(), rel)) {
        error = "The archive holds a member with an unsafe path";
        ok = false;
        break;
      }
    }
    const fs::path dest = map_dest(GenericPathUtf8(rel));
    if (dest.empty()) {
      archive_read_data_skip(a);
      continue;
    }
    if (!dest.is_absolute() || !inside_root(abs_root, dest)) {
      error = "The archive's member would be written outside its folder";
      ok = false;
      break;
    }
    if (archive_entry_hardlink(entry)) {
      // A hard link names another member's file: the package needs none, and one could reach out.
      error = "The archive holds a member that is not a file or folder";
      ok = false;
      break;
    }
    if (type == AE_IFLNK) {
      // A link only where it stays inside the root (a package's library alias next to its target).
      const char* raw_target = archive_entry_symlink_utf8(entry);
      if (!raw_target) raw_target = archive_entry_symlink(entry);
      fs::path target;
      if (!raw_target || !*raw_target) {
        error = "The archive holds a member with an unsafe path";
        ok = false;
        break;
      }
      target = PathFromUtf8(raw_target);
      const fs::path resolved = target.is_absolute() ? target : dest.parent_path() / target;
      if (!inside_root(abs_root, resolved.lexically_normal())) {
        error = "The archive holds a link that leaves its folder";
        ok = false;
        break;
      }
      if (!make_parents(dest)) {
        ok = false;
        break;
      }
      if (::symlink(PathUtf8(target).c_str(), PathUtf8(dest).c_str()) != 0) {
        // A link can't replace an existing file here: the archive wrote a file of that name before.
        if (errno == EEXIST && ::unlink(PathUtf8(dest).c_str()) == 0 &&
            ::symlink(PathUtf8(target).c_str(), PathUtf8(dest).c_str()) == 0) {
          archive_read_data_skip(a);
          continue;
        }
        error = "Could not create " + PathUtf8(dest) + " (" + std::strerror(errno) + ")";
        ok = false;
        break;
      }
      archive_read_data_skip(a);
      continue;
    }
    if (type == AE_IFSOCK || type == AE_IFIFO || type == AE_IFBLK || type == AE_IFCHR) {
      error = "The archive holds a member that is not a file or folder";
      ok = false;
      break;
    }
    if (type == AE_IFDIR) {
      if (!make_parents(dest)) {
        ok = false;
        break;
      }
      std::error_code ec;
      if (::mkdir(PathUtf8(dest).c_str(), 0700) != 0 && errno != EEXIST) {
        error = "Could not create " + PathUtf8(dest) + " (" + std::strerror(errno) + ")";
        ok = false;
        break;
      }
      const fs::file_status st = fs::symlink_status(dest, ec);
      if (ec || !fs::is_directory(st) || fs::is_symlink(st)) {
        error = PathUtf8(dest) + " is not a folder";
        ok = false;
        break;
      }
      archive_read_data_skip(a);
      continue;
    }
    if (type != AE_IFREG) {
      error = "The archive holds a member that is not a file or folder";
      ok = false;
      break;
    }
    const la_int64_t declared = archive_entry_size(entry);
    if (declared > la_int64_t(kArchiveMaxMemberBytes)) {
      error = "A member of the archive is larger than an update may hold";
      ok = false;
      break;
    }
    if (!make_parents(dest)) {
      ok = false;
      break;
    }
    // O_NOFOLLOW and O_EXCL on a fresh file: a name that is a link here is refused, never written
    // through, and a pre-existing file is replaced only when it is a plain one (a repeated member
    // name in one archive replaces its own earlier file, a hard link to elsewhere never does).
    const std::string dest_utf8 = PathUtf8(dest);
    int fd = ::open(dest_utf8.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
    if (fd < 0 && errno == EEXIST) {
      struct stat existing {};
      if (::lstat(dest_utf8.c_str(), &existing) == 0 && S_ISREG(existing.st_mode) &&
          ::unlink(dest_utf8.c_str()) == 0) {
        fd = ::open(dest_utf8.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW, 0600);
      }
    }
    if (fd < 0) {
      error = "Could not create " + dest_utf8 + " (" + std::strerror(errno) + ")";
      ok = false;
      break;
    }
    uint64_t written = 0;
    const void* buf = nullptr;
    size_t len = 0;
    la_int64_t offset = 0;
    while (true) {
      const int dr = archive_read_data_block(a, &buf, &len, &offset);
      if (dr == ARCHIVE_EOF) break;
      if (dr < ARCHIVE_OK) {
        error = archive_error_string(a) ? archive_error_string(a) : "Corrupt archive data";
        ok = false;
        break;
      }
      if (len > 0) {
        if (written + len > kArchiveMaxMemberBytes || total_written + len > kArchiveMaxBytes) {
          error = "The archive unpacks to more than an update may hold";
          ok = false;
          break;
        }
        const char* data = static_cast<const char*>(buf);
        size_t left = len;
        while (left > 0) {
          const ssize_t n = ::write(fd, data, left);
          if (n <= 0) break;
          data += n;
          left -= size_t(n);
        }
        if (left > 0) {
          error = "Could not write " + PathUtf8(dest) + " (" + std::strerror(errno) + ")";
          ok = false;
          break;
        }
        written += len;
        total_written += len;
      }
    }
    if (::close(fd) != 0 && ok) {
      error = "Could not write " + PathUtf8(dest) + " (" + std::strerror(errno) + ")";
      ok = false;
    }
    if (!ok) break;
    if ((archive_entry_mode(entry) & 0111) != 0) MakeExecutable(dest);
  }
  archive_read_close(a);
  archive_read_free(a);
  return ok;
#endif
}

void SetProcessVariable(const char* name, const std::string& value) {
#ifdef _WIN32
  SetEnvironmentVariableW(Utf8ToWide(name).c_str(), value.empty() ? nullptr : Utf8ToWide(value).c_str());
#else
  if (value.empty()) {
    unsetenv(name);
  } else {
    setenv(name, value.c_str(), 1);
  }
#endif
}

#ifdef _WIN32
std::wstring ProcessCommandLine(const fs::path& exe, const std::vector<std::string>& args) {
  auto quote = [](std::wstring_view a) -> std::wstring {
    if (!a.empty() && a.find_first_of(L" \t\"") == std::wstring_view::npos) return std::wstring(a);
    std::wstring out = L"\"";
    size_t bs = 0;
    for (wchar_t c : a) {
      if (c == L'\\') {
        ++bs;
      } else if (c == L'"') {
        out.append(bs * 2 + 1, L'\\');
        out.push_back(L'"');
        bs = 0;
      } else {
        out.append(bs, L'\\');
        bs = 0;
        out.push_back(c);
      }
    }
    out.append(bs * 2, L'\\');
    out.push_back(L'"');
    return out;
  };
  std::wstring command = quote(exe.wstring());
  for (const std::string& a : args) {
    command.push_back(L' ');
    command += quote(Utf8ToWide(a));
  }
  return command;
}
#endif

#ifndef _WIN32
namespace {
// `in` and `out` (-1: none) become its input, and its output with its errors.
void* StartPosix(const fs::path& exe, const std::vector<std::string>& args, const fs::path& cwd, int in, int out) {
  SweepOrphanPids();
  std::error_code ec;
  if (!fs::is_regular_file(exe, ec)) return nullptr;

  std::string exe_utf8 = PathUtf8(exe);
  std::vector<std::string> owned;
  owned.reserve(1 + args.size());
  owned.push_back(exe_utf8);
  for (const std::string& a : args) owned.push_back(a);
  std::vector<char*> argv;
  argv.reserve(owned.size() + 1);
  for (std::string& s : owned) argv.push_back(s.data());
  argv.push_back(nullptr);

  const std::string cwd_utf8 = cwd.empty() ? std::string() : PathUtf8(cwd);
  const pid_t pid = fork();
  if (pid < 0) return nullptr;
  if (pid == 0) {
    if (!cwd_utf8.empty()) {
      if (chdir(cwd_utf8.c_str()) != 0) _exit(127);
    }
    // Above the three first: should the launcher itself have been started without one of them, they are among these.
    if (in >= 0) in = fcntl(in, F_DUPFD_CLOEXEC, STDERR_FILENO + 1);
    if (out >= 0) out = fcntl(out, F_DUPFD_CLOEXEC, STDERR_FILENO + 1);
    if (out >= 0) {
      dup2(out, STDOUT_FILENO);
      dup2(out, STDERR_FILENO);
    }
    if (in >= 0) {
      dup2(in, STDIN_FILENO);
    } else {
      const int devnull = open("/dev/null", O_RDONLY);
      if (devnull >= 0) {
        dup2(devnull, STDIN_FILENO);
        if (devnull > STDERR_FILENO) close(devnull);
      }
    }
    execv(exe_utf8.c_str(), argv.data());
    _exit(127);
  }
  auto* proc = new PosixProcess();
  proc->state->pid = pid;
  return proc;
}
}  // namespace
#endif

void* SpawnProcess(const fs::path& exe, const std::vector<std::string>& args, const fs::path& cwd,
                   bool no_window, const fs::path& output) {
#ifdef _WIN32
  std::wstring command = ProcessCommandLine(exe, args);
  STARTUPINFOW startup = {sizeof(startup)};
  if (no_window) {
    startup.dwFlags = STARTF_USESHOWWINDOW;
    startup.wShowWindow = SW_HIDE;
  }
  HANDLE file = INVALID_HANDLE_VALUE;
  if (!output.empty()) {
    SECURITY_ATTRIBUTES inherit = {sizeof(inherit), nullptr, TRUE};
    file = CreateFileW(output.c_str(), GENERIC_WRITE, FILE_SHARE_READ, &inherit, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file != INVALID_HANDLE_VALUE) {
      startup.dwFlags |= STARTF_USESTDHANDLES;
      startup.hStdOutput = startup.hStdError = file;
    }
  }
  const BOOL inherits = file != INVALID_HANDLE_VALUE;
  PROCESS_INFORMATION info = {};
  const DWORD flags = no_window ? CREATE_NO_WINDOW : 0;
  const std::wstring cwd_w = cwd.empty() ? std::wstring() : cwd.wstring();
  // The child starts without Windows' own "... was not found" box (SEM_FAILCRITICALERRORS, inherited at
  // creation): a game whose DLL is gone (Core of Light #146: Windows Security took every game's
  // rexruntime.dll) then ends at once with 0xC0000135 and the launcher's box names the DLL and where to get
  // it back. With Windows' box the game hung on it until OK was pressed ("is starting ..." meanwhile), a
  // background run (the settings schema at the launcher's start) put it up unasked, and whether it came at
  // all depended on how the launcher was started (from its setup: never).
  const UINT error_mode = SetErrorMode(SEM_FAILCRITICALERRORS);
  SetErrorMode(error_mode | SEM_FAILCRITICALERRORS);
  const BOOL created = CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, inherits, flags, nullptr,
                                      cwd_w.empty() ? nullptr : cwd_w.c_str(), &startup, &info);
  const DWORD create_error = created ? ERROR_SUCCESS : GetLastError();
  SetErrorMode(error_mode);
  if (inherits) CloseHandle(file);  // the child has its own
  if (!created) {
    SetLastError(create_error);
    return nullptr;
  }
  CloseHandle(info.hThread);
  return info.hProcess;
#else
  (void)no_window;
  const int file = output.empty() ? -1 : open(PathUtf8(output).c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
  void* const process = StartPosix(exe, args, cwd, -1, file);
  if (file >= 0) close(file);
  return process;
#endif
}

#ifndef _WIN32
void* SpawnProcessPiped(const fs::path& exe, const std::vector<std::string>& args, const fs::path& cwd, int& in, int& out) {
  // Its input is a socket, not a pipe: writing to a pipe whose reader has ended raises SIGPIPE, which would end the
  // launcher (send has MSG_NOSIGNAL).
  int sockets[2] = {-1, -1}, pipes[2] = {-1, -1};
  if (socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sockets) != 0) return nullptr;
  if (pipe2(pipes, O_CLOEXEC) != 0) {
    close(sockets[0]);
    close(sockets[1]);
    return nullptr;
  }
  void* const process = StartPosix(exe, args, cwd, sockets[1], pipes[1]);
  close(sockets[1]);
  close(pipes[1]);
  if (!process) {
    close(sockets[0]);
    close(pipes[0]);
    return nullptr;
  }
  in = sockets[0];
  out = pipes[0];
  return process;
}

bool WriteToProcess(int in, std::string_view data) {
  while (!data.empty()) {
    const ssize_t put = send(in, data.data(), data.size(), MSG_NOSIGNAL);
    if (put < 0 && errno == EINTR) continue;
    if (put <= 0) return false;
    data.remove_prefix(size_t(put));
  }
  return true;
}

int64_t ReadFromProcess(int out, char* buf, size_t size) {
  for (;;) {
    const ssize_t got = read(out, buf, size);
    if (got >= 0 || errno != EINTR) return got;
  }
}

void ClosePipe(int& end) {
  if (end >= 0) close(end);
  end = -1;
}

void* ShareProcessHandle(void* handle) {
  return handle ? new PosixProcess(*static_cast<PosixProcess*>(handle)) : nullptr;
}
#endif

bool IsProcessRunning(void* handle, uint32_t wait_ms, int64_t* exit_code) {
  if (!handle) return false;
#ifdef _WIN32
  const HANDLE h = static_cast<HANDLE>(handle);
  if (WaitForSingleObject(h, wait_ms) == WAIT_TIMEOUT) return true;
  if (exit_code) {
    DWORD code = 0;
    *exit_code = GetExitCodeProcess(h, &code) ? int64_t(code) : -1;
  }
  return false;
#else
  SweepOrphanPids();
  auto* proc = static_cast<PosixProcess*>(handle);
  if (proc->state->exited) {
    if (exit_code) *exit_code = proc->state->exit_code;
    return false;
  }
  const auto deadline = wait_ms == 0xFFFFFFFFu
                            ? std::chrono::steady_clock::time_point::max()
                            : std::chrono::steady_clock::now() + std::chrono::milliseconds(wait_ms);
  for (;;) {
    int status = 0;
    const int flags = wait_ms == 0xFFFFFFFFu ? 0 : WNOHANG;
    const pid_t r = waitpid(proc->state->pid, &status, flags);
    if (r == proc->state->pid) {
      proc->state->exited = true;
      proc->state->exit_code = WIFEXITED(status) ? WEXITSTATUS(status) : (WIFSIGNALED(status) ? 128 + WTERMSIG(status) : 1);
      if (exit_code) *exit_code = proc->state->exit_code;
      return false;
    }
    if (r < 0) {
      if (errno == EINTR) continue;
      proc->state->exited = true;
      proc->state->exit_code = -1;
      if (exit_code) *exit_code = -1;
      return false;
    }
    if (wait_ms == 0 || std::chrono::steady_clock::now() >= deadline) return true;
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
#endif
}

void TerminateAndCloseProcess(void*& handle) {
  if (!handle) return;
#ifdef _WIN32
  const HANDLE h = static_cast<HANDLE>(handle);
  TerminateProcess(h, 1);
  // TerminateProcess only starts the end; the callers read the files the process wrote right after
  // (game_settings.cpp's schema, figure_import.cpp's result), so wait for it to be gone. It takes
  // milliseconds; the bound only guards against a process stuck in the kernel.
  WaitForSingleObject(h, 5000);
  CloseHandle(h);
  handle = nullptr;
#else
  auto* proc = static_cast<PosixProcess*>(handle);
  if (!proc->state->exited && proc->state->pid > 0) {
    kill(proc->state->pid, SIGTERM);
    if (IsProcessRunning(handle, 200)) {
      kill(proc->state->pid, SIGKILL);
      CloseProcessHandle(handle);
      return;
    }
  }
  delete proc;
  handle = nullptr;
#endif
}

void CloseProcessHandle(void*& handle) {
  if (!handle) return;
#ifdef _WIN32
  CloseHandle(static_cast<HANDLE>(handle));
  handle = nullptr;
#else
  auto* proc = static_cast<PosixProcess*>(handle);
  if (!proc->state->exited && proc->state->pid > 0 && proc->state.use_count() == 1) {  // a shared one is still waited for
    int status = 0;
    pid_t r;
    do {
      r = waitpid(proc->state->pid, &status, WNOHANG);
    } while (r < 0 && errno == EINTR);
    if (r == 0) {
      std::lock_guard lock(g_orphan_mutex);
      g_orphan_pids.push_back(proc->state->pid);
    }
  }
  delete proc;
  handle = nullptr;
#endif
}

uint64_t ProcessHandleId(void* handle) {
  if (!handle) return 0;
#ifdef _WIN32
  return GetProcessId(static_cast<HANDLE>(handle));
#else
  return uint64_t(static_cast<PosixProcess*>(handle)->state->pid);
#endif
}

namespace {
#ifndef _WIN32
std::vector<std::string> g_launch_args;
#endif
}  // namespace

void SetLaunchArgs(int argc, char* const* argv) {
#ifdef _WIN32
  (void)argc;
  (void)argv;
#else
  g_launch_args.clear();
  for (int i = 1; i < argc; ++i) {
    if (argv[i]) g_launch_args.emplace_back(argv[i]);
  }
#endif
}

std::vector<std::string> LaunchArgs() {
#ifdef _WIN32
  std::vector<std::string> out;
  int argc = 0;
  if (LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc)) {
    for (int i = 1; i < argc; ++i) out.push_back(WideToUtf8(argv[i]));
    LocalFree(argv);
  }
  return out;
#else
  return g_launch_args;
#endif
}

std::string LastSystemError() {
#ifdef _WIN32
  wchar_t text[256] = L"";
  FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, GetLastError(), 0, text, 255,
                 nullptr);
  std::string out = WideToUtf8(text);
  while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) out.pop_back();
  return out;
#else
  return std::strerror(errno);
#endif
}

}  // namespace coreoflight
