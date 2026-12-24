#include "game_font_files.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "alchemy/iga11_archive.h"
#include "alchemy/iga8_archive.h"
#include "alchemy/igz6_file.h"
#include "alchemy/igz8_file.h"

// The layouts were worked out in the games' own src/game/game_fonts.cpp, which say how; these are the same readers.

namespace coreoflight {
namespace {

namespace fs = std::filesystem;
namespace alchemy = skylanders::alchemy;
using skylanders::GameFont;
using skylanders::GameFontGlyph;
using skylanders::GameFontPage;
using FontPtr = std::shared_ptr<const GameFont>;

// Xbox 360 2D tiling (XGAddress2DTiledOffset): the byte offset of texel (x, y) of a surface `pitch` texels wide with
// 2^log2_bytes bytes per texel.
uint32_t TiledOffset2D(uint32_t x, uint32_t y, uint32_t pitch, uint32_t log2_bytes) {
  pitch = (pitch + 31) & ~31u;
  const uint32_t macro = ((x >> 5) + (y >> 5) * (pitch >> 5)) << (log2_bytes + 7);
  const uint32_t micro = ((x & 7) + ((y & 0xE) << 2)) << log2_bytes;
  const uint32_t off = macro + ((micro & ~0xFu) << 1) + (micro & 0xF) + ((y & 1) << 4);
  return ((off & ~0x1FFu) << 3) + ((y & 16) << 7) + ((off & 0x1C0) << 2) + (((((y & 8) >> 2) + (x >> 3)) & 3) << 6) +
         (off & 0x3F);
}

// The capital H and the first and last row of its cell with ink; null without one.
const GameFontGlyph* InkOfH(const GameFont& font, int* first, int* last) {
  for (const GameFontGlyph& g : font.glyphs) {
    if (g.codepoint != 'H') continue;
    const GameFontPage& page = font.pages[size_t(g.page)];
    *first = -1;
    for (int row = 0; row < g.height; ++row) {
      const uint8_t* line = page.alpha.data() + size_t(g.y + row) * size_t(page.width) + g.x;
      if (std::none_of(line, line + g.width, [](uint8_t a) { return a >= 128; })) continue;
      if (*first < 0) *first = row;
      *last = row;
    }
    return *first < 0 ? nullptr : &g;
  }
  return nullptr;
}

// The finished font, null when it isn't usable. From a line's top to its baseline: the bottom of the H.
FontPtr Finished(std::shared_ptr<GameFont> font) {
  if (!IsUsableFont(*font)) return nullptr;
  int first = 0, last = 0;
  const GameFontGlyph* h = InkOfH(*font, &first, &last);
  if (!h) return nullptr;
  font->ascent = h->y_offset + float(last) + 1;
  return font;
}

// --- Giants (IGZ 6) and Trap Team (IGZ 8): an igBitmapFont in the scene of a permanent archive -----------------------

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

// `read_page` puts the picture `page_name` into a page as coverage, `read_glyphs` the glyphs into the font.
template <typename Archive, typename Igz, typename ReadPage, typename ReadGlyphs>
FontPtr ReadSceneFont(const fs::path& file, std::string_view page_name, ReadPage read_page, ReadGlyphs read_glyphs) {
  auto archive = Archive::Open(file);
  if (!archive) return nullptr;
  const auto scene = archive->Find("level.bld");
  if (!scene) return nullptr;
  auto* a = archive.get();
  const size_t index = *scene;
  auto igz = Igz::Parse([a, index](uint64_t offset, size_t size, uint8_t* out) { return a->Read(index, offset, size, out); },
                        archive->length(index));
  if (!igz) return nullptr;
  const auto fonts = igz->Objects("igBitmapFont");
  if (fonts.empty()) return nullptr;
  const auto images = igz->Images();
  const auto image = std::find_if(images.begin(), images.end(), [&](const auto& i) { return i.name == page_name; });
  if (image == images.end()) return nullptr;
  auto font = std::make_shared<GameFont>();
  font->size = F32(*igz, fonts.front(), 0x0C);
  if (!read_page(*igz, *image, font->pages.emplace_back())) return nullptr;
  read_glyphs(*igz, fonts.front(), *font);
  return Finished(std::move(font));
}

// Giants: "contemp" (85 pixels) and "simple" (45). Both end with a row of the pad's buttons under these characters.
FontPtr ReadGiantsFont(const fs::path& file, std::string_view page_name) {
  using alchemy::Igz6File;
  return ReadSceneFont<alchemy::Iga8Archive, Igz6File>(
      file, page_name,
      [](const Igz6File& igz, const Igz6File::Image& image, GameFontPage& page) {
        const auto rgba = igz.Decode(image);
        if (!rgba || rgba->width <= 0 || rgba->height <= 0) return false;
        page.width = rgba->width;
        page.height = rgba->height;
        page.alpha.resize(size_t(page.width) * size_t(page.height));
        for (size_t i = 0; i < page.alpha.size(); ++i) page.alpha[i] = rgba->pixels[4 * i + 3];
        return true;
      },
      [](const Igz6File& igz, uint64_t object, GameFont& font) {
        static constexpr std::string_view kButtons = "&*<=>[\\]^_`{|}~";
        const auto list = igz.Pointer(igz.Field(object, 0x48));
        const auto items = list ? igz.Pointer(igz.Field(*list, 0x14)) : std::nullopt;
        if (!items) return;
        const uint32_t count = std::min(igz.Field(*list, 0x08), 4096u);
        for (uint32_t k = 0; k < count; ++k) {
          const auto g = igz.Pointer(igz.Field(*items, 4 * k));
          if (!g) continue;
          const GameFontGlyph glyph = ReadGlyph(igz, *g, font.pages.front());
          if (glyph.codepoint < 0x80 && kButtons.find(char(glyph.codepoint)) != std::string_view::npos) continue;
          font.glyphs.push_back(glyph);
        }
      });
}

// Trap Team: "font_002" (110 pixels, bold) and "font_001" (113). A second list holds the button symbols; its characters
// are blank circles in the first one. Each cell's padding is in its advance, on both sides.
FontPtr ReadTrapTeamFont(const fs::path& file, std::string_view page_name) {
  using alchemy::Igz8File;
  return ReadSceneFont<alchemy::Iga11Archive, Igz8File>(
      file, page_name,
      [](const Igz8File& igz, const Igz8File::Image& image, GameFontPage& page) {
        constexpr uint32_t kCoverageFormat = 0x1CB93819;  // 16 bits per texel, the first byte the coverage
        if (image.width <= 0 || image.height <= 0 || image.width > 4096 || image.height > 4096) return false;
        const auto raw = igz.Raw(image);
        const uint32_t pitch = (uint32_t(image.width) + 31) & ~31u, rows = (uint32_t(image.height) + 31) & ~31u;
        if (!raw || raw->format_hash != kCoverageFormat || raw->size < pitch * rows * 2) return false;
        std::vector<uint8_t> pixels(pitch * rows * 2);
        if (!igz.Read(raw->offset, pixels.size(), pixels.data())) return false;
        page.width = image.width;
        page.height = image.height;
        page.alpha.resize(size_t(page.width) * size_t(page.height));
        for (int y = 0; y < page.height; ++y) {
          for (int x = 0; x < page.width; ++x) {
            page.alpha[size_t(y) * size_t(page.width) + size_t(x)] =
                pixels[TiledOffset2D(uint32_t(x), uint32_t(y), uint32_t(page.width), 1)];
          }
        }
        return true;
      },
      [](const Igz8File& igz, uint64_t object, GameFont& font) {
        const auto each = [&](uint32_t field, auto&& take) {
          const auto list = igz.Pointer(igz.Field(object, field));
          if (!list) return;
          const uint32_t count = std::min(igz.Field(*list, 0x08), 4096u);
          for (uint32_t k = 0; k < count; ++k) {
            if (const auto g = igz.Pointer(igz.Field(*list, 0x18 + 4 * k))) take(*g);
          }
        };
        std::unordered_set<uint32_t> symbols;
        each(0x44, [&](uint64_t g) { symbols.insert(igz.Field(g, 0x08) >> 16); });
        const float padding = F32(igz, object, 0x48);
        const float shorter = padding > 0 && padding < 32 ? 2 * padding : 0.0f;
        each(0x40, [&](uint64_t g) {
          GameFontGlyph glyph = ReadGlyph(igz, g, font.pages.front());
          glyph.advance -= shorter;
          if (!symbols.contains(glyph.codepoint)) font.glyphs.push_back(glyph);
        });
      });
}

// --- Spyro's Adventure: textures\<name>.fnt (the glyph table) and <name>.apk (its page) ------------------------------

// `name` in `folder` as it is written there: an unpacked disc has Textures or textures, which matters on Linux.
fs::path Child(const fs::path& folder, const std::string& name) {
  const auto lower = [](std::string s) {
    for (char& c : s) c = c >= 'A' && c <= 'Z' ? char(c + 32) : c;
    return s;
  };
  std::error_code ec;
  if (fs::exists(folder / name, ec)) return folder / name;
  for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
    const std::u8string there = it->path().filename().u8string();
    if (lower(std::string(there.begin(), there.end())) == lower(name)) return it->path();
  }
  return folder / name;
}

std::vector<uint8_t> ReadSmallFile(const fs::path& path) {
  std::error_code ec;
  if (const auto size = fs::file_size(path, ec); ec || size > (32u << 20)) return {};
  std::ifstream in(path, std::ios::binary);
  return std::vector<uint8_t>(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

uint32_t Be32(const std::vector<uint8_t>& b, size_t at) {
  return uint32_t(b[at]) << 24 | uint32_t(b[at + 1]) << 16 | uint32_t(b[at + 2]) << 8 | b[at + 3];
}
int Be16(const std::vector<uint8_t>& b, size_t at) { return b[at] << 8 | b[at + 1]; }

bool ReadSpyroPage(const std::vector<uint8_t>& apk, GameFontPage& page) {
  static constexpr uint8_t kFetch[] = {0xFF, 0xFF, 0, 0, 0xFF, 0xFF, 0, 0}, kPhys[] = {'S', 'Y', 'H', 'P'};
  const auto fetch = std::search(apk.begin(), apk.end(), std::begin(kFetch), std::end(kFetch));
  const auto phys = std::search(apk.begin(), apk.end(), std::begin(kPhys), std::end(kPhys));
  if (fetch == apk.end() || phys == apk.end()) return false;
  const size_t f = size_t(fetch - apk.begin()) + sizeof(kFetch), p = size_t(phys - apk.begin());
  if (f + 12 > apk.size() || p + 20 > apk.size()) return false;
  const uint32_t d2 = Be32(apk, f + 8), offset = Be32(apk, p + 8), size = Be32(apk, p + 16);
  if ((Be32(apk, f + 4) & 0x3F) != 6 /* 8_8_8_8 */ || uint64_t(offset) + size > apk.size()) return false;
  const bool tiled = Be32(apk, f) >> 31;
  page.width = int(d2 & 0x1FFF) + 1;
  page.height = int((d2 >> 13) & 0x1FFF) + 1;
  page.alpha.resize(size_t(page.width) * size_t(page.height));
  for (int y = 0; y < page.height; ++y) {
    for (int x = 0; x < page.width; ++x) {
      const size_t pixel = size_t(y) * size_t(page.width) + size_t(x);
      const size_t at = tiled ? TiledOffset2D(uint32_t(x), uint32_t(y), uint32_t(page.width), 2) : pixel * 4;
      if (at + 4 > size) return false;
      const uint8_t* t = apk.data() + offset + at;  // alpha (with the shadow), then the white letter
      page.alpha[pixel] = uint8_t(t[0] * std::max({t[1], t[2], t[3]}) / 255);
    }
  }
  return true;
}

FontPtr ReadSpyroFont(const fs::path& textures, const std::string& name) {
  const std::vector<uint8_t> fnt = ReadSmallFile(Child(textures, name + ".fnt"));
  if (fnt.size() < 0x0C) return nullptr;
  auto font = std::make_shared<GameFont>();
  if (!ReadSpyroPage(ReadSmallFile(Child(textures, name + ".apk")), font->pages.emplace_back())) return nullptr;
  const GameFontPage& page = font->pages.front();
  const int line = fnt[0x02];
  font->size = float(line);
  GameFontGlyph space;
  space.codepoint = ' ';
  space.advance = float(Be16(fnt, 0x08));
  font->glyphs.push_back(space);
  for (size_t n = 0, at = 0x0C; at + 8 <= fnt.size(); ++n, at += 8) {
    GameFontGlyph g;
    if (n <= size_t('~' - '!')) g.codepoint = uint32_t('!' + n);
    else if (n >= 0xA1 + 33 && n <= 0xFF + 33) g.codepoint = uint32_t(n - 33);
    const int ink = fnt[at + 4], cell = fnt[at + 5];
    g.x = Be16(fnt, at);
    g.y = Be16(fnt, at + 2);
    if (!g.codepoint || !cell || g.x >= page.width || g.y >= page.height) continue;
    g.advance = float(cell);
    g.width = std::min(ink > 0 ? std::min(ink, cell) : cell, page.width - g.x);
    g.height = std::min(line, page.height - g.y);
    font->glyphs.push_back(g);
  }
  return Finished(std::move(font));
}

// The Russian texts put into Spyro's Adventure (its tools/add_russian_language.py) have Cyrillic letters in the places of
// the accented ones.
bool HasRussianFont(const fs::path& rom) {
  const fs::path texts = Child(Child(rom, "text"), "eng");
  std::error_code ec;
  return fs::exists(Child(texts, ".russian-import"), ec) || fs::exists(Child(texts, "global.port.lxb"), ec);
}

}  // namespace

bool IsUsableFont(const GameFont& font) {
  if (!(font.size >= 8 && font.size <= 512)) return false;
  std::unordered_set<uint32_t> there;
  for (const GameFontGlyph& g : font.glyphs) {
    if (g.page < 0 || size_t(g.page) >= font.pages.size()) return false;
    const GameFontPage& page = font.pages[size_t(g.page)];
    if (page.width <= 0 || page.height <= 0 || page.alpha.size() < size_t(page.width) * size_t(page.height)) return false;
    if (g.x < 0 || g.y < 0 || g.width < 0 || g.height < 0 || g.x + g.width > page.width || g.y + g.height > page.height) {
      return false;
    }
    const float most = font.size * 4;
    if (!(std::abs(g.advance) < most && std::abs(g.x_offset) < most && std::abs(g.y_offset) < most)) return false;  // NaN too
    there.insert(g.codepoint);
  }
  for (const auto& [from, to] : {std::pair{'A', 'Z'}, {'a', 'z'}, {'0', '9'}, {' ', ' '}}) {
    for (char c = from; c <= to; ++c) {
      if (!there.contains(uint32_t(c))) return false;
    }
  }
  for (const uint32_t c : {0xC4u, 0xD6u, 0xDCu, 0xE4u, 0xF6u, 0xFCu, 0xDFu}) {
    if (!there.contains(c)) return false;
  }
  return true;
}

float CapHeight(const GameFont& font) {
  int first = 0, last = 0;
  return InkOfH(font, &first, &last) ? float(last - first + 1) : 0.0f;
}

skylanders::GameFonts ReadGameFonts(std::string_view key, const fs::path& rom) {
  skylanders::GameFonts out;
  if (key == "trapteam") {
    out.title = ReadTrapTeamFont(rom / "permanent" / "global.bld", "fonts/360/font_002.png");
    out.body = ReadTrapTeamFont(rom / "permanent" / "bootstrap.bld", "fonts/360/font_001.png");
  } else if (key == "giants") {
    out.title = ReadGiantsFont(rom / "permanent" / "global.bld", "fonts/360/contemp.png");
    out.body = ReadGiantsFont(rom / "permanent" / "bootstrap.bld", "fonts/360/simple.png");
  } else if (key == "ssa" && !HasRussianFont(rom)) {
    out.title = ReadSpyroFont(Child(rom, "textures"), "ltnob");
    out.body = ReadSpyroFont(Child(rom, "textures"), "bleeker");
  }
  return out;
}

}  // namespace coreoflight
