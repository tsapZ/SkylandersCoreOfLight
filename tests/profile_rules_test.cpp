// profile_rules.h: which game's hero a profile without a picture shows. No files and no window.

#include <cstdio>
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

  if (g_failures) {
    std::fprintf(stderr, "%d profile_rules check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("all profile_rules tests passed\n");
  return 0;
}
