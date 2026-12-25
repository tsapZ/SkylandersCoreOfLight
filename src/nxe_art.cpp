#include "nxe_art.h"

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <system_error>
#include <utility>
#include <vector>

#include "imgui.h"
#include "stfs.h"
#include "textures.h"

namespace coreoflight {

namespace fs = std::filesystem;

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
  const auto file = ReadStfsFile(data, name);  // stfs.h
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
