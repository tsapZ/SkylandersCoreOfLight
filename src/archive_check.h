#pragma once

// Whether a game's archive (.pak, .bld, .arc: Alchemy igArchive versions 8, 10 and 11, Giants to Imaginators) is whole,
// without knowing how it should be: the archives hold no checksums, but nearly all of their data is in 32 KB blocks packed
// with LZMA or deflate, and a changed block hardly ever still unpacks to its size (99 of 100 damaged sectors in a try with
// LZMA blocks, 2026-12-27). For the disc editions there is no list for (disc_contents.h).

#include <atomic>
#include <cstddef>
#include <cstdint>

namespace coreoflight {

struct ArchiveCheck {
  bool archive = false;  // one of the games' archives at all
  bool whole = true;     // every table fits and every packed block unpacks
  uint64_t packed = 0;   // the bytes the packed blocks tell something about
  uint64_t stored = 0;   // the bytes in files kept as they are, which tell nothing
};

// `threads`: how many unpack at once. Stopped (`cancel`): whole, as far as it came.
ArchiveCheck CheckArchive(const uint8_t* data, size_t size, unsigned threads, const std::atomic<bool>* cancel = nullptr);

// Whether a file that begins with these bytes is one of the games' archives.
bool LooksLikeArchive(const uint8_t* data, size_t size);

}  // namespace coreoflight
