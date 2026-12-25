#pragma once

// A game's own settings, as its F4 menu has them (game_settings.cpp): the launcher starts the
// game's exe with --settings_schema=<file> (skylanders-portal settings_schema.h), reads the pages it
// writes and saves changes into the game's settings file, line by line, as the game's menu does.

#include <atomic>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include "settings_file.h"  // WriteGameSetting

namespace coreoflight {

struct Found;

// The launcher's rows that set something in every game (shared_graphics.h) have this in front of the game's cvar: the
// launcher has settings of its own by the same name (fullscreen), and SettingsScreen leaves writing them to LauncherUi.
inline constexpr char kForAllGames[] = "all_games.";
// Such a row's value while the games have different ones; no game takes it, so it is never written.
inline constexpr char kDiffersPerGame[] = "\x01";
inline bool IsForAllGames(std::string_view cvar) { return cvar.starts_with(kForAllGames); }
// The game's own cvar of a row, with or without kForAllGames in front.
inline std::string_view GameCvar(std::string_view cvar) {
  return IsForAllGames(cvar) ? cvar.substr(sizeof(kForAllGames) - 1) : cvar;
}

// Two values of a setting: the same text, or the same number (a game writes its double settings as "0.000000", the
// options say "0").
inline bool SameSettingValue(const std::string& a, const std::string& b) {
  if (a == b) return true;
  char* end_a = nullptr;
  char* end_b = nullptr;
  const double x = std::strtod(a.c_str(), &end_a);
  const double y = std::strtod(b.c_str(), &end_b);
  return !a.empty() && !b.empty() && *end_a == '\0' && *end_b == '\0' && std::fabs(x - y) < 1e-6;
}

struct SettingChoice {
  std::string value, en, de;
};

struct GameSetting {
  std::string cvar;  // empty for a preset
  std::string en, de, help_en, help_de;
  std::string type;      // "bool", "int", "float", "string"; "key": a keyboard key row (key_names.h, #156)
  std::string category;  // the settings file's [header]
  std::string value;     // as the game would start with it
  bool restart = false;
  bool buttons = false;  // the options are controller button combinations
  // A bool setting this one needs on (its cvar), else it is greyed and can't be changed: the
  // keyboard's player with the keyboard off. Empty: always.
  std::string enabled_by;
  // A bool setting this one needs on to be listed at all (its cvar): the cheats behind "Show cheats", as in the
  // game's own menu. Looked at when the screen opens. Empty: always listed.
  std::string shown_by;
  std::vector<SettingChoice> options;
  // A slider from slider_min to slider_max (an "int" without options, the launcher's own settings:
  // the music volume) when slider_max > slider_min; its value shows with slider_unit (" %").
  int slider_min = 0, slider_max = 0;
  std::string slider_unit;
  // A key row's default keys (Delete puts them back); its value empty while the games differ.
  std::string key_default;
  // A preset: what each option sets, (cvar, value, category, type).
  struct Assignment {
    std::string cvar, value, category, type;
  };
  std::map<std::string, std::vector<Assignment>> presets;
};

// A value in none of the row's options (1920x1200, which the setup wrote from the screen's size) becomes one more, so the
// player can step back to it. Nothing for a preset, a button, "Different per game" (settings_ui.cpp has that) or no value.
inline void KeepValueAsChoice(GameSetting& s) {
  if (s.cvar.empty() || s.options.empty() || s.type == "action" || s.type == "bool" || s.value.empty() ||
      s.value == kDiffersPerGame) {
    return;
  }
  for (const SettingChoice& o : s.options) {
    if (SameSettingValue(o.value, s.value)) return;
  }
  s.options.push_back({s.value, s.value, s.value});
}

// The option of a preset row whose settings are all as they are now (`now` gives a setting's value by its cvar), or
// empty: the row then says "Custom". A frame rate limit of 60 is left out: a game's presets have it only to take back
// the 30 of "As on the console", and "Performance" stays itself at 30 FPS, as in the game's own menu.
template <typename Now>
std::string PresetNow(const GameSetting& preset, const Now& now) {
  for (const auto& [option, assignments] : preset.presets) {
    bool all = !assignments.empty();
    for (const auto& a : assignments) {
      if (a.cvar == "frame_rate_limit" && a.value == "60") continue;
      if (now(a.cvar) != a.value) all = false;
    }
    if (all) return option;
  }
  return {};
}

struct GameSettingsPage {
  std::string en, de;
  std::vector<GameSetting> settings;
};

struct GameSettings {
  std::filesystem::path config_file;
  std::vector<GameSettingsPage> pages;
  bool headings = false;  // a game's own pages: their rows stand under headings (portal/setting_look.h)
  bool plain_picture = false;  // the game knows --plain_picture (skylanders-portal settings_schema.h)
};

// Loads a game's settings pages on a background thread (about 2-3 s: the game starts far enough
// to know them). `state` is 0 while loading, 1 done, -1 failed.
class SettingsLoader {
 public:
  void Start(const Found& game, const std::string& key);
  // Pages that are known already (the launcher's own settings, hub_settings.h): ready at once.
  void SetReady(std::shared_ptr<GameSettings> settings);
  int state() const { return shared_ ? shared_->state.load() : -1; }
  bool started() const { return bool(shared_); }
  std::shared_ptr<GameSettings> settings() const;

 private:
  // Shared with the loading thread, which may outlive a Start of its own (a game found again).
  struct Shared {
    std::atomic<int> state{0};
    std::mutex mutex;
    std::shared_ptr<GameSettings> settings;
  };
  std::shared_ptr<Shared> shared_;
};

}  // namespace coreoflight
