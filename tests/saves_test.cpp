// saves.cpp after a crash in the middle of saving (Core of Light #255): the game's SDK has moved the last whole save to
// save-backup/pending and puts it back at its next start. A version brought back before that start has to stay, the
// automatic copy must not take the half written save, and a save whose folder is gone still shows its copies. Every
// folder is made here; no real save is read.

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "games.h"
#include "platform.h"
#include "profiles.h"
#include "saves.h"

namespace fs = std::filesystem;
using namespace coreoflight;

static fs::path g_documents;

// What saves.cpp needs of games.cpp and profiles.cpp, which need the launcher's window.
namespace coreoflight {
fs::path SkylandersDir() { return g_documents; }
fs::path GameDataFolder(const Profile& p, const fs::path&) { return p.root / "Trap Team"; }
bool InUpdateFolder(const Profile&, const fs::path&) { return false; }
}  // namespace coreoflight

static int g_failures = 0;
#define CHECK(cond)                                                        \
  do {                                                                     \
    if (!(cond)) {                                                         \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++g_failures;                                                        \
    }                                                                      \
  } while (0)

static const char kTitle[] = "B13EBABEBABEBABE/41560911";
static const char kId[] = "B13EBABEBABEBABE_41560911_00000001_Save_Slot_1";

static void Write(const fs::path& file, const std::string& text) {
  fs::create_directories(file.parent_path());
  std::ofstream(file, std::ios::binary | std::ios::trunc) << text;
}

