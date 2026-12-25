// title_update_import.cpp and stfs.cpp: packed Xbox 360 updates made here, block by block, with made-up files; never a
// real one. By hand on a real package: coreoflight_title_update_test <package> <rom folder> <game's exe> <title, hex>
// unpacks it into `update` beside that rom folder.
#include "title_update_import.h"

#include <array>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include "stfs.h"
#include "xiso.h"

namespace fs = std::filesystem;
using namespace coreoflight;
using R = TitleUpdateResult;

static int failures = 0;
#define CHECK(cond)                                                  \
  do {                                                               \
    if (!(cond)) {                                                   \
      std::fprintf(stderr, "FAILED line %d: %s\n", __LINE__, #cond); \
      ++failures;                                                    \
    }                                                                \
  } while (0)

// SHA-1 of the test's own, so a mistake in the program's isn't checked against itself.
static std::array<uint8_t, 20> Sha1(const std::string& data) {
  auto rol = [](uint32_t v, int n) { return v << n | v >> (32 - n); };
  uint32_t h[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
  std::string text = data;
  text += char(0x80);
  while (text.size() % 64 != 56) text += '\0';
  const uint64_t bits = uint64_t(data.size()) * 8;
  for (int i = 7; i >= 0; --i) text += char(bits >> (8 * i) & 0xFF);
  for (size_t at = 0; at < text.size(); at += 64) {
    uint32_t w[80];
    for (size_t i = 0; i < 16; ++i) {
      const auto* p = reinterpret_cast<const uint8_t*>(&text[at + 4 * i]);
      w[i] = uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
    }
    for (int i = 16; i < 80; ++i) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
    for (int i = 0; i < 80; ++i) {
      const uint32_t f = i < 20 ? (b & c) | (~b & d) : i < 40 ? b ^ c ^ d : i < 60 ? (b & c) | (b & d) | (c & d) : b ^ c ^ d;
      const uint32_t k = i < 20 ? 0x5A827999 : i < 40 ? 0x6ED9EBA1 : i < 60 ? 0x8F1BBCDC : 0xCA62C1D6;
      const uint32_t t = rol(a, 5) + f + e + k + w[i];
      e = d, d = c, c = rol(b, 30), b = a, a = t;
    }
    h[0] += a, h[1] += b, h[2] += c, h[3] += d, h[4] += e;
  }
  std::array<uint8_t, 20> out;
  for (size_t i = 0; i < 20; ++i) out[i] = uint8_t(h[i / 4] >> (24 - 8 * (i % 4)));
  return out;
}

struct Item {
  std::string name;
  int parent = -1;  // the item's number
  bool folder = false;
  std::string data;
  int64_t size = -1;  // another size than the data's
};

struct Package {
  uint32_t title = 0x4156091F, content = 0x000B0000;
  std::string magic = "LIVE";
  uint8_t separation = 1;
  std::vector<Item> items;
};

constexpr uint32_t kGap = 3;  // unused blocks between a file's two halves: its blocks don't follow each other

static void Put(std::string& s, size_t at, uint64_t v, int bytes, bool little = false) {
  for (int i = 0; i < bytes; ++i) s[at + size_t(i)] = char(v >> (8 * (little ? i : bytes - 1 - i)) & 0xFF);
}

// The package's bytes; `where`, when given, gets the place of every block in them.
static std::string Build(const Package& p, std::vector<size_t>* where = nullptr) {
  std::vector<std::string> blocks(1, std::string(kStfsBlock, '\0'));  // block 0: the file table
  std::vector<uint32_t> next(1, 0xFFFFFF);
  for (size_t i = 0; i < p.items.size(); ++i) {
    const Item& item = p.items[i];
    const size_t e = i * 0x40;
    std::memcpy(&blocks[0][e], item.name.data(), item.name.size());
    blocks[0][e + 0x28] = char(item.name.size() | (item.folder ? 0x80 : 0));
    const size_t count = (item.data.size() + kStfsBlock - 1) / kStfsBlock;
    Put(blocks[0], e + 0x2F, blocks.size(), 3, true);
    Put(blocks[0], e + 0x32, uint16_t(item.parent), 2);
    Put(blocks[0], e + 0x34, item.size >= 0 ? uint64_t(item.size) : item.data.size(), 4);
    for (size_t b = 0; b < count; ++b) {
      if (b == count / 2 && b) {
        next.back() = uint32_t(blocks.size() + kGap);
        for (uint32_t g = 0; g < kGap; ++g) blocks.push_back(std::string(kStfsBlock, 'g')), next.push_back(0xFFFFFF);
      }
      std::string block = item.data.substr(b * kStfsBlock, kStfsBlock);
      block.resize(kStfsBlock, '\0');
      blocks.push_back(block);
      next.push_back(uint32_t(blocks.size()));
    }
  }
  std::string out(0xB000, '\0');
  std::memcpy(out.data(), p.magic.data(), 4);
  Put(out, 0x340, 0xAD0E, 4);
  Put(out, 0x344, p.content, 4);
  Put(out, 0x360, p.title, 4);
  out[0x379] = 0x24;
  out[0x37B] = char(p.separation);
  Put(out, 0x37C, 1, 2, true);
  for (size_t b = 0; b < blocks.size(); ++b) {
    if (b % 170 == 0) {
      if (b == 170) out += std::string(kStfsBlock, '\0');  // the first table of the level above
      std::string table(kStfsBlock, '\0');
      for (size_t i = b; i < std::min(b + 170, blocks.size()); ++i) {
        const auto sha = Sha1(blocks[i]);
        std::memcpy(&table[i % 170 * 0x18], sha.data(), sha.size());
        Put(table, i % 170 * 0x18 + 0x15, next[i], 3);
      }
      out += table;
    }
    if (where) where->push_back(out.size());
    out += blocks[b];
  }
  return out;
}

static void Write(const fs::path& path, const std::string& data) {
  fs::create_directories(path.parent_path());
  std::ofstream(path, std::ios::binary | std::ios::trunc).write(data.data(), std::streamsize(data.size()));
}

static std::string Read(const fs::path& p) {
  std::ifstream in(p, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

static std::string Sha(const std::string& data) { return Sha256Hex(data.data(), data.size()); }

int main(int argc, char** argv) {
  if (argc == 5) {
    const TitleUpdateGame game{"The game", uint32_t(std::stoul(argv[4], nullptr, 16)), argv[2], argv[3]};
    const auto start = std::chrono::steady_clock::now();
    const R result = UnpackTitleUpdate(argv[1], game);
    std::printf("%s (%.1f s)\n", TitleUpdateText(result, game.name, false).c_str(),
                std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
    return result == R::kDone ? 0 : 1;
  }

  // Where the blocks lie, with one hash table per level and with two: fixed numbers, the first column from the Python
  // tool that unpacked the real packages (unpack_update.py), both from the formula at free60.org, worked out apart.
  const struct {
    uint64_t block, one, two;
  } places[] = {{0x0, 0xC000, 0xD000},           {0xA9, 0xB5000, 0xB6000},
                {0xAA, 0xB8000, 0xBB000},        {0x70E3, 0x7199000, 0x7244000},
                {0x70E4, 0x719D000, 0x724B000},  {0x4AF767, 0x4B6901000, 0x4BDA90000},
                {0x4AF768, 0x4B6905000, 0x4BDA97000}};
  for (const auto& p : places) {
    StfsHeader header;
    header.first_block = 0xB000;
    CHECK(header.OffsetOf(p.block) == p.one);
    header.tables = 2;
    CHECK(header.OffsetOf(p.block) == p.two);
  }

  const fs::path dir = fs::temp_directory_path() /
                       ("coreoflight_title_update_test_" +
                        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  const fs::path game_dir = dir / "Game", update = game_dir / "update", part = game_dir / "update.unpacking";
  const fs::path package = dir / "tu00000006_00000000";
  const std::string disc = "the disc's program", patch = std::string(9000, 'p') + "the patch";
  std::string big(200 * kStfsBlock + 77, '\0');  // over the first hash table's 170 blocks
  for (size_t i = 0; i < big.size(); ++i) big[i] = char(i * 7 + i / 4096);
  const Package good{.items = {{.name = "archives", .folder = true},
                               {.name = "update.pak", .parent = 0, .data = big},
                               {.name = "default.xexp", .data = patch},
                               {.name = "empty.bin", .parent = 0}}};

  // The game: its exe names two updates, the second for another disc, one of the names across a read of 1 MB.
  Write(game_dir / "rom" / "default.xex", disc);
  Write(game_dir / "game_update.exe", "x");
  const std::string own = "own_update=" + Sha("other patch");
  const std::string first = "update=game_update.exe@" + Sha(disc) + "@" + Sha(patch);
  const std::string second = "update=game_update.exe@" + Sha("another disc") + "@" + Sha("patch for another disc");
  const std::string gone = "update=gone_update.exe@" + Sha(disc) + "@" + Sha("patch without its program");
  std::string exe((1u << 20) - 40, '\0');
  exe += "code=1," + first + "," + second + "," + gone + "," + own + std::string("\0update=\0", 9) + std::string(5000, 'e');
  Write(game_dir / "game.exe", exe);
  const TitleUpdateGame game{"Game", 0x4156091F, game_dir / "rom", game_dir / "game.exe"};

  const auto known = KnownTitleUpdates(game.exe);
  CHECK(known.size() == 2);
  CHECK(known.size() == 2 && known[0].disc_sha256 == Sha(disc) && known[0].update_sha256 == Sha(patch));
  CHECK(KnownTitleUpdates(dir / "missing.exe").empty());
  CHECK(CheckTitleUpdateGame(game) == R::kDone);

  auto unpack = [&](const std::string& bytes, const TitleUpdateGame& to, const TitleUpdateHooks& hooks = {}) {
    Write(package, bytes);
    const R result = UnpackTitleUpdate(package, to, hooks);
    CHECK(!fs::exists(part));  // never anything half done
    CHECK(result == R::kDone || result == R::kAlreadyThere || result == R::kFolderThere || !fs::exists(update));
    return result;
  };
  auto with = [&](auto change) {
    Package p = good;
    change(p);
    return unpack(Build(p), game);
  };

  // The package itself.
  Write(package, Build(good));
  CHECK(PackedUpdateTitle(package) == 0x4156091F);
  CHECK(PackedUpdateTitle(game.exe) == 0);
  CHECK(PackedUpdateTitle(dir / "missing") == 0);
  CHECK(unpack("not a package", game) == R::kNotAPackage);
  CHECK(unpack(std::string(100000, 'x'), game) == R::kNotAPackage);
  CHECK(with([](Package& p) { p.content = 0x00000002; }) == R::kNotAPackage);  // an add-on
  CHECK(PackedUpdateTitle(package) == 0);
  CHECK(with([](Package& p) { p.title = 0x41560930; }) == R::kOtherGame);
  CHECK(with([](Package& p) { p.separation = 0; }) == R::kOtherLayout);

  // What the game and its disc take.
  CHECK(with([](Package& p) { p.items[2].data = "another patch"; }) == R::kOtherUpdate);
  CHECK(with([](Package& p) { p.items[2].data = "patch for another disc"; }) == R::kOtherUpdate);
  CHECK(with([](Package& p) { p.items[2].data = "patch without its program"; }) == R::kOtherUpdate);
  CHECK(with([](Package& p) { p.items[2].name = "other.bin"; }) == R::kOtherUpdate);
  CHECK(with([](Package& p) { p.items[2].parent = 0; }) == R::kOtherUpdate);  // not at the top
  Write(game_dir / "rom" / "default.xex", "a European disc");
  CHECK(CheckTitleUpdateGame(game) == R::kOtherDisc);
  CHECK(unpack(Build(good), game) == R::kOtherDisc);
  Write(game_dir / "rom" / "default.xex", disc);
  TitleUpdateGame old = game;
  old.exe = game_dir / "game_update.exe";
  CHECK(CheckTitleUpdateGame(old) == R::kNoProgram);
  CHECK(unpack(Build(good), old) == R::kNoProgram);

  // Damaged ones: a block, one behind the second hash table, a hash table, the end missing.
  std::vector<size_t> where;
  const std::string whole = Build(good, &where);
  CHECK(where.size() > 180);
  for (const size_t at : {where[0] + 0x3F, where[5] + 100, where[180] + 4095, where[0] - kStfsBlock + 5 * 0x18}) {
    std::string bad = whole;
    bad[at] = char(bad[at] ^ 1);
    CHECK(unpack(bad, game) == R::kDamaged);
  }
  CHECK(unpack(whole.substr(0, whole.size() - 10 * kStfsBlock), game) == R::kDamaged);
  CHECK(unpack(whole.substr(0, 0xB000), game) == R::kDamaged);
  // A size over what the package holds, a folder inside itself, a file as a folder.
  CHECK(with([](Package& p) { p.items[1].size = 0x7FFFFFFF; }) == R::kDamaged);
  CHECK(with([](Package& p) { p.items[0].parent = 0; }) == R::kDamaged);
  CHECK(with([](Package& p) { p.items[1].parent = 2; }) == R::kDamaged);
  CHECK(with([](Package& p) { p.items[1].parent = 900; }) == R::kDamaged);

  // A chain that comes back to a block it had: in a file, in the file table.
  for (const size_t block : {size_t(20), size_t(0)}) {
    Package p = good;
    std::string bad = Build(p);
    if (block == 0) Put(bad, 0x37C, 2, 2, true);
    Put(bad, where[0] - kStfsBlock + block * 0x18 + 0x15, block ? 10 : 0, 3);
    CHECK(unpack(bad, game) == R::kDamaged);
  }

  // Two names that are one file on the drive, a file named as a folder; the same name in two folders is fine.
  CHECK(with([](Package& p) { p.items.push_back({.name = "Default.XEXP", .data = "another patch"}); }) == R::kDamaged);
  CHECK(with([](Package& p) { p.items.push_back({.name = "default.xexp", .data = "another patch"}); }) == R::kDamaged);
  CHECK(with([](Package& p) { p.items.push_back({.name = "EMPTY.bin", .parent = 0}); }) == R::kDamaged);
  CHECK(with([](Package& p) {
          p.items.push_back({.name = "ARCHIVES", .folder = true});
          p.items.push_back({.name = "Update.pak", .parent = 4, .data = "x"});
        }) == R::kDamaged);
  CHECK(with([](Package& p) { p.items.push_back({.name = "Archives", .data = "x"}); }) == R::kDamaged);
  CHECK(with([](Package& p) {
          p.items.push_back({.name = "\xC4.bin", .data = "x"});
          p.items.push_back({.name = "\xE4.bin", .data = "x"});
        }) == R::kDamaged);

  // The patch is changed after it was checked: what lies in the folder counts.
  {
    Package p = good;
    std::swap(p.items[1], p.items[2]);  // the patch first
    TitleUpdateHooks change;
    change.progress = [&](uint64_t done, uint64_t total) {
      if (done == total) Write(part / "default.xexp", "another patch");
      return true;
    };
    CHECK(unpack(Build(p), game, change) == R::kCannotWrite);
  }

  // Names that lead somewhere else.
  for (const char* name : {"..", ".", "../out", "..\\out", "/out", "C:out", "out.", "out ", "NUL", "com1.txt", "a\nb", "COM\xB9",
                           "lpt\xB2.txt", "com\xB3.x"}) {
    CHECK(with([&](Package& p) { p.items[1].name = name; }) == R::kBadName);
    CHECK(with([&](Package& p) { p.items[0].name = name; }) == R::kBadName);
  }
  CHECK(!fs::exists(dir / "out") && !fs::exists(game_dir / "out"));

  // No room; stopped in the middle.
  TitleUpdateHooks full;
  full.free_bytes = [&](const fs::path&) { return std::optional<uint64_t>((256ull << 20) + big.size()); };
  CHECK(unpack(whole, game, full) == R::kNoRoom);
  TitleUpdateHooks stop;
  bool seen_part = false;
  stop.progress = [&](uint64_t done, uint64_t total) {
    seen_part = seen_part || fs::exists(part / "archives" / "update.pak");
    return done * 2 < total;
  };
  CHECK(unpack(whole, game, stop) == R::kStopped);
  CHECK(seen_part);

  // An `update` folder with something else in it stays as it is.
  Write(update / "mine.txt", "mine");
  CHECK(unpack(whole, game) == R::kFolderThere);
  CHECK(Read(update / "mine.txt") == "mine");
  CHECK(!TitleUpdateIn(game.rom));
  fs::remove_all(update);

  // Whole, over an empty folder and over what an earlier try left behind.
  fs::create_directories(update);
  Write(part / "archives" / "old.pak", "left over");
  uint64_t last = 0;
  TitleUpdateHooks count;
  count.progress = [&](uint64_t done, uint64_t total) {
    CHECK(done > last && done <= total);
    last = done;
    return true;
  };
  CHECK(unpack(whole, game, count) == R::kDone);
  CHECK(last == big.size() + patch.size());
  CHECK(Read(update / "default.xexp") == patch);
  CHECK(Read(update / "archives" / "update.pak") == big);
  CHECK(fs::exists(update / "archives" / "empty.bin") && fs::file_size(update / "archives" / "empty.bin") == 0);
  CHECK(!fs::exists(update / "archives" / "old.pak"));
  CHECK(TitleUpdateIn(game.rom));
  CHECK(unpack(whole, game) == R::kAlreadyThere);

  // What a launcher that ended in the middle left behind goes when the page opens; the update stays.
  ClearTitleUpdateRest(game.rom);
  Write(part / "archives" / "old.pak", "left over");
  ClearTitleUpdateRest(game.rom);
  CHECK(!fs::exists(part) && TitleUpdateIn(game.rom));

  // Taken out: kept beside it under another name, the second time too.
  CHECK(TakeTitleUpdateOut(game.rom) == "update-removed");
  CHECK(!TitleUpdateIn(game.rom));
  CHECK(Read(game_dir / "update-removed" / "default.xexp") == patch);
  CHECK(with([](Package& p) { p.items[2].name = "Default.XEXP"; }) == R::kDone);
  CHECK(Read(update / "default.xexp") == patch);
  CHECK(TakeTitleUpdateOut(game.rom) == "update-removed-2");
  CHECK(TakeTitleUpdateOut(game.rom).empty());  // none there

  // On its own thread, as the launcher runs it.
  auto wait = [](const TitleUpdateImport& import) {
    for (int i = 0; i < 1000 && import.running(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    CHECK(!import.running());
  };
  TitleUpdateImport import;
  CHECK(!import.running() && import.TakeSummary().empty() && !import.TakeChecked());
  import.StartCheck(game, false);
  wait(import);
  CHECK(import.TakeSummary().empty() && import.TakeChecked() && !import.TakeChecked());
  import.StartCheck(old, false);
  wait(import);
  CHECK(!import.TakeChecked());
  CHECK(import.TakeSummary() == TitleUpdateText(R::kNoProgram, "Game", false));
  Write(package, whole);
  import.Start(package, game, true);
  wait(import);
  CHECK(import.TakeSummary() == TitleUpdateText(R::kDone, "Game", true));
  CHECK(import.TakeSummary().empty());
  CHECK(TitleUpdateIn(game.rom));
  import.Stop();  // nothing runs: no wait
  // Stopped while it unpacks, as when the launcher closes.
  CHECK(TakeTitleUpdateOut(game.rom) == "update-removed-3");
  import.Start(package, game, false);
  import.Stop();
  CHECK(!import.running());
  CHECK(import.TakeSummary() == TitleUpdateText(R::kStopped, "Game", false));
  CHECK(!fs::exists(part) && !fs::exists(update));

  // The updates among a folder's files; one that is only online isn't opened.
  size_t online = 0;
  auto look = [&](const std::vector<fs::path>& files) {
    const auto scan = StartTitleUpdateScan(files);
    for (int i = 0; i < 1000 && !scan->done; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    CHECK(scan->done);
    online = scan->online.size();
    return scan->found;
  };
  const auto found = look({game.exe, dir / "missing", dir, package});
  CHECK(found.size() == 1 && found[0].first == package && found[0].second == 0x4156091F);
  CHECK(look({}).empty() && online == 0);
#ifdef _WIN32
  SetFileAttributesW(package.c_str(), FILE_ATTRIBUTE_OFFLINE);
  CHECK(look({package}).empty() && online == 1);
  SetFileAttributesW(package.c_str(), FILE_ATTRIBUTE_NORMAL);
#endif

  // The disc pictures' reader (nxe_art.cpp): a package in memory whose blocks follow each other, with one hash table per
  // level and with two.
  const std::string picture = std::string(kStfsBlock, 'a') + std::string(kStfsBlock, 'b') + "end";
  for (const uint32_t tables : {1u, 2u}) {
    std::string bytes(0x20000, '\0');
    std::memcpy(bytes.data(), "PIRS", 4);
    Put(bytes, 0x340, 0xAD0E, 4);
    bytes[0x37B] = char(tables == 1 ? 1 : 0);
    Put(bytes, 0x37C, 1, 2, true);
    const size_t table = 0xB000 + tables * kStfsBlock;  // block 0, behind the hash tables
    std::memcpy(&bytes[table + 0x40], "nxebg.jpg", 9);
    bytes[table + 0x40 + 0x28] = 9;
    Put(bytes, table + 0x40 + 0x2F, 2, 3, true);
    Put(bytes, table + 0x40 + 0x34, picture.size(), 4);
    std::memcpy(&bytes[table + 2 * kStfsBlock], picture.data(), picture.size());
    const std::vector<uint8_t> data(bytes.begin(), bytes.end());
    const auto read = ReadStfsFile(data, "nxebg.jpg");
    CHECK(read && std::string(read->begin(), read->end()) == picture);
    CHECK(!ReadStfsFile(data, "nxeslot.jpg"));
    const std::vector<uint8_t> cut(bytes.begin(), bytes.begin() + std::ptrdiff_t(table + 3 * kStfsBlock));
    CHECK(!ReadStfsFile(cut, "nxebg.jpg"));
    CHECK(!ReadStfsFile({}, "nxebg.jpg"));
  }

  // Every result has a sentence in both languages.
  for (int r = 0; r <= int(R::kStopped); ++r) {
    CHECK(!TitleUpdateText(R(r), "Game", false).empty() && !TitleUpdateText(R(r), "Game", true).empty());
  }

  std::error_code ec;
  fs::remove_all(dir, ec);
  if (failures) return 1;
  std::puts("title update: all checks passed");
  return 0;
}
