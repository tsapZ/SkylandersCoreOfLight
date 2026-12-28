// XDVDFS, the Xbox discs' file system (as extract-xiso and Xenia read it): 2048-byte sectors; at
// sector 32 of the game partition the volume descriptor, "MICROSOFT*XBOX*MEDIA" at +0, the root
// directory's sector (u32, little-endian) at +0x14 and its size at +0x18. A directory is a table
// of entries forming a binary tree: u16 left and u16 right (the subtrees' entries, in 4-byte units
// from the table's start, 0 for none, 0xFFFF for the padding at a sector's end), u32 sector, u32
// size, u8 attributes (0x10 a directory), u8 name length, the name. A full dump of an Xbox 360 disc
// (XGD2, 8,738,846,720 bytes) has the game partition 0xFD90000 into the image; XGD3 discs at
// 0x2080000, the first Xbox's at 0x18300000, a trimmed image at 0.
//
// A game installed from its disc ("SVOD", as Xenia reads it): the package file holds only a header,
// "LIVE", "PIRS" or "CON " at its start, all numbers big-endian: the parts' number (u32) at 0x39D,
// the kind (u32) at 0x3A9, 1 for this one, the title (UTF-16) at 0x411 and at 0x379 a descriptor with
// the flags at +0x18 and the first data block (u24, little-endian) at +0x1C. The disc's sectors are
// in <package>.data, Data0000 and on: 0x14388 sectors to a part, which begins with a checksum table
// of 0x1000 bytes, and before every 0x198 sectors another one of that size. The first data block
// counts pairs of sectors that were left out at the disc's start; with flag 0x40 the data begins
// one pair later. The volume descriptor is at sector 32 here as well.

#include "xiso.h"

#include "error_text.h"
#include "launcher_texts.h"

#ifdef _WIN32
#include <windows.h>
#include <bcrypt.h>
#else
#include <cerrno>
#include <cstring>
#include <openssl/evp.h>
#endif

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <string_view>
#include <system_error>

namespace coreoflight {
namespace {

namespace fs = std::filesystem;

constexpr uint64_t kSector = 2048;
constexpr char kMagic[] = "MICROSOFT*XBOX*MEDIA";
constexpr uint64_t kPartitions[] = {0xFD90000, 0x2080000, 0x18300000, 0};

constexpr uint64_t kPartSectors = 0x14388;  // of an installed game's Data file
constexpr uint64_t kGroupSectors = 0x198;   // behind each checksum table
constexpr uint64_t kTable = 0x1000;
constexpr size_t kMaxParts = 100;  // 17 GB; a disc has 8.7
constexpr size_t kPackageHeader = 0x511;  // up to the title's end

uint16_t U16(const uint8_t* p) { return uint16_t(p[0] | p[1] << 8); }
uint32_t U32(const uint8_t* p) { return uint32_t(p[0] | p[1] << 8 | p[2] << 16 | uint32_t(p[3]) << 24); }

uint32_t BigU32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1] << 16 | p[2] << 8 | p[3]); }

std::string Lower(std::string s) {
  for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

// A name that stays inside the folder it is extracted to.
bool SafeName(const std::string& name) {
  if (name.empty() || name == "." || name == "..") return false;
  return name.find_first_of("/\\:*?\"<>|") == std::string::npos &&
         std::none_of(name.begin(), name.end(), [](char c) { return static_cast<unsigned char>(c) < 0x20; });
}

// The start of an Xbox 360 package, or empty if the file is none.
std::vector<uint8_t> PackageHeader(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  std::vector<uint8_t> header(kPackageHeader);
  if (!in.read(reinterpret_cast<char*>(header.data()), std::streamsize(header.size()))) return {};
  for (const char* magic : {"LIVE", "PIRS", "CON "}) {
    if (std::memcmp(header.data(), magic, 4) == 0) return header;
  }
  return {};
}

bool IsDiscPackage(const std::vector<uint8_t>& header) { return !header.empty() && BigU32(&header[0x3A9]) == 1; }

fs::path PartsFolder(const fs::path& package) {
  fs::path folder = package;
  folder += ".data";
  return folder;
}

// The parts in their order (Data0000, Data0001, ...): the files in the folder by name.
std::vector<fs::path> PartFiles(const fs::path& folder) {
  std::vector<fs::path> files;
  std::error_code ec;
  for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
    std::error_code type_ec;
    const std::u8string u8 = it->path().filename().u8string();
    if (Lower(std::string(u8.begin(), u8.end())).starts_with("data") && it->is_regular_file(type_ec)) {
      files.push_back(it->path());
    }
  }
  std::sort(files.begin(), files.end());
  return files;
}

}  // namespace

