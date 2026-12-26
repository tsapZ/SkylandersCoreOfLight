// wua_unpack.cpp (#166): .wua archives written here with ZArchive's own writer, made-up titles and files only.
#include "wua_unpack.h"

#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

#include "error_text.h"
#include "zarchive/zarchivewriter.h"

namespace fs = std::filesystem;

static int failures = 0;
#define CHECK(cond)                                                    \
  do {                                                                 \
    if (!(cond)) {                                                     \
      std::fprintf(stderr, "FAILED line %d: %s\n", __LINE__, #cond); \
      ++failures;                                                      \
    }                                                                  \
  } while (0)

static void Write(const fs::path& wua, const std::vector<std::pair<std::string, std::string>>& files) {
  std::ofstream out(wua, std::ios::binary | std::ios::trunc);
  ZArchiveWriter writer([](int32_t, void*) {},
                        [](const void* data, size_t length, void* ctx) {
                          static_cast<std::ofstream*>(ctx)->write(static_cast<const char*>(data), std::streamsize(length));
                        },
                        &out);
  for (const auto& [path, content] : files) {
    const size_t slash = path.rfind('/');
    if (slash != std::string::npos) writer.MakeDir(path.substr(0, slash).c_str(), true);
    writer.StartNewFile(path.c_str());
    writer.AppendData(content.data(), content.size());
  }
  writer.Finalize();
}

static std::string Read(const fs::path& p) {
  std::ifstream in(p, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

int main() {
  const fs::path dir = fs::temp_directory_path() /
                       ("coreoflight_wua_test_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  fs::create_directories(dir / "folder.wua");
  std::ofstream(dir / "Game.WUA") << "x";
  std::ofstream(dir / "game.wud") << "x";

  // A file with the extension in any case; a folder named so or another extension is not one.
  CHECK(coreoflight::IsWuaFile(dir / "Game.WUA"));
  CHECK(!coreoflight::IsWuaFile(dir / "folder.wua"));
  CHECK(!coreoflight::IsWuaFile(dir / "game.wud"));
  CHECK(!coreoflight::IsWuaFile(dir / "missing.wua"));
  // Disc images (SuperChargersRecomp #23): .wux and .wud in any case, files only; a .wua is none.
  std::ofstream(dir / "Disc.WUX") << "x";
  CHECK(coreoflight::IsWiiuDiscImage(dir / "Disc.WUX"));
  CHECK(coreoflight::IsWiiuDiscImage(dir / "game.wud"));
  CHECK(!coreoflight::IsWiiuDiscImage(dir / "Game.WUA"));
  CHECK(!coreoflight::IsWiiuDiscImage(dir / "missing.wux"));

  // A game without the markers first, the game with them, two updates of it, a DLC, the game's code.
  std::string big(300 * 1024, '\0');
  for (size_t i = 0; i < big.size(); ++i) big[i] = char(i * 7 + i / 4096);
  const fs::path full = dir / "full.wua";
  Write(full, {{"0005000010000000_v0/content/archives/Other.pak", "another game"},
               {"0005000010aabb00_v0/code/app.rpx", "code"},
               {"0005000010aabb00_v0/content/archives/Bowser.pak", "base bowser"},
               {"0005000010aabb00_v0/content/archives/APA4.pak", "apa4"},
               {"0005000010aabb00_v0/content/archives/Keep.pak", big},
               {"0005000010aabb00_v0/content/archives/sub/Inner.pak", "inner"},
               {"0005000e10aabb00_v16/content/archives/Bowser.pak", "update v16"},
               {"0005000E10AABB00_v32/content/archives/bowser.PAK", "update v32"},
               {"0005000c10aabb00_v0/content/archives/Dlc.pak", "dlc"}});
  std::atomic<float> progress{0.0f};
  std::atomic<uint64_t> bytes{0};
  coreoflight::ErrorText error;
  const fs::path out = dir / "out";
  CHECK(coreoflight::UnpackWuaArchives(full, out, {"Bowser.pak", "APA4.pak"}, &progress, &bytes, error));
  if (!error.log.empty()) std::fprintf(stderr, "error: %s\n", error.log.c_str());
  const fs::path archives = out / "content" / "archives";
  // The newest update's content under the game's spelling of the name (the update has it as bowser.PAK).
  CHECK(Read(archives / "Bowser.pak") == "update v32");
  CHECK(Read(archives / "Keep.pak") == big);
  CHECK(Read(archives / "sub" / "Inner.pak") == "inner");
  CHECK(Read(archives / "APA4.pak") == "apa4");
  CHECK(!fs::exists(archives / "Other.pak"));
  CHECK(!fs::exists(archives / "Dlc.pak"));
  CHECK(!fs::exists(out / "code"));
  CHECK(progress.load() == 1.0f);
  // Each file once: the game's Bowser.pak, which the update replaces, isn't written or counted.
  CHECK(bytes.load() == std::string("update v32").size() + std::string("apa4").size() + big.size() + 5);

  // Another marker picks the other game; one no game has stops before anything is written.
  const fs::path out2 = dir / "out2";
  error = {};
  CHECK(coreoflight::UnpackWuaArchives(full, out2, {"Other.pak"}, nullptr, nullptr, error));
  CHECK(Read(out2 / "content" / "archives" / "Other.pak") == "another game");
  error = {};
  CHECK(!coreoflight::UnpackWuaArchives(full, dir / "out3", {"Bowser.pak", "APL1.pak"}, nullptr, nullptr, error));
  CHECK(error.log.find("APL1.pak") != std::string::npos);
  CHECK(!fs::exists(dir / "out3"));

  // A game whose title folder has no title id (0000000000000000_v0, as a player's .wua of the US SuperChargers, #187).
  const fs::path zero_id = dir / "zero.wua";
  Write(zero_id, {{"0000000000000000_v0/content/archives/Bowser.pak", "us bowser"},
                  {"0000000000000000_v0/content/archives/DonkeyKong.pak", "us dk"}});
  error = {};
  CHECK(coreoflight::UnpackWuaArchives(zero_id, dir / "out9", {"Bowser.pak"}, nullptr, nullptr, error));
  CHECK(Read(dir / "out9" / "content" / "archives" / "Bowser.pak") == "us bowser");
  CHECK(Read(dir / "out9" / "content" / "archives" / "DonkeyKong.pak") == "us dk");

  // A damaged movie: left out when no converter needs it, still an error for one of the four copied and for a .pak.
  // The first file's compressed blocks start the archive, so its first bytes are the ones broken here.
  const std::vector<std::pair<std::string, bool>> damaged = {
      {"SG_Test.bk2", true}, {"SG_Bowser.bk2", false}, {"Test.pak", false}};
  for (const auto& [name, unpacks] : damaged) {
    const fs::path broken = dir / ("broken_" + name + ".wua");
    Write(broken, {{"0005000010aabb00_v0/content/archives/" + name, std::string(300 * 1024, 'm')},
                   {"0005000010aabb00_v0/content/archives/Bowser.pak", "bowser"},
                   {"0005000010aabb00_v0/content/archives/Good.bk2", "a good movie"}});
    {
      std::fstream file(broken, std::ios::binary | std::ios::in | std::ios::out);
      file.write("XXXXXXXX", 8);
    }
    const fs::path to = dir / ("out_broken_" + name);
    error = {};
    std::atomic<float> done{0.0f};
    CHECK(coreoflight::UnpackWuaArchives(broken, to, {"Bowser.pak"}, &done, nullptr, error) == unpacks);
    if (unpacks) {
      CHECK(error.log.empty() && error.de.empty());
      CHECK(done.load() == 1.0f);
      CHECK(!fs::exists(to / "content" / "archives" / name));
      CHECK(Read(to / "content" / "archives" / "Bowser.pak") == "bowser");
      CHECK(Read(to / "content" / "archives" / "Good.bk2") == "a good movie");
    } else {
      CHECK(error.log.find("damaged at " + name) != std::string::npos);
    }
  }

  // Only an update: no game.
  const fs::path update_only = dir / "update.wua";
  Write(update_only, {{"0005000e10aabb00_v32/content/archives/Bowser.pak", "update"}});
  error = {};
  CHECK(!coreoflight::UnpackWuaArchives(update_only, dir / "out4", {"Bowser.pak"}, nullptr, nullptr, error));
  CHECK(error.log.find("Bowser.pak") != std::string::npos);
  // The message says what the archive holds and where the marker is (#187).
  CHECK(error.log.find("0005000e10aabb00_v32 (update)") != std::string::npos);
  // The player reads what is missing, not how the archive looks inside.
  CHECK(error.en.find("(Bowser.pak is missing)") != std::string::npos);
  CHECK(error.de.find("(Bowser.pak fehlt)") != std::string::npos);
  CHECK(error.de.find("0005000e") == std::string::npos);
  CHECK(error.log.find("is at 0005000e10aabb00_v32/content/archives/Bowser.pak") != std::string::npos);
  // A game whose marker sits deeper than content/archives: named with its place, nothing unpacked.
  const fs::path deeper = dir / "deeper.wua";
  Write(deeper, {{"0005000010aabb00_v0/content/archives/en/BOWSER.PAK", "b"},
                 {"0005000c10aabb00_v0/content/archives/Dlc.pak", "dlc"}});
  error = {};
  CHECK(!coreoflight::UnpackWuaArchives(deeper, dir / "out7", {"Bowser.pak"}, nullptr, nullptr, error));
  CHECK(error.log.find("0005000010aabb00_v0 (game), 0005000c10aabb00_v0 (DLC)") != std::string::npos);
  CHECK(error.log.find("is at 0005000010aabb00_v0/content/archives/en/BOWSER.PAK") != std::string::npos);
  CHECK(!fs::exists(dir / "out7"));
  // None anywhere.
  error = {};
  CHECK(!coreoflight::UnpackWuaArchives(update_only, dir / "out8", {"Nothing.pak"}, nullptr, nullptr, error));
  CHECK(error.log.find("Nothing.pak is nowhere in it") != std::string::npos);

  // Folders nested deeper than any game's: a damaged archive, not a crash.
  std::string deep = "0005000010aabb00_v0/content/archives";
  for (int i = 0; i < 40; ++i) deep += "/d";
  const fs::path deep_wua = dir / "deep.wua";
  Write(deep_wua, {{"0005000010aabb00_v0/content/archives/Bowser.pak", "b"}, {deep + "/x.pak", "x"}});
  error = {};
  CHECK(!coreoflight::UnpackWuaArchives(deep_wua, dir / "out5", {"Bowser.pak"}, nullptr, nullptr, error));
  CHECK(error.log.find("too deep") != std::string::npos);

  // Not an archive at all.
  const fs::path text = dir / "text.wua";
  std::ofstream(text) << "not an archive, just some text that is long enough to have a footer's size or more......";
  error = {};
  CHECK(!coreoflight::UnpackWuaArchives(text, dir / "out6", {"Bowser.pak"}, nullptr, nullptr, error));
  CHECK(!error.log.empty() && error.In(true).starts_with("Die Datei "));

  std::error_code ec;
  fs::remove_all(dir, ec);
  std::printf("%s\n", failures ? "wua_unpack: FAILED" : "wua_unpack: ok");
  return failures ? 1 : 0;
}
