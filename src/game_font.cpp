#include "game_font.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <utility>

#include "game_font_files.h"
#include "imgui_internal.h"

namespace coreoflight {
namespace {

using skylanders::GameFont;
using skylanders::GameFontGlyph;
using skylanders::GameFontPage;

constexpr float kReferenceSize = 32.0f;  // as main.cpp loads the usual fonts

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

const Source& SourceOf(const ImFontConfig* src) { return *static_cast<const Source*>(src->FontLoaderData); }

// A glyph's cell as `out_w` x `out_h` pixels, the cell starting `left`, `top` pixels into them. Every pixel is the average of
// the page below it, over at least one page pixel (a linear blend where the letter gets larger).
void DrawCell(const GameFontPage& page, const GameFontGlyph& g, float scale, float left, float top, int out_w, int out_h,
              uint8_t* out) {
  const float step = 1.0f / scale, reach = std::max(step, 1.0f) * 0.5f;
  // Enlarged (the later games' letters are small), the blend alone leaves an edge as wide as a page pixel: steeper by as
  // much as the letter grew.
  const float steep = std::clamp(scale, 1.0f, 3.0f);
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
      sum = (sum - 127.5f) * steep + 127.5f;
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

// `game` as a font on the line of `usual` and about as wide.
ImFont* AddGameFont(const std::shared_ptr<const GameFont>& game, const std::string& name, ImFont* usual, bool bold) {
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

  ImFontConfig config;
  std::snprintf(config.Name, sizeof(config.Name), "%s", name.c_str());
  config.FontLoader = Loader();
  config.SizePixels = kReferenceSize;
  return ImGui::GetIO().Fonts->AddFont(&config);
}

// A game's font in Dear ImGui and its characters.
struct Face {
  ImFont* font = nullptr;
  const Source* source = nullptr;
};

// What the background thread hands over; it may still be reading when the launcher has gone on without it.
struct Reading {
  std::mutex mutex;
  bool done = false;
  skylanders::GameFonts fonts;
  long long ms = 0;
};

struct Slot {
  enum class State { kWaiting, kWanted, kReading, kThere, kNone };
  State state = State::kWaiting;
  bool said = false;  // that there is none
  Face bold, row;
  std::shared_ptr<Reading> reading;
};

std::vector<FontDisc> g_discs;
std::vector<Slot> g_slots;  // one for each of them
ImFont *g_regular = nullptr, *g_bold = nullptr;
FontLog g_log;
FontReader g_read;
std::string g_setting = kAutomaticFont;
int g_last = -1;    // the last played game
int g_shared = -1;  // the game whose font the pages of all games have
int g_page = -1;    // the one drawn with now
int g_added = 0;    // so every font has its own name

void Want(int game) {
  if (game >= 0 && g_slots[size_t(game)].state == Slot::State::kWaiting) g_slots[size_t(game)].state = Slot::State::kWanted;
}

// One at a time, they are on the same drive; the one of the pages of all games first.
void ReadNext() {
  int next = -1;
  for (int i = 0; i < int(g_slots.size()); ++i) {
    if (g_slots[size_t(i)].state == Slot::State::kReading) return;
    if (g_slots[size_t(i)].state == Slot::State::kWanted && (next < 0 || i == g_shared)) next = i;
  }
  if (next < 0) return;
  Slot& slot = g_slots[size_t(next)];
  slot.state = Slot::State::kReading;
  slot.reading = std::make_shared<Reading>();
  std::thread([reading = slot.reading, disc = g_discs[size_t(next)], read = g_read] {
    const auto start = std::chrono::steady_clock::now();
    skylanders::GameFonts fonts;
    try {
      fonts = read ? read(disc.key, disc.rom) : ReadGameFonts(disc.key, disc.rom);
    } catch (...) {
      // A damaged file can ask for more memory than there is; out of a thread that would end the launcher, at every start.
      fonts = {};
    }
    const std::lock_guard lock(reading->mutex);
    reading->fonts = std::move(fonts);
    reading->ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
    reading->done = true;
  }).detach();
}

void TakeRead(Slot& slot, const std::string& key) {
  if (slot.state != Slot::State::kReading) return;
  const std::shared_ptr<Reading> reading = slot.reading;
  const std::lock_guard lock(reading->mutex);
  if (!reading->done) return;
  const auto face = [](const std::shared_ptr<const GameFont>& font, ImFont* usual, bool bold) {
    const std::string name = "game font " + std::to_string(++g_added);
    ImFont* added = AddGameFont(font, name, usual, bold);
    return Face{added, &g_sources[name]};
  };
  if (reading->fonts.title && reading->fonts.body) {
    slot.bold = face(reading->fonts.title, g_bold, true);
    slot.row = face(reading->fonts.body, g_regular, false);
  }
  slot.reading.reset();
  const bool there = slot.bold.font && slot.row.font;
  slot.state = there ? Slot::State::kThere : Slot::State::kNone;
  if (g_log && there) g_log("fonts: " + key + " read in " + std::to_string(reading->ms) + " ms");
  if (g_log && !there && !slot.said) g_log("fonts: none usable in " + key + ", the usual one stays");
  slot.said = !there;
}

// The page's face for `text`; `usual` without one, or where it lacks a character.
ImFont* Choose(Face Slot::*which, ImFont* usual, std::string_view text) {
  if (g_page < 0 || size_t(g_page) >= g_slots.size()) return usual;
  const Slot& slot = g_slots[size_t(g_page)];
  if (slot.state != Slot::State::kThere) return usual;
  const Face& face = slot.*which;
  for (const char *at = text.data(), *end = at + text.size(); at < end;) {
    unsigned int c = 0;
    at += ImTextCharFromUtf8(&c, at, end);
    if (c == 0) break;
    if (c != '\n' && c != '\r' && !face.source->glyphs.contains(c)) return usual;
  }
  return face.font;
}

}  // namespace

void RememberFontFile(ImFont* font, const std::filesystem::path& file) { g_files[font] = file; }

void SetGameFonts(std::vector<FontDisc> discs, ImFont* regular, ImFont* bold, FontLog log, FontReader read) {
  const bool same = regular == g_regular && bold == g_bold && discs.size() == g_slots.size();
  g_regular = regular;
  g_bold = bold;
  g_log = std::move(log);
  g_read = std::move(read);
  std::vector<Slot> old = std::exchange(g_slots, std::vector<Slot>(discs.size()));
  for (size_t i = 0; i < discs.size(); ++i) {
    if (!same || g_discs[i].key != discs[i].key || g_discs[i].rom != discs[i].rom) continue;
    g_slots[i] = std::move(old[i]);
    // Its disc may have come in meanwhile.
    if (g_slots[i].state == Slot::State::kNone) g_slots[i].state = Slot::State::kWaiting;
  }
  g_discs = std::move(discs);
  if (!same) g_page = g_shared = -1;
}

int FontGame(int page, std::string_view setting, int last, const std::vector<FontDisc>& discs) {
  const auto there = [&](int game) { return game >= 0 && size_t(game) < discs.size() && !discs[size_t(game)].rom.empty(); };
  if (setting == kPlainFont) return -1;
  if (page >= 0) return there(page) ? page : -1;
  int first = -1;
  for (int i = int(discs.size()) - 1; i >= 0; --i) {
    if (!there(i)) continue;
    if (discs[size_t(i)].key == setting) return i;
    first = i;
  }
  return there(last) ? last : first;
}

void ChooseGameFont(std::string_view setting, int last) {
  g_setting = setting;
  g_last = last;
  g_page = g_shared = FontGame(kEveryGame, g_setting, g_last, g_discs);
  Want(g_shared);
  for (size_t i = 0; i < g_slots.size(); ++i) TakeRead(g_slots[i], g_discs[i].key);
  ReadNext();
}

bool GameFontsLoading() {
  return std::any_of(g_slots.begin(), g_slots.end(),
                     [](const Slot& s) { return s.state == Slot::State::kWanted || s.state == Slot::State::kReading; });
}

GameFontScope::GameFontScope(int game) : before_(g_page) {
  if (game == kSamePage) return;
  g_page = game < 0 ? g_shared : FontGame(game, g_setting, g_last, g_discs);
  Want(g_page);
}

GameFontScope::~GameFontScope() { g_page = before_; }

ImFont* FontFor(ImFont* font, std::string_view text) {
  return font && font == g_bold ? Choose(&Slot::bold, font, text) : font;
}

ImFont* RowFont(ImFont* regular, std::string_view text) { return Choose(&Slot::row, regular, text); }

}  // namespace coreoflight
