#include "stfs.h"

#ifdef _WIN32
#include <windows.h>
#include <bcrypt.h>
#else
#include <openssl/evp.h>
#endif

#include <algorithm>
#include <cctype>
#include <cstring>
#include <set>
#include <string_view>
#include <system_error>
#include <utility>

namespace coreoflight {
namespace {

namespace fs = std::filesystem;

uint32_t Big32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
uint32_t Little24(const uint8_t* p) { return p[0] | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16; }

// More entries than a folder's 16-bit number can name.
constexpr uint32_t kMostTableBlocks = 0x10000 / (kStfsBlock / kStfsEntrySize);
constexpr size_t kMostFolders = 16;

// A name that is one file's or folder's on every system: no way out of the folder, none of Windows' device names.
bool SafeName(const std::string& name) {
  if (name.empty() || name.back() == '.' || name.back() == ' ') return false;  // "." and ".." too; Windows drops these
  if (name.find_first_of("/\\:*?\"<>|") != std::string::npos) return false;
  if (std::any_of(name.begin(), name.end(), [](char c) { return static_cast<unsigned char>(c) < 0x20; })) return false;
  std::string stem = name.substr(0, name.find('.'));
  while (!stem.empty() && stem.back() == ' ') stem.pop_back();
  for (char& c : stem) c = char(std::tolower(static_cast<unsigned char>(c)));
  for (const char* device : {"con", "prn", "aux", "nul", "conin$", "conout$"}) {
    if (stem == device) return false;
  }
  if (stem.size() != 4 || !(stem.starts_with("com") || stem.starts_with("lpt"))) return true;
  const auto digit = static_cast<unsigned char>(stem[3]);  // Windows takes the superscript 1, 2 and 3 as well
  return !(std::isdigit(digit) || digit == 0xB9 || digit == 0xB2 || digit == 0xB3);
}

// A Latin-1 name as Windows compares it.
std::string Folded(std::string name) {
  for (char& c : name) {
    const auto b = static_cast<unsigned char>(c);
    if ((b >= 'A' && b <= 'Z') || (b >= 0xC0 && b <= 0xDE && b != 0xD7)) c = char(b + 0x20);
  }
  return name;
}

std::string Utf8FromLatin1(const std::string& text) {
  std::string out;
  for (const char c : text) {
    const auto b = static_cast<unsigned char>(c);
    if (b < 0x80) {
      out += c;
    } else {
      out += char(0xC0 | b >> 6);
      out += char(0x80 | (b & 0x3F));
    }
  }
  return out;
}

}  // namespace

uint64_t StfsHeader::OffsetOf(uint64_t block) const {
  uint64_t before = (block / 170 + 1) * tables;
  if (block >= 170) before += (block / 28900 + 1) * tables;
  if (block >= 28900) before += (block / 4913000 + 1) * tables;
  return first_block + (block + before) * kStfsBlock;
}

std::optional<StfsHeader> ReadStfsHeader(const uint8_t* data, size_t size) {
  if (size < kStfsHeaderSize) return std::nullopt;
  const std::string_view magic(reinterpret_cast<const char*>(data), 4);
  if (magic != "PIRS" && magic != "LIVE" && magic != "CON ") return std::nullopt;
  StfsHeader header;
  header.first_block = (uint64_t(Big32(data + 0x340)) + 0xFFF) & ~uint64_t(0xFFF);
  header.content_type = Big32(data + 0x344);
  header.title_id = Big32(data + 0x360);
  header.tables = (data[0x37B] & 1) ? 1 : 2;
  header.table_blocks = data[0x37C] | uint32_t(data[0x37D]) << 8;
  header.table_first = Little24(data + 0x37E);
  return header;
}

std::optional<StfsHeader> ReadStfsHeader(const fs::path& package) {
  std::ifstream in(package, std::ios::binary);
  uint8_t head[kStfsHeaderSize];
  if (!in.read(reinterpret_cast<char*>(head), sizeof(head))) return std::nullopt;
  return ReadStfsHeader(head, sizeof(head));
}

StfsEntry ReadStfsEntry(const uint8_t* data) {
  StfsEntry entry;
  entry.name.assign(reinterpret_cast<const char*>(data), std::min<size_t>(data[0x28] & 0x3F, 0x28));
  entry.folder = (data[0x28] & 0x80) != 0;
  entry.first = Little24(data + 0x2F);
  entry.parent = int16_t(uint16_t(data[0x32] << 8 | data[0x33]));
  entry.size = Big32(data + 0x34);
  return entry;
}

std::optional<std::vector<uint8_t>> ReadStfsFile(const std::vector<uint8_t>& d, const std::string& name) {
  const auto header = ReadStfsHeader(d.data(), d.size());
  if (!header) return std::nullopt;
  for (uint32_t b = 0; b < header->table_blocks; ++b) {
    const uint64_t table = header->OffsetOf(header->table_first + b);
    for (uint64_t e = table; e < table + kStfsBlock && e + kStfsEntrySize <= d.size(); e += kStfsEntrySize) {
      const StfsEntry entry = ReadStfsEntry(d.data() + e);
      if (entry.name.empty() || entry.name != name) continue;
      if (entry.size > d.size()) return std::nullopt;
      std::vector<uint8_t> out;
      out.reserve(entry.size);
      for (uint64_t block = entry.first; out.size() < entry.size; ++block) {
        const uint64_t at = header->OffsetOf(block);
        const size_t n = std::min<size_t>(kStfsBlock, entry.size - out.size());
        if (at + n > d.size()) return std::nullopt;
        out.insert(out.end(), d.begin() + at, d.begin() + at + n);
      }
      return out;
    }
  }
  return std::nullopt;
}

// The provider opened once: a package has up to 90,000 blocks.
struct StfsReader::Sha1 {
#ifdef _WIN32
  BCRYPT_ALG_HANDLE alg = nullptr;
  Sha1() {
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA1_ALGORITHM, nullptr, 0) != 0) alg = nullptr;
  }
  ~Sha1() {
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
  }
  Sha1(const Sha1&) = delete;
  Sha1& operator=(const Sha1&) = delete;
  bool Matches(const uint8_t* data, size_t size, const uint8_t* expected) const {
    BCRYPT_HASH_HANDLE hash = nullptr;
    if (!alg || BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0) != 0) return false;
    uint8_t digest[20] = {};
    const bool ok = BCryptHashData(hash, const_cast<PUCHAR>(data), ULONG(size), 0) == 0 &&
                    BCryptFinishHash(hash, digest, sizeof(digest), 0) == 0;
    BCryptDestroyHash(hash);
    return ok && std::memcmp(digest, expected, sizeof(digest)) == 0;
  }
