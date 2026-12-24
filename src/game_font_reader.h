#pragma once

// What game_font_files.cpp and game_font_later.cpp share. The igCharMetrics of a glyph is the same in every version.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <memory>

#include "portal_rex/game_font.h"

namespace skylanders::alchemy {}

namespace coreoflight {

namespace alchemy = skylanders::alchemy;
using skylanders::GameFont;
using skylanders::GameFontGlyph;
using skylanders::GameFontPage;
using FontPtr = std::shared_ptr<const GameFont>;

// Xbox 360 2D tiling (XGAddress2DTiledOffset): the byte offset of texel (x, y) of a surface `pitch` texels wide with
// 2^log2_bytes bytes per texel.
inline uint32_t TiledOffset2D(uint32_t x, uint32_t y, uint32_t pitch, uint32_t log2_bytes) {
  pitch = (pitch + 31) & ~31u;
  const uint32_t macro = ((x >> 5) + (y >> 5) * (pitch >> 5)) << (log2_bytes + 7);
  const uint32_t micro = ((x & 7) + ((y & 0xE) << 2)) << log2_bytes;
  const uint32_t off = macro + ((micro & ~0xFu) << 1) + (micro & 0xF) + ((y & 1) << 4);
  return ((off & ~0x1FFu) << 3) + ((y & 16) << 7) + ((off & 0x1C0) << 2) + (((((y & 8) >> 2) + (x >> 3)) & 3) << 6) +
         (off & 0x3F);
}

// The finished font, null when it isn't usable. From a line's top to its baseline: the bottom of the H.
FontPtr Finished(std::shared_ptr<GameFont> font);

// Swap Force's, SuperChargers' and Imaginators' menu font out of its archive (game_font_later.cpp).
FontPtr ReadLaterFont(const std::filesystem::path& archive_file);

template <typename Igz>
float F32(const Igz& igz, uint64_t object, uint32_t field) {
  const uint32_t bits = igz.Field(object, field);
  float value;
  std::memcpy(&value, &bits, 4);
  return value;
}

// An igCharMetrics: the code point, the advance, the cell's offset, its size, its top left in the page (0 to 1).
template <typename Igz>
GameFontGlyph ReadGlyph(const Igz& igz, uint64_t g, const GameFontPage& page) {
  const auto pixels = [&](uint32_t field, int times) {
    const float v = F32(igz, g, field) * float(times);
    return v > -1.0f && v < 65536.0f ? int(std::lround(v)) : -1;  // -1 for a NaN too: IsUsableFont refuses the font
  };
  GameFontGlyph glyph;
  glyph.codepoint = igz.Field(g, 0x08) >> 16;
  glyph.advance = F32(igz, g, 0x0C);
  glyph.x_offset = F32(igz, g, 0x10);
  glyph.y_offset = F32(igz, g, 0x14);
  glyph.x = pixels(0x20, page.width);
  glyph.y = pixels(0x24, page.height);
  glyph.width = std::min(pixels(0x18, 1), page.width - glyph.x);
  glyph.height = std::min(pixels(0x1C, 1), page.height - glyph.y);
  return glyph;
}

}  // namespace coreoflight
