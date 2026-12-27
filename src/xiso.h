#pragma once

// Reading an Xbox 360 disc image (xiso.cpp): the game partition's XDVDFS file system, as a full
// dump (the partition 0xFD90000 into the image, XGD2) or a trimmed image (at 0) has it. A disc
// unpacked into a folder (default.xex in it) is read the same way, file by file. So is a game that
// was installed from its disc onto an Xbox 360's hard drive or USB drive, as it lies there: a
// package file without an extension and a folder of the same name plus ".data" beside it.

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace coreoflight {

struct ErrorText;  // error_text.h

class XisoImage {
 public:
  struct Entry {
    std::string path;  // "media/ui/eng/hud.str", '/' between folders
    uint64_t offset = 0;
    uint64_t size = 0;
    bool directory = false;
  };

  // nullptr if the file is neither an Xbox disc image nor an installed game's package (or can't be read).
  static std::unique_ptr<XisoImage> Open(const std::filesystem::path& path);

  const std::vector<Entry>& entries() const { return entries_; }
  // The files' bytes, without those in the top folder `skip_folder` (any case) if one is given.
  uint64_t total_size(const std::string& skip_folder = {}) const;
  const Entry* Find(const std::string& path) const;  // case-insensitive
  bool Read(const Entry& entry, std::vector<uint8_t>& out);

  // Writes every file under `to` (made if missing), default.xex last, without the top folder
  // `skip_folder` if one is given. `progress(done, total)` is called now and then with the bytes
  // written; returning false stops. False on an error or a stop (`error`: its words for
  // the log and for the player). `seen` gets each file's bytes in order as they are written.
  bool Extract(const std::filesystem::path& to, const std::function<bool(uint64_t, uint64_t)>& progress,
               ErrorText& error, const std::string& skip_folder = {},
               const std::function<void(const Entry&, const char*, size_t)>& seen = {});

  // Whether `path` ("$SystemUpdate/su20076000_00000000") is in the top folder `folder`, any case.
  static bool InFolder(const std::string& path, const std::string& folder);

  // `size` bytes from `at` on in the file `entry`; false when it doesn't hold that much.
  bool ReadPart(const Entry& entry, uint64_t at, void* out, size_t size);

 private:
  bool ReadAt(uint64_t offset, void* out, size_t size);
  bool ReadPackedAt(uint64_t offset, void* out, size_t size);
  bool ReadDirectory(uint32_t sector, uint32_t size, const std::string& prefix, int depth);
  bool OpenPackage(const std::filesystem::path& path);
  bool ReadPackedDisc();

  std::ifstream file_;
  // An installed game: its Data0000, Data0001, ... and where the disc's sectors begin in them.
  std::vector<std::ifstream> parts_;
  uint64_t first_sector_ = 0;
  uint64_t partition_ = 0;
  std::vector<Entry> entries_;
};

// Whether `path` is the package file of a game installed on an Xbox 360, with its .data folder beside it.
bool IsPackedGame(const std::filesystem::path& path);
// The title in its header ("Skylanders Giants"), UTF-8; empty if there is none.
std::string PackedGameTitle(const std::filesystem::path& path);

// Why a file or folder somebody chose holds no disc, for a message that helps.
enum class NotADisc {
  kOther,        // nothing known about it
  kVideoPart,    // a PC drive's copy of an Xbox 360 disc: only the disc's small video part
  kPs3,          // a PlayStation 3 disc
  kPackedParts,  // an installed game whose .data folder is missing or incomplete
  kPackedUnread,  // an installed game with all its files, but no disc found in them
  kPackedOther,  // an Xbox 360 package that is no disc game (an update, an add-on)
};
NotADisc WhyNotADisc(const std::filesystem::path& path);
std::string NotADiscText(NotADisc why, bool german);

// SHA-256 of a buffer, lower-case hex (Windows' CNG).
std::string Sha256Hex(const void* data, size_t size);

// Whether `folder` is all a PC drive shows of an Xbox 360 disc (or a copy of that): the small video part, VIDEO_TS
// and AUDIO_TS with a default.xex of 16 KB beside them, which is no game (the six games' have 7 MB and more).
bool IsVideoPart(const std::filesystem::path& folder);

// An unpacked disc's default.xex in `folder`: the plain file named default.xex, in any case (a
// case-sensitive file system's DEFAULT.XEX is the same disc), or empty when there is none. A link
// is not taken (the search skips linked entries), and only `folder`'s own children are looked at,
// so the result never leaves it. Empty for a disc's video part too. The one place a disc root is recognised.
std::filesystem::path FindDiscXex(const std::filesystem::path& folder);

// The default.xex of a disc: an ISO image's, or an unpacked folder's (one with default.xex in it),
// read into `out`; false if it has none. `bytes`, when given, is the disc's files without its
// $SystemUpdate folder (what setting it up writes); 0 when they couldn't all be added up.
bool ReadDiscXex(const std::filesystem::path& disc, std::vector<uint8_t>& out, uint64_t* bytes = nullptr);

// The folders up to `dir` made one by one, an existing one (also a link) taken as it is; false
// when `dir` isn't a folder afterwards. In place of std::filesystem::create_directories, which
// checks each existing part: under Wine a Linux symlink such as Bazzite's /home -> /var/home may
// not pass that, and nothing could be unpacked below it (a colleague's games folder, 2026-10-24;
// C: worked, Z:\home\... didn't).
bool MakeDirs(const std::filesystem::path& dir);

// The text of the last Windows error, with its number, for a log.
std::string LastErrorText();

}  // namespace coreoflight
