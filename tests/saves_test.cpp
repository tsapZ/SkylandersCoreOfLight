// saves.cpp after a crash in the middle of saving (Core of Light #255): the game's SDK has moved the last whole save to
// save-backup/pending and puts it back at its next start. A version brought back before that start has to stay, the
// automatic copy must not take the half written save, and a save whose folder is gone still shows its copies. And
// Imaginators' photos, save folders of their own beside the slot's: no saves in the list, copied and brought back with
// their slot, never deleted or mixed between slots. And SuperChargers' Boom 5000 parts, a file beside the saves: with its slot in
// every copy and back with it, whatever is in it. Every folder is made here; no real save or picture is read.

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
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

// Imaginators' slots and photos with made-up content, `minutes` ago. A photo has the game's 307,200 bytes.
static fs::path ImFolder(const Profile& p) { return p.root / "Trap Team" / "B13EBABEBABEBABE" / "41560930" / "00000001"; }

static void ImSave(const Profile& p, const std::string& name, const std::string& text, int minutes) {
  const fs::path file = ImFolder(p) / name / (name + ".xsg");
  Write(file, text);
  fs::last_write_time(file, fs::file_time_type::clock::now() - std::chrono::minutes(minutes));
  Write(ImFolder(p).parent_path() / "Headers" / "00000001" / (name + ".header"), name + " " + text.substr(0, 1));
}

static void Photo(const Profile& p, const std::string& name, char fill, int minutes) {
  ImSave(p, name, std::string(307200, fill), minutes);
}

// The photo's first byte ('-' when it isn't there or isn't whole); its header has to be of the same version.
static char PhotoIs(const Profile& p, const std::string& name) {
  const std::string text = Read(ImFolder(p) / name / (name + ".xsg"));
  if (text.size() != 307200) return '-';
  const std::string header = Read(ImFolder(p).parent_path() / "Headers" / "00000001" / (name + ".header"));
  return header == name + " " + text[0] ? text[0] : '?';
}

static std::string Listed(const std::string& slot, const std::vector<std::string>& numbers) {
  std::string text = "slot of " + slot;
  for (const std::string& n : numbers) text += std::string(1, '\0') + "save:\\" + slot + "_ALBM_" + n;
  return text;
}

