// data_transfer.cpp with one game's saves (#161), here Imaginators with its photos: each photo is a save folder of its
// own beside its slot's. The export takes them with the slot, the import counts saves only, and the photos of the saves
// it replaces go into the backups with them, never to the new save. SuperChargers' Boom 5000 parts, a file beside the saves, go the
// same way. The figures it replaces stay out of the games' Shared
// progress (skylanders-portal shared_files.h). Every folder is made here in the temporary folder;
// no real save, picture or desktop is touched.

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "data_transfer.h"
#include "games.h"
#include "hub_log.h"
#include "platform.h"
#include "portal/figure_file.h"
#include "portal/figure_stats.h"
#include "portal/figures_folder_use.h"
#include "portal/shared_files.h"
#include "profiles.h"
#include "saves.h"

namespace fs = std::filesystem;
using namespace coreoflight;

static fs::path g_documents;
static Profile g_profile;
static bool g_shares = false;  // a game has Shared progress on

// What data_transfer.cpp and saves.cpp need of games.cpp, profiles.cpp and hub_log.cpp, which need the launcher.
namespace skylanders {
fs::path DocumentsFolder() { return {}; }  // never the real one: ExportFolder then takes DocumentsDir
}  // namespace skylanders
namespace sp = skylanders::portal;
namespace coreoflight {
fs::path DocumentsDir() { return g_documents; }
fs::path SkylandersDir() { return g_documents / "Skylanders"; }
const std::vector<Game>& AllGames() {
  static const std::vector<Game> games = [] {
    Game g{};
    g.key = "imaginators";
    g.name_en = g.name_de = "Imaginators";
    return std::vector<Game>{g};
  }();
  return games;
}
std::string UserDataName(const fs::path&) { return "imaginators"; }
const Profile& ActiveProfile() { return g_profile; }
fs::path ProfileFiguresDir(const Profile& p) { return p.root / "Figures"; }
fs::path GameDataFolder(const Profile& p, const fs::path&) { return p.root / "Imaginators"; }
bool InUpdateFolder(const Profile&, const fs::path&) { return false; }
bool AnySharesProgress(const std::vector<fs::path>& exes) { return g_shares && !exes.empty(); }
void HubLog(const std::string&) {}
void HubWarn(const std::string& line) { std::printf("%s\n", line.c_str()); }
}  // namespace coreoflight

static int g_failures = 0;
#define CHECK(cond)                                                        \
  do {                                                                     \
    if (!(cond)) {                                                         \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++g_failures;                                                        \
    }                                                                      \
  } while (0)

static fs::path Saves() {
  return g_profile.root / "Imaginators" / "B13EBABEBABEBABE" / "41560930" / "00000001";
}

static void Save(const std::string& name, const std::string& text) {
  const fs::path header = Saves().parent_path() / "Headers" / "00000001" / (name + ".header");
  fs::create_directories(Saves() / name);
  fs::create_directories(header.parent_path());
  std::ofstream(Saves() / name / (name + ".xsg"), std::ios::binary | std::ios::trunc) << text;
  std::ofstream(header, std::ios::binary | std::ios::trunc) << "header " << text[0];
}

static void Photo(const std::string& name, char fill) { Save(name, std::string(307200, fill)); }

