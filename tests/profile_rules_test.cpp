// profile_rules.h: which game's hero a profile without a picture shows, and when the first start asks for a name. No
// window; the look for a player's data runs on folders made in the system's temporary folder.

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>

#include "profile_rules.h"

using namespace coreoflight;

static int g_failures = 0;
#define CHECK(cond)                                                        \
  do {                                                                     \
    if (!(cond)) {                                                         \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++g_failures;                                                        \
    }                                                                      \
  } while (0)

int main() {
  // Each of the first six profiles another game's hero, then from the front again.
  {
    const auto all = [](size_t) { return true; };
    std::set<size_t> games;
    for (const char* id : {"", "p2", "p3", "p4", "p5", "p6"}) games.insert(DefaultPictureGame(id, 6, all).value_or(99));
    CHECK(games == std::set<size_t>({0, 1, 2, 3, 4, 5}));
    CHECK(DefaultPictureGame("", 6, all) == 0u);
    CHECK(DefaultPictureGame("p2", 6, all) == 1u);
    CHECK(DefaultPictureGame("p7", 6, all) == 0u);
    CHECK(DefaultPictureGame("p999", 6, all).has_value());
    // A folder named by hand is a profile too.
    CHECK(DefaultPictureGame("someone", 6, all) == 0u);
    CHECK(DefaultPictureGame("p", 6, all) == 0u);
  }
  // Only the games that have left pictures; without one there is none (the emblem is drawn then).
  {
    const std::set<size_t> there{2, 4};
    const auto has = [&](size_t game) { return there.contains(game); };
    CHECK(DefaultPictureGame("", 6, has) == 2u);
    CHECK(DefaultPictureGame("p4", 6, has) == 4u);
    CHECK(DefaultPictureGame("p6", 6, has) == 2u);
    CHECK(!DefaultPictureGame("", 6, [](size_t) { return false; }));
    CHECK(!DefaultPictureGame("p2", 0, [](size_t) { return true; }));
  }

  // The name asked for at the first start: a new installation yes, somebody who has data here no.
  {
    CHECK(AsksForName(false, false, false));
    CHECK(!AsksForName(true, false, false));  // an update, the main profile still called "Main profile"
    CHECK(!AsksForName(true, false, true));
    CHECK(AsksForName(true, true, false));  // closed in the middle of the first start: asked again
    CHECK(!AsksForName(true, true, true));
    CHECK(!AsksForName(false, false, true));
  }
  // What counts as data.
  {
    namespace fs = std::filesystem;
    const fs::path base = fs::temp_directory_path() / "coreoflight_profile_rules_test";
    fs::remove_all(base);
    CHECK(!HasPlayerData(base / "Skylanders"));  // not there yet
    fs::create_directories(base / "Skylanders" / "Figures");
    CHECK(!HasPlayerData(base / "Skylanders"));  // only empty folders
    std::ofstream(base / "Skylanders" / "coreoflight.toml") << "[\"Hub\"]\n";
    CHECK(HasPlayerData(base / "Skylanders"));
    fs::remove(base / "Skylanders" / "coreoflight.toml");
    fs::create_directories(base / "Skylanders" / "Giants" / "saves");
    std::ofstream(base / "Skylanders" / "Giants" / "saves" / "slot") << "x";
    CHECK(HasPlayerData(base / "Skylanders"));  // played before without the launcher
    fs::remove_all(base);
  }
  // An empty name is none, and neither is one of spaces.
  {
    CHECK(TrimmedName("").empty());
    CHECK(TrimmedName("   ").empty());
    CHECK(TrimmedName("\t ").empty());
    CHECK(TrimmedName("  Kaos ") == "Kaos");
    CHECK(TrimmedName("Flynn der 2.") == "Flynn der 2.");
    CHECK(FitsInAName("A") && FitsInAName("\xC3\x84") && FitsInAName(" ") && FitsInAName("-"));
    CHECK(!FitsInAName("#") && !FitsInAName(";") && !FitsInAName("\""));
  }

  if (g_failures) {
    std::fprintf(stderr, "%d profile_rules check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("all profile_rules tests passed\n");
  return 0;
}
