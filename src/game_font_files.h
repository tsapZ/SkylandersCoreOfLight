#pragma once

// The bitmap fonts inside the six games' files (game_font.h), the ones the portal menu in each game takes too.

#include <filesystem>
#include <memory>
#include <string_view>

#include "portal_rex/game_font.h"

namespace coreoflight {

// The two fonts of the game `key` (games.h Game::key) from its disc folder, `title` the bold one. Either is null when it
// can't be read or lacks a letter. The later three games' heading fonts do (Swap Force's and Imaginators' have no small
// letters, SuperChargers' no small a and u with dots), so there both are the menu font, its capitals 19 to 22 pixels high.
skylanders::GameFonts ReadGameFonts(std::string_view key, const std::filesystem::path& rom);

// Whether it has A-Z, a-z, 0-9 and German's letters, with every cell inside its page.
bool IsUsableFont(const skylanders::GameFont& font);

// The height of the capital H's ink in pixels, 0 without one. For a font IsUsableFont takes.
float CapHeight(const skylanders::GameFont& font);

}  // namespace coreoflight