#else
  bool Matches(const uint8_t* data, size_t size, const uint8_t* expected) const {
    uint8_t digest[EVP_MAX_MD_SIZE] = {};
    unsigned int length = 0;
    return EVP_Digest(data, size, digest, &length, EVP_sha1(), nullptr) == 1 && length == 20 &&
           std::memcmp(digest, expected, 20) == 0;
  }
#endif
};

StfsReader::StfsReader(const fs::path& package, const StfsHeader& header)
    : file_(package, std::ios::binary), header_(header), hashes_(kStfsBlock), sha1_(std::make_unique<Sha1>()) {
  std::error_code ec;
  file_size_ = fs::file_size(package, ec);
  if (ec) file_size_ = 0;
}

StfsReader::~StfsReader() = default;

bool StfsReader::ReadAt(uint64_t offset, uint8_t* out) {
  file_.clear();
  file_.seekg(std::streamoff(offset));
  return bool(file_.read(reinterpret_cast<char*>(out), std::streamsize(kStfsBlock)));
}

bool StfsReader::Block(uint64_t number, uint8_t* out, uint32_t& next) {
  const uint64_t table = header_.HashTableOf(number);
  if (table != hashes_at_) {
    hashes_at_ = 0;
    if (!ReadAt(table, hashes_.data())) return false;
    hashes_at_ = table;
  }
  const uint8_t* entry = hashes_.data() + number % 170 * 0x18;
  if (!ReadAt(header_.OffsetOf(number), out) || !sha1_->Matches(out, kStfsBlock, entry)) return false;
  next = uint32_t(entry[0x15]) << 16 | uint32_t(entry[0x16]) << 8 | entry[0x17];
  return true;
}

bool StfsReader::Read(uint32_t first, uint64_t size, const std::function<bool(const uint8_t*, size_t)>& take) {
  if (header_.tables != 1 || size > file_size_) return false;
  std::vector<uint8_t> block(kStfsBlock);
  std::vector<bool> seen(size_t(file_size_ / kStfsBlock) + 1);
  for (uint32_t number = first; size;) {
    uint32_t next = 0;
    if (number >= seen.size() || seen[number] || !Block(number, block.data(), next)) return false;
    seen[number] = true;
    const size_t n = size_t(std::min<uint64_t>(size, kStfsBlock));
    if (!take(block.data(), n)) return false;
    size -= n;
    number = next;
  }
  return true;
}

StfsReader::Files StfsReader::List(std::vector<StfsFile>& out) {
  out.clear();
  if (!header_.table_blocks || header_.table_blocks > kMostTableBlocks) return Files::kDamaged;
  std::vector<StfsEntry> entries;
  const bool read = Read(header_.table_first, uint64_t(header_.table_blocks) * kStfsBlock,
                         [&](const uint8_t* data, size_t size) {
                           for (size_t at = 0; at + kStfsEntrySize <= size; at += kStfsEntrySize) {
                             entries.push_back(ReadStfsEntry(data + at));
                           }
                           return true;
                         });
  if (!read) return Files::kDamaged;
  uint64_t total = 0;
  std::set<std::string> names, folders;  // whole paths, folded
  for (const StfsEntry& entry : entries) {
    if (entry.name.empty() || entry.folder) continue;
    StfsFile file;
    file.first = entry.first;
    file.size = entry.size;
    std::string whole;
    for (const StfsEntry* at = &entry;;) {
      if (!SafeName(at->name)) return Files::kBadName;
      file.parts.insert(file.parts.begin(), Utf8FromLatin1(at->name));
      whole = Folded(at->name) + (whole.empty() ? "" : "/") + whole;
      if (at->parent == -1) break;
      if (at->parent < 0 || size_t(at->parent) >= entries.size() || file.parts.size() > kMostFolders) {
        return Files::kDamaged;
      }
      at = &entries[size_t(at->parent)];
      if (!at->folder) return Files::kDamaged;
    }
    // Two that are one file on the drive: the second would take the place of the first, which was checked.
    for (size_t slash = whole.find('/'); slash != std::string::npos; slash = whole.find('/', slash + 1)) {
      folders.insert(whole.substr(0, slash));
    }
    if (!names.insert(whole).second) return Files::kDamaged;
    // More than the package holds: the same blocks again and again, which would fill the drive.
    total += file.size;
    if (total > file_size_) return Files::kDamaged;
    out.push_back(std::move(file));
  }
  for (const std::string& folder : folders) {
    if (names.count(folder)) return Files::kDamaged;  // a file and a folder of the same name
  }
  return Files::kOk;
}

}  // namespace coreoflight