static void PhotoCases(const Game& game, const fs::path& exe, const std::function<Profile(const char*)>& start) {
  std::error_code ec;
  const std::string first = "IMAGINATORS_0", second = "IMAGINATORS_1";

  {  // The names.
    CHECK(IsPhotoFolder("IMAGINATORS_0_ALBM_13"));
    CHECK(!IsPhotoFolder("IMAGINATORS_0") && !IsPhotoFolder("IMAGINATORS_OPTIONS") && !IsPhotoFolder("_ALBM_13"));
    CHECK(!IsPhotoFolder("IMAGINATORS_0_ALBM_") && !IsPhotoFolder("IMAGINATORS_0_ALBM_1x"));
    CHECK(SaveFolderNumber("IMAGINATORS_0_ALBM_13") == 0);
    CHECK(SaveFolderNumber("IMAGINATORS_0") == 1 && SaveFolderNumber("IMAGINATORS_1") == 2);
  }

  {  // Two slots with photos of the same numbers: two saves in the list, and each copy has its own slot's photos.
    const Profile p = start("photos");
    ImSave(p, first, Listed(first, {"00", "13"}), 60);
    ImSave(p, second, Listed(second, {"00"}), 60);
    Photo(p, first + "_ALBM_00", 'a', 70);
    Photo(p, first + "_ALBM_13", 'b', 61);
    Photo(p, second + "_ALBM_00", 'c', 61);
    CHECK(AutoBackup(p, game, exe) == 2);
    CHECK(AutoBackup(p, game, exe) == 0);
    auto slots = ListSavesWithCopies(p, game, exe);
    CHECK(slots.size() == 2 && ListSaves(p, exe).size() == 2);
    if (slots.size() != 2) return;
    CHECK(slots[0].number == 1 && slots[1].number == 2);
    CHECK(PhotosOf(slots[0]).size() == 2 && PhotosOf(slots[1]).size() == 1);

    // Photo 00 taken anew, 13 deleted, 14 new; the slot's older version brings 00 and 13 back and leaves 14 alone.
    ImSave(p, first, Listed(first, {"00", "14"}), 5);
    Photo(p, first + "_ALBM_00", 'd', 6);
    fs::remove_all(ImFolder(p) / (first + "_ALBM_13"), ec);
    Photo(p, first + "_ALBM_14", 'e', 6);
    auto copies = ListCopies(p, game, exe, slots[0]);
    CHECK(copies.size() == 1);
    if (copies.empty()) return;
    CHECK(RestoreSave(p, game, slots[0], copies[0]));
    CHECK(PhotoIs(p, first + "_ALBM_00") == 'a' && PhotoIs(p, first + "_ALBM_13") == 'b');
    CHECK(PhotoIs(p, first + "_ALBM_14") == 'e');
    CHECK(PhotoIs(p, second + "_ALBM_00") == 'c');
    CHECK(ListSaves(p, exe).size() == 2);

    // And back again: the copy made before has the photo that was replaced.
    copies = ListCopies(p, game, exe, slots[0]);
    CHECK(copies.size() == 2 && copies[0].before_restore);
    if (copies.size() != 2) return;
    CHECK(RestoreSave(p, game, slots[0], copies[0]));
    CHECK(PhotoIs(p, first + "_ALBM_00") == 'd' && PhotoIs(p, first + "_ALBM_14") == 'e');
    CHECK(PhotoIs(p, second + "_ALBM_00") == 'c');
  }

  {  // A copy without photos (the SDK's, or of a slot that had none then): the photos that are there stay.
    const Profile p = start("photos kept");
    ImSave(p, first, "no album yet", 60);
    CHECK(AutoBackup(p, game, exe) == 1);
    ImSave(p, first, Listed(first, {"00"}), 5);
    Photo(p, first + "_ALBM_00", 'a', 6);
    const auto slots = ListSaves(p, exe);
    const auto copies = slots.empty() ? std::vector<SaveCopy>{} : ListCopies(p, game, exe, slots[0]);
    CHECK(copies.size() == 1);
    if (copies.empty()) return;
    CHECK(RestoreSave(p, game, slots[0], copies[0]));
    CHECK(Read(ImFolder(p) / first / (first + ".xsg")) == "no album yet");
    CHECK(PhotoIs(p, first + "_ALBM_00") == 'a');
  }

  {  // The save is unchanged since its last copy, but a photo isn't in it (a copy of an older launcher): copied anew.
    const Profile p = start("photos new");
    ImSave(p, first, Listed(first, {"00"}), 60);
    CHECK(AutoBackup(p, game, exe) == 1);
    Photo(p, first + "_ALBM_00", 'a', 61);
    CHECK(AutoBackup(p, game, exe) == 1);
    CHECK(AutoBackup(p, game, exe) == 0);
  }

  {  // An older launcher copied each photo like a save. The slot's copy lists 00, 01 and 02, none is there any more:
     // 00 has a copy from then, 01 only one that is newer than the save (another picture), 02 none.
    const Profile p = start("photos old copies");
    ImSave(p, first, Listed(first, {"00", "01", "02"}), 60);
    CHECK(AutoBackup(p, game, exe) == 1);
    const auto slots = ListSaves(p, exe);
    if (slots.size() != 1) return;
    Photo(p, first + "_ALBM_00", 'a', 70);
    Photo(p, first + "_ALBM_01", 'b', 10);
    for (const char* number : {"00", "01"}) {
      SaveSlot photo;
      photo.name = first + "_ALBM_" + number;
      photo.folder = ImFolder(p) / photo.name;
      photo.header = ImFolder(p).parent_path() / "Headers" / "00000001" / (photo.name + ".header");
      CHECK(BackupSave(p, game, photo, "auto"));
      fs::remove_all(photo.folder, ec);
    }
    CHECK(ListSavesWithCopies(p, game, exe).size() == 1);  // the photos' copies are no saves that are gone
    const auto copies = ListCopies(p, game, exe, slots[0]);
    CHECK(copies.size() == 1);
    if (copies.empty()) return;
    CHECK(RestoreSave(p, game, slots[0], copies[0]));
    CHECK(PhotoIs(p, first + "_ALBM_00") == 'a');
    CHECK(PhotoIs(p, first + "_ALBM_01") == '-' && PhotoIs(p, first + "_ALBM_02") == '-');
  }

  {  // The game crashed writing a photo: the copy takes its last whole version, once.
    const Profile p = start("photo half");
    const fs::path data = p.root / "Trap Team";
    const std::string photo = first + "_ALBM_00";
    ImSave(p, first, Listed(first, {"00"}), 60);
    ImSave(p, photo, "ha", 1);
    const fs::path pending = data / "save-backup" / "pending" / ("B13EBABEBABEBABE_41560930_00000001_" + photo);
    Write(pending / "package" / (photo + ".xsg"), std::string(307200, 'w'));
    fs::last_write_time(pending / "package" / (photo + ".xsg"),
                        fs::file_time_type::clock::now() - std::chrono::minutes(70));
    Write(pending / "header", photo + " w");
    Write(pending / "manifest.txt", "B13EBABEBABEBABE/41560930/00000001/" + photo + "\n");
    CHECK(AutoBackup(p, game, exe) == 1);
    CHECK(AutoBackup(p, game, exe) == 0);
    const auto slots = ListSavesWithCopies(p, game, exe);
    CHECK(slots.size() == 1);
    if (slots.size() != 1) return;
    const auto copies = ListCopies(p, game, exe, slots[0]);
    if (copies.empty()) return;
    CHECK(RestoreSave(p, game, slots[0], copies[0]));
    CHECK(PhotoIs(p, photo) == 'w');
    CHECK(!fs::exists(pending));  // else the game's next start would put it over the photo brought back
  }

  {  // The slot's folder is gone, a newer photo of the same number is there: kept in a copy before the older comes back.
    const Profile p = start("photos slot gone");
    ImSave(p, first, Listed(first, {"00"}), 60);
    Photo(p, first + "_ALBM_00", 'a', 61);
    CHECK(AutoBackup(p, game, exe) == 1);
    fs::remove_all(ImFolder(p) / first, ec);
    Photo(p, first + "_ALBM_00", 'b', 5);
    CHECK(ListSaves(p, exe).empty() && PhotosWithoutSlot(p, exe).size() == 1);
    const auto slots = ListSavesWithCopies(p, game, exe);
    CHECK(slots.size() == 1);
    if (slots.size() != 1) return;
    const auto copies = ListCopies(p, game, exe, slots[0]);
    if (copies.empty()) return;
    CHECK(RestoreSave(p, game, slots[0], copies[0]));
    CHECK(PhotoIs(p, first + "_ALBM_00") == 'a');
    CHECK(PhotosWithoutSlot(p, exe).empty());
    const auto photos = PhotosOf(slots[0]);
    const auto kept = photos.empty() ? std::vector<SaveCopy>{} : ListCopies(p, game, exe, photos[0]);
    CHECK(kept.size() == 1);
    if (kept.size() == 1) CHECK(Read(kept[0].folder / "package" / (first + "_ALBM_00.xsg")) == std::string(307200, 'b'));
  }
}

