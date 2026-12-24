#pragma once

// The graphics settings of all games at once (the owner, 2026-12-23: "why should I configure every single game"): a page
// of the launcher's own settings (hub_settings.h) with the rows of the games' F4 > Graphics and F4 > Frame rate that every
// game has under the same name and with the same values. A row shows what the set-up games have in common; saving writes
// the rows the player changed into every game's settings file, and no other. Each game's own page stays for values of its
// own. No window and no files here (LauncherUi reads and writes them), so tests/shared_graphics_test.cpp needs nothing else.
//
// Left out on purpose: the preset and the base resolution (their sizes differ per game), glow and motion blur (another
// look in each game, not all have them), the extra smooth edges (darkens the picture), HD textures (a pack per game),
// the menus on ultrawide (not finished everywhere), the monitor (each game lists the screens itself), and what is for
// trouble with one graphics card only: graphics accuracy, graphics card, DirectX or Vulkan.

#include <cstddef>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "game_settings.h"

namespace coreoflight {

// A set-up game: its name, its settings file as ReadIni gives it, and the pages it told the launcher itself, if it has
// (they say exactly which values it offers).
struct SharedGame {
  std::string key;  // games.h Game::key
  std::string name_en, name_de;
  const std::unordered_map<std::string, std::string>* settings = nullptr;
  std::shared_ptr<const GameSettings> known;
};

// The page: each row's value as all of `games` have it, kDiffersPerGame while they differ. The rows' cvars carry
// kForAllGames in front (game_settings.h).
GameSettingsPage SharedGraphicsPage(const std::vector<SharedGame>& games);

// What a row with this cvar (kForAllGames in front) shows for `games` now.
std::string SharedGraphicsValue(const std::string& cvar, const std::vector<SharedGame>& games);

// One changed row: what goes into which game's settings file.
struct SharedChange {
  GameSetting row;  // the game's own cvar, its category, type and names
  std::string value;
  std::vector<size_t> take;  // indices into `games`: those that offer the value
  std::vector<size_t> keep;  // those that don't: they keep their own
};
// The rows of this page among what the settings screen saved (SettingsScreen::TakeSaved, only what the player changed).
std::vector<SharedChange> SharedGraphicsChanges(const std::map<std::string, std::string>& saved,
                                                const std::vector<SharedGame>& games);

// What a save didn't reach.
struct NotSaved {
  std::vector<size_t> failed;    // indices into `games`: their settings file couldn't be written
  std::vector<size_t> updating;  // those whose update is running: it puts the settings file back as it was
  bool own = false;              // the launcher's own settings file couldn't be written
  bool empty() const { return failed.empty() && updating.empty() && !own; }
};

// What the player is told after saving: how many games took it, which keep their own value, and what wasn't saved.
// `changes` empty: something else went into the games (the vibration, the keys). Never more than two lines on the
// settings screen: many names become a number, what matters less is left out.
std::string SharedGraphicsMessage(const std::vector<SharedChange>& changes, const std::vector<SharedGame>& games,
                                  const NotSaved& not_saved, bool german);

}  // namespace coreoflight
