#include "game_font.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <map>
#include <memory>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "game_font_files.h"
#include "hub_log.h"
#include "imgui_internal.h"

namespace coreoflight {
namespace {

using skylanders::GameFont;
using skylanders::GameFontGlyph;
using skylanders::GameFontPage;

constexpr float kReferenceSize = 32.0f;  // as main.cpp loads the usual fonts

// Trap Team's letters are the sharpest (capitals of 60 pixels in both fonts), Giants' have 47 and 27, Spyro's Adventure's
// 31 and 26.
constexpr const char* kBestFirst[] = {"trapteam", "giants", "ssa"};

// The usual fonts' measures as shares of the size: where the baseline is and how high a capital is (their OS/2 and hhea
// tables), and how wide kSample is. A game's font stands on the same line and is as wide, so no text runs out of its place.
struct Measures {
  float baseline, cap, wide_regular, wide_bold;
};
constexpr Measures kSegoe = {0.8114f, 0.5267f, 26.612f, 28.304f}, kNoto = {0.7849f, 0.5242f, 27.717f, 29.149f};
constexpr char32_t kSample[] = U"W\u00E4hle den Ordner mit den Spielst\u00E4nden, die \u00FCbernommen werden sollen. 100 %";
// How much lower or higher than the usual font's the letters may get for that.
constexpr float kLowest = 0.86f, kHighest = 1.08f;

struct Source {
  std::shared_ptr<const GameFont> font;
  std::unordered_map<uint32_t, const GameFontGlyph*> glyphs;
  float scale = 1.0f;     // a pixel of the game's font at size 1
  float baseline = 0.8f;  // from a line's top, at size 1
};
std::map<std::string, Source> g_sources;  // by ImFontConfig::Name: AddFont wants FontLoaderData empty
std::map<ImFont*, std::filesystem::path> g_files;
std::map<ImFont*, ImFont*> g_usual;  // a game's font -> the one it stands for
ImFont *g_heading = nullptr, *g_row = nullptr;

const Source& SourceOf(const ImFontConfig* src) { return *static_cast<const Source*>(src->FontLoaderData); }

// A glyph's cell as `out_w` x `out_h` pixels, the cell starting `left`, `top` pixels into them. Every pixel is the average of
// the page below it, over at least one page pixel (a linear blend where the letter gets larger).
void DrawCell(const GameFontPage& page, const GameFontGlyph& g, float scale, float left, float top, int out_w, int out_h,
              uint8_t* out) {
  const float step = 1.0f / scale, reach = std::max(step, 1.0f) * 0.5f;
  // The shares of the cell's columns or rows in one output pixel.
  struct Share {
    int first = 0;
    std::vector<float> of;
  };
  const auto shares = [&](int count, float before, int cell) {
    std::vector<Share> all{size_t(count)};
    for (int i = 0; i < count; ++i) {
      const float middle = (float(i) + 0.5f - before) * step;
      const int from = std::max(int(std::floor(middle - reach)), 0), to = std::min(int(std::ceil(middle + reach)), cell);
      all[size_t(i)].first = from;
      for (int c = from; c < to; ++c) {
        const float part = std::min(middle + reach, float(c + 1)) - std::max(middle - reach, float(c));
        all[size_t(i)].of.push_back(std::max(part, 0.0f) / (2 * reach));
      }
    }
    return all;
  };
  const std::vector<Share> columns = shares(out_w, left, g.width), rows = shares(out_h, top, g.height);
  for (int y = 0; y < out_h; ++y) {
    for (int x = 0; x < out_w; ++x) {
      float sum = 0;
      const Share &row = rows[size_t(y)], &column = columns[size_t(x)];
      for (size_t r = 0; r < row.of.size(); ++r) {
        const size_t line = size_t(g.y + row.first + int(r)) * size_t(page.width) + size_t(g.x + column.first);
        float along = 0;
        for (size_t c = 0; c < column.of.size(); ++c) along += float(page.alpha[line + c]) * column.of[c];
        sum += along * row.of[r];
      }
      out[size_t(y) * size_t(out_w) + size_t(x)] = uint8_t(std::clamp(sum + 0.5f, 0.0f, 255.0f));
    }
  }
}

bool InitSource(ImFontAtlas*, ImFontConfig* src) {
  const auto it = g_sources.find(src->Name);
  if (it == g_sources.end()) return false;
  src->FontLoaderData = &it->second;
  return true;
}

bool InitBaked(ImFontAtlas*, ImFontConfig* src, ImFontBaked* baked, void*) {
  const float baseline = SourceOf(src).baseline;
  baked->Ascent = ImCeil(baseline * baked->Size);  // as Dear ImGui rounds the usual font's
  baked->Descent = ImFloor((baseline - 1.0f) * baked->Size);
  return true;
}

bool LoadGlyph(ImFontAtlas* atlas, ImFontConfig* src, ImFontBaked* baked, void*, ImWchar codepoint, ImFontGlyph* out,
               float* advance) {
  const Source& source = SourceOf(src);
  const auto it = source.glyphs.find(codepoint);
  if (it == source.glyphs.end()) return false;
  const GameFontGlyph& g = *it->second;
  const float layout = baked->Size * source.scale;
  if (advance) {
    *advance = g.advance * layout;
    return true;
  }
  out->Codepoint = codepoint;
  out->AdvanceX = g.advance * layout;
  if (g.width == 0 || g.height == 0) return true;
  // On whole pixels, or every letter would be blurred twice.
  const float density = src->RasterizerDensity * baked->RasterizerDensity;
  const float x = g.x_offset * layout * density;
  const float y = ((g.y_offset - source.font->ascent) * layout + baked->Ascent) * density;
  const float x0 = std::floor(x), y0 = std::floor(y);
  const int w = std::max(1, int(std::ceil(x + float(g.width) * layout * density) - x0));
  const int h = std::max(1, int(std::ceil(y + float(g.height) * layout * density) - y0));
  const ImFontAtlasRectId pack_id = ImFontAtlasPackAddRect(atlas, w, h);
  if (pack_id == ImFontAtlasRectId_Invalid) return false;
  ImTextureRect* r = ImFontAtlasPackGetRect(atlas, pack_id);
  ImFontAtlasBuilder* builder = atlas->Builder;
  builder->TempBuffer.resize(w * h);
  DrawCell(source.font->pages[size_t(g.page)], g, layout * density, x - x0, y - y0, w, h, builder->TempBuffer.Data);
  out->X0 = x0 / density;
  out->Y0 = y0 / density;
  out->X1 = (x0 + float(w)) / density;
  out->Y1 = (y0 + float(h)) / density;
  out->Visible = true;
  out->PackId = pack_id;
  ImFontAtlasBakedSetFontGlyphBitmap(atlas, baked, src, out, r, builder->TempBuffer.Data, ImTextureFormat_Alpha8, w);
  return true;
}

const ImFontLoader* Loader() {
  static const ImFontLoader loader = [] {
    ImFontLoader l;
    l.Name = "game font";
    l.FontSrcInit = InitSource;
    l.FontSrcDestroy = [](ImFontAtlas*, ImFontConfig* src) { src->FontLoaderData = nullptr; };
    l.FontSrcContainsGlyph = [](ImFontAtlas*, ImFontConfig* src, ImWchar c) { return SourceOf(src).glyphs.contains(c); };
    l.FontBakedInit = InitBaked;
    l.FontBakedLoadGlyph = LoadGlyph;
    return l;
  }();
  return &loader;
}

// `game` as a font, `usual`'s file behind it for the characters it lacks.
ImFont* AddGameFont(const std::shared_ptr<const GameFont>& game, const char* name, ImFont* usual, bool bold) {
  const std::filesystem::path file = g_files.contains(usual) ? g_files[usual] : std::filesystem::path();
  const Measures& like = file.filename().u8string().starts_with(u8"segoe") ? kSegoe : kNoto;
  Source& source = g_sources[name];
  source.font = game;
  source.baseline = like.baseline;
  for (const GameFontGlyph& g : game->glyphs) source.glyphs.emplace(g.codepoint, &g);
  float wide = 0;
  for (const char32_t c : kSample) {
    if (const auto it = source.glyphs.find(uint32_t(c)); it != source.glyphs.end()) wide += it->second->advance;
  }
  const float cap = like.cap / std::max(CapHeight(*game), 1.0f);
  source.scale = std::clamp((bold ? like.wide_bold : like.wide_regular) / std::max(wide, 1.0f), cap * kLowest, cap * kHighest);

  ImFontAtlas* atlas = ImGui::GetIO().Fonts;
  ImFontConfig config;
  std::snprintf(config.Name, sizeof(config.Name), "%s", name);
  config.FontLoader = Loader();
  config.SizePixels = kReferenceSize;
  ImFont* font = atlas->AddFont(&config);
  if (font && !file.empty()) {
    ImFontConfig merge;
    merge.MergeMode = true;
    merge.DstFont = font;
    merge.Flags |= ImFontFlags_NoLoadError;
    const std::u8string u8 = file.u8string();
    atlas->AddFontFromFileTTF(reinterpret_cast<const char*>(u8.c_str()), kReferenceSize, &merge);
#ifdef _WIN32
    // Segoe UI has no Japanese: Windows' own font for it comes last, for profile names. It lies next to Segoe UI.
    const std::filesystem::path japanese = file.parent_path() / (bold ? "YuGothB.ttc" : "YuGothM.ttc");
    if (std::error_code ec; std::filesystem::exists(japanese, ec)) {
      const std::u8string japanese8 = japanese.u8string();
      atlas->AddFontFromFileTTF(reinterpret_cast<const char*>(japanese8.c_str()), kReferenceSize, &merge);
    }
#endif
  }
  return font;
}

}  // namespace

GameFontUse GameFontUseOf(const std::string& setting) {
  return setting == "headings" ? GameFontUse::kHeadings
         : setting == "names"  ? GameFontUse::kNames
         : setting == "all"    ? GameFontUse::kAll
                               : GameFontUse::kOff;
}

void RememberFontFile(ImFont* font, const std::filesystem::path& file) { g_files[font] = file; }

ImFont* GameHeadingFont() { return g_heading; }

ImFont* RowFont(ImFont* regular) { return g_row ? g_row : regular; }

ImFont* UsualFont(ImFont* font) {
  const auto it = g_usual.find(font);
  return it == g_usual.end() ? font : it->second;
}

bool UseGameFont(GameFontUse use, const std::vector<Found>& games, ImFont*& regular, ImFont*& bold) {
  if (use == GameFontUse::kOff || !g_usual.empty()) return false;
  const auto start = std::chrono::steady_clock::now();
  for (const std::string_view key : kBestFirst) {
    for (size_t i = 0; i < games.size() && i < AllGames().size(); ++i) {
      if (key != AllGames()[i].key || games[i].exe.empty() || games[i].rom.empty()) continue;
      const skylanders::GameFonts fonts = ReadGameFonts(key, games[i].rom);
      if (!fonts.title || !fonts.body) {
        HubLog("fonts: none usable in " + std::string(key));
        continue;
      }
      ImFont* title = AddGameFont(fonts.title, "game font, bold", bold, true);
      ImFont* body = use != GameFontUse::kHeadings ? AddGameFont(fonts.body, "game font", regular, false) : regular;
      if (!title || !body) return false;
      g_usual[title] = bold;
      if (body != regular) g_usual[body] = regular;
      bold = title;
      if (use == GameFontUse::kNames) {
        g_row = body;
      } else {
        g_heading = title;
        regular = body;
      }
      ImGui::GetIO().FontDefault = regular;
      const auto took = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start);
      HubLog("fonts: " + std::string(key) + "'s for " + (use == GameFontUse::kAll ? "all text, in " : use == GameFontUse::kNames ? "names and buttons, in " : "the bold text, in ") +
             std::to_string(took.count()) + " ms");
      return true;
    }
  }
  return false;
}

}  // namespace coreoflight
