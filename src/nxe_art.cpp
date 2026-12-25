#include "nxe_art.h"

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <optional>
#include <system_error>
#include <utility>
#include <vector>

#include "imgui.h"
#include "stfs.h"
#include "textures.h"

namespace coreoflight {
namespace {

namespace fs = std::filesystem;

// One file of the STFS package (stfs.h) from a disc, whose blocks follow each other (a package written once and never
// changed), or nothing.
std::optional<std::vector<uint8_t>> ReadStfsFile(const std::vector<uint8_t>& d, const std::string& name) {
  const auto header = ReadStfsHeader(d.data(), d.size());
  if (!header) return std::nullopt;
  for (uint32_t b = 0; b < header->table_blocks; ++b) {
    const uint64_t table = header->OffsetOf(header->table_first + b);
    for (uint64_t e = table; e < table + kStfsBlock && e + kStfsEntrySize <= d.size(); e += kStfsEntrySize) {
      const StfsEntry entry = ReadStfsEntry(d.data() + e);
      if (entry.name.empty() || entry.name != name) continue;
      if (entry.size > d.size()) return std::nullopt;
      std::vector<uint8_t> out;
      out.reserve(entry.size);
      for (uint64_t block = entry.first; out.size() < entry.size; ++block) {
        const uint64_t at = header->OffsetOf(block);
        const size_t n = std::min<size_t>(kStfsBlock, entry.size - out.size());
        if (at + n > d.size()) return std::nullopt;
        out.insert(out.end(), d.begin() + at, d.begin() + at + n);
      }
      return out;
    }
  }
  return std::nullopt;
}

}  // namespace

fs::path NxeArt(const fs::path& rom_dir, const fs::path& cache_dir, const std::string& name) {
  std::error_code ec;
  const fs::path package = rom_dir / "nxeart";
  const fs::path cached = cache_dir / name;
  if (!fs::is_regular_file(package, ec)) return {};
  if (fs::is_regular_file(cached, ec) && fs::last_write_time(cached, ec) >= fs::last_write_time(package, ec)) {
    return cached;
  }
  std::ifstream in(package, std::ios::binary);
  const std::vector<uint8_t> data{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
  const auto file = ReadStfsFile(data, name);
  if (!file) return {};
  fs::create_directories(cache_dir, ec);
  const fs::path temp = fs::path(cached) += ".new";
  {
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(file->data()), std::streamsize(file->size()));
    if (!out) return {};
  }
  fs::rename(temp, cached, ec);
  return ec ? fs::path() : cached;
}

namespace {
std::vector<fs::path> g_backgrounds, g_tiles;
}  // namespace

void DrawBackdrop(ImDrawList* dl, float width, float height, const fs::path& picture, bool strong) {
  const ImTextureID texture = picture.empty() ? ImTextureID{} : LoadTexture(picture);
  if (texture) {
    const float scale = std::max(width / 1920.0f, height / 1080.0f);
    const float bw = 1920.0f * scale, bh = 1080.0f * scale;
    dl->AddImage(texture, {(width - bw) * 0.5f, (height - bh) * 0.5f}, {(width + bw) * 0.5f, (height + bh) * 0.5f});
    const int top = strong ? 215 : 170, bottom = strong ? 240 : 225;
    dl->AddRectFilledMultiColor({0, 0}, {width, height}, IM_COL32(10, 22, 60, top), IM_COL32(10, 22, 60, top),
                                IM_COL32(3, 7, 22, bottom), IM_COL32(3, 7, 22, bottom));
  } else {
    dl->AddRectFilledMultiColor({0, 0}, {width, height}, IM_COL32(10, 22, 60, 255), IM_COL32(10, 22, 60, 255),
                                IM_COL32(3, 7, 22, 255), IM_COL32(3, 7, 22, 255));
  }
}

void SetGameBackgrounds(std::vector<fs::path> pictures) { g_backgrounds = std::move(pictures); }

fs::path GameBackground(size_t game) { return game < g_backgrounds.size() ? g_backgrounds[game] : fs::path(); }

void SetGameTiles(std::vector<fs::path> pictures) { g_tiles = std::move(pictures); }

fs::path GameTile(size_t game) { return game < g_tiles.size() ? g_tiles[game] : fs::path(); }

}  // namespace coreoflight
