#pragma once

// The games' own lettering for the launcher (an idea of tne5's, 2026-12): the bitmap fonts of an installed game, read
// from the player's files at the launcher's start. Nothing of them is in this repository, and without a game there the
// launcher keeps its usual font. Characters a game's font lacks come from the usual one, glyph by glyph.
//
// Hidden while it is tried out: no row in the settings, only `game_font = "headings"`, `"names"` or `"all"` below
// ["Hub"] in the data folder's coreoflight.toml.

#include <filesystem>
#include <string>
#include <vector>

#include "games.h"
#include "imgui.h"

namespace coreoflight {

enum class GameFontUse {
  kOff,
  kHeadings,  // what is drawn bold: headings, buttons, tabs, the games' and Skylanders' names
  kNames,     // the same without the large headings, which stay the launcher's own letters, but with rows' names (RowFont)
  kAll,
};
// "headings", "names" and "all"; anything else is kOff.
GameFontUse GameFontUseOf(const std::string& setting);

// Which file a font came from: the same file fills the gaps of a game's font.
void RememberFontFile(ImFont* font, const std::filesystem::path& file);

// Puts an installed game's font in place of `regular` and `bold` (only `bold` with kHeadings and kNames). Without a
// usable one both stay as they are. Before the first frame. True when it changed them.
bool UseGameFont(GameFontUse use, const std::vector<Found>& games, ImFont*& regular, ImFont*& bold);

// For the name of a row (a setting, a figure's value): the game's font with kNames, else `regular`. Text that explains is
// drawn with `regular` itself.
ImFont* RowFont(ImFont* regular);

// The game's bold font once UseGameFont took one, else null (also with kNames): headings are drawn with it instead of
// the launcher's own letters (heading.h).
ImFont* GameHeadingFont();
// Where a line's capitals are in it, as shares of the size from the line's top.
constexpr float kGameCapTop = 0.255f, kGameCapBottom = 0.811f;

// The usual font behind a game's one, any other as it is: for the names of keys and buttons (a small Q reads as an O in the
// games' letters).
ImFont* UsualFont(ImFont* font);

}  // namespace coreoflight
