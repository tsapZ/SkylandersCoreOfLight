#pragma once

// An Xbox 360 package (STFS: "LIVE", "PIRS" or "CON "), read-only: the pictures a disc brings along (nxe_art.cpp) and
// the packed title updates of a console (title_update_import.cpp). The layout: the header's size at 0x340, the content
// type at 0x344, the title at 0x360 and the volume descriptor at 0x379 (block separation, the file table's block count
// and first block); 4 KB blocks after the header, a hash table in front of every 170 of them (and of every 28,900 and
// 4,913,000), one per level when bit 0 of the block separation is set (a read-only package), else two. A hash table's
// entry is 24 bytes: the block's SHA-1 and the number of the block after it. The file table has 64 bytes per entry.
// https://free60.org/System-Software/Formats/STFS/

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace coreoflight {

inline constexpr size_t kStfsBlock = 0x1000;
inline constexpr size_t kStfsHeaderSize = 0x3A0;  // what ReadStfsHeader needs of the file's start
inline constexpr size_t kStfsEntrySize = 0x40;    // of the file table
inline constexpr uint32_t kTitleUpdateContent = 0x000B0000;

struct StfsHeader {
  uint32_t content_type = 0;  // kTitleUpdateContent for a title update
  uint32_t title_id = 0;
  uint64_t first_block = 0;  // where the blocks and their hash tables begin in the file
  uint32_t tables = 1;       // hash tables per level: 1 (read-only) or 2
  uint32_t table_blocks = 0, table_first = 0;  // the file table

  uint64_t OffsetOf(uint64_t block) const;
  // Where the hash table with the block's entry begins; right only with one table per level.
  uint64_t HashTableOf(uint64_t block) const { return OffsetOf(block - block % 170) - kStfsBlock; }
};

// The header from the file's first bytes; nothing when it is no such package.
std::optional<StfsHeader> ReadStfsHeader(const uint8_t* data, size_t size);
std::optional<StfsHeader> ReadStfsHeader(const std::filesystem::path& package);

struct StfsEntry {
  std::string name;  // as in the package (Latin-1); empty: an unused entry
  bool folder = false;
  uint32_t first = 0, size = 0;
  int parent = -1;  // the number of its folder's entry, -1 at the top
};
StfsEntry ReadStfsEntry(const uint8_t* data);

// The file `name` of a whole package in memory whose blocks follow each other (one written once and never changed, as the
// one on a disc, nxe_art.cpp), or nothing.
std::optional<std::vector<uint8_t>> ReadStfsFile(const std::vector<uint8_t>& package, const std::string& name);

// A file of the package with its folders, checked: no name leaves the folder it is written to, and no two are the same
// file where the case of a name doesn't count.
struct StfsFile {
  std::vector<std::string> parts;  // UTF-8, the file's name last
  uint32_t first = 0, size = 0;
};

// Reads a package with one hash table per level block by block, each one checked against its SHA-1; nothing of it is
// kept in memory.
class StfsReader {
 public:
  enum class Files { kOk, kDamaged, kBadName };

  // `header`: ReadStfsHeader's of the same file.
  StfsReader(const std::filesystem::path& package, const StfsHeader& header);
  ~StfsReader();
  StfsReader(const StfsReader&) = delete;
  StfsReader& operator=(const StfsReader&) = delete;

  Files List(std::vector<StfsFile>& out);
  // Hands `size` bytes from block `first` on to `take`, a block at a time; false when a block is damaged or missing, when
  // the chain comes back to a block it had, or when `take` says to stop.
  bool Read(uint32_t first, uint64_t size, const std::function<bool(const uint8_t*, size_t)>& take);

 private:
  struct Sha1;
  bool Block(uint64_t number, uint8_t* out, uint32_t& next);
  bool ReadAt(uint64_t offset, uint8_t* out);

  std::ifstream file_;
  StfsHeader header_;
  uint64_t file_size_ = 0;
  std::vector<uint8_t> hashes_;  // the hash table read last
  uint64_t hashes_at_ = 0;       // where it lies (0: none yet)
  std::unique_ptr<Sha1> sha1_;
};

}  // namespace coreoflight
