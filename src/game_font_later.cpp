// Swap Force (IGZ 7), SuperChargers and Imaginators (IGZ 9): proximanova-body.igz in essentialui.pak, as in the games' own
// src/game/game_fonts.cpp. Apart from game_font_files.cpp, whose headers name a picture as igz_file.h does.

#include <string>
#include <utility>
#include <vector>

#include "alchemy/iga_archive.h"
#include "alchemy/igz_file.h"
#include "game_font_reader.h"

namespace coreoflight {

static bool IsBodyFont(std::string name) {
  for (char& c : name) c = c >= 'A' && c <= 'Z' ? char(c + 32) : c;
  return name.ends_with("proximanova-body.igz");
}

// An igBitmapFont; each igCharMetricsList holds the glyphs of one page, the igImage2 objects in the same order. The page
// with 32 bits per texel (symbols) is left out.
FontPtr ReadLaterFont(const std::filesystem::path& archive_file) {
  using alchemy::IgzFile;
  constexpr uint32_t kCoverageFormat = 0xF8C753BD;  // 16 bits per texel, the first byte the coverage
  auto archive = alchemy::IgaArchive::Open(archive_file);
  if (!archive) return nullptr;
  for (size_t i = 0; i < archive->size(); ++i) {
    if (!IsBodyFont(archive->name(i))) continue;
    auto data = archive->Read(i);
    if (!data) return nullptr;
    const auto igz = IgzFile::Parse(std::move(*data));
    if (!igz) return nullptr;
    const auto fonts = igz->Objects("igBitmapFont"), lists = igz->Objects("igCharMetricsList");
    if (fonts.empty()) return nullptr;
    const auto images = igz->RawImages();
    const std::vector<uint8_t>& bytes = igz->Bytes();
    auto font = std::make_shared<GameFont>();
    font->size = F32(*igz, fonts.front().first, 0x0C);
    for (size_t n = 0; n < images.size() && n < lists.size(); ++n) {
      const alchemy::RawImage& image = images[n];
      if (image.format_hash != kCoverageFormat || image.width <= 0 || image.height <= 0 || image.width > 4096 ||
          image.height > 4096) {
        continue;
      }
      const uint32_t pitch = (uint32_t(image.width) + 31) & ~31u, rows = (uint32_t(image.height) + 31) & ~31u;
      const uint32_t need = pitch * rows * 2;
      if (image.size < need || image.data > bytes.size() || bytes.size() - image.data < need) continue;
      GameFontPage page;
      page.width = image.width;
      page.height = image.height;
      page.alpha.resize(size_t(page.width) * size_t(page.height));
      for (int y = 0; y < page.height; ++y) {
        for (int x = 0; x < page.width; ++x) {
          page.alpha[size_t(y) * size_t(page.width) + size_t(x)] =
              bytes[image.data + TiledOffset2D(uint32_t(x), uint32_t(y), uint32_t(page.width), 1)];
        }
      }
      const size_t list = lists[n].first;
      const uint32_t count = std::min(igz->Field(list, 0x08), 4096u);
      for (uint32_t k = 0; k < count; ++k) {
        const auto g = igz->Pointer(igz->Field(list, 0x18 + 4 * k));
        if (!g || *g + 0x30 > bytes.size()) continue;
        GameFontGlyph glyph = ReadGlyph(*igz, *g, page);
        glyph.page = int(font->pages.size());
        if (glyph.x < 0 || glyph.y < 0 || glyph.width < 0 || glyph.height < 0) continue;
        font->glyphs.push_back(glyph);
      }
      font->pages.push_back(std::move(page));
    }
    return Finished(std::move(font));
  }
  return nullptr;
}

}  // namespace coreoflight
