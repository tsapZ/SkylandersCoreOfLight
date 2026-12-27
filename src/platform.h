#pragma once

#include <cstddef>
#include <cstdint>
#include <ctime>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace coreoflight {

// UTF-8 / path conversions (avoids ANSI code page issues on Windows and char/wchar_t mismatches).
std::string PathUtf8(const std::filesystem::path& path);
std::filesystem::path PathFromUtf8(std::string_view utf8);
std::string GenericPathUtf8(const std::filesystem::path& path);
std::filesystem::path WithPathSuffix(const std::filesystem::path& path, std::string_view suffix);
// Whether `path` is inside the portal's "real" toy folder (/real/ or \real\).
bool IsRealToySubpath(const std::filesystem::path& path);

// Standard OS paths and environment info.
std::filesystem::path SelfExePath();
std::filesystem::path LocalAppDataDir();
std::filesystem::path DesktopDir();
std::filesystem::path UserDownloadsDir();
std::filesystem::path TempDir();
std::string EnvVarUtf8(const char* name);
std::string CurrentUserName();
std::string CurrentComputerName();
std::string CpuModelName();
std::string OsVersionSummary();
// The system's display language by the name the games' `language` setting has for it ("french"), "english" for any other.
std::string SystemLanguage();

// Time helpers.
uint64_t MonotonicMs();
// Windows FILETIME ticks (100 ns since 1601-01-01 UTC), used by releases.txt and save timestamps.
uint64_t NowFileTimeTicks();
uint64_t PathFileTimeTicks(const std::filesystem::path& path);
struct LocalDateTime {
  uint16_t year = 0;
  uint16_t month = 0;
  uint16_t day = 0;
  uint16_t hour = 0;
  uint16_t minute = 0;
  uint16_t second = 0;
  uint16_t millisecond = 0;
};
LocalDateTime NowLocalDateTime();
std::tm ToLocalTm(std::time_t t);
bool FileTimeToLocalTm(uint64_t filetime_ticks, std::tm& out);

// Filesystem, shell, hashing, and archive helpers.
std::optional<uint64_t> FreeDiskBytes(std::filesystem::path path);
bool MoveReplaceFile(const std::filesystem::path& from, const std::filesystem::path& to);
bool MoveFileNewAside(const std::filesystem::path& from, const std::filesystem::path& to);
bool MovePathToTrash(const std::filesystem::path& path);
bool OpenInFileManager(const std::filesystem::path& path, bool select_file = false);
bool MakeExecutable(const std::filesystem::path& path);
std::string Sha256FileHex(const std::filesystem::path& path);
bool BinaryContainsString(const std::filesystem::path& file, std::string_view needle);
// Extracts `archive_path` below `root`; `map_dest` gives each member's place there (an empty path
// skips it). Only regular files, folders and links that stay inside `root` are taken, the paths are
// normalized below `root` (no absolute or ".." member), and folders and files are created private
// (0700 / 0600). At most kArchiveMaxEntries members, kArchiveMaxMemberBytes each and
// kArchiveMaxBytes in all. False with `error` set when the archive is damaged or unsafe.
inline constexpr uint64_t kArchiveMaxEntries = 100000;
inline constexpr uint64_t kArchiveMaxMemberBytes = 1ull << 30;
inline constexpr uint64_t kArchiveMaxBytes = 4ull << 30;
bool ExtractArchive(const std::filesystem::path& archive_path, const std::filesystem::path& root,
                    const std::function<std::filesystem::path(const std::string& rel_path)>& map_dest,
                    std::string& error);

// An environment variable of this process, for the programs it starts next; empty takes it away.
void SetProcessVariable(const char* name, const std::string& value);
// Subprocess handles: opaque void* matches games.h / launcher_ui.h across platforms
// (HANDLE on Windows, heap PosixProcess* on POSIX). `output`: a file its output and errors go to, made anew.
void* SpawnProcess(const std::filesystem::path& exe, const std::vector<std::string>& args,
                   const std::filesystem::path& cwd = {}, bool no_window = false, const std::filesystem::path& output = {});
#ifdef _WIN32
// The command line of `exe` with `args`, each quoted where it needs it.
std::wstring ProcessCommandLine(const std::filesystem::path& exe, const std::vector<std::string>& args);
#else
// The same with its input and its output (its errors too) in the caller's hands: `in` to write to with WriteToProcess,
// `out` to read from until 0; both closed with ClosePipe.
void* SpawnProcessPiped(const std::filesystem::path& exe, const std::vector<std::string>& args,
                        const std::filesystem::path& cwd, int& in, int& out);
bool WriteToProcess(int in, std::string_view data);  // false once it has ended
int64_t ReadFromProcess(int out, char* buf, size_t size);
void ClosePipe(int& end);
// A second handle of the same process, closed on its own.
void* ShareProcessHandle(void* handle);
#endif
bool IsProcessRunning(void* handle, uint32_t wait_ms = 0, int64_t* exit_code = nullptr);
void TerminateAndCloseProcess(void*& handle);
void CloseProcessHandle(void*& handle);
uint64_t ProcessHandleId(void* handle);
void SetLaunchArgs(int argc, char* const* argv);
std::vector<std::string> LaunchArgs();
std::string LastSystemError();

}  // namespace coreoflight