std::unique_ptr<XisoImage> XisoImage::Open(const fs::path& path) {
  auto image = std::unique_ptr<XisoImage>(new XisoImage());
  image->file_.open(path, std::ios::binary);
  if (!image->file_) return nullptr;
  if (image->OpenPackage(path)) return image->ReadPackedDisc() ? std::move(image) : nullptr;
  for (const uint64_t partition : kPartitions) {
    uint8_t volume[kSector];
    if (!image->ReadAt(partition + 32 * kSector, volume, sizeof(volume))) continue;
    if (std::memcmp(volume, kMagic, sizeof(kMagic) - 1) != 0) continue;
    image->partition_ = partition;
    if (!image->ReadDirectory(U32(volume + 0x14), U32(volume + 0x18), "", 0)) return nullptr;
    return image->entries_.empty() ? nullptr : std::move(image);
  }
  return nullptr;
}

// The volume descriptor lies at a fixed place at the front of the first part: behind its two checksum tables, or 32
// sectors further. It needn't fit the header's word on where the data begins: a console that leaves out the disc's empty
// start puts the descriptor in front of the gap (Trap Team #39: all 47 parts there, "isn't complete"; the same rule as the
// SDK's stfs_container_device.cpp). Where the header's word leads to no game, the data follows the descriptor directly.
bool XisoImage::ReadPackedDisc() {
  const uint64_t header_first = first_sector_;
  for (const uint64_t place : {uint64_t(0), uint64_t(32)}) {
    uint8_t volume[kSector];
    std::ifstream& part = parts_.front();
    part.clear();
    part.seekg(std::streamoff(2 * kTable + place * kSector));
    if (!part.read(reinterpret_cast<char*>(volume), sizeof(volume))) continue;
    if (std::memcmp(volume, kMagic, sizeof(kMagic) - 1) != 0) continue;
    for (const uint64_t first : {header_first, 32 - place}) {
      first_sector_ = first;
      entries_.clear();
      if (ReadDirectory(U32(volume + 0x14), U32(volume + 0x18), "", 0) && Find("default.xex")) return true;
    }
  }
  return false;
}

bool XisoImage::OpenPackage(const fs::path& path) {
  const std::vector<uint8_t> header = PackageHeader(path);
  if (!IsDiscPackage(header)) return false;
  const std::vector<fs::path> files = PartFiles(PartsFolder(path));
  if (files.empty() || files.size() > kMaxParts || files.size() < BigU32(&header[0x39D])) return false;
  for (const fs::path& file : files) {
    parts_.emplace_back(file, std::ios::binary);
    if (!parts_.back()) {
      parts_.clear();
      return false;
    }
  }
  const uint8_t* descriptor = &header[0x379];
  const uint32_t first_block = descriptor[0x1C] | descriptor[0x1D] << 8 | descriptor[0x1E] << 16;
  const bool later = (descriptor[0x18] & 0x40) != 0;
  first_sector_ = uint64_t(first_block) * 2;
  if (later) first_sector_ = first_sector_ >= 2 ? first_sector_ - 2 : 0;
  return true;
}