static std::string Read(const fs::path& file) {
  std::ifstream in(file, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

// A copy as the SDK writes it, in save-backup/<kind>.
static void SdkWrites(const fs::path& data, const char* kind, const std::string& text) {
  const fs::path copy = data / "save-backup" / kind / kId;
  Write(copy / "package" / "save.xsg", text);
  Write(copy / "header", text + " header");
  Write(copy / "manifest.txt",
        "B13EBABEBABEBABE/41560911/00000001/Save_Slot_1\nB13EBABEBABEBABE/41560911/Headers/00000001/Save_Slot_1.header\n");
}

int main() {
  std::error_code ec;
  const fs::path base = fs::temp_directory_path() / "coreoflight_saves_test";
  fs::remove_all(base, ec);

  Game game{};
  game.key = "trapteam";
  const fs::path exe = "game.exe";

  // Every case in a folder of its own.
  auto start = [&](const char* name) {
    g_documents = base / name;
    Profile p;
    p.root = g_documents;
    return p;
  };
  auto save_file = [&](const Profile& p) {
    return p.root / "Trap Team" / kTitle / "00000001" / "Save_Slot_1" / "save.xsg";
  };

  {  // A whole save: copied once, and the same save isn't copied again.
    const Profile p = start("whole");
    Write(save_file(p), "whole");
    CHECK(AutoBackup(p, game, exe) == 1);
    CHECK(AutoBackup(p, game, exe) == 0);
    const auto slots = ListSaves(p, exe);
    CHECK(slots.size() == 1 && slots[0].number == 1 && slots[0].written != 0);
  }

  {  // The game crashed writing the save.
    const Profile p = start("crashed");
    const fs::path data = p.root / "Trap Team";
    const fs::path pending = data / "save-backup" / "pending" / kId;
    Write(save_file(p), "ha");
    SdkWrites(data, "pending", "whole");
    SdkWrites(data, "previous", "older");
    CHECK(AutoBackup(p, game, exe) == 0);  // not the half written one
    const auto slots = ListSavesWithCopies(p, game, exe);
    CHECK(slots.size() == 1);
    if (slots.size() != 1) return 1;
    auto copies = ListCopies(p, game, exe, slots[0]);
    CHECK(copies.size() == 2);
    if (copies.size() != 2) return 1;
    CHECK(copies[0].folder == pending && copies[0].previous);

    // The older version brought back: the game's next start finds nothing to put over it, the whole one is kept.
    CHECK(RestoreSave(p, game, slots[0], copies[1]));
    CHECK(Read(save_file(p)) == "older");
    CHECK(Read(slots[0].header) == "older header");
    CHECK(!fs::exists(pending));
    copies = ListCopies(p, game, exe, slots[0]);
    CHECK(copies.size() == 2 && copies[1].before_restore);
    if (copies.size() == 2) CHECK(Read(copies[1].folder / "package" / "save.xsg") == "whole");
  }

  {  // The whole one itself brought back.
    const Profile p = start("pending");
    const fs::path data = p.root / "Trap Team";
    Write(save_file(p), "ha");
    SdkWrites(data, "pending", "whole");
    const auto slots = ListSavesWithCopies(p, game, exe);
    const auto copies = slots.empty() ? std::vector<SaveCopy>{} : ListCopies(p, game, exe, slots[0]);
    CHECK(copies.size() == 1);
    if (copies.size() != 1) return 1;
    CHECK(RestoreSave(p, game, slots[0], copies[0]));
    CHECK(Read(save_file(p)) == "whole");
    CHECK(ListCopies(p, game, exe, slots[0]).empty());
  }

  {  // Before an import: the whole one is back in its place, also where nothing but the SDK's copy is left.
    const Profile p = start("import");
    const fs::path data = p.root / "Trap Team";
    CHECK(PutBackUnfinishedSaves(p, exe));  // nothing to do
    SdkWrites(data, "pending", "whole");
    CHECK(PutBackUnfinishedSaves(p, exe));
    CHECK(Read(save_file(p)) == "whole");
    CHECK(Read(data / kTitle / "Headers" / "00000001" / "Save_Slot_1.header") == "whole header");
    CHECK(!fs::exists(data / "save-backup" / "pending" / kId));
  }

  {  // A step that fails leaves the game's copy whole for the next try: here the header's place is taken.
    const Profile p = start("blocked");
    const fs::path data = p.root / "Trap Team";
    const fs::path pending = data / "save-backup" / "pending" / kId;
    const fs::path header = data / kTitle / "Headers" / "00000001" / "Save_Slot_1.header";
    Write(save_file(p), "ha");
    Write(header / "in the way", "x");
    SdkWrites(data, "pending", "whole");
    CHECK(!PutBackUnfinishedSaves(p, exe));
    CHECK(Read(pending / "package" / "save.xsg") == "whole");
    CHECK(Read(pending / "header") == "whole header");
    CHECK(Read(save_file(p)) == "ha");
    fs::remove_all(header, ec);
    CHECK(PutBackUnfinishedSaves(p, exe));
    CHECK(Read(save_file(p)) == "whole");
    CHECK(Read(header) == "whole header");
    CHECK(!fs::exists(pending));
  }

  {  // Two title ids with a save of the same name: each is offered its own copies only.
    const Profile p = start("titles");
    const fs::path data = p.root / "Trap Team";
    const fs::path other = data / "B13EBABEBABEBABE" / "41560999" / "00000001" / "Save_Slot_1";
    Write(save_file(p), "first");
    Write(other / "save.xsg", "second");
    CHECK(AutoBackup(p, game, exe) == 2);
    fs::remove_all(other, ec);
    const auto slots = ListSavesWithCopies(p, game, exe);
    CHECK(slots.size() == 2);
    for (const auto& slot : slots) {
      const auto copies = ListCopies(p, game, exe, slot);
      CHECK(copies.size() == 1);
      if (copies.size() == 1) {
        CHECK(Read(copies[0].folder / "package" / "save.xsg") == (slot.folder == other ? "second" : "first"));
      }
    }
  }

  {  // The save's folder is gone, a copy of the launcher's is left.
    const Profile p = start("gone");
    Write(save_file(p), "whole");
    CHECK(AutoBackup(p, game, exe) == 1);
    fs::remove_all(p.root / "Trap Team", ec);
    CHECK(ListSaves(p, exe).empty());
    const auto slots = ListSavesWithCopies(p, game, exe);
    CHECK(slots.size() == 1);
    if (slots.size() != 1) return 1;
    CHECK(slots[0].written == 0 && slots[0].number == 1);
    const auto copies = ListCopies(p, game, exe, slots[0]);
    CHECK(copies.size() == 1 && copies[0].automatic);
    if (copies.size() != 1) return 1;
    CHECK(RestoreSave(p, game, slots[0], copies[0]));
    CHECK(Read(save_file(p)) == "whole");
    CHECK(ListSaves(p, exe).size() == 1);
  }

  {  // A manifest that names something else than a save of this layout isn't followed.
    const Profile p = start("odd");
    const fs::path copy = p.root / "Trap Team" / "save-backup" / "previous" / "odd";
    Write(copy / "package" / "save.xsg", "x");
    for (const char* line : {"B13EBABEBABEBABE/41560911/00000001/..", "B13EBABEBABEBABE/../00000001/Save_Slot_1",
                             "C:/41560911/00000001/Save_Slot_1", "Save_Slot_1", ""}) {
      Write(copy / "manifest.txt", std::string(line) + "\n");
      CHECK(ListSavesWithCopies(p, game, exe).empty());
    }
  }

  fs::remove_all(base, ec);
  if (g_failures == 0) std::printf("saves: all tests passed\n");
  return g_failures == 0 ? 0 : 1;
}
