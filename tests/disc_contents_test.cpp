// disc_contents.cpp's tests (SuperChargers #28: a copy of the disc with two damaged archives): made-up lists, archives and
// files in a folder of the test's own, no game data. Disc folders given as arguments are read as well: every archive in
// them has to unpack, or a player's good copy of an edition without a list would be called damaged.

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

#include "archive_check.h"
#include "disc_contents.h"
#include "import_records.h"
#include "sha256.h"

namespace fs = std::filesystem;
using namespace coreoflight;

static int g_failures = 0;
#define CHECK(cond)                                                        \
  do {                                                                     \
    if (!(cond)) {                                                         \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++g_failures;                                                        \
    }                                                                      \
  } while (0)

// 3000 bytes of made-up words, packed as the games' archives have a block: its size (u16), for LZMA 5 property bytes, the
// stream.
static const char kLzma[] =
    "52035d0000010000391a4b32e44e86051d3eb1d3317774be3ab0e8f5e0b216d758d60ddc94f813555ca22d3d2a0defcb01db015b7717fa"
    "a57233a145209ba5e194134067ef47150258c5d09d0a0afadd325841af0fef569ec4c90855c5c837582d49faba93afff16154e05f6c271"
    "7ea10b6d3965acf82ef46bee5eff0f128276515752f5936de9ac4be3b8cec121dc51fce91a4a53f04d8249fea9368538f01cb52c335f60"
    "a19eaff538589b4789cd7d352c11e96a46d6783ed6221c9fde6aa7875bb0d2f84977e74fab8904b06f43a17cebd3b4f493266d7fbd62e8"
    "e7eb2e40e1d58cf13f34893a302552a0463d5f53bfcb60fa7c3f536c4a0cf51e192a4712bc1504cdf4d0c54b6b91a7d9330b7059b1bf05"
    "1bf8fe78c807ddd1f4f6ee49aa6266c035c3b20752ed29e8dc52a7730b8e74144314daf85141f3cb196dc6b9b0c3728c2c68895816a393"
    "7e915062e833028da45d420557f1a584b521e08dafe1fbb0c3094b5bc3d421612b698c4557a80c426642c51523308a350b5ee429bc4dce"
    "24af50ac68e677b4f4b194704f8fa2f85dbe06527f4df6f15829c6882cdadac263af788ab3f0d3508245914fe569e5cee186767291bda8"
    "ddfd9c16e3848377bbaf13be9e88df1b8a21a557ef1fbaf33fc87ae20adcd6270aed4ce253233ac2259297aa842c2f9d08426914c6cd34"
    "ca8ee7e6f9cac91f2cb50ef24dc5e1881bece043f97ea4e8a57bc0bed28add72b09388e9d12d71c3e4d3bcfa8904f93ae2dafe68a0c02e"
    "2d0d1dbb0595fa25a771d468c283adf25d41ebb97a3c96a7c6da87340e76f6e43b4b432ee93a663ca22da3e913a550e9e58ca233d4500b"
    "3e6cac9b64bb0838e95161eac3ed91ae9de199a856974b5357a9ae066022b083ce9dfb61d308a61b83238b1e4c15b1723f561de303d635"
    "af7d50f7e4d479526531e176b9e2e8d11716095fe6f410953a0af792a1abc41859ff45decbbd67a5503d3a75a4a92ec7e48bd31863232d"
    "fb4426f1365bde251db5f2f4e8816a788aeb1a8cbaca70ccec5dc8431794e01a2ff77ce3c6c26b663c44e64b58a1c44bb725430375c994"
    "f41b672b015771c7230d832a014b607aaf4d3c9f9e974d8a856a01e5323fcc7443ea6789ed0a01a61c0f6067bc778799eb17a09bc79e69"
    "d3cd850df8948eff2050085032337fbebaf55869be7ec973d3a95fff24026000";
