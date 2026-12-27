#pragma once

// Whether the files of a game's disc folder have the disc's contents (SuperChargers #28: two damaged archives of a full-sized
// copy, found after a day of questions). "Check game files" (game_files.h) runs this after names and sizes, the disc import
// asks the same of what it writes.
//
// The launcher has a list of every file for the disc editions we own (assets/discs/<game>.txt, made by
// maintainer/tools/disc_lists.py from images whose MD5 is the public one: names, sizes and hashes). A disc is known by its
// default.xex. For any other edition nothing here says "damaged" because a file differs from a list: a file that is on one of
// our editions as well is right, an archive has to unpack (archive_check.h), and the rest is only counted as not comparable.

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace coreoflight {

// The first 64 bits of a file's SHA-256, as 16 hex digits: what the lists keep.
inline constexpr size_t kHashDigits = 16;

class DiscList {
 public:
  struct File {
    std::string path;  // '/' between folders
    uint64_t size = 0;
    std::string hash;
    uint32_t discs = 0;  // a bit per edition that has it
  };
  enum class Match { kThisDisc, kOtherDisc, kDiffers };

  DiscList() = default;
  explicit DiscList(std::string_view text);  // empty when the text isn't a list

  bool empty() const { return files_.empty(); }
  // The edition a default.xex belongs to (its SHA-256), or -1.
  int DiscOf(std::string_view xex_sha256) const;
  const std::string& name(int disc) const { return discs_[size_t(disc)].name; }
  std::vector<const File*> FilesOf(int disc) const;
  // Whether a file with this hash is on `disc` (-1: none of ours), or else on another edition, under this path.
  Match Look(const std::string& path, const std::string& hash, int disc) const;

 private:
  struct Disc {
    std::string xex, name;
  };
  std::vector<Disc> discs_;
  std::vector<File> files_;
  std::unordered_multimap<std::string, size_t> by_path_;  // lower case
};

// The launcher's list for a game (games.h Game::key), built into the program; empty for a game without one.
const DiscList& DiscListFor(std::string_view game_key);

struct ContentsFile {
  std::string path;
  std::string setup_hash;  // what the disc import wrote there, if it kept that (game_files.h)
};

struct ContentsJob {
  std::filesystem::path rom;
  std::vector<ContentsFile> files;
  const DiscList* list = nullptr;
  int disc = -1;  // DiscList::DiscOf
  // Whether an option of the launcher replaced this file as a whole (the Wii U figures): nothing to compare then.
  std::function<bool(const std::string& path, const std::filesystem::path& file)> replaced;
};

struct ContentsResult {
  bool known = false;        // compared with this very edition
  std::string edition;       // its name, when known
  size_t files = 0;          // looked at
  size_t unknown = 0;        // nothing to compare them with, and no archives
  size_t replaced = 0;       // changed by an option of the launcher
  std::vector<std::string> damaged;
  // Of those: how many can't be read or don't unpack. The others only differ from the disc, which a mod does as well.
  size_t broken = 0;
  // All of them were right when the disc was set up (true), or the copy it came from was damaged already (false).
  bool since_setup = false;
  bool stopped = false;
  uint64_t bytes = 0;
  double seconds = 0;
};

// Reads every file: minutes from a hard disk. `done`: the bytes read so far. `threads`: for unpacking archives.
ContentsResult CheckContents(const ContentsJob& job, unsigned threads, std::atomic<uint64_t>* done = nullptr,
                             const std::atomic<bool>* cancel = nullptr);

// The same on a thread of its own.
class ContentsCheck {
 public:
  ~ContentsCheck() { Cancel(); }
  void Start(ContentsJob job);
  bool running() const { return shared_ && !shared_->finished; }
  void Cancel() {
    if (shared_) shared_->cancel = true;
  }
  float progress() const;  // 0..1
  // What came of it, once, when it is done; false before that and after it.
  bool TakeResult(ContentsResult& result);

 private:
  struct Shared {
    std::atomic<bool> finished{false}, cancel{false};
    std::atomic<uint64_t> done{0}, total{0};
    ContentsResult result;
    bool taken = false;
  };
  std::shared_ptr<Shared> shared_;
};

// "2 files of your disc copy are damaged: archives/a.pak, archives/b.pak. ..." with what to do; what was checked when all is
// well. `most`: this many names.
std::string ContentsText(const ContentsResult& result, bool german, size_t most = 4);
// The same for a report, in English on one line, with up to 40 names.
std::string ContentsLine(const ContentsResult& result);

}  // namespace coreoflight