bool XisoImage::ReadPackedAt(uint64_t offset, void* out, size_t size) {
  char* to = static_cast<char*>(out);
  while (size) {
    const uint64_t sector = offset / kSector, within = offset % kSector;
    if (sector < first_sector_) return false;
    const uint64_t part = (sector - first_sector_) / kPartSectors, in_part = (sector - first_sector_) % kPartSectors;
    if (part >= parts_.size()) return false;
    const uint64_t group = in_part / kGroupSectors;
    // As much as lies in one piece: up to the next checksum table.
    const uint64_t piece = (kGroupSectors - in_part % kGroupSectors) * kSector - within;
    const size_t n = size_t(std::min<uint64_t>(size, piece));
    std::ifstream& file = parts_[size_t(part)];
    file.clear();
    file.seekg(std::streamoff(kTable + (group + 1) * kTable + in_part * kSector + within));
    file.read(to, std::streamsize(n));
    if (size_t(file.gcount()) != n) return false;
    to += n;
    offset += n;
    size -= n;
  }
  return true;
}

bool XisoImage::ReadAt(uint64_t offset, void* out, size_t size) {
  if (!parts_.empty()) return ReadPackedAt(offset, out, size);
  file_.clear();
  file_.seekg(std::streamoff(offset));
  file_.read(static_cast<char*>(out), std::streamsize(size));
  return size_t(file_.gcount()) == size;
}

bool XisoImage::ReadDirectory(uint32_t sector, uint32_t size, const std::string& prefix, int depth) {
  if (depth > 32 || size == 0 || size > (64u << 20)) return depth == 0 ? false : true;
  std::vector<uint8_t> table(size);
  if (!ReadAt(partition_ + uint64_t(sector) * kSector, table.data(), size)) return false;
  std::vector<uint8_t> seen(size / 4 + 1);
  std::vector<uint32_t> stack = {0};
  while (!stack.empty()) {
    const uint32_t at = stack.back() * 4;
    stack.pop_back();
    if (at + 14 > size || seen[at / 4]) continue;
    seen[at / 4] = 1;
    const uint8_t* e = table.data() + at;
    const uint16_t left = U16(e), right = U16(e + 2);
    if (left == 0xFFFF) continue;  // padding
    const uint32_t start = U32(e + 4), length = U32(e + 8);
    const uint8_t attributes = e[12], name_length = e[13];
    if (at + 14 + name_length > size) continue;
    const std::string name(reinterpret_cast<const char*>(e + 14), name_length);
    if (left) stack.push_back(left);
    if (right) stack.push_back(right);
    if (!SafeName(name)) continue;
    Entry entry;
    entry.path = prefix + name;
    entry.offset = partition_ + uint64_t(start) * kSector;
    entry.size = length;
    entry.directory = (attributes & 0x10) != 0;
    entries_.push_back(entry);
    if (entry.directory && !ReadDirectory(start, length, entry.path + "/", depth + 1)) return false;
  }
  return true;
}

bool XisoImage::InFolder(const std::string& path, const std::string& folder) {
  if (folder.empty()) return false;
  const std::string p = Lower(path), f = Lower(folder);
  return p == f || (p.size() > f.size() && p.compare(0, f.size(), f) == 0 && p[f.size()] == '/');
}

uint64_t XisoImage::total_size(const std::string& skip_folder) const {
  uint64_t total = 0;
  for (const Entry& e : entries_) total += e.directory || InFolder(e.path, skip_folder) ? 0 : e.size;
  return total;
}

const XisoImage::Entry* XisoImage::Find(const std::string& path) const {
  const std::string want = Lower(path);
  for (const Entry& e : entries_) {
    if (Lower(e.path) == want) return &e;
  }
  return nullptr;
}

bool XisoImage::Read(const Entry& entry, std::vector<uint8_t>& out) {
  if (entry.directory || entry.size > (512ull << 20)) return false;
  out.resize(size_t(entry.size));
  return ReadAt(entry.offset, out.data(), out.size());
}

bool XisoImage::ReadPart(const Entry& entry, uint64_t at, void* out, size_t size) {
  if (entry.directory || at > entry.size || size > entry.size - at) return false;
  return ReadAt(entry.offset + at, out, size);
}

bool IsPackedGame(const fs::path& path) {
  std::error_code ec;
  return fs::is_directory(PartsFolder(path), ec) && IsDiscPackage(PackageHeader(path));
}

