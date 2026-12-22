#pragma once

// A 3DS game's settings for the launcher's settings screen (settings_ui.h), as the Xbox 360 games have theirs. A 3DS game
// keeps them in a small settings.ini in its save folder, written by its own menu (Esc in the game); the launcher changes the
// same file (game_settings.h WriteGameSetting) and leaves out what only makes sense while playing.

#include <filesystem>
#include <memory>
#include <string>

#include "ds3_games.h"
#include "game_settings.h"

namespace coreoflight {

// <data folder>\3DS\<game>\<title id>: where the game keeps its save and its settings.
std::filesystem::path Ds3TitleFolder(const Ds3Game& game);

// Its settings pages with the values in the file, or the game's own defaults. `installed`: its package's version; `newest`: the
// one on GitHub, empty when none is newer. `dumps`, `packages`: the two folders shown on the last page.
std::shared_ptr<GameSettings> Ds3Settings(const Ds3Game& game, const std::string& installed, const std::string& newest,
                                          const std::filesystem::path& dumps, const std::filesystem::path& packages);

// The console's language the game is started with, as the 3DS counts them (1 English, 3 German, ...): the player's choice,
// or the launcher's own. The choice is kept in language.ini beside settings.ini too: the game's own menu writes only the
// lines it knows into settings.ini, so its next save drops this one.
int Ds3Language(const Ds3Game& game, bool german);

// The buttons on that page (SettingsScreen::TakeAction).
inline constexpr char kDs3Update[] = "ds3_update";
inline constexpr char kDs3Folder[] = "ds3_folder";

}  // namespace coreoflight