static const char kDeflate[] =
    "4d035d565b92db300cbb8a8f60bda5e3a4ddcc7667b2d98e9bf6fcd51a00a9e4cb894df10182a08e8f7fd723eddb8fe3e3edfd5afbf6eb"
    "f2f9793d7adafe3cbeeed714b7e3db62fe7fbf3caeb19d8f5cb69fb7afbf6f61fbfd753c2eb7f91fc752a3a3ccf3619c070acecd38e7b9"
    "6ef1c676bbdc1fd7e3ce3823d1e5fc0193d1f8058f0a4fa5c3933b50a4cac4b3e766b1ce2f9149941d07947b904ba4aaf34d19e54c472c"
    "ad46856e955f82de64c015327d2b66afb2181dd1adfe02afade359a2905422331e2c827ad4f925a192ca0742c504c0f2a0d504084d0b02"
    "6497e7645929e1b67b1ff44d4004a6da0d8020002698a08b1a5c98f4ec970aed309985be706ea8d2e9f8cc3403a3b0ebecfc008be85929"
    "62396d7716ddc882000fdd1a74bece4aafc96116956991ac226557abb98665b15e76e34a15a29672cd3896acd373a4e091b9ce7e828f22"
    "a2850c646c436355ea30e745400dd597d8e3e21cc197d89d061c2cf57a56a4de687c3103152c366cac8480444237ec8584385249b68216"
    "72787b583ac9e0fd19851e3d61a260383731b759c04c7588c8387800b350246103a2144e7153ef1cf56cf18459d3e830c7f0a420917fe7"
    "18622e507313bea59896fab0cb013a9a9d535039b6baa8214265ac7324a1c011aa5bd53449c135ffa52cea74861fae1fae4a4a0cf1bae3"
    "89680c3365980433787d72c44e2d0543d6c74444ca3c24de4cd0ce045a3221d1f850dd55bef6832ce64c339c666037da92358ce5e3037e"
    "0fd512096591c23ae11984740eec5fa6d636ba760553630571d78f26f9186a69b0bda237b53aa6cbf634a14c5d7ae03a70daedafcade74"
    "2496e75273d468a3dfc6f9640bd5dfd55570c40709a4a943a2d20d12a1a7c527f4c2861463545e0d48ae6c27635d77f258b481cd277f54"
    "b8f776591ad9e8774e6b7a0529a8252dfa5a6071eabbf6c41061d971cb2465176d406aaaaaa13629b62f892c6f548e386c1c707b2292b6"
    "ccb89398449594fb02f7d132351a8bba43f29a65489a572f1771936b0612c4e5aa6b945c54979b1f69509c72dc9c02cf089e8d46ea2f67"
    "56b71fcd70c38436de22b2c991ee7f8335b9b875ede0103c47ec08eab0ef3b97d7245b62639c9056c6f23249bbed4029256f4eb6a4b43d"
    "a2cb9de2799b84ac3aae5b86cd92ca5aeedadf09fd07";
constexpr uint32_t kTextSize = 3000;

using Bytes = std::vector<uint8_t>;

static Bytes FromHex(const char* hex) {
  Bytes out;
  for (; hex[0] && hex[1]; hex += 2) out.push_back(uint8_t(std::stoul(std::string(hex, 2), nullptr, 16)));
  return out;
}

struct Writer {
  Bytes data;
  bool big;
  void U32(uint32_t v) {
    for (int i = 0; i < 4; ++i) data.push_back(uint8_t(v >> (big ? 24 - 8 * i : 8 * i)));
  }
  void U64(uint64_t v) {
    U32(uint32_t(big ? v >> 32 : v));
    U32(uint32_t(big ? v : v >> 32));
  }
  void PadTo(size_t size) { data.resize(std::max(data.size(), size)); }
};