std::string PackedGameTitle(const fs::path& path) {
  const std::vector<uint8_t> header = PackageHeader(path);
  std::string title;
  for (size_t at = 0x411; !header.empty() && at + 1 < header.size(); at += 2) {
    const uint32_t c = uint32_t(header[at] << 8 | header[at + 1]);
    if (!c) break;
    if (c < 0x20 || (c >= 0xD800 && c < 0xE000)) continue;
    if (c < 0x80) {
      title += char(c);
    } else if (c < 0x800) {
      title += char(0xC0 | c >> 6);
      title += char(0x80 | (c & 0x3F));
    } else {
      title += char(0xE0 | c >> 12);
      title += char(0x80 | (c >> 6 & 0x3F));
      title += char(0x80 | (c & 0x3F));
    }
  }
  return title;
}

namespace {

// An ordinary disc's image (ISO 9660: "CD001" in sector 16) by what its top folder holds: an Xbox 360 disc's video part
// has VIDEO_TS there, as a DVD film does.
NotADisc OrdinaryDisc(std::ifstream& in) {
  uint8_t volume[190] = {};
  in.clear();
  in.seekg(16 * kSector);
  if (!in.read(reinterpret_cast<char*>(volume), sizeof(volume)) || volume[0] != 1 ||
      std::memcmp(volume + 1, "CD001", 5) != 0) {
    return NotADisc::kOther;
  }
  if (std::memcmp(volume + 40, "PS3VOLUME", 9) == 0) return NotADisc::kPs3;
  const uint8_t* root = volume + 156;
  std::vector<uint8_t> folder(std::min<uint32_t>(U32(root + 10), 64 * 1024));
  in.seekg(std::streamoff(uint64_t(U32(root + 2)) * kSector));
  in.read(reinterpret_cast<char*>(folder.data()), std::streamsize(folder.size()));
  folder.resize(size_t(std::max<std::streamsize>(in.gcount(), 0)));
  for (size_t at = 0; at + 34 <= folder.size();) {
    const size_t length = folder[at], name = folder[at + 32];
    if (!length) {  // the rest of this sector is empty
      at = (at / kSector + 1) * kSector;
      continue;
    }
    if (at + 33 + name <= folder.size() &&
        std::string_view(reinterpret_cast<const char*>(&folder[at + 33]), name) == "VIDEO_TS") {
      return NotADisc::kVideoPart;
    }
    at += length;
  }
  return NotADisc::kOther;
}

}  // namespace

NotADisc WhyNotADisc(const fs::path& path) {
  std::error_code ec;
  if (fs::is_directory(path, ec)) {
    if (fs::is_directory(path / "PS3_GAME", ec)) return NotADisc::kPs3;
    // The PC's own drive with the disc in it, or its files copied into a folder.
    return IsVideoPart(path) ? NotADisc::kVideoPart : NotADisc::kOther;
  }
  const std::vector<uint8_t> header = PackageHeader(path);
  if (!header.empty()) {
    if (!IsDiscPackage(header)) return NotADisc::kPackedOther;
    const size_t files = PartFiles(PartsFolder(path)).size();
    return files && files >= BigU32(&header[0x39D]) ? NotADisc::kPackedUnread : NotADisc::kPackedParts;
  }
  std::ifstream in(path, std::ios::binary);
  return in ? OrdinaryDisc(in) : NotADisc::kOther;
}

