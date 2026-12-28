#pragma once

// The launcher's own settings (the owner's wish, 2026-10-22: the library's "only mine" and the
// "I own it" marks as options to switch and save, the menus' language), shown in the same
// settings screen as a game's (settings_ui.h) and saved in Documents\Skylanders\coreoflight.toml,
// line by line like a game's settings file.

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "game_settings.h"
#include "shared_graphics.h"

namespace coreoflight {

struct HubSettings {
  std::string language = "auto";  // "auto" (the system's), or a name of texts::Languages(): "english", "french" ...
  bool figures_only_mine = true;  // the figure library opens on the owner's figures, not all
  bool figures_marks = true;      // Y marks a figure without a file as owned ("Hab ich")
  bool figures_progress = false;  // the library's tabs count the figures owned, "84/120" (#43)
  bool figures_edit = false;      // the library's Edit page (figure_edit_ui.h); off, so it doesn't tempt
  bool title_music = true;        // a game's title music while its card is chosen
  int music_volume = 60;          // its loudness in percent, 0..100 (a colleague found it loud, 2026-10-23)
  bool animations = true;         // screens slide and fade in
  bool fullscreen = false;        // the window fills the screen (F11 / Alt+Enter switch it too)
  bool auto_backup = true;        // the saves copied at a game's start, end and every 60 minutes
  bool auto_update_games = true;  // a game's update found by a check installs without asking (#27)
  bool test_versions = false;     // updates of the testers' round too, a day before everybody else (updates.h IsTestAsset)
  std::string handheld = "auto";  // handheld mode (#39): "auto" (handheld.h DetectHandheld), "on", "off"
  bool setup_done = false;        // the first-run setup (setup_ui.h) finished or skipped
  bool ask_name = false;          // a first start that has no name for the main profile yet (profile_rules.h AsksForName)
  std::string games_dir;          // where the games are and new ones go (the setup or "Spiele-Ordner"); empty: %LOCALAPPDATA%\Programs
  bool old_data_kept = false;     // the old per-game folders were kept when asked (data_move.h): not asked again
  std::string ds3_folder;         // where the 3DS screen looks for the cartridge dumps (ds3_ui.h); empty: Downloads
  std::string font = "auto";      // names and buttons in a game's own font (game_font.h): "auto", a game's key, "plain"
  int coop_mbit = 0;              // online co-op, host: the picture's most Mbit/s for each friend, 0 automatic
  bool coop_show_me = true;       // online co-op: friends see the profile's name and picture (coop_ui.h, its Y)
  // How strongly player 1's and 2's controllers vibrate, 0-100 % (#35): the games' pad_rumble_p1/2
  // (their F4 > Controller), written into every game's settings file when changed here; -1 while
  // not set here (the launcher then shows a game's value).
  int pad_rumble[2] = {-1, -1};
};

// The "Controller" page's index in HubSettingsPages (a click on a pad at the top opens on it).
constexpr int kHubControllerPage = 4;

std::filesystem::path HubSettingsFile();
HubSettings LoadHubSettings();
// The menus' language with these settings, a name of texts::Languages(): for "auto" the system's when there is a file for it,
// else English.
std::string MenuLanguage(const HubSettings& settings);
// Whether the menus are German with these settings.
bool HubGerman(const HubSettings& settings);

// The settings as pages for SettingsScreen, the current values: the launcher's own, then the ones that go into every game
// (graphics, controller, keyboard). `keys`: the keyboard page's values, keybind_* -> the keys every set-up game has
// (empty: they differ; missing: the default). `games`: the set-up games, for the graphics page (shared_graphics.h).
std::shared_ptr<GameSettings> HubSettingsPages(const HubSettings& settings,
                                               const std::map<std::string, std::string>& keys = {},
                                               const std::vector<SharedGame>& games = {});
// The launcher's rows about one game (games.h Game::key), a tab in that game's settings; empty for a game without any.
// They are buttons LauncherUi runs, not settings of the game.
GameSettingsPage OneGameRows(const std::string& key);
// What the "Spiele-Ordner" row shows: the games folder, "Standard: ..." while none is chosen.
void GamesFolderLabels(std::string& en, std::string& de);
// What the "Data folder" row shows: the data folder (games.h SkylandersDir), "Standard: ..."
// for Documents\Skylanders.
void DataFolderLabels(std::string& en, std::string& de);
// What the "Portable data" row shows: "Aus", or "An: <folder>" with the folder
// portable-data.txt is in.
void PortableDataLabels(std::string& en, std::string& de);

}  // namespace coreoflight
