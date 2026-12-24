#pragma once

// The bitmap fonts inside three of the games' files (game_font.h): Trap Team's, Giants' and Spyro's Adventure's have
// every letter of English and German, large and small. The later three games' menu font is only 19 to 22 pixels high (its
// capitals), and their heading fonts lack letters, so they aren't read.

#include <filesystem>
#include <memory>
#include <string_view>

#include "portal_rex/game_font.h"

namespace coreoflight {

// The two fonts of the game `key` (games.h Game::key) from its disc folder, `title` the bold one. Either is null when it
// can't be read or lacks a letter.
skylanders::GameFonts ReadGameFonts(std::string_view key, const std::filesystem::path& rom);

// Whether it has A-Z, a-z, 0-9 and German's letters, with every cell inside its page.
bool IsUsableFont(const skylanders::GameFont& font);

// The height of the capital H's ink in pixels, 0 without one. For a font IsUsableFont takes.
float CapHeight(const skylanders::GameFont& font);

}  // namespace coreoflight
