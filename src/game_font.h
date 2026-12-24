#pragma once

// The games' own lettering for the launcher (an idea of tne5's, 2026-12): the bitmap fonts of an installed game, read
// from the player's files at the launcher's start, for everything drawn bold (tabs, buttons, names) and the names of rows.
// The large headings stay the launcher's own letters (heading.h), text that explains stays in the usual font. Nothing of
// the games' fonts is in this repository, and without a game there the launcher keeps its usual font. Characters a game's
// font lacks come from the usual one and the system's (name_font.h), glyph by glyph.
//
// `game_font = false` below ["Hub"] in the data folder's coreoflight.toml turns it off; there is no row for it.

#include <filesystem>
#include <string>
#include <vector>

#include "games.h"
#include "imgui.h"

namespace coreoflight {

// Which file a font came from: the same file fills the gaps of a game's font.
void RememberFontFile(ImFont* font, const std::filesystem::path& file);

// Puts an installed game's font in place of `bold`, and behind RowFont(`regular`). Without a usable one both stay as they
// are. Before the first frame. True when it changed them.
bool UseGameFont(const std::vector<Found>& games, ImFont* regular, ImFont*& bold);

// For the name of a row (a setting, a figure's value): the game's font once UseGameFont took one, else `regular`. Text that
// explains is drawn with `regular` itself.
ImFont* RowFont(ImFont* regular);

// The usual font behind a game's one, any other as it is: for the names of keys and buttons (a small Q reads as an O in the
// games' letters).
ImFont* UsualFont(ImFont* font);

}  // namespace coreoflight