// SuperChargers' saves with the Boom 5000's files beside them.
static fs::path ScData(const Profile& p) { return p.root / "Trap Team"; }
static fs::path Boom(const Profile& p, const char* name) { return ScData(p) / "boom5000" / name; }

static void ScSave(const Profile& p, const std::string& name, const std::string& text, int minutes) {
  const fs::path file = ScData(p) / "B13EBABEBABEBABE" / "4156091F" / "00000001" / name / (name + ".xsg");
  Write(file, text);
  fs::last_write_time(file, fs::file_time_type::clock::now() - std::chrono::minutes(minutes));
}

static std::string ScSaveIs(const Profile& p, const std::string& name) {
  return Read(ScData(p) / "B13EBABEBABEBABE" / "4156091F" / "00000001" / name / (name + ".xsg"));
}

static void BoomCases(const Game& game, const fs::path& exe, const std::function<Profile(const char*)>& start) {
  std::error_code ec;
  const std::string first = "SUPERCHARGERS_0", second = "SUPERCHARGERS_1";

  {  // The names.
    const std::vector<std::string> names = BoomFileNames(second);
    CHECK(names.size() == 2 && names[0] == "boom5000/slot_1.txt" && names[1] == "boom5000/slot_1.txt.bak");
    for (const char* other : {"SUPERCHARGERS_OPTIONS", "SUPERCHARGERS_4", "SUPERCHARGERS_", "SUPERCHARGERS_10", "IMAGINATORS_0",
                              "SUPERCHARGERS_0.header", ""}) {
      CHECK(BoomFileNames(other).empty());
    }
  }

  {  // Two slots with parts: each copy has its own, also when only the parts changed since; and none without a change.
    const Profile p = start("boom copies");
    ScSave(p, first, "save A", 60);
    ScSave(p, second, "save B", 60);
    ScSave(p, "SUPERCHARGERS_OPTIONS", "options", 60);
    Write(Boom(p, "slot_0.txt"), "parts A2");
    Write(Boom(p, "slot_0.txt.bak"), "parts A1");
    Write(Boom(p, "slot_1.txt"), "parts B");
    CHECK(AutoBackup(p, game, exe) == 3);
    CHECK(AutoBackup(p, game, exe) == 0);
    Write(Boom(p, "slot_1.txt"), "parts B2");
    CHECK(AutoBackup(p, game, exe) == 1);
    CHECK(AutoBackup(p, game, exe) == 0);
    const auto slots = ListSaves(p, exe);
    CHECK(slots.size() == 3);
    if (slots.size() != 3) return;
    auto copies = ListCopies(p, game, exe, slots[0]);
    CHECK(copies.size() == 1);
    if (copies.size() != 1) return;
    CHECK(Read(copies[0].folder / "boom5000" / "slot_0.txt") == "parts A2");
    CHECK(Read(copies[0].folder / "boom5000" / "slot_0.txt.bak") == "parts A1");
    CHECK(!fs::exists(copies[0].folder / "boom5000" / "slot_1.txt"));

    // Played on, then the copy put back: its parts with it, the ones of now in the copy made before; the other slot's stay.
    ScSave(p, first, "save A later", 5);
    Write(Boom(p, "slot_0.txt"), "parts A3");
    Write(Boom(p, "slot_0.txt.bak"), "parts A2");
    CHECK(RestoreSave(p, game, slots[0], copies[0]));
    CHECK(ScSaveIs(p, first) == "save A");
    CHECK(Read(Boom(p, "slot_0.txt")) == "parts A2" && Read(Boom(p, "slot_0.txt.bak")) == "parts A1");
    CHECK(Read(Boom(p, "slot_1.txt")) == "parts B2" && ScSaveIs(p, second) == "save B");
    copies = ListCopies(p, game, exe, slots[0]);
    CHECK(copies.size() == 2 && copies[0].before_restore);
    if (copies.size() != 2) return;
    CHECK(Read(copies[0].folder / "boom5000" / "slot_0.txt") == "parts A3");
    CHECK(RestoreSave(p, game, slots[0], copies[0]));
    CHECK(ScSaveIs(p, first) == "save A later" && Read(Boom(p, "slot_0.txt")) == "parts A3");

    // By hand, too.
    CHECK(BackupSave(p, game, slots[1]));
    copies = ListCopies(p, game, exe, slots[1]);
    CHECK(!copies.empty() && Read(copies[0].folder / "boom5000" / "slot_1.txt") == "parts B2");
  }

  {  // No parts: no folder of theirs in the copy, and a restore makes none.
    const Profile p = start("boom none");
    ScSave(p, first, "save A", 60);
    CHECK(AutoBackup(p, game, exe) == 1);
    CHECK(AutoBackup(p, game, exe) == 0);
    const auto slots = ListSaves(p, exe);
    const auto copies = slots.empty() ? std::vector<SaveCopy>{} : ListCopies(p, game, exe, slots[0]);
    CHECK(copies.size() == 1);
    if (copies.size() != 1) return;
    CHECK(!fs::exists(copies[0].folder / "boom5000"));
    CHECK(RestoreSave(p, game, slots[0], copies[0]));
    CHECK(!fs::exists(ScData(p) / "boom5000"));

    // A copy without parts (an older launcher's, the SDK's) never takes away those that are there now.
    Write(Boom(p, "slot_0.txt"), "parts A");
    CHECK(RestoreSave(p, game, slots[0], copies[0]));
    CHECK(Read(Boom(p, "slot_0.txt")) == "parts A");
  }

  {  // A damaged file is copied as it is, with the good one before it: the game chooses. One without a .bak doesn't keep an old .bak
     // of other parts beside it, and only the .bak left is taken along as well.
    const Profile p = start("boom damaged");
    ScSave(p, first, "save A", 60);
    Write(Boom(p, "slot_0.txt"), "par");
    Write(Boom(p, "slot_0.txt.bak"), "parts A1");
    CHECK(AutoBackup(p, game, exe) == 1);
    CHECK(AutoBackup(p, game, exe) == 0);
    const auto slots = ListSaves(p, exe);
    if (slots.size() != 1) return;
    Write(Boom(p, "slot_0.txt"), "");
    fs::remove(Boom(p, "slot_0.txt.bak"), ec);
    CHECK(AutoBackup(p, game, exe) == 1);  // an empty one
    fs::remove(Boom(p, "slot_0.txt"), ec);
    Write(Boom(p, "slot_0.txt.bak"), "parts A3");
    CHECK(AutoBackup(p, game, exe) == 1);
    const auto copies = ListCopies(p, game, exe, slots[0]);
    CHECK(copies.size() == 3);
    if (copies.size() != 3) return;
    CHECK(!fs::exists(copies[0].folder / "boom5000" / "slot_0.txt"));
    CHECK(Read(copies[0].folder / "boom5000" / "slot_0.txt.bak") == "parts A3");
    CHECK(RestoreSave(p, game, slots[0], copies[1]));  // the empty one
    CHECK(fs::exists(Boom(p, "slot_0.txt")) && Read(Boom(p, "slot_0.txt")).empty() && !fs::exists(Boom(p, "slot_0.txt.bak")));
    CHECK(RestoreSave(p, game, slots[0], copies[2]));
    CHECK(Read(Boom(p, "slot_0.txt")) == "par" && Read(Boom(p, "slot_0.txt.bak")) == "parts A1");
  }

  {  // The save was deleted, a copy is left: it comes back with its parts. Those of the game that was there go aside, as in the game.
    const Profile p = start("boom deleted");
    ScSave(p, first, "save A", 60);
    Write(Boom(p, "slot_0.txt"), "parts A");
    CHECK(AutoBackup(p, game, exe) == 1);
    fs::remove_all(ScData(p) / "B13EBABEBABEBABE", ec);
    Write(Boom(p, "slot_0.txt"), "parts X2");
    Write(Boom(p, "slot_0.txt.bak"), "parts X1");
    Write(Boom(p, "slot_0.txt.old"), "older");
    const auto slots = ListSavesWithCopies(p, game, exe);
    const auto copies = slots.empty() ? std::vector<SaveCopy>{} : ListCopies(p, game, exe, slots[0]);
    CHECK(copies.size() == 1);
    if (copies.size() != 1) return;
    CHECK(RestoreSave(p, game, slots[0], copies[0]));
    CHECK(ScSaveIs(p, first) == "save A");
    CHECK(Read(Boom(p, "slot_0.txt")) == "parts A" && !fs::exists(Boom(p, "slot_0.txt.bak")));
    CHECK(Read(Boom(p, "slot_0.txt.old")) == "older" && Read(Boom(p, "slot_0.txt.old.2")) == "parts X2");
    CHECK(Read(Boom(p, "slot_0.txt.old.3")) == "parts X1");
  }

  {  // Its place can't be written (a folder is there): nothing is brought back, the save stays the one that was there.
    const Profile p = start("boom blocked");
    ScSave(p, first, "save A", 60);
    Write(Boom(p, "slot_0.txt"), "parts A");
    CHECK(AutoBackup(p, game, exe) == 1);
    ScSave(p, first, "save A later", 5);
    fs::remove(Boom(p, "slot_0.txt"), ec);
    Write(Boom(p, "slot_0.txt") / "in the way", "x");
    const auto slots = ListSaves(p, exe);
    const auto copies = slots.empty() ? std::vector<SaveCopy>{} : ListCopies(p, game, exe, slots[0]);
    CHECK(copies.size() == 1);
    if (copies.size() != 1) return;
    CHECK(!RestoreSave(p, game, slots[0], copies[0]));
    CHECK(!LastSaveError().empty() && ScSaveIs(p, first) == "save A later");
  }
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

  PhotoCases(game, exe, start);
  BoomCases(game, exe, start);

  fs::remove_all(base, ec);
  if (g_failures == 0) std::printf("saves: all tests passed\n");
  return g_failures == 0 ? 0 : 1;
}
