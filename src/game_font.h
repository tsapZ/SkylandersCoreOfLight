#pragma once

// The games' own lettering for the launcher (an idea of tne5's, 2026-12): the bitmap fonts of an installed game, read
// from the player's files at the launcher's start. Nothing of them is in this repository, and without a game there the
// launcher keeps its usual font. Characters a game's font lacks come from the usual one, glyph by glyph.
//
// Hidden while it is tried out: no row in the settings, only `game_font = "headings"` or `"all"` below ["Hub"] in the
// data folder's coreoflight.toml.

#include <filesystem>
#include <string>
#include <vector>

#include "games.h"
#include "imgui.h"

namespace coreoflight {

enum class GameFontUse {
  kOff,
  kHeadings,  // what is drawn bold: headings, buttons, tabs, the games' and Skylanders' names
  kAll,
};
// "headings" and "all"; anything else is kOff.
GameFontUse GameFontUseOf(const std::string& setting);

// Which file a font came from: the same file fills the gaps of a game's font.
void RememberFontFile(ImFont* font, const std::filesystem::path& file);

// Puts an installed game's font in place of `regular` and `bold` (only `bold` with kHeadings). Without a usable one both
// stay as they are. Before the first frame. True when it changed them.
bool UseGameFont(GameFontUse use, const std::vector<Found>& games, ImFont*& regular, ImFont*& bold);

// Whether UseGameFont took one: the launcher's own heading letters (heading.h) step back for it.
bool GameFontUsed();

}  // namespace coreoflight