// An archive with an LZMA file, a deflate one and one kept as it is, one block each.
constexpr uint32_t kSector = 0x100;
constexpr size_t kFirstBlock = 0x100, kSecondBlock = 0x600, kPlain = 0xA00, kNames = 0xB00;
static Bytes Archive(uint32_t version, bool big) {
  Writer w{{}, big};
  w.U32(0x1A414749);
  w.U32(version);
  w.U32(0);  // size of the tables, not read
  w.U32(3);
  w.U32(kSector);
  w.U32(0);
  w.U32(0);
  if (version == 8) {
    w.U32(uint32_t(kNames));
    w.U32(0x40);
    w.U32(0);
    w.U32(0);
    w.U32(2);
    w.PadTo(0x34);
  } else {
    w.U32(0);
    w.U32(0);
    w.U32(2);
    w.U64(kNames);
    w.U32(0x40);  // the table's size has 32 bits, whatever the order of the bytes; another number follows
    w.U32(5);
  }
  for (int i = 0; i < 3; ++i) w.U32(uint32_t(i));  // name hashes
  const auto entry = [&](size_t at, uint32_t length, uint32_t block) {
    if (version == 8) {
      w.U32(uint32_t(at));
    } else {
      w.U64(7ull << 40 | at);  // an ordinal above the offset
    }
    w.U32(length);
    w.U32(block);
  };
  entry(kFirstBlock, kTextSize, 2u << 28 | 0);
  entry(kSecondBlock, kTextSize, 1u << 28 | 1);
  entry(kPlain, 0x80, 0xFFFFFFFF);
  w.data.push_back(0x80);  // both blocks packed, at the file's own first sector
  w.data.push_back(0x80);
  w.PadTo(kFirstBlock);
  const Bytes lzma = FromHex(kLzma), deflate = FromHex(kDeflate);
  w.data.insert(w.data.end(), lzma.begin(), lzma.end());
  w.PadTo(kSecondBlock);
  w.data.insert(w.data.end(), deflate.begin(), deflate.end());
  w.PadTo(kPlain);
  for (int i = 0; i < 0x80; ++i) w.data.push_back(uint8_t(i));
  w.PadTo(kNames + 0x40);
  return w.data;
}

static std::string Hash(const Bytes& data) {
  Sha256 sha;
  sha.Add(data.data(), data.size());
  return sha.Hex().substr(0, kHashDigits);
}

static void Write(const fs::path& path, const Bytes& data) {
  fs::create_directories(path.parent_path());
  std::ofstream(path, std::ios::binary | std::ios::trunc)
      .write(reinterpret_cast<const char*>(data.data()), std::streamsize(data.size()));
}