std::string NotADiscText(NotADisc why, bool german) {
  switch (why) {
    case NotADisc::kVideoPart:
      return german ? "Da ist kein Xbox-360-Spiel drin. Ein normales PC-Laufwerk liest von einer Xbox-360-Disc nur den "
                      "kleinen Videoteil. Installiere das Spiel auf der Xbox 360 auf einen USB-Stick und kopiere es von dort."
                    : T("There is no Xbox 360 game in it. A normal PC drive only reads the small video part of an Xbox 360 "
                      "disc. Install the game to a USB drive on the Xbox 360 and copy it from there.");
    case NotADisc::kPs3:
      return german ? "Das ist eine PS3-Disc. Die Spiele brauchen ihre Xbox-360-Disc; eine PS3-Disc hilft nur Imaginators, "
                      "f\xC3\xBCr seine Sprachen (Karte von Imaginators: Y > Sprache und Figuren)."
                    : T("That's a PS3 disc. The games need their Xbox 360 disc; a PS3 disc only helps Imaginators, for its "
                      "languages (Imaginators' card: Y > Language and figures).");
    case NotADisc::kPackedParts:
      return german ? "Das installierte Spiel ist nicht vollst\xC3\xA4ndig: Der Ordner mit demselben Namen und .data am "
                      "Ende muss mit allen Dateien daneben liegen."
                    : T("The installed game isn't complete: the folder with the same name and .data at its end has to be "
                      "next to it, with all its files.");
    case NotADisc::kPackedUnread:
      return german ? "Von dem installierten Spiel sind alle Dateien da, aber Core of Light findet das Spiel darin nicht. "
                      "Schick mir bitte einen Problembericht."
                    : T("All files of the installed game are there, but Core of Light can't find the game in them. Please "
                      "send me a problem report.");
    case NotADisc::kPackedOther:
      return german ? "Das ist ein Xbox-360-Paket, aber kein Spiel von einer Disc (ein Update oder ein Zusatz)."
                    : T("That's an Xbox 360 package, but not a game from a disc (it's an update or an add-on).");
    case NotADisc::kOther:
      break;
  }
  return german ? "Das ist keine Xbox-360-Disc (ISO, entpackter Ordner oder installiertes Spiel)."
                : T("That isn't an Xbox 360 disc (ISO, unpacked folder or installed game).");
}

bool MakeDirs(const fs::path& dir) {
#ifdef _WIN32
  const std::wstring path = dir.wstring();
  // Each prefix that ends before a separator, then the whole path; the drive ("Z:") and a UNC
  // server part are left alone (they exist or nothing can be made).
  for (size_t i = 1; i <= path.size(); ++i) {
    if (i < path.size() && path[i] != L'\\' && path[i] != L'/') continue;
    const std::wstring part = path.substr(0, i);
    if (part.size() <= 3 && part.size() >= 2 && part[1] == L':') continue;
    if (part.starts_with(L"\\\\") && std::count(part.begin(), part.end(), L'\\') <= 3) continue;
    if (GetFileAttributesW(part.c_str()) != INVALID_FILE_ATTRIBUTES) continue;  // there: as it is
    CreateDirectoryW(part.c_str(), nullptr);
  }
  const DWORD attributes = GetFileAttributesW(path.c_str());
  return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY);
#else
  std::error_code ec;
  fs::create_directories(dir, ec);
  return fs::is_directory(dir, ec);
#endif
}

// The system's last error as a code, for ReasonText.
static std::error_code LastErrorCode() {
#ifdef _WIN32
  return {int(GetLastError()), std::system_category()};
#else
  return {errno, std::generic_category()};
#endif
}

std::string LastErrorText() {
#ifdef _WIN32
  const DWORD code = GetLastError();
  char text[256] = "";
  FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, code,
                 MAKELANGID(LANG_ENGLISH, SUBLANG_DEFAULT), text, sizeof(text), nullptr);
  std::string out = text;
  while (!out.empty() && (out.back() == '\n' || out.back() == '\r' || out.back() == ' ')) out.pop_back();
  return "Windows error " + std::to_string(code) + (out.empty() ? "" : ": " + out);
#else
  const int code = errno;
  const char* msg = std::strerror(code);
  return "errno " + std::to_string(code) + (msg && *msg ? std::string(": ") + msg : std::string());
#endif
}

