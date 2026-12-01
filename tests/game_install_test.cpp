// game_install.h's POSIX install/update transaction (games.cpp StartGameInstall): synthetic packages
// in a scratch folder, so nothing here needs a game, its disc or its saves.

#include <fcntl.h>
#include <signal.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

#include "game_install.h"

namespace fs = std::filesystem;

static int g_failures = 0;
#define CHECK(cond)                                                        \
  do {                                                                     \
    if (!(cond)) {                                                         \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++g_failures;                                                        \
    }                                                                      \
  } while (0)

static std::string ReadFile(const fs::path& p) {
  std::ifstream in(p, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

static void WriteFile(const fs::path& p, std::string_view data) {
  fs::create_directories(p.parent_path());
  std::ofstream(p, std::ios::binary | std::ios::trunc).write(data.data(), std::streamsize(data.size()));
}

static bool Contains(const std::string& text, std::string_view needle) {
  return text.find(needle) != std::string::npos;
}

static int Count(const std::string& text, std::string_view needle) {
  int count = 0;
  for (size_t at = text.find(needle); at != std::string::npos; at = text.find(needle, at + needle.size())) ++count;
  return count;
}

static bool StatFile(const fs::path& p, struct stat& st) { return stat(p.c_str(), &st) == 0; }
static bool StatLink(const fs::path& p, struct stat& st) { return lstat(p.c_str(), &st) == 0; }

static void MakePackage(const fs::path& archive, const fs::path& root) {
  std::error_code ec;
  fs::remove(archive, ec);
  const std::string cmd = "tar -czf '" + archive.string() + "' -C '" + root.string() + "' .";
  CHECK(std::system(cmd.c_str()) == 0);
}

// Runs the script the launcher runs, with the same positional arguments (the game's exe is "game").
static int RunInstall(const fs::path& archive, const fs::path& dest, const std::string& toml,
                      const std::string& ver, const std::string& scale, const std::string& lang,
                      const std::string& res, const fs::path& log) {
  fs::create_directories(log.parent_path());
  std::string script = coreoflight::kGameInstallScript;
  std::vector<std::string> values = {archive.string(), dest.string(), toml, ver, scale, lang, res,
                                     log.string(),   "game"};
  const pid_t pid = fork();
  if (pid == 0) {
    std::vector<char*> argv = {const_cast<char*>("sh"), const_cast<char*>("-c"), script.data(),
                               const_cast<char*>("coreoflight-install")};
    for (std::string& value : values) argv.push_back(value.data());
    argv.push_back(nullptr);
    execv("/bin/sh", argv.data());
    _exit(127);
  }
  if (pid < 0) return -1;
  int status = 0;
  while (waitpid(pid, &status, 0) < 0) {
  }
  return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

// No staging or rollback folder was left in the install or beside it.
static bool NoWorkDirs(const fs::path& dest) {
  const fs::path parent = dest.parent_path();
  const std::string base = dest.filename().string();
  return !fs::exists(dest / ".coreoflight-extract") && !fs::exists(dest / ".coreoflight-rollback") &&
         !fs::exists(parent / ("." + base + ".extract")) &&
         !fs::exists(parent / ("." + base + ".rollback"));
}

static bool SameFile(const struct stat& a, const struct stat& b) {
  return a.st_dev == b.st_dev && a.st_ino == b.st_ino;
}

// Waits for a child to exec, so the install's /proc check sees its real executable.
static bool WaitForExe(pid_t pid, const fs::path& target) {
  std::error_code ec;
  const fs::path want = fs::canonical(target, ec);
  if (ec) return false;
  const std::string proc = "/proc/" + std::to_string(pid) + "/exe";
  for (int attempt = 0; attempt < 200; ++attempt) {
    char buf[4096];
    const ssize_t n = readlink(proc.c_str(), buf, sizeof(buf) - 1);
    if (n > 0) {
      buf[n] = '\0';
      if (fs::path(buf) == want) return true;
    }
    usleep(10000);
  }
  return false;
}

int main() {
  const fs::path root = fs::temp_directory_path() / ("coreoflight_game_install_test_" + std::to_string(getpid()));
  std::error_code ec;
  fs::remove_all(root, ec);
  fs::create_directories(root);
  const fs::path log = root / "install.log";

  // A new install: the package's Game table has no language, so it is added inside that table.
  const fs::path pkg1 = root / "pkg1";
  WriteFile(pkg1 / "game", "exe-1");
  WriteFile(pkg1 / "data.bin", "data-1");
  WriteFile(pkg1 / "coreoflight.toml",
            "[\"Game\"]\n"
            "portal_mode = \"usb\"\n"
            "resolution = \"1280x720\"\n"
            "resolution_scale = 1\n");
  const fs::path archive1 = root / "ssa-1.tar.gz";
  MakePackage(archive1, pkg1);

  const fs::path games = root / "games";
  const fs::path dest = games / "ssa";
  CHECK(RunInstall(archive1, dest, "coreoflight.toml", "1.2.3", "2", "german", "1920x1080", log) == 0);
  CHECK(fs::is_regular_file(dest / "game"));
  CHECK(ReadFile(dest / "game") == "exe-1");
  CHECK(ReadFile(dest / "data.bin") == "data-1");
  const std::string fresh_toml = ReadFile(dest / "coreoflight.toml");
  CHECK(Count(fresh_toml, "[\"Game\"]") == 1);
  CHECK(Contains(fresh_toml, "language = \"german\""));
  CHECK(Contains(fresh_toml, "portal_mode = \"hybrid\""));
  CHECK(Contains(fresh_toml, "resolution = \"1920x1080\""));
  CHECK(Contains(fresh_toml, "resolution_scale = 2"));
  CHECK(ReadFile(dest / ".coreoflight-version") == "1.2.3\n");
  CHECK(NoWorkDirs(dest));

  // An update keeps the user's settings, rom and saves with their inodes and permissions, and the
  // install folder keeps its own mode because it is never replaced.
  const fs::path pkg2 = root / "pkg2" / "SSARecomp";
  WriteFile(pkg2 / "game", "exe-2");
  WriteFile(pkg2 / "data.bin", "data-2");
  WriteFile(pkg2 / "coreoflight.toml", "[\"Game\"]\nlanguage = \"english\"\n");
  const fs::path archive2 = root / "ssa-2.tar.gz";
  MakePackage(archive2, root / "pkg2");
  WriteFile(dest / "saves" / "user.sav", "SAVE");
  fs::permissions(dest / "saves" / "user.sav",
                  fs::perms::owner_read | fs::perms::owner_write | fs::perms::group_read);
  WriteFile(dest / "rom" / "default.xex", "ROM");
  struct stat update_rom_before{}, update_save_before{};
  CHECK(StatFile(dest / "rom" / "default.xex", update_rom_before));
  CHECK(StatFile(dest / "saves" / "user.sav", update_save_before));
  const std::string user_toml =
      "[\"Game\"]\n"
      "language = \"english\"\n"
      "portal_mode = \"usb\"\n"
      "resolution = \"640x480\"\n"
      "resolution_scale = 1\n";
  WriteFile(dest / "coreoflight.toml", user_toml);
  fs::permissions(dest, fs::perms::owner_all | fs::perms::group_read | fs::perms::group_exec);
  struct stat dest_before{}, dest_after{};
  CHECK(StatFile(dest, dest_before));
  CHECK(RunInstall(archive2, dest, "coreoflight.toml", "2.0.0", "2", "german", "1920x1080", log) == 0);
  CHECK(StatFile(dest, dest_after));
  CHECK(SameFile(dest_before, dest_after));
  CHECK(ReadFile(dest / "game") == "exe-2");
  CHECK(ReadFile(dest / "data.bin") == "data-2");
  CHECK(ReadFile(dest / "coreoflight.toml") == user_toml);
  CHECK(ReadFile(dest / "saves" / "user.sav") == "SAVE");
  CHECK(fs::status(dest / "saves" / "user.sav").permissions() ==
        (fs::perms::owner_read | fs::perms::owner_write | fs::perms::group_read));
  CHECK(ReadFile(dest / "rom" / "default.xex") == "ROM");
  struct stat update_rom_after{}, update_save_after{};
  CHECK(StatFile(dest / "rom" / "default.xex", update_rom_after));
  CHECK(StatFile(dest / "saves" / "user.sav", update_save_after));
  CHECK(SameFile(update_rom_before, update_rom_after));
  CHECK(SameFile(update_save_before, update_save_after));
  CHECK(fs::status(dest).permissions() ==
        (fs::perms::owner_all | fs::perms::group_read | fs::perms::group_exec));
  CHECK(ReadFile(dest / ".coreoflight-version") == "2.0.0\n");
  CHECK(NoWorkDirs(dest));

  // A package without the game's exe is refused before anything is replaced.
  const fs::path pkg3 = root / "pkg3";
  WriteFile(pkg3 / "data.bin", "bad-data");
  const fs::path archive3 = root / "ssa-3.tar.gz";
  MakePackage(archive3, pkg3);
  fs::remove(log, ec);
  CHECK(RunInstall(archive3, dest, "coreoflight.toml", "3.0.0", "2", "german", "1920x1080", log) != 0);
  CHECK(ReadFile(dest / "game") == "exe-2");
  CHECK(ReadFile(dest / "data.bin") == "data-2");
  CHECK(ReadFile(dest / "coreoflight.toml") == user_toml);
  CHECK(ReadFile(dest / "saves" / "user.sav") == "SAVE");
  CHECK(StatFile(dest / "rom" / "default.xex", update_rom_after));
  CHECK(SameFile(update_rom_before, update_rom_after));
  CHECK(NoWorkDirs(dest));
  // The failure leaves an actionable line the launcher surfaces (GameInstallError: "ROM: ").
  CHECK(Contains(ReadFile(log), "ROM: "));
  CHECK(Contains(ReadFile(log), "game"));

  // A package that ships the game's own data (rom) is refused; the live rom stays.
  const fs::path guard_games = root / "guard-games";
  const fs::path guarded = guard_games / "ssa";
  CHECK(RunInstall(archive1, guarded, "coreoflight.toml", "1.0.0", "2", "german", "1920x1080", log) == 0);
  WriteFile(guarded / "rom" / "default.xex", "ROM-REAL");
  const fs::path pkg_rom = root / "pkg_rom";
  WriteFile(pkg_rom / "game", "exe-rom");
  WriteFile(pkg_rom / "rom" / "default.xex", "REPLACED");
  const fs::path archive_rom = root / "ssa-rom.tar.gz";
  MakePackage(archive_rom, pkg_rom);
  fs::remove(log, ec);
  CHECK(RunInstall(archive_rom, guarded, "coreoflight.toml", "9.1.0", "2", "german", "1920x1080", log) != 0);
  CHECK(ReadFile(guarded / "game") == "exe-1");
  CHECK(ReadFile(guarded / "rom" / "default.xex") == "ROM-REAL");
  CHECK(Contains(ReadFile(log), "rom"));
  CHECK(NoWorkDirs(guarded));

  // Legitimately symlinked rom and saves survive an update as the same links (the package has
  // neither); they stay in place for the whole update.
  const fs::path external_rom = root / "external-rom";
  WriteFile(external_rom / "default.xex", "LINKED-ROM");
  const fs::path external_saves = root / "external-saves";
  WriteFile(external_saves / "slot.sav", "LINKED-SAVE");
  const fs::path link_games = root / "sym-games";
  const fs::path symlinked = link_games / "ssa";
  CHECK(RunInstall(archive1, symlinked, "coreoflight.toml", "1.0.0", "2", "german", "1920x1080", log) == 0);
  fs::remove_all(symlinked / "rom", ec);
  fs::create_directory_symlink(external_rom, symlinked / "rom");
  fs::remove_all(symlinked / "saves", ec);
  fs::create_directory_symlink(external_saves, symlinked / "saves");
  struct stat rom_link_before{}, saves_link_before{};
  CHECK(StatLink(symlinked / "rom", rom_link_before));
  CHECK(StatLink(symlinked / "saves", saves_link_before));
  CHECK(RunInstall(archive2, symlinked, "coreoflight.toml", "2.1.0", "2", "german", "1920x1080", log) == 0);
  struct stat rom_link_after{}, saves_link_after{};
  CHECK(StatLink(symlinked / "rom", rom_link_after));
  CHECK(StatLink(symlinked / "saves", saves_link_after));
  CHECK(fs::is_symlink(symlinked / "rom"));
  CHECK(fs::is_symlink(symlinked / "saves"));
  CHECK(SameFile(rom_link_before, rom_link_after));
  CHECK(SameFile(saves_link_before, saves_link_after));
  CHECK(ReadFile(external_rom / "default.xex") == "LINKED-ROM");
  CHECK(ReadFile(external_saves / "slot.sav") == "LINKED-SAVE");
  CHECK(ReadFile(symlinked / "game") == "exe-2");
  CHECK(NoWorkDirs(symlinked));

  // A settings link stays a link and its target is not written through.
  const fs::path toml_dest = root / "toml-games" / "ssa";
  CHECK(RunInstall(archive1, toml_dest, "coreoflight.toml", "1.0.0", "2", "german", "1920x1080", log) == 0);
  const fs::path external_toml = root / "external.toml";
  const std::string external_toml_text = "[\"Game\"]\nlanguage = \"english\"\n";
  WriteFile(external_toml, external_toml_text);
  fs::remove(toml_dest / "coreoflight.toml", ec);
  fs::create_symlink(external_toml, toml_dest / "coreoflight.toml", ec);
  CHECK(!ec);
  CHECK(RunInstall(archive2, toml_dest, "coreoflight.toml", "2.3.0", "2", "german", "1920x1080", log) == 0);
  CHECK(fs::is_symlink(toml_dest / "coreoflight.toml"));
  CHECK(fs::read_symlink(toml_dest / "coreoflight.toml") == external_toml);
  CHECK(ReadFile(external_toml) == external_toml_text);
  CHECK(ReadFile(toml_dest / "game") == "exe-2");
  CHECK(NoWorkDirs(toml_dest));

  // The game's own data is not copied: a sparse ROM and a save keep their device and inode across
  // an update, and the ROM stays sparse.
  const fs::path kept = root / "kept-games" / "ssa";
  CHECK(RunInstall(archive1, kept, "coreoflight.toml", "1.0.0", "2", "german", "1920x1080", log) == 0);
  WriteFile(kept / "saves" / "slot1.sav", "SAVE-KEEP");
  fs::create_directories(kept / "rom");
  {
    const int fd = open((kept / "rom" / "default.xex").c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
    CHECK(fd >= 0);
    CHECK(ftruncate(fd, 512 * 1024 * 1024) == 0);
    CHECK(close(fd) == 0);
  }
  struct stat rom_before{}, save_before{};
  CHECK(StatFile(kept / "rom" / "default.xex", rom_before));
  CHECK(StatFile(kept / "saves" / "slot1.sav", save_before));
  CHECK(rom_before.st_blocks * 512 < rom_before.st_size);
  CHECK(RunInstall(archive2, kept, "coreoflight.toml", "2.0.0", "2", "german", "1920x1080", log) == 0);
  struct stat rom_after{}, save_after{};
  CHECK(StatFile(kept / "rom" / "default.xex", rom_after));
  CHECK(StatFile(kept / "saves" / "slot1.sav", save_after));
  CHECK(SameFile(rom_before, rom_after));
  CHECK(SameFile(save_before, save_after));
  CHECK(rom_after.st_size == rom_before.st_size);
  CHECK(ReadFile(kept / "saves" / "slot1.sav") == "SAVE-KEEP");
  CHECK(ReadFile(kept / "game") == "exe-2");
  CHECK(NoWorkDirs(kept));

  // Files the owner added inside a folder the package also ships are kept.
  const fs::path pkg_merge = root / "pkg_merge";
  WriteFile(pkg_merge / "game", "exe-merge");
  WriteFile(pkg_merge / "data" / "shared.txt", "PACKAGE");
  WriteFile(pkg_merge / "data" / "new.txt", "NEW");
  const fs::path archive_merge = root / "ssa-merge.tar.gz";
  MakePackage(archive_merge, pkg_merge);
  const fs::path merge_dest = root / "merge-games" / "ssa";
  CHECK(RunInstall(archive1, merge_dest, "coreoflight.toml", "1.0.0", "2", "german", "1920x1080", log) == 0);
  WriteFile(merge_dest / "data" / "user.txt", "USER");
  WriteFile(merge_dest / "saves" / "slot.sav", "SAVE-MERGE");
  WriteFile(merge_dest / "rom" / "default.xex", "ROM-MERGE");
  struct stat merge_rom_before{}, merge_save_before{};
  CHECK(StatFile(merge_dest / "rom" / "default.xex", merge_rom_before));
  CHECK(StatFile(merge_dest / "saves" / "slot.sav", merge_save_before));
  CHECK(RunInstall(archive_merge, merge_dest, "coreoflight.toml", "2.4.0", "2", "german", "1920x1080", log) == 0);
  CHECK(ReadFile(merge_dest / "game") == "exe-merge");
  CHECK(ReadFile(merge_dest / "data" / "user.txt") == "USER");
  CHECK(ReadFile(merge_dest / "data" / "shared.txt") == "PACKAGE");
  CHECK(ReadFile(merge_dest / "data" / "new.txt") == "NEW");
  struct stat merge_rom_after{}, merge_save_after{};
  CHECK(StatFile(merge_dest / "rom" / "default.xex", merge_rom_after));
  CHECK(StatFile(merge_dest / "saves" / "slot.sav", merge_save_after));
  CHECK(SameFile(merge_rom_before, merge_rom_after));
  CHECK(SameFile(merge_save_before, merge_save_after));
  CHECK(NoWorkDirs(merge_dest));

  // A second run for the same folder cannot start while the first holds the per-target lock, so it
  // cannot touch the shared staging and rollback folders.
  const fs::path lock_games = root / "lock-games";
  const fs::path locked = lock_games / "ssa";
  CHECK(RunInstall(archive1, locked, "coreoflight.toml", "1.0.0", "2", "german", "1920x1080", log) == 0);
  const fs::path lock_path = lock_games / ".ssa.lock";
  const int lock_fd = open(lock_path.c_str(), O_RDWR | O_CREAT, 0600);
  CHECK(lock_fd >= 0);
  CHECK(flock(lock_fd, LOCK_EX | LOCK_NB) == 0);
  fs::remove(log, ec);
  CHECK(RunInstall(archive2, locked, "coreoflight.toml", "9.0.0", "2", "german", "1920x1080", log) != 0);
  CHECK(ReadFile(locked / "game") == "exe-1");
  CHECK(Contains(ReadFile(log), "another install"));
  flock(lock_fd, LOCK_UN);
  close(lock_fd);

  // The game running from the install refuses the update before anything is touched.
  const fs::path run_games = root / "run-games";
  const fs::path running_dest = run_games / "ssa";
  CHECK(RunInstall(archive1, running_dest, "coreoflight.toml", "1.0.0", "2", "german", "1920x1080", log) == 0);
  WriteFile(running_dest / "saves" / "slot.sav", "SAVE-RUN");
  WriteFile(running_dest / "rom" / "default.xex", "ROM-RUN");
  struct stat run_rom_before{}, run_save_before{};
  CHECK(StatFile(running_dest / "rom" / "default.xex", run_rom_before));
  CHECK(StatFile(running_dest / "saves" / "slot.sav", run_save_before));
  fs::remove(running_dest / "game", ec);
  CHECK(!ec);
  fs::copy_file("/bin/sleep", running_dest / "game", fs::copy_options::overwrite_existing, ec);
  CHECK(!ec);
  fs::permissions(running_dest / "game",
                  fs::perms::owner_all | fs::perms::group_read | fs::perms::group_exec |
                      fs::perms::others_read | fs::perms::others_exec);
  const pid_t helper = fork();
  if (helper == 0) {
    execl((running_dest / "game").c_str(), "game", "60", static_cast<char*>(nullptr));
    _exit(127);
  }
  CHECK(helper > 0);
  CHECK(WaitForExe(helper, running_dest / "game"));
  fs::remove(log, ec);
  CHECK(RunInstall(archive2, running_dest, "coreoflight.toml", "9.0.0", "2", "german", "1920x1080", log) != 0);
  CHECK(Contains(ReadFile(log), "ROM: "));
  CHECK(Contains(ReadFile(log), "running"));
  CHECK(ReadFile(running_dest / "game") != "exe-2");
  CHECK(ReadFile(running_dest / "data.bin") == "data-1");
  struct stat run_rom_after{}, run_save_after{};
  CHECK(StatFile(running_dest / "rom" / "default.xex", run_rom_after));
  CHECK(StatFile(running_dest / "saves" / "slot.sav", run_save_after));
  CHECK(SameFile(run_rom_before, run_rom_after));
  CHECK(SameFile(run_save_before, run_save_after));
  CHECK(NoWorkDirs(running_dest));
  kill(helper, SIGKILL);
  int helper_status = 0;
  CHECK(waitpid(helper, &helper_status, 0) == helper);
  CHECK(RunInstall(archive2, running_dest, "coreoflight.toml", "9.1.0", "2", "german", "1920x1080", log) == 0);
  CHECK(fs::is_regular_file(running_dest / "game"));
  CHECK(ReadFile(running_dest / "game") == "exe-2");
  CHECK(StatFile(running_dest / "rom" / "default.xex", run_rom_after));
  CHECK(StatFile(running_dest / "saves" / "slot.sav", run_save_after));
  CHECK(SameFile(run_rom_before, run_rom_after));
  CHECK(SameFile(run_save_before, run_save_after));

  // A symlinked install folder stays a symlink, its target is updated in place, and its mode and
  // its rom and saves are kept.
  const fs::path symdest_games = root / "symdest-games";
  const fs::path real_dest = symdest_games / "real-ssa";
  const fs::path sym_dest = symdest_games / "ssa";
  fs::create_directories(real_dest);
  fs::create_directory_symlink(real_dest, sym_dest, ec);
  CHECK(!ec);
  struct stat sym_before{};
  CHECK(StatLink(sym_dest, sym_before));
  CHECK(RunInstall(archive1, sym_dest, "coreoflight.toml", "1.0.0", "2", "german", "1920x1080", log) == 0);
  CHECK(fs::is_symlink(sym_dest));
  CHECK(ReadFile(real_dest / "game") == "exe-1");
  WriteFile(real_dest / "saves" / "slot.sav", "SAVE-SYMDEST");
  WriteFile(real_dest / "rom" / "default.xex", "ROM-SYMDEST");
  struct stat symdest_rom_before{}, symdest_save_before{};
  CHECK(StatFile(real_dest / "rom" / "default.xex", symdest_rom_before));
  CHECK(StatFile(real_dest / "saves" / "slot.sav", symdest_save_before));
  fs::permissions(real_dest, fs::perms::owner_all | fs::perms::group_read | fs::perms::group_exec);
  CHECK(RunInstall(archive2, sym_dest, "coreoflight.toml", "2.5.0", "2", "german", "1920x1080", log) == 0);
  struct stat sym_after{};
  CHECK(StatLink(sym_dest, sym_after));
  CHECK(fs::is_symlink(sym_dest));
  CHECK(SameFile(sym_before, sym_after));
  CHECK(ReadFile(real_dest / "game") == "exe-2");
  struct stat symdest_rom_after{}, symdest_save_after{};
  CHECK(StatFile(real_dest / "rom" / "default.xex", symdest_rom_after));
  CHECK(StatFile(real_dest / "saves" / "slot.sav", symdest_save_after));
  CHECK(SameFile(symdest_rom_before, symdest_rom_after));
  CHECK(SameFile(symdest_save_before, symdest_save_after));
  CHECK(fs::status(real_dest).permissions() ==
        (fs::perms::owner_all | fs::perms::group_read | fs::perms::group_exec));
  CHECK(NoWorkDirs(sym_dest));

  // A run killed during staging leaves only private copies: the next run clears them and updates.
  const fs::path staging_dest = root / "staging-games" / "ssa";
  CHECK(RunInstall(archive1, staging_dest, "coreoflight.toml", "1.0.0", "2", "german", "1920x1080", log) == 0);
  WriteFile(staging_dest / "saves" / "slot.sav", "SAVE-STAGE");
  WriteFile(staging_dest / "rom" / "default.xex", "ROM-STAGE");
  struct stat stage_rom_before{}, stage_save_before{};
  CHECK(StatFile(staging_dest / "rom" / "default.xex", stage_rom_before));
  CHECK(StatFile(staging_dest / "saves" / "slot.sav", stage_save_before));
  const fs::path staging_work = staging_dest / ".coreoflight-extract";
  WriteFile(staging_work / "stage" / "game", "exe-partial");
  WriteFile(staging_work / "stage" / "data.bin", "data-partial");
  CHECK(!fs::exists(staging_work / "committing"));
  CHECK(RunInstall(archive2, staging_dest, "coreoflight.toml", "2.6.0", "2", "german", "1920x1080", log) == 0);
  CHECK(ReadFile(staging_dest / "game") == "exe-2");
  CHECK(NoWorkDirs(staging_dest));
  struct stat stage_rom_after{}, stage_save_after{};
  CHECK(StatFile(staging_dest / "rom" / "default.xex", stage_rom_after));
  CHECK(StatFile(staging_dest / "saves" / "slot.sav", stage_save_after));
  CHECK(SameFile(stage_rom_before, stage_rom_after));
  CHECK(SameFile(stage_save_before, stage_save_after));

  // A commit killed after the first entry was swapped: recovery puts the old entry back and leaves
  // the entry the commit had not reached alone, then the retry installs the new package.
  const fs::path commit_dest = root / "commit-games" / "ssa";
  CHECK(RunInstall(archive1, commit_dest, "coreoflight.toml", "1.0.0", "2", "german", "1920x1080", log) == 0);
  WriteFile(commit_dest / "saves" / "slot.sav", "SAVE-COMMIT");
  WriteFile(commit_dest / "rom" / "default.xex", "ROM-COMMIT");
  struct stat commit_rom_before{}, commit_save_before{};
  CHECK(StatFile(commit_dest / "rom" / "default.xex", commit_rom_before));
  CHECK(StatFile(commit_dest / "saves" / "slot.sav", commit_save_before));
  const fs::path commit_work = commit_dest / ".coreoflight-extract";
  const fs::path commit_stage = commit_work / "stage";
  const fs::path commit_rollback = commit_dest / ".coreoflight-rollback";
  fs::create_directories(commit_stage);
  fs::create_directories(commit_rollback);
  WriteFile(commit_work / "manifest", "game\ndata.bin\n");
  WriteFile(commit_work / "added", "");
  WriteFile(commit_work / "committing", "");
  WriteFile(commit_stage / "game", "exe-9");
  WriteFile(commit_stage / "data.bin", "data-9");
  fs::rename(commit_dest / "game", commit_rollback / "game", ec);
  CHECK(!ec);
  fs::rename(commit_stage / "game", commit_dest / "game", ec);
  CHECK(!ec);
  CHECK(!fs::exists(commit_rollback / "rom"));
  CHECK(!fs::exists(commit_rollback / "saves"));
  CHECK(!fs::exists(commit_stage / "rom"));
  CHECK(!fs::exists(commit_stage / "saves"));
  fs::remove(log, ec);
  CHECK(RunInstall(archive3, commit_dest, "coreoflight.toml", "3.0.0", "2", "german", "1920x1080", log) != 0);
  CHECK(ReadFile(commit_dest / "game") == "exe-1");
  CHECK(ReadFile(commit_dest / "data.bin") == "data-1");
  CHECK(NoWorkDirs(commit_dest));
  struct stat commit_rom_after{}, commit_save_after{};
  CHECK(StatFile(commit_dest / "rom" / "default.xex", commit_rom_after));
  CHECK(StatFile(commit_dest / "saves" / "slot.sav", commit_save_after));
  CHECK(SameFile(commit_rom_before, commit_rom_after));
  CHECK(SameFile(commit_save_before, commit_save_after));
  CHECK(RunInstall(archive2, commit_dest, "coreoflight.toml", "2.7.0", "2", "german", "1920x1080", log) == 0);
  CHECK(ReadFile(commit_dest / "game") == "exe-2");
  CHECK(ReadFile(commit_dest / "data.bin") == "data-2");
  CHECK(StatFile(commit_dest / "rom" / "default.xex", commit_rom_after));
  CHECK(StatFile(commit_dest / "saves" / "slot.sav", commit_save_after));
  CHECK(SameFile(commit_rom_before, commit_rom_after));
  CHECK(SameFile(commit_save_before, commit_save_after));

  // Recovery killed halfway through: the next run finishes the remaining entries, removes the new
  // entry the killed commit had added, and is safe to repeat.
  const fs::path recover_dest = root / "recover-games" / "ssa";
  CHECK(RunInstall(archive1, recover_dest, "coreoflight.toml", "1.0.0", "2", "german", "1920x1080", log) == 0);
  WriteFile(recover_dest / "saves" / "slot.sav", "SAVE-RECOVER");
  WriteFile(recover_dest / "rom" / "default.xex", "ROM-RECOVER");
  struct stat recover_rom_before{}, recover_save_before{};
  CHECK(StatFile(recover_dest / "rom" / "default.xex", recover_rom_before));
  CHECK(StatFile(recover_dest / "saves" / "slot.sav", recover_save_before));
  const fs::path recover_work = recover_dest / ".coreoflight-extract";
  const fs::path recover_stage = recover_work / "stage";
  const fs::path recover_rollback = recover_dest / ".coreoflight-rollback";
  fs::create_directories(recover_stage);
  fs::create_directories(recover_rollback);
  WriteFile(recover_work / "manifest", "game\ndata.bin\nnewfile\n");
  WriteFile(recover_work / "added", "newfile\n");
  WriteFile(recover_work / "committing", "");
  fs::rename(recover_dest / "game", recover_rollback / "game", ec);
  CHECK(!ec);
  fs::rename(recover_dest / "data.bin", recover_rollback / "data.bin", ec);
  CHECK(!ec);
  WriteFile(recover_dest / "game", "exe-8");
  WriteFile(recover_dest / "data.bin", "data-8");
  WriteFile(recover_dest / "newfile", "NEW");
  // A partial recovery already restored the first entry before it was killed.
  fs::remove(recover_dest / "game", ec);
  CHECK(!ec);
  fs::rename(recover_rollback / "game", recover_dest / "game", ec);
  CHECK(!ec);
  CHECK(!fs::exists(recover_rollback / "rom"));
  CHECK(!fs::exists(recover_rollback / "saves"));
  CHECK(!fs::exists(recover_stage / "rom"));
  CHECK(!fs::exists(recover_stage / "saves"));
  fs::remove(log, ec);
  CHECK(RunInstall(archive3, recover_dest, "coreoflight.toml", "3.1.0", "2", "german", "1920x1080", log) != 0);
  CHECK(ReadFile(recover_dest / "game") == "exe-1");
  CHECK(ReadFile(recover_dest / "data.bin") == "data-1");
  CHECK(!fs::exists(recover_dest / "newfile"));
  CHECK(NoWorkDirs(recover_dest));
  struct stat recover_rom_after{}, recover_save_after{};
  CHECK(StatFile(recover_dest / "rom" / "default.xex", recover_rom_after));
  CHECK(StatFile(recover_dest / "saves" / "slot.sav", recover_save_after));
  CHECK(SameFile(recover_rom_before, recover_rom_after));
  CHECK(SameFile(recover_save_before, recover_save_after));
  // Running the recovery again changes nothing more.
  CHECK(RunInstall(archive3, recover_dest, "coreoflight.toml", "3.2.0", "2", "german", "1920x1080", log) != 0);
  CHECK(ReadFile(recover_dest / "game") == "exe-1");
  CHECK(ReadFile(recover_dest / "data.bin") == "data-1");
  CHECK(!fs::exists(recover_dest / "newfile"));
  CHECK(RunInstall(archive2, recover_dest, "coreoflight.toml", "2.8.0", "2", "german", "1920x1080", log) == 0);
  CHECK(ReadFile(recover_dest / "game") == "exe-2");
  CHECK(ReadFile(recover_dest / "data.bin") == "data-2");
  CHECK(StatFile(recover_dest / "rom" / "default.xex", recover_rom_after));
  CHECK(StatFile(recover_dest / "saves" / "slot.sav", recover_save_after));
  CHECK(SameFile(recover_rom_before, recover_rom_after));
  CHECK(SameFile(recover_save_before, recover_save_after));

  // A finished commit killed before its cleanup is kept: without a commit marker the rollback is
  // only old program files, so the next run clears it and then updates.
  const fs::path finished_dest = root / "finished-games" / "ssa";
  CHECK(RunInstall(archive1, finished_dest, "coreoflight.toml", "1.0.0", "2", "german", "1920x1080", log) == 0);
  WriteFile(finished_dest / "saves" / "slot.sav", "SAVE-FINISHED");
  WriteFile(finished_dest / "rom" / "default.xex", "ROM-FINISHED");
  struct stat finished_rom_before{}, finished_save_before{};
  CHECK(StatFile(finished_dest / "rom" / "default.xex", finished_rom_before));
  CHECK(StatFile(finished_dest / "saves" / "slot.sav", finished_save_before));
  const fs::path finished_work = finished_dest / ".coreoflight-extract";
  const fs::path finished_rollback = finished_dest / ".coreoflight-rollback";
  fs::create_directories(finished_work / "stage");
  fs::create_directories(finished_rollback);
  fs::rename(finished_dest / "game", finished_rollback / "game", ec);
  CHECK(!ec);
  WriteFile(finished_dest / "game", "exe-7");
  CHECK(RunInstall(archive2, finished_dest, "coreoflight.toml", "2.9.0", "2", "german", "1920x1080", log) == 0);
  CHECK(ReadFile(finished_dest / "game") == "exe-2");
  CHECK(NoWorkDirs(finished_dest));
  struct stat finished_rom_after{}, finished_save_after{};
  CHECK(StatFile(finished_dest / "rom" / "default.xex", finished_rom_after));
  CHECK(StatFile(finished_dest / "saves" / "slot.sav", finished_save_after));
  CHECK(SameFile(finished_rom_before, finished_rom_after));
  CHECK(SameFile(finished_save_before, finished_save_after));

  // A package cannot use the update's own workspace names to reach the staging or rollback folder.
  const fs::path pkg_reserved = root / "pkg_reserved";
  WriteFile(pkg_reserved / "game", "exe-reserved");
  WriteFile(pkg_reserved / ".coreoflight-extract" / "payload", "BAD");
  const fs::path archive_reserved = root / "ssa-reserved.tar.gz";
  MakePackage(archive_reserved, pkg_reserved);
  const fs::path reserved_dest = root / "reserved-games" / "ssa";
  CHECK(RunInstall(archive1, reserved_dest, "coreoflight.toml", "1.0.0", "2", "german", "1920x1080", log) == 0);
  fs::remove(log, ec);
  CHECK(RunInstall(archive_reserved, reserved_dest, "coreoflight.toml", "9.2.0", "2", "german", "1920x1080", log) != 0);
  CHECK(ReadFile(reserved_dest / "game") == "exe-1");
  CHECK(Contains(ReadFile(log), "reserved"));
  CHECK(NoWorkDirs(reserved_dest));

  fs::remove_all(root, ec);
  if (g_failures == 0) std::printf("game_install: all tests passed\n");
  return g_failures == 0 ? 0 : 1;
}