static std::string Read(const fs::path& file) {
  std::ifstream in(file, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

// The first byte of a save's file, '-' when it isn't there; a photo has to be whole.
static char Is(const std::string& name) {
  const std::string text = Read(Saves() / name / (name + ".xsg"));
  if (text.empty() || (name.find("_ALBM_") != std::string::npos && text.size() != 307200)) return '-';
  return Read(Saves().parent_path() / "Headers" / "00000001" / (name + ".header")) == std::string("header ") + text[0]
             ? text[0]
             : '?';
}

static void Wait(DataTransfer& t) {
  for (int i = 0; i < 3000 && t.running(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
  CHECK(!t.running());
}

static fs::path Figures() { return g_profile.root / "Figures"; }

static sp::FigureData Figure(uint16_t id, uint16_t variant, uint8_t serial, uint32_t xp, uint16_t gold) {
  sp::FigureData d = sp::CreateBlankFigure(id, variant, {serial, 0x22, 0x33, 0xAB});
  CHECK(sp::CreateFigureSaveArea(d, gold, xp));
  return d;
}

static void PutFigure(const fs::path& file, const sp::FigureData& data) {
  fs::create_directories(file.parent_path());
  CHECK(sp::SaveFigureFileAtomic(file, data));
}

// What a game does with a figure about to go on its portal, with Shared progress on.
static sp::ShareResult PutOn(const fs::path& file) {
  sp::FiguresFolderUse use(Figures());
  sp::ShareOptions options;
  options.figures_dir = Figures();
  return sp::ShareInto(file, use, options).result;
}

int main() {
  std::error_code ec;
  const fs::path base = fs::temp_directory_path() / "coreoflight_data_transfer_test";
  fs::remove_all(base, ec);
  auto pc = [&](const char* name) {
    g_documents = base / name;
    g_profile = {};
    g_profile.root = g_documents / "Skylanders";
    fs::create_directories(g_profile.root);
  };
  Found found;
  found.exe = base / "game" / "imaginators.exe";

  // One PC's save with two photos, exported.
  pc("one");
  Save("IMAGINATORS_0", "A");
  Photo("IMAGINATORS_0_ALBM_00", 'a');
  Photo("IMAGINATORS_0_ALBM_13", 'b');
  Save("IMAGINATORS_OPTIONS", "O");
  DataTransfer out;
  out.StartExportGame(0, found, false, false);
  Wait(out);
  const fs::path file = out.TakeExported();
  CHECK(fs::exists(file, ec) && file.parent_path() == g_documents);
  CHECK(out.TakeSummary().find("(1 saves)") != std::string::npos);

  // Another PC with two saves, a photo of the same number, one of a number the file doesn't have, and a photo whose
  // slot is gone in the place of one of the file's.
  pc("two");
  Save("IMAGINATORS_1", "B");
  Photo("IMAGINATORS_1_ALBM_00", 'c');
  Photo("IMAGINATORS_1_ALBM_07", 'd');
  Photo("IMAGINATORS_0_ALBM_13", 'e');
  Save("IMAGINATORS_OPTIONS", "P");
  Save("Skylanders - Global Data", "Q");  // Spyro's Adventure's options
  DataTransfer in;
  std::string error;
  CHECK(in.PlanImport(file, {found}, false, error));
  CHECK(in.one_game_saves() == 1 && in.one_game_saves_here() == 1);
  in.StartImport(false, false);
  Wait(in);
  const std::string summary = in.TakeSummary();
  CHECK(summary.find("saves from the file are imported (1)") != std::string::npos && summary.find("backups (1,") != std::string::npos);
  CHECK(Is("IMAGINATORS_0") == 'A' && Is("IMAGINATORS_0_ALBM_00") == 'a' && Is("IMAGINATORS_0_ALBM_13") == 'b');
  CHECK(Is("IMAGINATORS_1") == '-' && Is("IMAGINATORS_1_ALBM_00") == '-' && Is("IMAGINATORS_1_ALBM_07") == '-');
  CHECK(Is("IMAGINATORS_OPTIONS") == 'P');
  CHECK(Is("Skylanders - Global Data") == 'Q');
  CHECK(!fs::exists(g_profile.root / "Imaginators" / "import-old", ec));

  // The save that was replaced comes back from its copy with its photos; the imported one's stay.
  const Game& game = AllGames()[0];
  bool back = false;
  for (const SaveSlot& slot : ListSavesWithCopies(g_profile, game, found.exe)) {
    CHECK(!IsPhotoFolder(slot.name));
    if (slot.name != "IMAGINATORS_1") continue;
    const auto copies = ListCopies(g_profile, game, found.exe, slot);
    CHECK(copies.size() == 1);
    back = !copies.empty() && RestoreSave(g_profile, game, slot, copies[0]);
  }
  CHECK(back);
  CHECK(Is("IMAGINATORS_1") == 'B' && Is("IMAGINATORS_1_ALBM_00") == 'c' && Is("IMAGINATORS_1_ALBM_07") == 'd');
  CHECK(Is("IMAGINATORS_0_ALBM_00") == 'a' && Is("IMAGINATORS_0_ALBM_13") == 'b');
  // The photo without a slot is kept in a copy too.
  bool kept = false;
  for (fs::recursive_directory_iterator it(SkylandersDir() / "Backups", ec), end; !ec && it != end; it.increment(ec)) {
    kept = kept || (it->path().filename() == "IMAGINATORS_0_ALBM_13.xsg" && Read(it->path())[0] == 'e');
  }
  CHECK(kept);

  // A file with the options in it: left alone, and taken when the marker says so (our saves with everything done). The
  // launcher never writes one itself, so an export is changed afterwards: the name, then the marker's date.
  pc("three");
  Save("IMAGINATORS_0", "F");
  Save("IMAGINATORS_OPTIONX", "G");
  DataTransfer with;
  with.StartExportGame(0, found, false, false);
  Wait(with);
  const fs::path full = with.TakeExported();
  std::string bytes = Read(full);
  size_t named = 0;
  for (size_t at = 0; (at = bytes.find("OPTIONX", at)) != std::string::npos; ++named) bytes[at + 6] = 'S';
  CHECK(named > 0);
  for (const bool marked : {false, true}) {
    if (marked) {
      const std::string first = "Skylanders: Core of Light export\n", line = "options: replace";
      const size_t at = bytes.find(first);
      CHECK(at != std::string::npos && bytes[at + first.size() + line.size()] == '\n');
      bytes.replace(at + first.size(), line.size(), line);
    }
    std::ofstream(full, std::ios::binary | std::ios::trunc) << bytes;
    pc(marked ? "five" : "four");
    Save("IMAGINATORS_0", "H");
    Save("IMAGINATORS_OPTIONS", "I");
    Save("Skylanders - Global Data", "J");
    DataTransfer all;
    CHECK(all.PlanImport(full, {found}, false, error));
    CHECK(all.one_game_saves() == 1 && all.one_game_saves_here() == 1);
    all.StartImport(false, false);
    Wait(all);
    CHECK(Is("IMAGINATORS_0") == 'F' && Is("IMAGINATORS_OPTIONS") == (marked ? 'G' : 'I') && Is("Skylanders - Global Data") == 'J');
    bool options_kept = false;
    for (fs::recursive_directory_iterator it(SkylandersDir() / "Backups", ec), end; !ec && it != end; it.increment(ec)) {
      options_kept = options_kept || (it->path().filename() == "IMAGINATORS_OPTIONS.xsg" && Read(it->path())[0] == 'I');
    }
    CHECK(options_kept == marked);
  }

  // A one-game file with an old Spyro in it, onto a PC whose Spyros share their progress: the replaced figure keeps what the
  // file had until the player takes it back in, a figure that is only added shares like any new one, and the others go on.
  const fs::path spyro = fs::path("Spyros Adventure") / "Spyro.dump", series2 = fs::path("Giants") / "Spyro (Series 2).dump",
                 legendary = fs::path("Spyros Adventure") / "Legendary Spyro.dump", eruptor = "Eruptor.dump";
  const sp::FigureData old = Figure(16, 0, 1, 300, 30), old_eruptor = Figure(9, 0, 4, 200, 20);
  pc("eleven");
  Save("IMAGINATORS_0", "A");
  PutFigure(Figures() / spyro, old);
  PutFigure(Figures() / legendary, Figure(416, 0, 3, 100, 10));
  PutFigure(Figures() / eruptor, old_eruptor);
  DataTransfer figures_out;
  figures_out.StartExportGame(0, found, true, false);
  Wait(figures_out);
  const fs::path with_figures = figures_out.TakeExported();
  std::string said;
  const auto import = [&](bool replace) {
    DataTransfer t;
    CHECK(t.PlanImport(with_figures, {found}, false, error));
    t.StartImport(false, replace);
    Wait(t);
    said = t.TakeSummary();
  };
  // "first": a game has it on, but nothing was shared yet.
  for (const std::string how : {"shared", "first", "off"}) {
    pc(how.c_str());
    const bool shares = how != "off";
    g_shares = shares;
    PutFigure(Figures() / spyro, Figure(16, 0, 1, 5000, 1000));
    PutFigure(Figures() / series2, Figure(16, 0x1801, 2, 9000, 2000));
    if (how == "shared") CHECK(PutOn(Figures() / spyro) == sp::ShareResult::kChanged);
    const auto before = sp::LoadFigureFile(Figures() / spyro);
    import(false);
    CHECK(sp::LoadFigureFile(Figures() / spyro) == before && !sp::IsLeftOutOfSharedProgress(Figures() / spyro, Figures()));
    import(true);
    CHECK(sp::LoadFigureFile(Figures() / spyro) == old && sp::LoadFigureFile(Figures() / eruptor) == old_eruptor);
    CHECK(sp::ListFigureBackups(sp::FigureBackupDir(Figures() / spyro, Figures())).size() == 1);
    CHECK(sp::IsLeftOutOfSharedProgress(Figures() / spyro, Figures()) == shares);
    CHECK(!sp::IsLeftOutOfSharedProgress(Figures() / legendary, Figures()));
    if (shares) {
      CHECK(PutOn(Figures() / spyro) == sp::ShareResult::kLeftOut && sp::LoadFigureFile(Figures() / spyro) == old);
      CHECK(PutOn(Figures() / legendary) == sp::ShareResult::kChanged);
      CHECK(said.find("shared progress") == std::string::npos);
      // Damaged notes: the figures are replaced all the same, and the player hears that they may change again.
      std::ofstream(sp::SharedNotesFile(Figures()), std::ios::binary | std::ios::trunc) << "shared pro";
      PutFigure(Figures() / spyro, Figure(16, 0, 1, 5000, 1000));
      import(true);
      CHECK(sp::LoadFigureFile(Figures() / spyro) == old && said.find("shared progress again") != std::string::npos);
    } else {  // nobody shares here: no notes and no lock file from the launcher
      CHECK(!fs::exists(sp::SharedNotesFile(Figures()), ec) && !fs::exists(Figures() / "shared_progress.lock", ec));
    }
  }

  g_shares = false;

  // SuperChargers' Boom 5000 parts (saves.h): out and in with their save. The test's one game takes any save's name.
  const auto boom = [](const char* name) { return g_profile.root / "Imaginators" / "boom5000" / name; };
  const auto put = [&](const char* name, const char* text) {
    fs::create_directories(boom(name).parent_path());
    std::ofstream(boom(name), std::ios::binary | std::ios::trunc) << text;
  };
  pc("boom out");
  Save("SUPERCHARGERS_0", "A");
  Save("SUPERCHARGERS_1", "B");
  put("slot_0.txt", "parts A2");
  put("slot_0.txt.bak", "parts A1");
  put("slot_2.txt", "no save");     // of a deleted game: stays here
  put("slot_0.txt.old", "older");  // the game's own leftovers, too
  DataTransfer boom_out;
  boom_out.StartExportGame(0, found, false, false);
  Wait(boom_out);
  const fs::path with_boom = boom_out.TakeExported();
  const std::string packed = Read(with_boom);
  CHECK(packed.find("Save/boom5000/slot_0.txt.bak") != std::string::npos);
  CHECK(packed.find("no save") == std::string::npos && packed.find("older") == std::string::npos);

  // Onto a PC with other saves and parts: slot 0 gets the file's, slot 1 comes without any, slot 2 is replaced away with its own.
  pc("boom in");
  Save("SUPERCHARGERS_0", "C");
  Save("SUPERCHARGERS_2", "D");
  put("slot_0.txt", "parts C");
  put("slot_1.txt", "parts of a deleted game");
  put("slot_2.txt", "parts D");
  DataTransfer boom_in;
  CHECK(boom_in.PlanImport(with_boom, {found}, false, error));
  CHECK(boom_in.one_game_saves() == 2 && boom_in.one_game_saves_here() == 2);
  boom_in.StartImport(false, false);
  Wait(boom_in);
  CHECK(Is("SUPERCHARGERS_0") == 'A' && Is("SUPERCHARGERS_1") == 'B' && Is("SUPERCHARGERS_2") == '-');
  CHECK(Read(boom("slot_0.txt")) == "parts A2" && Read(boom("slot_0.txt.bak")) == "parts A1");
  CHECK(!fs::exists(boom("slot_1.txt"), ec) && Read(boom("slot_1.txt.old")) == "parts of a deleted game");
  CHECK(!fs::exists(boom("slot_2.txt"), ec));
  CHECK(!fs::exists(g_profile.root / "Imaginators" / "import-old", ec) && !fs::exists(g_profile.root / "Imaginators" / "import-new", ec));
  // Both saves that were here come back from their copies with their parts.
  int brought = 0;
  for (const SaveSlot& slot : ListSavesWithCopies(g_profile, game, found.exe)) {
    if (slot.name == "SUPERCHARGERS_1") continue;
    const auto copies = ListCopies(g_profile, game, found.exe, slot);
    CHECK(copies.size() == 1);
    brought += !copies.empty() && RestoreSave(g_profile, game, slot, copies[0]);
  }
  CHECK(brought == 2 && Is("SUPERCHARGERS_0") == 'C' && Is("SUPERCHARGERS_2") == 'D');
  CHECK(Read(boom("slot_0.txt")) == "parts C" && !fs::exists(boom("slot_0.txt.bak"), ec) && Read(boom("slot_2.txt")) == "parts D");

  // A file changed on the way: other names below boom5000 are not taken, damaged parts change nothing.
  for (const std::string how : {"boom name", "boom broken"}) {
    std::string changed = packed;
    if (how == "boom name") {
      const std::string from = "boom5000/slot_0.txt.bak", to = "boom5000/../../../abcde";
      CHECK(from.size() == to.size());
      for (size_t at = 0; (at = changed.find(from, at)) != std::string::npos; ++at) changed.replace(at, from.size(), to);
    } else {
      changed[changed.find("parts A2")] = 'q';
    }
    pc(how.c_str());
    Save("SUPERCHARGERS_0", "E");
    put("slot_0.txt", "parts E");
    const fs::path other = g_documents / "changed.zip";
    std::ofstream(other, std::ios::binary | std::ios::trunc) << changed;
    DataTransfer t;
    CHECK(t.PlanImport(other, {found}, false, error));
    t.StartImport(false, false);
    Wait(t);
    const bool taken = how == "boom name";
    CHECK(Is("SUPERCHARGERS_0") == (taken ? 'A' : 'E') && Read(boom("slot_0.txt")) == (taken ? "parts A2" : "parts E"));
    CHECK(!fs::exists(boom("slot_0.txt.bak"), ec));
    size_t strange = 0;
    for (fs::recursive_directory_iterator it(g_documents, ec), end; !ec && it != end; it.increment(ec)) {
      strange += it->path().filename() == "abcde";
    }
    CHECK(strange == 0);
  }

  // A file without parts: the saves here are replaced with theirs, and the new save doesn't get the old one's parts.
  pc("boom plain out");
  Save("SUPERCHARGERS_0", "F");
  DataTransfer plain_out;
  plain_out.StartExportGame(0, found, false, false);
  Wait(plain_out);
  const fs::path plain = plain_out.TakeExported();
  CHECK(Read(plain).find("boom5000") == std::string::npos);
  pc("boom plain in");
  Save("SUPERCHARGERS_0", "G");
  put("slot_0.txt", "parts G");
  DataTransfer plain_in;
  CHECK(plain_in.PlanImport(plain, {found}, false, error));
  plain_in.StartImport(false, false);
  Wait(plain_in);
  CHECK(Is("SUPERCHARGERS_0") == 'F' && !fs::exists(boom("slot_0.txt"), ec));

  // "Export my data" has the title update's whole folder, so the parts as well.
  pc("boom all out");
  const auto all_parts = [] { return SkylandersDir() / "SuperChargers Update" / "boom5000" / "slot_3.txt"; };
  fs::create_directories(all_parts().parent_path());
  std::ofstream(all_parts(), std::ios::binary) << "parts H";
  DataTransfer all_out;
  all_out.StartExport({found}, false);
  Wait(all_out);
  const fs::path everything = all_out.TakeExported();
  pc("boom all in");
  DataTransfer all_in;
  CHECK(all_in.PlanImport(everything, {found}, false, error));
  all_in.StartImport(false, false);
  Wait(all_in);
  CHECK(Read(all_parts()) == "parts H");

  // The notes and the lock file of a PC that shares: the lock never goes along, the notes only into a folder without
  // figures, old ones there or not. Next to figures the folder stays without notes, or keeps its own.
  pc("six");
  Save("IMAGINATORS_0", "A");
  PutFigure(Figures() / spyro, Figure(16, 0, 1, 5000, 1000));
  PutFigure(Figures() / series2, Figure(16, 0x1801, 2, 9000, 2000));
  CHECK(PutOn(Figures() / spyro) == sp::ShareResult::kChanged && fs::exists(Figures() / "shared_progress.lock", ec));
  const std::string notes = Read(sp::SharedNotesFile(Figures()));
  CHECK(!notes.empty());
  DataTransfer notes_out;
  notes_out.StartExportGame(0, found, true, false);
  Wait(notes_out);
  const fs::path with_notes = notes_out.TakeExported();
  CHECK(Read(with_notes).find("shared_progress.lock") == std::string::npos);
  for (const std::string had : {"", "old notes"}) {
    for (const bool figure_here : {false, true}) {
      pc(had.empty() ? (figure_here ? "seven" : "eight") : (figure_here ? "nine" : "ten"));
      if (figure_here) PutFigure(Figures() / series2, Figure(16, 0x1801, 2, 100, 10));
      fs::create_directories(Figures());
      if (!had.empty()) std::ofstream(sp::SharedNotesFile(Figures()), std::ios::binary) << had;
      DataTransfer t;
      CHECK(t.PlanImport(with_notes, {found}, false, error));
      t.StartImport(false, false);
      Wait(t);
      CHECK(t.TakeSummary().find("shared_progress") == std::string::npos);
      CHECK(Read(sp::SharedNotesFile(Figures())) == (figure_here ? had : notes));
      CHECK(!fs::exists(Figures() / "shared_progress.lock", ec) && fs::exists(Figures() / spyro, ec));
    }
  }

  fs::remove_all(base, ec);
  if (g_failures == 0) std::printf("data_transfer: all tests passed\n");
  return g_failures == 0 ? 0 : 1;
}