bool XisoImage::Extract(const fs::path& to, const std::function<bool(uint64_t, uint64_t)>& progress,
                        ErrorText& error, const std::string& skip_folder,
                        const std::function<void(const Entry&, const char*, size_t)>& seen) {
  const uint64_t total = total_size(skip_folder);
  uint64_t done = 0;
  std::error_code ec;
  if (!MakeDirs(to)) {
    const std::error_code code = LastErrorCode();
    const std::string folder = reinterpret_cast<const char*>(to.u8string().c_str());
    error = FileError("cannot make the folder " + folder + " (" + LastErrorText() + ")", folder, code);
    return false;
  }
  std::vector<char> buffer(size_t(4) << 20);
  // default.xex last: the launcher and the game take a folder with it as a complete disc, so one
  // left half done (the launcher closed, the disk full) never looks ready.
  std::vector<const Entry*> order;
  for (const Entry& e : entries_) {
    if (!InFolder(e.path, skip_folder)) order.push_back(&e);
  }
  std::stable_partition(order.begin(), order.end(), [](const Entry* e) { return Lower(e->path) != "default.xex"; });
#ifdef _WIN32
  // Windows' 260-character limit (MAX_PATH), checked before anything is written: a deep install
  // folder plus the disc's longest names (Spyro's Adventure's models/characters/minionsmonsters/...)
  // passes it, and the game couldn't open such a file either (seen with a folder of 150 characters,
  // which only said "cannot write" half way through).
  const size_t folder_length = fs::absolute(to, ec).wstring().size() + 1;
  for (const Entry* e : order) {
    if (folder_length + fs::path(std::u8string(reinterpret_cast<const char8_t*>(e->path.data()), e->path.size()))
                            .wstring()
                            .size() >= MAX_PATH) {
      error = {"path too long, over 260 characters: " + e->path,
               T("The game's folder is too deep for Windows: with the disc's files the path gets over 260 characters. "
                 "Install the game into a folder with a shorter path."),
               "Der Ordner des Spiels liegt zu tief f\xC3\xBCr Windows: Mit den Dateien der Disc wird der Pfad l\xC3\xA4nger als 260 "
               "Zeichen. Installiere das Spiel in einen Ordner mit k\xC3\xBCrzerem Pfad."};
      return false;
    }
  }
#endif
  for (const Entry* entry : order) {
    const Entry& e = *entry;
    const fs::path target = to / fs::path(std::u8string(reinterpret_cast<const char8_t*>(e.path.data()), e.path.size()));
    if (e.directory) {
      MakeDirs(target);
      continue;
    }
    if (!MakeDirs(target.parent_path())) {
      const std::error_code code = LastErrorCode();
      error = FileError("cannot make the folder for " + e.path + " (" + LastErrorText() + ")", e.path, code);
      return false;
    }
    std::ofstream out(target, std::ios::binary | std::ios::trunc);
    if (!out) {
      const std::error_code code = LastErrorCode();
      error = FileError("cannot write " + e.path + " (" + LastErrorText() + ")", e.path, code);
      return false;
    }
    uint64_t left = e.size, at = e.offset;
    while (left) {
      const size_t n = size_t(std::min<uint64_t>(left, buffer.size()));
      if (!ReadAt(at, buffer.data(), n)) {
        error = {"cannot read " + e.path + " from the image",
                 T("The disc file can't be read to its end (") + e.path + T("). It is damaged or not complete: copy it again."),
                 "Die Disc-Datei l\xC3\xA4sst sich nicht ganz lesen (" + e.path +
                     "). Sie ist besch\xC3\xA4" "digt oder nicht vollst\xC3\xA4ndig: Kopiere sie noch einmal."};
        return false;
      }
      out.write(buffer.data(), std::streamsize(n));
      if (!out) {
        error = UnfinishedFileError("cannot write " + e.path + " (disk full?)", e.path);
        return false;
      }
      if (seen) seen(e, buffer.data(), n);
      left -= n;
      at += n;
      done += n;
      if (progress && !progress(done, total)) {
        error = {"stopped", "Stopped.", "Abgebrochen."};
        return false;
      }
    }
  }
  if (progress) progress(total, total);
  return true;
}

std::string Sha256Hex(const void* data, size_t size) {
  std::string out;
  unsigned char digest[32] = {};
#ifdef _WIN32
  BCRYPT_ALG_HANDLE alg = nullptr;
  BCRYPT_HASH_HANDLE hash = nullptr;
  if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0) return {};
  if (BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0) == 0) {
    if (BCryptHashData(hash, static_cast<PUCHAR>(const_cast<void*>(data)), ULONG(size), 0) == 0 &&
        BCryptFinishHash(hash, digest, sizeof(digest), 0) == 0) {
      char hex[65];
      for (int i = 0; i < 32; ++i) std::snprintf(hex + 2 * i, 3, "%02x", digest[i]);
      out.assign(hex, 64);
    }
    BCryptDestroyHash(hash);
  }
  BCryptCloseAlgorithmProvider(alg, 0);
