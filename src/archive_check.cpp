#include "archive_check.h"

#include <algorithm>
#include <cstring>
#include <optional>
#include <thread>
#include <vector>

#include "alchemy/inflate.h"
#include "alchemy/lzma_decoder.h"

namespace coreoflight {
namespace {

constexpr uint32_t kMagic = 0x1A414749;  // "IGA\x1a" little-endian (Giants, Trap Team), "\x1aAGI" big-endian (the others)
constexpr uint32_t kBlock = 0x8000;
constexpr uint32_t kStored = 0xFFFFFFFF;

// The layouts are in skylanders-portal's alchemy/iga8_archive.h, iga_archive.h and iga11_archive.h.
struct Reader {
  const uint8_t* data;
  size_t size;
  bool big;
  uint32_t U16(uint64_t at) const {
    return big ? uint32_t(data[at] << 8 | data[at + 1]) : uint32_t(data[at + 1] << 8 | data[at]);
  }
  uint32_t U32(uint64_t at) const { return big ? U16(at) << 16 | U16(at + 2) : U16(at + 2) << 16 | U16(at); }
  uint64_t U64(uint64_t at) const {
    return big ? uint64_t(U32(at)) << 32 | U32(at + 4) : uint64_t(U32(at + 4)) << 32 | U32(at);
  }
};

struct Packed {
  uint64_t at;
  uint32_t want;
  uint32_t kind;  // 1 deflate, 2 LZMA
};

uint32_t PackedSize(const uint8_t* data, const Packed& b) {
  return uint32_t(data[b.at] | data[b.at + 1] << 8) + (b.kind == 2 ? 5 : 0);  // LZMA: 5 property bytes first
}

bool Unpacks(const uint8_t* data, size_t size, const Packed& b) {
  const uint32_t packed = PackedSize(data, b);
  if (b.at + 2 + packed > size) return false;
  const uint8_t* from = data + b.at + 2;
  return b.kind == 2 ? skylanders::alchemy::LzmaDecode(from, packed, b.want).has_value()
                     : skylanders::alchemy::InflateRaw(from, packed, b.want).has_value();
}

}  // namespace

bool LooksLikeArchive(const uint8_t* data, size_t size) {
  if (size < 0x38) return false;
  const Reader little{data, size, false}, big{data, size, true};
  const bool is_big = big.U32(0) == kMagic;
  if (!is_big && little.U32(0) != kMagic) return false;
  const uint32_t version = is_big ? big.U32(4) : little.U32(4);
  return version == 8 || version == 10 || version == 11;
}

ArchiveCheck CheckArchive(const uint8_t* data, size_t size, unsigned threads, const std::atomic<bool>* cancel) {
  ArchiveCheck out;
  if (!LooksLikeArchive(data, size)) return out;
  out.archive = true;
  const Reader r{data, size, Reader{data, size, true}.U32(0) == kMagic};
  const bool v8 = r.U32(4) == 8;
  const uint64_t count = r.U32(0x0C), sector = r.U32(0x10);
  const uint64_t tables_at = v8 ? 0x24 : 0x1C, head = v8 ? 0x34 : 0x38, entry = v8 ? 12 : 16;
  const uint64_t n_large = r.U32(tables_at), n_medium = r.U32(tables_at + 4), n_small = r.U32(tables_at + 8);
  const uint64_t names_at = v8 ? r.U32(0x1C) : r.U64(0x28), names_size = r.U32(v8 ? 0x20 : 0x30);
  // An archive without files: its header names a table behind its end (Swap Force has 54 of them).
  if (!count) return out;
  const uint64_t entries = head + 4 * count, large = entries + entry * count, medium = large + 4 * n_large,
                 small = medium + 2 * n_medium;
  if (!sector || small + n_small > size || names_at > size || names_size > size - names_at) {
    out.whole = false;
    return out;
  }
  std::vector<Packed> blocks;
  for (uint64_t i = 0; i < count; ++i) {
    const uint64_t e = entries + entry * i;
    const uint64_t offset = v8 ? r.U32(e) : r.U64(e) & 0xFFFFFFFFFFull;
    const uint32_t length = r.U32(e + (v8 ? 4 : 8)), first = r.U32(e + (v8 ? 8 : 12));
    if (first == kStored) {
      if (offset + length > size) out.whole = false;
      out.stored += length;
      continue;
    }
    const uint32_t kind = first >> 28;
    // Which table a file's blocks are in depends on how many sectors it can span.
    const int table = 0x7F * sector >= length ? 0 : 0x7FFF * sector >= length ? 1 : 2;
    const uint64_t entries_there = table == 0 ? n_small : table == 1 ? n_medium : n_large;
    const uint64_t n = (uint64_t(length) + kBlock - 1) / kBlock, begin = first & 0x0FFFFFFF;
    if (begin + n > entries_there) {
      out.whole = false;
      continue;
    }
    for (uint64_t b = begin; b < begin + n; ++b) {
      const uint32_t v = table == 0 ? data[small + b] : table == 1 ? r.U16(medium + 2 * b) : r.U32(large + 4 * b);
      const int top = table == 0 ? 7 : table == 1 ? 15 : 31;
      const uint64_t at = offset + uint64_t(v & ((1u << top) - 1)) * sector;
      const uint32_t want = uint32_t(std::min<uint64_t>(kBlock, length - (b - begin) * kBlock));
      if (!(v >> top)) {
        if (at + want > size) out.whole = false;
        out.stored += want;
      } else if (at + 2 > size || (kind != 1 && kind != 2)) {
        out.whole = false;
      } else {
        blocks.push_back({at, want, kind});
        out.packed += PackedSize(data, blocks.back());
      }
    }
  }
  if (!out.whole) return out;
  std::atomic<size_t> next{0};
  std::atomic<bool> whole{true};
  const auto work = [&] {
    for (size_t i; (i = next.fetch_add(1)) < blocks.size();) {
      if (!whole || (cancel && *cancel)) return;
      if (!Unpacks(data, size, blocks[i])) whole = false;
    }
  };
  std::vector<std::thread> pool;
  // A thread more only where it has something to do: most archives are small.
  const size_t helpers = std::min<size_t>(threads ? threads - 1 : 0, blocks.size() / 32);
  for (size_t i = 0; i < helpers; ++i) pool.emplace_back(work);
  work();
  for (std::thread& t : pool) t.join();
  out.whole = whole;
  return out;
}

}  // namespace coreoflight
