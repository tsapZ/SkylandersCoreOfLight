// plain_errors.cpp and error_text.h: the English messages of the games' library, the Linux setup script and the Wii U
// converter as a player reads them. The library's own code makes the mod and copy errors here (synthetic mods in a
// folder of the test's own), so a changed wording there fails this test instead of showing English again.
#include "plain_errors.h"

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

#include "error_text.h"
#include "portal/data_folder.h"
#include "portal/mod_list.h"

namespace fs = std::filesystem;
using namespace coreoflight;
namespace portal = skylanders::portal;

static int failures = 0;
#define CHECK(cond)                                                  \
  do {                                                               \
    if (!(cond)) {                                                   \
      std::fprintf(stderr, "FAILED line %d: %s\n", __LINE__, #cond); \
      ++failures;                                                    \
    }                                                                \
  } while (0)

static bool Has(const std::string& text, const char* part) { return text.find(part) != std::string::npos; }

// Known to the function: both languages differ from the original and from each other, and end as sentences do.
static void CheckBoth(std::string (*text)(const std::string&, bool), const std::string& original) {
  const std::string en = text(original, false), de = text(original, true);
  if (en == original || de == original || en == original + "." || de == original + "." || en == de) {
    std::fprintf(stderr, "FAILED: not translated: %s\n", original.c_str());
    ++failures;
  }
}

static void Write(const fs::path& file, const std::string& text) {
  fs::create_directories(file.parent_path());
  std::ofstream(file, std::ios::binary) << text;
}

int main() {
  const fs::path dir = fs::temp_directory_path() /
                       ("coreoflight_plain_errors_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));

  // Every way a mod.toml can be wrong, from the library's own reader.
  for (const char* manifest : {"nonsense", " = \"a\"", "id = \"a\"\nid = \"b\"", "discs = \"a\"", "discs = [\"a\" \"b\"]",
                               "discs = [a]", "name = a", "name = \"a", "name = \"\\q\"", "name = \"a\" b",
                               "discs = [\"a\"] b"}) {
    portal::ModManifest read;
    std::string error;
    CHECK(!portal::ParseModManifest(manifest, read, error));
    CheckBoth(ModProblemText, error);
    const std::string de = ModProblemText(error, true);
    CHECK(de.starts_with("Fehler in Zeile "));
    CHECK(!Has(de, "expected") && !Has(de, "something after") && !Has(de, "twice") && !Has(de, "needs a list"));
  }
  CHECK(Has(ModProblemText("mod.toml line 7: name twice", true), "Zeile 7 "));

  // Every reason a folder in mods can't be used, and those between two mods.
  const fs::path mods = dir / "mods";
  Write(mods / "bad name" / "mod.toml", "game = \"giants\"");
  Write(mods / "empty" / "readme.txt", "x");
  Write(mods / "long" / "mod.toml", std::string(70 * 1024, '#'));
  Write(mods / "other" / "mod.toml", "id = \"right\"\ngame = \"giants\"");
  Write(mods / "nogame" / "mod.toml", "name = \"a\"");
  size_t problems = 0;
  for (const portal::FoundMod& mod : portal::FindMods(mods)) {
    if (mod.problem.empty()) continue;
    ++problems;
    CheckBoth(ModProblemText, mod.problem);
  }
  CHECK(problems == 5);
  Write(mods / "ssa" / "mod.toml", "game = \"ssa\"");
  Write(mods / "nofiles" / "mod.toml", "game = \"giants\"");
  Write(mods / "disc" / "mod.toml", "game = \"giants\"\ndiscs = [\"a\"]");
  Write(mods / "good" / "mod.toml", "game = \"giants\"");
  Write(mods / "good" / "files" / "a", "x");
  Write(mods / "needs" / "mod.toml", "game = \"giants\"\nrequires = [\"gone\"]");
  Write(mods / "needs" / "files" / "a", "x");
  Write(mods / "rival" / "mod.toml", "game = \"giants\"\nconflicts = [\"good\"]");
  Write(mods / "rival" / "files" / "a", "x");
  size_t left_out = 0;
  for (const std::string& line :
       portal::PlanMods(portal::FindMods(mods), "good;ssa;nofiles;disc;needs;rival;gone", "giants", "b").lines) {
    const size_t at = line.find(": left out, ");
    if (at == std::string::npos) continue;
    ++left_out;
    CheckBoth(ModProblemText, line.substr(at + 12));
  }
  CHECK(left_out == 6);
  CHECK(Has(ModProblemText("made for another game (ssa)", true), "Spyro's Adventure."));
  CHECK(ModProblemText("something new", true) == "something new.");

  // The row's help: only the reason at the end changes; a help without one stays.
  const std::string about = "Version 1\nVon mir\n\nGeht nicht: sagt der Text.\n";
  CHECK(ModHelpText(about + "\nGeht nicht: no files folder.", true) ==
        about + "\nGeht nicht: " + ModProblemText("no files folder", true));
  CHECK(ModHelpText("By me\n\nCan't be used: no mod.toml.", false) ==
        "By me\n\nCan't be used: " + ModProblemText("no mod.toml", false));
  CHECK(ModHelpText("Von mir\n\nWirkt ab dem Start.", true) == "Von mir\n\nWirkt ab dem Start.");

  // The data folder's copy, with the library's own errors where a test can cause them.
  const fs::path from = dir / "from";
  Write(from / "a.bin", "x");
  const auto copy_error = [&](const fs::path& to) {
    const skylanders::CopyResult copy = skylanders::CopyFolderVerified(from, to, {});
    CHECK(!copy.ok && !copy.error.empty());
    return copy.error;
  };
  Write(dir / "taken" / "b.bin", "x");
  CheckBoth(DataMoveText, copy_error(dir / "taken"));
  CheckBoth(DataMoveText, copy_error(from / "below"));
  Write(dir / "file", "x");
  CheckBoth(DataMoveText, copy_error(dir / "file" / "to"));
  CheckBoth(DataMoveText, "a move is running");
  CheckBoth(DataMoveText, "D:/Skylanders is there already and not empty");
  const std::string copied = DataMoveText("cannot copy C:\\Games\\a.sav: Zugriff verweigert", true);
  CHECK(copied.starts_with("a.sav ") && !Has(copied, "Zugriff verweigert") && Has(copied, "noch am alten Ort"));
  CHECK(DataMoveText("the copy of /home/a/b.sav has the wrong size", false).starts_with("b.sav "));
  CHECK(DataMoveText("something new", true) == "something new");

  // The Linux setup script's lines (game_install.h).
  for (const char* why :
       {"flock (util-linux) is needed to install a game", "the install folder /x could not be resolved",
        "/x exists but is not a folder", "another install or update of x is already running",
        "x is running; close the game before installing", "the interrupted update in /x could not be rolled back",
        "the package could not be read", "the package could not be unpacked; see the log",
        "the package contains an absolute path: /x", "the package's x is not a regular file in it",
        "the package could not be copied into the install", "could not replace 'x'",
        "installation stopped while copying_the_install", "the installed x is not a usable regular file"}) {
    CheckBoth(GameInstallText, why);
  }
  CHECK(Has(GameInstallText("the package changes 'rom', which holds the game's own data", true), "stimmt etwas nicht"));
  CHECK(GameInstallText("", true).empty());

  // The Wii U converter's last lines.
  for (const char* line : {"Bowser.pak not found in /x: extracted SuperChargers Wii U is needed", "permanent.pak not found in /x",
                           "Wii U files missing in /x: a.pak, b.pak", "Xbox 360 game languages not recognized", "MemoryError",
                           "OSError: [Errno 28] No space left on device: '/x'", "PermissionError: [Errno 13] Permission denied"}) {
    CheckBoth(WiiuToolText, line);
  }
  CHECK(Has(WiiuToolText("a.exe not found in /x: give the Core of Light SuperChargers folder", true), "Installiere das Spiel"));
  CHECK(WiiuToolText("something new", true) == "something new");

  // The system's reasons, the same words on Windows and Linux.
  const auto code = [](std::errc e) { return std::make_error_code(e); };
  CHECK(Has(ReasonText(code(std::errc::no_space_on_device), true), "voll"));
  CHECK(Has(ReasonText(code(std::errc::permission_denied), false), "blocked"));
  CHECK(Has(ReasonText(code(std::errc::no_such_file_or_directory), true), "angeschlossen"));
  CHECK(Has(ReasonText(std::error_code(1234567, std::generic_category()), true), "(Fehler 1234567)"));
  CHECK(ReasonText({}, false) == "Try again.");
#ifdef _WIN32
  CHECK(Has(ReasonText(std::error_code(112, std::system_category()), true), "voll"));
  CHECK(Has(ReasonText(std::error_code(32, std::system_category()), true), "gesperrt"));
  CHECK(Has(ReasonText(std::error_code(19, std::system_category()), true), "Schutz"));
#endif
  const ErrorText file = FileError("cannot write a.bin (5)", "a.bin", code(std::errc::permission_denied));
  CHECK(file.log == "cannot write a.bin (5)" && file.In(true).starts_with("a.bin ") && file.In(false).starts_with("a.bin "));
  CHECK(Gigabytes(uint64_t(3) << 29, true) == "1,5 GB" && Gigabytes(uint64_t(3) << 29, false) == "1.5 GB");

  std::error_code ec;
  fs::remove_all(dir, ec);
  std::printf("%s\n", failures ? "plain_errors: FAILED" : "plain_errors: ok");
  return failures ? 1 : 0;
}