#else
  unsigned int digest_len = 0;
  if (EVP_Digest(data, size, digest, &digest_len, EVP_sha256(), nullptr) == 1 && digest_len == 32) {
    char hex[65];
    for (int i = 0; i < 32; ++i) std::snprintf(hex + 2 * i, 3, "%02x", digest[i]);
    out.assign(hex, 64);
  }
#endif
  return out;
}

namespace {

// The default.xex in `folder`, in any case, the game's or the video part's.
fs::path XexIn(const fs::path& folder) {
  std::error_code ec;
  // The plain name first (the usual case, no listing needed), then any other case of it. A link is
  // declined here as in the scan below: a disc root is a real file, not one pointing elsewhere.
  const fs::path plain = folder / "default.xex";
  if (!fs::is_symlink(plain, ec) && !ec && fs::is_regular_file(plain, ec)) return plain;
  ec.clear();
  for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
    std::error_code type_ec;
    if (it->is_symlink(type_ec) || !it->is_regular_file(type_ec)) continue;
    std::u8string name = it->path().filename().u8string();
    for (char8_t& c : name) {
      if (c >= u8'A' && c <= u8'Z') c = char8_t(c - u8'A' + u8'a');
    }
    if (name == u8"default.xex") return it->path();
  }
  return {};
}

}  // namespace

bool IsVideoPart(const fs::path& folder) {
  std::error_code ec;
  if (!fs::is_directory(folder / "VIDEO_TS", ec)) return false;
  // Both parts of a disc copied into one folder: the game is there.
  const fs::path xex = XexIn(folder);
  if (xex.empty()) return true;
  const uintmax_t size = fs::file_size(xex, ec);
  return ec || size < (1ull << 20);
}

fs::path FindDiscXex(const fs::path& folder) {
  std::error_code ec;
  if (!fs::is_directory(folder, ec) || IsVideoPart(folder)) return {};
  return XexIn(folder);
}

bool ReadDiscXex(const fs::path& disc, std::vector<uint8_t>& out, uint64_t* bytes) {
  std::error_code ec;
  if (fs::is_directory(disc, ec)) {
    // An unpacked disc: a folder with default.xex in it (the browser's "Diesen Ordner einlesen").
    const fs::path xex = FindDiscXex(disc);
    if (xex.empty()) return false;
    const uintmax_t size = fs::file_size(xex, ec);
    if (ec || size == 0 || size > (512ull << 20)) return false;
    std::ifstream in(xex, std::ios::binary);
    if (!in) return false;
    out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    if (out.empty()) return false;
    if (bytes) {
      // Every file but the system update's; a walk that hit an error (a folder gone, no permission)
      // leaves the total unknown (0) rather than a low guess.
      uint64_t total = 0;
      bool complete = true;
      for (fs::recursive_directory_iterator it(disc, ec), end; it != end; it.increment(ec)) {
        if (ec) {
          complete = false;
          break;
        }
        if (!it->is_regular_file(ec)) {
          if (ec) {
            complete = false;
            break;
          }
          continue;
        }
        const std::u8string relative = it->path().lexically_relative(disc).generic_u8string();
        if (XisoImage::InFolder(std::string(relative.begin(), relative.end()), "$SystemUpdate")) continue;
        total += it->file_size(ec);
        if (ec) {
          complete = false;
          break;
        }
      }
      *bytes = complete ? total : 0;
    }
    return true;
  }
  auto image = XisoImage::Open(disc);
  if (!image) return false;
  const XisoImage::Entry* entry = image->Find("default.xex");
  if (!entry || !image->Read(*entry, out)) return false;
  if (bytes) *bytes = image->total_size("$SystemUpdate");
  return true;
}

}  // namespace coreoflight