static void TestSha() {
  Sha256 sha;
  sha.Add("a", 1);
  sha.Add("bc", 2);
  CHECK(sha.Hex() == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
  Sha256 none;
  CHECK(none.Hex() == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
}

static void TestArchive() {
  for (const auto& [version, big] : {std::pair{8u, false}, {10u, true}, {11u, true}, {11u, false}}) {
    const Bytes good = Archive(version, big);
    const ArchiveCheck check = CheckArchive(good.data(), good.size(), 4);
    CHECK(check.archive && check.whole);
    CHECK(check.stored == 0x80 && check.packed > 1000);
    // A piece of a packed block gone: nearly always noticed.
    int noticed = 0, tried = 0;
    for (const size_t block : {kFirstBlock, kSecondBlock}) {
      for (size_t at = block + 8; at < block + 700; at += 23) {
        Bytes bad = good;
        for (size_t i = 0; i < 64; ++i) bad[at + i] = uint8_t(i * 89 + at);
        ++tried;
        noticed += !CheckArchive(bad.data(), bad.size(), 1).whole;
      }
    }
    CHECK(noticed * 100 >= tried * 90);
    Bytes cut(good.begin(), good.begin() + kSecondBlock + 20);
    CHECK(!CheckArchive(cut.data(), cut.size(), 1).whole);
    Bytes table = good;
    table[0x0C] = table[0x0D] = table[0x0E] = table[0x0F] = 0xFF;  // the number of files
    CHECK(!CheckArchive(table.data(), table.size(), 1).whole);
  }
  // An archive without files, as Swap Force has them: 80 bytes, its name table named at 0x800.
  Writer none{{}, true};
  for (uint32_t v : {0x1A414749u, 10u, 0u, 0u, 0x800u, 1u, 0u, 0u, 0u, 0u, 0u, 0x800u, 0u, 3u, 0xFFFFFFFFu, 0x800000u, 0u,
                     0u, 0u, 0u}) {
    none.U32(v);
  }
  CHECK(none.data.size() == 80);
  const ArchiveCheck empty = CheckArchive(none.data.data(), none.data.size(), 1);
  CHECK(empty.archive && empty.whole && !empty.packed && !empty.stored);
  const Bytes other(500, 'x');
  CHECK(!CheckArchive(other.data(), other.size(), 1).archive);
  CHECK(!CheckArchive(other.data(), 0, 1).archive);
}

static void TestRecords() {
  ImportRecord r;
  CHECK(ParseImportRecord(R"({"size": 4711, "entries": [[56, "000102030405060708090a0b0c0d0eFF"], [72, "zz"], )"
                          R"([88, "ffffffffffffffffffffffffffffffff"]]})", r));
  CHECK(r.size == 4711 && r.entries.size() == 2);
  if (r.entries.size() == 2) {
    CHECK(r.entries[0].first == 56 && r.entries[0].second[1] == 1 && r.entries[0].second[15] == 0xFF);
    CHECK(r.entries[1].first == 88);
  }
  ImportRecord empty;
  CHECK(ParseImportRecord(R"({"size": 5, "entries": []})", empty) && empty.entries.empty() && empty.size == 5);
  CHECK(!ParseImportRecord("nothing", empty));
}

static const std::string kXexA(64, 'a'), kXexB(64, 'b');

// Edition 0 has everything; edition 1 only shares the movie and has another gate.pak.
static std::string ListText(const Bytes& gate, const Bytes& movie, const Bytes& plain, const Bytes& other) {
  const auto line = [](const Bytes& data, const char* discs, const char* path) {
    return Hash(data) + " " + std::to_string(data.size()) + " " + discs + " " + path + "\n";
  };
  return "# a list\ndisc 0 " + kXexA.substr(0, kHashDigits) + " First edition (En,De)\r\ndisc 1 " +
         kXexB.substr(0, kHashDigits) + " Second\n" + line(gate, "1", "archives/Gate.pak") +
         line(other, "2", "archives/Gate.pak") + line(movie, "3", "archives/a movie.bk2") + line(plain, "1", "plain.txt");
}

static void TestContents(const fs::path& root) {
  const Bytes gate = Archive(11, true), movie(5000, 'm'), plain(300, 'p'), other(700, 'o');
  const DiscList list(ListText(gate, movie, plain, other));
  CHECK(list.DiscOf(kXexA) == 0 && list.DiscOf(kXexB) == 1 && list.DiscOf(std::string(64, 'c')) == -1);
  CHECK(list.DiscOf("") == -1);
  CHECK(list.name(0) == "First edition (En,De)");
  CHECK(list.FilesOf(0).size() == 3 && list.FilesOf(1).size() == 2 && list.FilesOf(-1).empty());
  CHECK(list.Look("ARCHIVES/gate.pak", Hash(gate), 0) == DiscList::Match::kThisDisc);
  CHECK(list.Look("archives/Gate.pak", Hash(gate), 1) == DiscList::Match::kOtherDisc);
  CHECK(list.Look("archives/Gate.pak", Hash(plain), 0) == DiscList::Match::kDiffers);
  CHECK(DiscList("no list at all\n\n").empty());

  const fs::path rom = root / "rom", archives = rom / "archives";
  const auto reset = [&] {
    fs::remove_all(rom);
    Write(archives / "Gate.pak", gate);
    Write(archives / "a movie.bk2", movie);
    Write(rom / "plain.txt", plain);
  };
  ContentsJob job;
  job.rom = rom;
  job.files = {{"archives/Gate.pak", ""}, {"archives/a movie.bk2", ""}, {"plain.txt", ""}, {"gone.txt", ""}};
  job.list = &list;
  job.disc = 0;
  ContentsJob unknown = job;
  unknown.disc = -1;

  reset();
  ContentsResult r = CheckContents(job, 2);
  CHECK(r.known && r.files == 3 && r.damaged.empty() && r.edition == "First edition (En,De)");
  CHECK(r.bytes == gate.size() + movie.size() + plain.size());
  CHECK(ContentsText(r, false).find("exactly as on the disc") != std::string::npos);
  r = CheckContents(unknown, 2);
  CHECK(!r.known && r.damaged.empty() && r.unknown == 0);  // all of them are on an edition of ours

  // The same size, other bytes.
  Bytes bad_gate = gate, bad_plain = plain;
  for (size_t i = 0; i < 200; ++i) bad_gate[kFirstBlock + 100 + i] = uint8_t(i * 37 + 11);
  bad_plain[7] ^= 1;
  Write(archives / "Gate.pak", bad_gate);
  Write(rom / "plain.txt", bad_plain);
  r = CheckContents(job, 2);
  CHECK(r.damaged == (std::vector<std::string>{"archives/Gate.pak", "plain.txt"}) && r.broken == 1 && !r.since_setup);
  CHECK(ContentsText(r, false).find("2 files of your disc copy are damaged: archives/Gate.pak, plain.txt.") == 0);
  CHECK(ContentsText(r, true).find("2 Dateien deiner Disc-Kopie sind besch\xC3\xA4" "digt: archives/Gate.pak, plain.txt.") == 0);
  CHECK(ContentsLine(r).find("2 DAMAGED: archives/Gate.pak, plain.txt (1 can't be read or unpacked)") != std::string::npos);
  // Another edition: only what is broken for certain.
  r = CheckContents(unknown, 2);
  CHECK(r.damaged == std::vector<std::string>{"archives/Gate.pak"} && r.unknown == 1);

  // Only a plain file, so a mod is a possible reason.
  Write(archives / "Gate.pak", gate);
  r = CheckContents(job, 1);
  CHECK(r.damaged.size() == 1 && r.broken == 0);
  CHECK(ContentsText(r, false).find("1 file of your disc copy is damaged") == 0);
  CHECK(ContentsText(r, false).find("mod") != std::string::npos);

  // What the import wrote down: right then, changed since; or damaged from the start.
  ContentsJob noted = job;
  noted.files[2].setup_hash = Hash(plain);
  r = CheckContents(noted, 1);
  CHECK(r.damaged.size() == 1 && r.since_setup);
  CHECK(ContentsText(r, false).find("has changed since the disc was added") != std::string::npos);
  noted.files[2].setup_hash = Hash(bad_plain);
  r = CheckContents(noted, 1);
  CHECK(r.damaged.size() == 1 && !r.since_setup);
  noted.disc = -1;
  CHECK(CheckContents(noted, 1).damaged.empty());  // as it was written, and nothing to compare it with
  noted.files[2].setup_hash = Hash(plain);
  r = CheckContents(noted, 1);
  CHECK(r.damaged.size() == 1 && r.since_setup);

  // An option of the launcher replaced it.
  ContentsJob replaced = job;
  replaced.replaced = [](const std::string& path, const fs::path&) { return path == "plain.txt"; };
  r = CheckContents(replaced, 1);
  CHECK(r.damaged.empty() && r.replaced == 1);

  // The language import: an entry changed and data behind the archive, its record; a movie replaced, the disc's kept.
  reset();
  const fs::path backup = archives / "german_text_backup";
  Bytes imported = gate;
  const size_t entry = 0x38 + 3 * 4 + 16 * 2;  // the plain file's
  std::string old;
  for (size_t i = 0; i < 16; ++i) {
    char hex[3];
    std::snprintf(hex, sizeof(hex), "%02x", gate[entry + i]);
    old += hex;
  }
  imported[entry + 6] = 0x0B;  // points at the end now
  imported[entry + 7] = 0x40;
  imported.insert(imported.end(), 0x80, 'd');
  Write(archives / "Gate.pak", imported);
  Write(archives / "a movie.bk2", Bytes(6000, 'n'));
  Write(backup / "movies" / "a movie.bk2", movie);
  const std::string record = "{\"size\": " + std::to_string(gate.size()) + ", \"entries\": [[" + std::to_string(entry) + ", \"" + old + "\"]]}";
  Write(backup / "Gate.pak.json", Bytes(record.begin(), record.end()));
  r = CheckContents(job, 2);
  CHECK(r.damaged.empty() && r.unknown == 0 && r.files == 3);
  // Damage under the import is still found, by what doesn't unpack.
  for (size_t i = 0; i < 200; ++i) imported[kFirstBlock + 100 + i] = uint8_t(i * 37 + 11);
  Write(archives / "Gate.pak", imported);
  r = CheckContents(job, 2);
  CHECK(r.damaged == std::vector<std::string>{"archives/Gate.pak"} && r.broken == 1);

  // Stopped.
  std::atomic<bool> stop{true};
  CHECK(CheckContents(job, 1, nullptr, &stop).stopped);

  // On its own thread.
  reset();
  Write(rom / "plain.txt", bad_plain);
  ContentsCheck check;
  CHECK(!check.running() && !check.TakeResult(r));
  check.Start(job);
  for (int i = 0; check.running() && i < 1000; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
  CHECK(check.progress() == 1.0f);
  CHECK(check.TakeResult(r) && r.damaged.size() == 1);
  CHECK(!check.TakeResult(r));
}

// A pressing with a default.xex we know but other files: not damage.
static void TestOtherPressing(const fs::path& root) {
  const fs::path rom = root / "pressing";
  std::string text = "disc 0 " + kXexA.substr(0, kHashDigits) + " First\n";
  ContentsJob job;
  job.rom = rom;
  job.disc = 0;
  for (int i = 0; i < 40; ++i) {
    const std::string name = "file" + std::to_string(i);
    text += Hash(Bytes(100, uint8_t(i))) + " 100 1 " + name + "\n";
    Write(rom / name, Bytes(100, uint8_t(i < 30 ? i + 100 : i)));
    job.files.push_back({name, ""});
  }
  const DiscList list(text);
  job.list = &list;
  ContentsResult r = CheckContents(job, 1);
  CHECK(!r.known && r.damaged.empty() && r.unknown == 30);
  // A few of them: damage.
  for (int i = 0; i < 27; ++i) Write(rom / ("file" + std::to_string(i)), Bytes(100, uint8_t(i)));
  r = CheckContents(job, 1);
  CHECK(r.known && r.damaged.size() == 3);
}

// Real disc folders: every archive has to be whole.
static void ReadFolder(const fs::path& folder) {
  const auto began = std::chrono::steady_clock::now();
  size_t archives = 0, broken = 0;
  uint64_t bytes = 0, packed = 0, stored = 0;
  for (const auto& e : fs::recursive_directory_iterator(folder)) {
    if (!e.is_regular_file() || e.file_size() > 512ull << 20) continue;
    std::ifstream in(e.path(), std::ios::binary);
    Bytes data(0x38);
    if (!in.read(reinterpret_cast<char*>(data.data()), 0x38) || !LooksLikeArchive(data.data(), data.size())) continue;
    data.resize(size_t(e.file_size()));
    in.seekg(0);
    in.read(reinterpret_cast<char*>(data.data()), std::streamsize(data.size()));
    const ArchiveCheck c = CheckArchive(data.data(), data.size(), std::thread::hardware_concurrency());
    ++archives;
    bytes += data.size();
    packed += c.packed;
    stored += c.stored;
    if (!c.whole) {
      ++broken;
      std::printf("doesn't unpack: %s\n", e.path().filename().string().c_str());
    }
  }
  const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
  std::printf("%zu archives, %.2f GB (%.0f %% packed, %.0f %% stored), %zu don't unpack, %.0f s\n", archives, double(bytes) / 1e9,
              bytes ? 100.0 * double(packed) / double(bytes) : 0, bytes ? 100.0 * double(stored) / double(bytes) : 0, broken, seconds);
  CHECK(broken == 0);
}

int main(int argc, char** argv) {
  TestSha();
  TestArchive();
  TestRecords();
  const fs::path root = fs::temp_directory_path() / "coreoflight_disc_contents_test";
  fs::remove_all(root);
  TestContents(root);
  TestOtherPressing(root);
  fs::remove_all(root);
  for (int i = 1; i < argc; ++i) ReadFolder(argv[i]);
  if (g_failures) return 1;
  std::printf("disc contents: ok\n");
  return 0;
}
