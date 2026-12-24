// shared_graphics.h: the graphics settings of all games at once. Which value a row shows, that only changed rows are
// written, and which games take a value. No files and no window: the games' settings are maps made here.

#include <cstdio>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "shared_graphics.h"

using namespace coreoflight;

static int g_failures = 0;
#define CHECK(cond)                                                        \
  do {                                                                     \
    if (!(cond)) {                                                         \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++g_failures;                                                        \
    }                                                                      \
  } while (0)

using Settings = std::unordered_map<std::string, std::string>;

static std::string ValueOf(const GameSettingsPage& page, const std::string& cvar) {
  for (const GameSetting& s : page.settings) {
    if (s.cvar == kForAllGames + cvar) return s.value;
  }
  return "no such row";
}

// A game's own pages with one row, as SettingsLoader reads them.
static std::shared_ptr<const GameSettings> Pages(const std::string& cvar, std::vector<SettingChoice> options,
                                                 const char* file = "game.toml") {
  auto pages = std::make_shared<GameSettings>();
  pages->config_file = file;
  GameSetting row;
  row.cvar = cvar;
  row.options = std::move(options);
  pages->pages.push_back({"Graphics", "Grafik", {row}});
  return pages;
}

int main() {
  const Settings ssa{{"resolution_scale", "2"}, {"fullscreen", "true"}, {"resolution", ""}, {"vsync", "1"},
                     {"present_cas_additional_sharpness", "0.500000"}};
  const Settings giants{{"resolution_scale", "3"}, {"fullscreen", "true"}, {"resolution", ""}, {"vsync", "true"},
                        {"present_cas_additional_sharpness", "0.5"}};
  const Settings trapteam{{"resolution_scale", "2"}, {"fullscreen", "true"}, {"resolution", "1920x1080"}};
  const std::vector<SharedGame> two = {{"ssa", "Spyro's Adventure", "Spyro's Adventure", &ssa, nullptr},
                                       {"giants", "Giants", "Giants", &giants, nullptr}};
  const std::vector<SharedGame> three = {two[0], two[1], {"trapteam", "Trap Team", "Trap Team", &trapteam, nullptr}};

  // What a row shows: the value all games have, however their files write it.
  {
    const GameSettingsPage page = SharedGraphicsPage(two);
    CHECK(ValueOf(page, "resolution_scale") == kDiffersPerGame);
    CHECK(ValueOf(page, "fullscreen") == "true");
    CHECK(ValueOf(page, "vsync") == "true");
    CHECK(ValueOf(page, "present_cas_additional_sharpness") == "0.5");
    // Not in the files: what the games start with.
    CHECK(ValueOf(page, "frame_rate_limit") == "60");
    CHECK(ValueOf(page, "present_effect") == "fsr");
    // The window size's empty value is a value ("Automatic"), not "different".
    CHECK(ValueOf(page, "resolution").empty());
    CHECK(ValueOf(SharedGraphicsPage(three), "resolution") == kDiffersPerGame);
    // A value in no list (written by hand) shows as it is when all games have it.
    const Settings fast{{"frame_rate_limit", "500"}};
    CHECK(ValueOf(SharedGraphicsPage({{"ssa", "", "", &fast, nullptr}}), "frame_rate_limit") == "500");
    // Left out for a reason (shared_graphics.h).
    for (const char* cvar : {"scene_size", "bloom_strength", "gpu_backend", "monitor", "hd_textures"}) {
      CHECK(ValueOf(page, cvar) == "no such row");
    }
  }

  // Without a game: the defaults, and nothing to write.
  {
    CHECK(ValueOf(SharedGraphicsPage({}), "resolution_scale") == "1");
    const auto changes = SharedGraphicsChanges({{kForAllGames + std::string("vsync"), "false"}}, {});
    CHECK(changes.size() == 1 && changes[0].take.empty() && changes[0].keep.empty());
    CHECK(SharedGraphicsMessage(changes, {}, {}, false) == "No game is set up yet: there is nothing to change.");
  }

  // Only the rows that were changed: the launcher's own settings of the same name and rows still "different" are none.
  {
    CHECK(SharedGraphicsChanges({}, two).empty());
    const auto changes = SharedGraphicsChanges({{"fullscreen", "false"},
                                                {"keybind_a", "Space"},
                                                {kForAllGames + std::string("resolution_scale"), kDiffersPerGame},
                                                {kForAllGames + std::string("resolution"), ""}},
                                               two);
    CHECK(changes.size() == 1);
    if (changes.size() == 1) {
      CHECK(changes[0].row.cvar == "resolution");  // the game's own name and place
      CHECK(changes[0].row.category == "Graphics");
      CHECK(changes[0].row.type == "string");
      CHECK(changes[0].value.empty());
      CHECK(changes[0].take == std::vector<size_t>({0, 1}));
      CHECK(SharedGraphicsMessage(changes, two, {}, false) == "Saved in all 2 games.");
    }
  }

  // A value a game doesn't offer: it keeps its own, and the message says so.
  {
    const std::map<std::string, std::string> saved{{kForAllGames + std::string("frame_rate_limit"), "240"}};
    auto changes = SharedGraphicsChanges(saved, three);
    CHECK(changes.size() == 1 && changes[0].take == std::vector<size_t>({0, 2}));
    CHECK(changes.size() == 1 && changes[0].keep == std::vector<size_t>({1}));
    CHECK(SharedGraphicsMessage(changes, three, {}, false) ==
          "Saved in 2 of 3 games. Frame rate limit 240: Giants doesn't have this value and keeps its own.");
    CHECK(SharedGraphicsMessage(changes, three, NotSaved{.failed = {2}}, false) ==
          "Saved in 1 of 3 games. Frame rate limit 240: Giants doesn't have this value and keeps its own. Not written "
          "(settings file locked?): Trap Team.");
    changes = SharedGraphicsChanges({{kForAllGames + std::string("frame_rate_limit"), "165"}}, three);
    CHECK(changes.size() == 1 && changes[0].keep.empty());

    // What the game says itself counts more than the launcher's own list.
    std::vector<SharedGame> told = three;
    told[1].known = Pages("frame_rate_limit", {{"60", "60", "60"}, {"240", "240", "240"}});
    told[2].known = Pages("frame_rate_limit", {{"60", "60", "60"}});
    changes = SharedGraphicsChanges(saved, told);
    CHECK(changes.size() == 1 && changes[0].take == std::vector<size_t>({0, 1}));
    // A build without the setting keeps out of it; pages that hold only the launcher's own rows say nothing.
    told[1].known = Pages("vsync", {});
    told[2].known = Pages("im_language", {}, "");
    changes = SharedGraphicsChanges(saved, told);
    CHECK(changes.size() == 1 && changes[0].take == std::vector<size_t>({0, 2}));
  }

  // After a save where a game kept its own, the row says "different" again.
  {
    const Settings now60{{"frame_rate_limit", "60"}}, now240{{"frame_rate_limit", "240"}};
    CHECK(SharedGraphicsValue(kForAllGames + std::string("frame_rate_limit"),
                              {{"ssa", "", "", &now240, nullptr}, {"giants", "", "", &now60, nullptr}}) == kDiffersPerGame);
  }

  // What a save didn't reach: a game whose update is running, a locked file, the launcher's own file.
  {
    const auto changes = SharedGraphicsChanges({{kForAllGames + std::string("vsync"), "false"}}, three);
    CHECK(SharedGraphicsMessage(changes, three, NotSaved{.updating = {1}}, false) ==
          "Saved in 2 of 3 games. Not written, update running right now: Giants. Set it again afterwards.");
    CHECK(SharedGraphicsMessage(changes, three, NotSaved{.failed = {0}, .updating = {1}}, false) ==
          "Saved in 1 of 3 games. Not written (settings file locked?): Spyro's Adventure. Not written, update running right "
          "now: Giants. Set it again afterwards.");
    CHECK(SharedGraphicsMessage(changes, three, NotSaved{.own = true}, false) ==
          "The launcher's own settings could not be saved (file locked?). Saved in all 3 games.");
    // The vibration or the keys alone.
    CHECK(SharedGraphicsMessage({}, three, NotSaved{.failed = {2}}, false) ==
          "Saved, but not in every game. Not written (settings file locked?): Trap Team.");
    CHECK(!NotSaved{.own = true}.empty() && NotSaved{}.empty());
  }

  // A value in none of the options stays one the player can go back to, and every game that had it takes it again.
  {
    GameSetting row;
    row.cvar = "resolution";
    row.type = "string";
    row.options = {{"", "Automatic", "Automatisch"}, {"1280x720", "1280x720", "1280x720"}};
    for (const char* known : {"", "1280x720", kDiffersPerGame}) {
      row.value = known;
      KeepValueAsChoice(row);
      CHECK(row.options.size() == 2);
    }
    row.value = "1920x1200";
    KeepValueAsChoice(row);
    KeepValueAsChoice(row);
    CHECK(row.options.size() == 3 && row.options.back().value == "1920x1200" && row.options.back().de == "1920x1200");
    // The same number written differently is no new value.
    row.type = "float";
    row.options = {{"0.5", "More", "Mehr"}};
    row.value = "0.500000";
    KeepValueAsChoice(row);
    CHECK(row.options.size() == 1);

    std::vector<SharedGame> told = three;
    told[0].known = Pages("resolution", {{"1280x720", "", ""}});
    told[1].known = Pages("vsync", {});  // a build without the setting still keeps out of it
    const auto changes = SharedGraphicsChanges({{kForAllGames + std::string("resolution"), "1920x1200"}}, told);
    CHECK(changes.size() == 1 && changes[0].take == std::vector<size_t>({0, 2}));
  }

  if (g_failures) {
    std::fprintf(stderr, "%d shared_graphics check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("all shared_graphics tests passed\n");
  return 0;
}
