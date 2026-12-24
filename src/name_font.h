#pragma once

// Characters the launcher's font lacks (Segoe UI and Noto Sans have no Japanese, Chinese, Korean or Thai, and no star),
// for names the player gave: a profile, a figure, a co-op friend. They come from the fonts the player's system has.
//
// Nothing of it happens before such a character is drawn: then the first of the system's fonts that has it is mapped into
// memory, not read (they are up to 20 MB). A font that is missing or damaged is passed over; without any, the character
// stays the sign it was before.

#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

struct ImFont;

namespace coreoflight {

// Where the system keeps its fonts.
std::vector<std::filesystem::path> SystemFontFolders();

// Puts the fonts of `folders` behind `font`. `log`, when there is one, gets a line for every font file taken.
void AddNameFallback(ImFont* font, bool bold, std::vector<std::filesystem::path> folders = SystemFontFolders(),
                     void (*log)(const std::string&) = nullptr);

// A line's height in ems of the (first) font in a TTF, OTF or TTC file's bytes; 0 for one Dear ImGui can't draw: not a font,
// cut short, or with outlines it doesn't know (the variable Noto Sans CJK's CFF2).
float FontLineInEms(std::span<const uint8_t> file);

}  // namespace coreoflight
