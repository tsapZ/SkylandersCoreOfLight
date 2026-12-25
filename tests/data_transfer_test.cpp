// data_transfer.cpp with one game's saves (#161), here Imaginators with its photos: each photo is a save folder of its
// own beside its slot's. The export takes them with the slot, the import counts saves only, and the photos of the saves
// it replaces go into the backups with them, never to the new save. Every folder is made here in the temporary folder;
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
#include "profiles.h"
#include "saves.h"

namespace fs = std::filesystem;
using namespace coreoflight;

static fs::path g_documents;
static Profile g_profile;

// What data_transfer.cpp and saves.cpp need of games.cpp, profiles.cpp and hub_log.cpp, which need the launcher.
namespace skylanders {
fs::path DocumentsFolder() { return {}; }  // never the real one: ExportFolder then takes DocumentsDir
namespace portal {
bool IsFigureFileName(const fs::path&) { return false; }
fs::path FigureBackupDir(const fs::path&, const fs::path&) { return {}; }
fs::path BackUpFigureFile(const fs::path&, const fs::path&, int, std::string_view) { return {}; }
}  // namespace portal
}  // namespace skylanders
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

  fs::remove_all(base, ec);
  if (g_failures == 0) std::printf("data_transfer: all tests passed\n");
  return g_failures == 0 ? 0 : 1;
}
