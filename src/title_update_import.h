#pragma once

// The packed Xbox 360 update of SuperChargers and Imaginators, as a console downloads it (one big file such as
// tu00000006_00000000, an STFS package, stfs.h), unpacked into the folder `update` beside the game's rom folder, where
// the game finds it (skylanders-portal xex/title_update.h). A player on Linux had no tool to unpack it (2026-12-25).
//
// Nothing is written before everything is known to fit: the package is this game's, the installed game has a program
// for exactly this update (its exe names it: "update=<exe>@<disc's SHA-256>@<update's SHA-256>") and the disc is the one
// that program is made for. The files go into update.unpacking, every block checked, and get their name at the end.

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace coreoflight {

// The title a file is the packed update of (0x4156091F ...), 0 when it is no such package.
uint32_t PackedUpdateTitle(const std::filesystem::path& file);

// Looks for packed updates among `files` on a thread of its own: a slow drive must not hold the launcher's window up.
// Files that are only online (OneDrive) are left alone, reading one would download it; the ones without an ending, as an
// update has none, are named so the player can be told.
struct TitleUpdateScan {
  std::atomic<bool> stop{false}, done{false};
  std::mutex mutex;
  std::vector<std::pair<std::filesystem::path, uint32_t>> found;  // the file and its title
  std::vector<std::filesystem::path> online;
};
std::shared_ptr<TitleUpdateScan> StartTitleUpdateScan(std::vector<std::filesystem::path> files);

// The game an update is for: its name for the messages, its title, its disc folder and its program.
struct TitleUpdateGame {
  std::string name;
  uint32_t title_id = 0;
  std::filesystem::path rom, exe;
};

enum class TitleUpdateResult {
  kDone,          // also: nothing against it (CheckTitleUpdateGame)
  kNotAPackage,   // no packed Xbox 360 update
  kOtherGame,     // another game's
  kOtherLayout,   // a package written to after it was made: not what a console downloads
  kNoProgram,     // the installed game has no program for an update
  kOtherDisc,     // the disc isn't the one the update is for
  kOtherUpdate,   // an update the installed game has no program for
  kAlreadyThere,  // this update is in
  kFolderThere,   // an `update` folder with something else in it
  kDamaged,
  kBadName,  // a file name in it that could leave the folder
  kNoRoom,
  kCannotWrite,
  kStopped,
};
// What that means, in one sentence for the player.
std::string TitleUpdateText(TitleUpdateResult result, const std::string& game, bool german);

// An update the installed game has a program for, from the entries in its exe.
struct KnownTitleUpdate {
  std::filesystem::path exe;  // the update's own, beside the game's
  std::string disc_sha256, update_sha256;
};
std::vector<KnownTitleUpdate> KnownTitleUpdates(const std::filesystem::path& exe);

// Whether the game can take its update at all: kDone, kNoProgram or kOtherDisc. Reads the exe and default.xex.
TitleUpdateResult CheckTitleUpdateGame(const TitleUpdateGame& game);

struct TitleUpdateHooks {
  std::function<bool(uint64_t done, uint64_t total)> progress;  // false stops
  std::function<std::optional<uint64_t>(const std::filesystem::path&)> free_bytes;  // empty: the drive's
};
// Unpacks `package` for `game`; blocks. What it wrote is gone again unless the result is kDone.
TitleUpdateResult UnpackTitleUpdate(const std::filesystem::path& package, const TitleUpdateGame& game,
                                    const TitleUpdateHooks& hooks = {});

// The folder beside `rom` the game takes an update from, and whether one is in it.
std::filesystem::path TitleUpdateFolder(const std::filesystem::path& rom);
bool TitleUpdateIn(const std::filesystem::path& rom);
// Takes it out: the folder gets another name beside it, nothing is deleted. The new name, empty when it didn't work.
std::string TakeTitleUpdateOut(const std::filesystem::path& rom);
// Removes what a launcher that ended while it unpacked left beside `rom`. Not while one unpacks.
void ClearTitleUpdateRest(const std::filesystem::path& rom);

// The two on a thread of their own, for the launcher.
class TitleUpdateImport {
 public:
  void StartCheck(const TitleUpdateGame& game, bool german);
  void Start(const std::filesystem::path& package, const TitleUpdateGame& game, bool german);
  // Stops it and waits a moment until its files are gone (the launcher closes).
  void Stop();
  bool running() const { return shared_ && !shared_->done; }
  float progress() const { return shared_ ? shared_->progress.load() : 0.0f; }
  // What it does now, for the note at the top right.
  std::string step() const;
  // What came of it, once, when it is done; empty before and for a check with nothing to say.
  std::string TakeSummary();
  // Once after a check with nothing against it: the package can be chosen.
  bool TakeChecked();

 private:
  struct Shared {
    std::atomic<bool> done{false}, stop{false};
    std::atomic<float> progress{-1.0f};
    std::mutex mutex;
    std::string step, summary;
    bool checked = false;
  };
  std::shared_ptr<Shared> shared_;
};

}  // namespace coreoflight
