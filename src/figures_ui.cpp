#include "figures_ui.h"
#include "hints.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <set>
#include <string_view>
#include <system_error>
#include <tuple>
#include <utility>
#include <vector>

#include "game_font.h"
#include "game_modes_ui.h"
#include "games.h"
#include "hub_log.h"
#include "launcher_texts.h"
#include "profiles.h"
#include "imgui.h"
#include "launcher_style.h"
#include "mark_groups.h"
#include "nxe_art.h"
#include "platform.h"
#include "portal/figure_catalog.h"
#include "portal/figure_file.h"
#include "portal/imaginator_picture.h"
#include "portal/menu_favourites.h"
#include "portal/shared_files.h"
#include "portal_rex/element_shape.h"
#include "portal_rex/stone_portal.h"
#include "soul_gems.h"
#include "textures.h"

#ifdef _WIN32
#include <windows.h>
#endif

namespace coreoflight {
namespace {

namespace fs = std::filesystem;
namespace sp = skylanders::portal;

ImU32 Rgba(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }

const ImU32 kGold = Rgba(255, 204, 64);
const ImU32 kWhite = Rgba(255, 255, 255);
const ImU32 kDim = Rgba(180, 190, 215);
const ImU32 kPanel = Rgba(24, 30, 70, 235);
const ImU32 kEdge = Rgba(90, 100, 150);

constexpr std::string_view kGames[] = {"Spyro's Adventure", "Giants", "Swap Force", "Trap Team", "SuperChargers",
                                       "Imaginators"};

// A favourite's mark: a gold star on a dark disc, as on the games' portal menu cards
// (skylanders-portal portal_menu.cpp DrawFavouriteStar), so it reads the same in both.
void DrawFavouriteStar(ImDrawList* dl, ImVec2 c, float r, float line) {
  constexpr float kPi = 3.14159265f;
  dl->AddCircleFilled(c, r * 1.3f, Rgba(10, 12, 30, 225), 32);
  ImVec2 pts[10];
  for (int i = 0; i < 10; ++i) {
    const float a = -kPi / 2 + i * kPi / 5.0f;
    const float rr = (i % 2) ? r * 0.42f : r;
    pts[i] = {c.x + std::cos(a) * rr, c.y + std::sin(a) * rr};
  }
  dl->AddConcavePolyFilled(pts, 10, kGold);
  dl->AddPolyline(pts, 10, Rgba(40, 25, 0), ImDrawFlags_Closed, line);
}

// A found Soul Gem's mark: the games' own gem, small: a violet pane with a blue ring in a pale pointed frame, on the
// favourite star's dark disc.
void DrawSoulGem(ImDrawList* dl, ImVec2 c, float r, int alpha = 255) {
  constexpr float kPi = 3.14159265f;
  constexpr int kPoints = 10;
  dl->AddCircleFilled(c, r * 1.3f, Rgba(10, 12, 30, alpha * 225 / 255), 32);
  ImVec2 pts[kPoints * 2];
  for (int i = 0; i < kPoints * 2; ++i) {
    const float a = -kPi / 2 + i * kPi / kPoints;
    const float rr = (i % 2) ? r * 0.88f : r * 1.12f;
    pts[i] = {c.x + std::cos(a) * rr, c.y + std::sin(a) * rr};
  }
  dl->AddConcavePolyFilled(pts, kPoints * 2, Rgba(224, 208, 164, alpha));
  dl->AddCircleFilled(c, r * 0.76f, Rgba(116, 176, 226, alpha), 32);
  dl->AddCircleFilled(c, r * 0.64f, Rgba(98, 44, 214, alpha), 32);
  dl->AddCircleFilled({c.x, c.y - r * 0.06f}, r * 0.40f, Rgba(204, 96, 255, alpha), 24);
}

ImU32 ElementColor(sp::Element e) {
  switch (e) {
    case sp::Element::kMagic: return Rgba(160, 80, 220);
    case sp::Element::kEarth: return Rgba(150, 100, 50);
    case sp::Element::kWater: return Rgba(40, 110, 220);
    case sp::Element::kFire: return Rgba(220, 70, 40);
    case sp::Element::kTech: return Rgba(240, 150, 30);
    case sp::Element::kUndead: return Rgba(110, 120, 130);
    case sp::Element::kLife: return Rgba(70, 170, 60);
    case sp::Element::kAir: return Rgba(120, 200, 240);
    case sp::Element::kLight: return Rgba(250, 220, 90);
    case sp::Element::kDark: return Rgba(80, 50, 110);
    case sp::Element::kKaos: return Rgba(204, 56, 128);  // the portal menu's (Imaginators' Kaos, the Kaos traps)
    default: return Rgba(90, 95, 120);
  }
}

// The colour behind a figure's portrait: its element's, dark, as on the portal menu's.
ImU32 FaceColor(sp::Element e, int alpha) {
  const ImVec4 c = ImGui::ColorConvertU32ToFloat4(ElementColor(e));
  const auto dark = [](float v) { return 0.04f + 0.42f * v; };
  return ImGui::ColorConvertFloat4ToU32({dark(c.x), dark(c.y), dark(c.z), float(alpha) / 255.0f});
}

// The English ones are the library's:
// texts: "Magic", "Earth", "Water", "Fire", "Tech", "Undead", "Life", "Air", "Light", "Dark", "Kaos", "Series"
const char* ElementDe(sp::Element e) {
  switch (e) {
    case sp::Element::kMagic: return "Magie";
    case sp::Element::kEarth: return "Erde";
    case sp::Element::kWater: return "Wasser";
    case sp::Element::kFire: return "Feuer";
    case sp::Element::kTech: return "Technologie";
    case sp::Element::kUndead: return "Gespenster";
    case sp::Element::kLife: return "Leben";
    case sp::Element::kAir: return "Luft";
    case sp::Element::kLight: return "Licht";
    case sp::Element::kDark: return "Schatten";
    case sp::Element::kKaos: return "Kaos";
    default: return "";
  }
}

float TextWidth(ImFont* font, float size, const std::string& text) {
  return FontFor(font, text)->CalcTextSizeA(size, FLT_MAX, 0.0f, text.c_str()).x;
}

void Text(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, ImU32 col, const std::string& text,
          float wrap = 0.0f) {
  dl->AddText(FontFor(font, text), size, pos, col, text.c_str(), nullptr, wrap);
}

// Shortens `text` with "..." to fit `width`.
std::string Utf8(const fs::path& path) {
  const std::u8string text = path.u8string();
  return std::string(text.begin(), text.end());
}

std::string Fit(ImFont* font, float size, std::string text, float width) {
  if (TextWidth(font, size, text) <= width) return text;
  while (!text.empty() && TextWidth(font, size, text + "...") > width) {
    text.pop_back();
    while (!text.empty() && (static_cast<unsigned char>(text.back()) & 0xC0) == 0x80) text.pop_back();
  }
  return text + "...";
}

// A card's left edge `w` wide in `col`, for a card from `a` to `b` with corners of radius `r`: it
// follows the card's own corners. A narrow bar rounded by itself got smaller corners than the card
// and stood out over the card's corners (the owner, 2026-10-26).
void LeftStripe(ImDrawList* dl, ImVec2 a, ImVec2 b, float w, float r, ImU32 col) {
  r = std::min(r, (b.y - a.y) * 0.5f);
  w = std::min(w, r);
  // Where a corner's arc is `w` in from the left: the angle from its centre (between pi/2 and pi).
  constexpr float kPi = 3.14159265f;
  const float t = std::acos((w - r) / r);
  dl->PathArcTo({a.x + r, a.y + r}, r, 2.0f * kPi - t, kPi, 10);
  dl->PathArcTo({a.x + r, b.y - r}, r, kPi, t, 10);
  dl->PathFillConvex(col);
}

// A day as the reader writes it, the same two ways as achievements.h FileTimeDate.
std::string DayText(unsigned day, unsigned month, unsigned year, bool german) {
  char text[32];
  if (german) {
    std::snprintf(text, sizeof(text), "%02u.%02u.%04u", day, month, year);
  } else {
    std::snprintf(text, sizeof(text), "%04u-%02u-%02u", year, month, day);
  }
  return text;
}

// A hint: the controller button or the keyboard key (hints.h), and what it does.
float Hint(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, const char* button, ImU32 col,
           const char* label, const char* key = nullptr) {
  const float x = pos.x + HintGlyph(dl, font, size, pos, button, col, key) + size * 0.4f;
  Text(dl, font, size, {x, pos.y}, kWhite, label);
  HintClickArea({pos.x - size * 0.2f, pos.y - size * 0.25f}, {x + TextWidth(font, size, label) + size * 0.3f, pos.y + size * 1.3f},
                button);  // a click on it presses the button (hints.h)
  return x + TextWidth(font, size, label) + size * 1.2f;
}

std::string Category(std::string_view c, bool german) {
  // The catalog's "Cores" are just the Skylanders (the owner, 2026-10-24: "Kern-Skylander" can
  // simply be "Skylander").
  if (c == "Cores") return german ? "Skylander" : T("Skylanders");
  if (!german) return T(std::string(c));
  // The German words are the discs' own, the newest game's where they differ: "Riesen", "Mini-Skylander", "Kreations-
  // kristalle", "Eons Elite" (Imaginators), "Trap Master", "Swap Force", "LightCore" (Trap Team). No game names a chase
  // variant. The portal menu's BadgeLabel says the same.
  // texts: 0 with 1
  static const std::pair<std::string_view, std::string_view> kDe[] = {
      {"Variants", "Varianten"},     {"Chase Variants", "Seltene Varianten"},
      {"Items", "Magische Objekte"},   {"Sidekicks", "Mini-Skylander"}, {"LightCores", "LightCore"},
      {"Giants", "Riesen"},            {"Swappers", "Swap Force"},    {"Trap Masters", "Trap Masters"},
      {"Traps", "Fallen"},             {"Minis", "Mini-Skylander"},   {"Eon's Elite", "Eons Elite"},
      {"Vehicles", "Fahrzeuge"},       {"Vehicle Variants", "Fahrzeug-Varianten"},
      {"SuperChargers", "SuperChargers"}, {"Senseis", "Sensei"},      {"Sensei Variants", "Sensei-Varianten"},
      {"Villain Senseis", "Schurken-Sensei"}, {"Villain Variants", "Schurken-Varianten"},
      {"Creation Crystals", "Kreationskristalle"},
  };
  for (const auto& [en, de] : kDe) {
    if (c == en) return std::string(de);
  }
  return std::string(c);
}

// A Skylander's, vehicle's or crystal's element, or the one a trap is made for.
sp::Element ElementOf(const sp::SkylanderInfo& info) {
  const sp::Element element = sp::FigureElement(info);
  return element != sp::Element::kNone ? element : sp::TrapElement(info);
}

// Kaos' symbol until Imaginators has left its own (element-kaos.png, since its versions of December 2026): the mark on his
// forehead, six petals, white on a dark blue disc like the game's.
void DrawKaosMark(ImDrawList* dl, ImVec2 c, float r) {
  dl->AddCircleFilled(c, r, Rgba(16, 18, 84), 32);
  skylanders::menu_draw::DrawElementShape(dl, c, r * 0.80f, sp::Element::kKaos, Rgba(232, 240, 250), 0, 0);
}

// The version badge in the menu's language ("Series 2" -> "Serie 2"), as the games' menus have it.
std::string Badge(const std::string& badge, bool german) {
  if (!german) return T(badge);  // "Series 2": the word, and its number as it is
  if (badge.starts_with("Series ")) return "Serie " + badge.substr(7);
  // texts: 0 with 1
  static const std::pair<std::string_view, std::string_view> kDe[] = {
      {"Variant", "Variante"}, {"Chase", "Seltene Variante"}, {"Vehicle", "Fahrzeug"}, {"Trap", "Falle"},
      {"Giant", "Riese"}, {"Swapper", "Swap Force"}, {"Sidekick", "Mini-Skylander"}, {"Eon's Elite", "Eons Elite"},
      {"Vehicle Variant", "Fahrzeug-Variante"}, {"Sensei Variant", "Sensei-Variante"},
      {"Villain Variant", "Schurken-Variante"},
      {"Mini", "Mini-Skylander"}, {"Creation Crystal", "Kreationskristall"}, {"Villain Sensei", "Schurken-Sensei"},
  };
  for (const auto& [en, de] : kDe) {
    if (badge == en) return std::string(de);
  }
  return badge;
}

// A figure file's bytes, read so that a game's save renaming over the file at that moment still works: an ifstream
// opens it on Windows without FILE_SHARE_DELETE, and SaveFigureFileAtomic's rename then fails (code review
// 2026-12-07, with the library's worker reading at launcher start).
std::optional<sp::FigureData> ReadFigureShared(const fs::path& path) {
#ifdef _WIN32
  const HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                               nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE) return std::nullopt;
  sp::FigureData data{};
  DWORD got = 0;
  LARGE_INTEGER size{};
  const bool ok = GetFileSizeEx(h, &size) && size.QuadPart == LONGLONG(data.size()) &&
                  ReadFile(h, data.data(), DWORD(data.size()), &got, nullptr) && got == data.size();
  CloseHandle(h);
  if (!ok) return std::nullopt;
  return data;
#else
  return sp::LoadFigureFile(path);
#endif
}

std::string PlayTime(uint32_t seconds, bool german) {
  char text[48];
  if (seconds >= 3600) {
    std::snprintf(text, sizeof(text), german ? "%u Std. %u Min." : T("%u h %u min"), seconds / 3600, seconds / 60 % 60);
  } else {
    std::snprintf(text, sizeof(text), german ? "%u Min." : T("%u min"), seconds / 60);
  }
  return text;
}

}  // namespace

void FiguresScreen::Init(ImFont* regular, ImFont* bold, bool german) {
  regular_ = regular;
  bold_ = bold;
  german_ = german;
  edit_page_.Init(regular, bold, german);
}

void FiguresScreen::Configure(bool only_mine, bool marks, bool progress, bool edit) {
  // The progress counts every figure of a game, so the library opens on all of them then.
  all_ = !only_mine || progress;
  marks_enabled_ = marks;
  progress_ = progress;
  edit_enabled_ = edit;
}

void FiguresScreen::LoadGems() {
  gems_.clear();
  for (size_t i = 0; i < AllGames().size() && i < std::size(kGames); ++i) {
    const SoulGemList list =
        LoadSoulGems(AllGames()[i], ActiveProfile(), games_ && i < games_->size() ? (*games_)[i].exe : fs::path());
    for (size_t g = 0; g < list.all.size(); ++g) {
      const sp::SkylanderInfo* info =
          list.all[g].has_toy ? sp::FindSkylander(list.all[g].toy, list.all[g].variant) : nullptr;
      if (!info) continue;  // Imaginators' Creation Crystal classes
      Gem gem{std::string(kGames[i])};
      for (const SoulGemSlot& slot : list.slots) {
        const int found = g < slot.found.size() ? slot.found[g] : 0;
        if (found == 1) gem.state = GemState::kFound;
        if (found == 2 && gem.state == GemState::kMissing) gem.state = GemState::kMaybe;
      }
      gems_[sp::FavouriteName(*info)].push_back(std::move(gem));
    }
  }
}

bool FiguresScreen::AnyGameRuns() const {
  if (game_running_) return true;
  if (!games_) return false;
  return std::any_of(games_->begin(), games_->end(), [](const Found& g) { return !g.exe.empty() && GameRuns(g); });
}

bool FiguresScreen::GemFound(const Figure& f) const {
  const auto it = f.character.empty() ? gems_.end() : gems_.find(f.character);
  return it != gems_.end() && std::any_of(it->second.begin(), it->second.end(),
                                          [](const Gem& g) { return g.state == GemState::kFound; });
}

void FiguresScreen::Open(const fs::path& figures_dir, const std::vector<Found>* games) {
  open_ = true;
  if (games) games_ = games;
  LoadGems();
  copying_ = false;
  managing_ = false;
  grouping_ = false;
  editing_ = false;
  figures_dir_ = figures_dir;
  selected_ = 0;
  versions_of_.clear();
  // Each game leaves the pictures it reads from its disc there (skylanders-portal
  // StartFigurePictureCache): looked for again on every open.
  pictures_dirs_ = {figures_dir.parent_path() / "Pictures"};
  if (MainFiguresDir().parent_path() / "Pictures" != pictures_dirs_[0]) {
    pictures_dirs_.push_back(MainFiguresDir().parent_path() / "Pictures");
  }
  pictures_.clear();
  imaginator_pictures_.clear();
  listings_.clear();
  trees_.clear();
  tree_ = false;
  // The hats: each game's hats.txt, read oldest game first so the newest one's names win (and
  // the profile's after the main profile's).
  hats_.clear();
  for (const std::string_view game : kGames) {
    for (size_t root = pictures_dirs_.size(); root-- > 0;) {
      const fs::path dir = pictures_dirs_[root] / fs::path(std::u8string(game.begin(), game.end()));
      std::ifstream in(dir / "hats.txt", std::ios::binary);
      std::string line;
      while (std::getline(in, line)) {
        const size_t tab1 = line.find('\t'), tab2 = line.find('\t', tab1 + 1);
        if (tab1 == std::string::npos || tab2 == std::string::npos) continue;
        const int number = std::atoi(line.substr(0, tab1).c_str());
        if (number <= 0 || number > 0xFFFF) continue;
        Hat hat{line.substr(tab1 + 1, tab2 - tab1 - 1), line.substr(tab2 + 1), {}};
        const fs::path picture = dir / ("hat-" + std::to_string(number) + ".png");
        Hat& known = hats_[uint16_t(number)];
        // A newer game's name, but an older game's picture when the newer one left none:
        // Imaginators names 266 hats and leaves 3 of their pictures, Trap Team 35 of 245, while
        // Swap Force and SuperChargers leave all of theirs.
        hat.picture = Listed(dir, picture.filename()) ? picture : known.picture;
        known = std::move(hat);
      }
    }
  }
  // The element symbols the same way: the newest game's, an older game's for the ones it has none
  // of (Light and Dark come only from Trap Team on, Kaos only from Imaginators).
  element_pictures_.clear();
  kind_pictures_.clear();
  class_pictures_.clear();
  for (const std::string_view game : kGames) {
    for (size_t root = pictures_dirs_.size(); root-- > 0;) {
      const fs::path dir = pictures_dirs_[root] / fs::path(std::u8string(game.begin(), game.end()));
      for (int e = int(sp::Element::kMagic); e <= int(sp::Element::kKaos); ++e) {
        std::string name(sp::ElementName(sp::Element(e)));
        for (char& c : name) c = char(std::tolower(static_cast<unsigned char>(c)));
        const fs::path picture = dir / ("element-" + name + ".png");
        if (Listed(dir, picture.filename())) element_pictures_[e] = picture;
      }
      for (const char* kind : {"swapper", "sensei"}) {
        const fs::path picture = dir / (std::string("kind-") + kind + ".png");
        if (Listed(dir, picture.filename())) kind_pictures_[kind] = picture;
      }
      for (const sp::BattleClass& c : sp::kBattleClasses) {
        const fs::path picture = dir / (std::string("class-") + c.picture + ".png");
        if (Listed(dir, picture.filename())) class_pictures_[c.number] = picture;
      }
    }
  }
  owned_.clear();
  catalog_.clear();
  unreadable_.clear();
  std::set<std::pair<uint16_t, uint16_t>> have;
  // The games' copies of a real toy before they write to it (Figures\real): not a figure file of
  // its own to put on, but the toy is the player's, so it counts as owned (TrapTeamRecomp #22).
  // Creation crystals by their number too: each holds an Imaginator of its own, and three of one shape were one card
  // (auraoflucario991 on Discord, 2026-12-22). 0 for every other toy.
  std::map<std::tuple<uint16_t, uint16_t, uint32_t>, fs::path> real_toys;
  // A real Spyro's Adventure chase toy's copy renamed to its chase name ("Red Drill Sergeant <uid>.dump", Core of
  // Light #219; the games then keep that copy and name): owns the chase figure's card, not its base's.
  std::map<const sp::SkylanderInfo*, fs::path> real_twins;
  // Both filled after the walk from the copies found (sorted out per toy there).
  struct RealCopy {
    fs::path file;
    uint16_t id = 0, variant = 0;
    uint32_t uid = 0;                        // the toy's number: the first four bytes of block 0, low byte first
    const sp::SkylanderInfo* twin = nullptr;  // the chase figure its name makes it, as the games' bridge reads it
  };
  std::vector<RealCopy> real_copies;
  std::set<fs::path> seen;  // file_cache_ keeps these
  std::error_code ec;
  for (fs::recursive_directory_iterator it(figures_dir, ec), end; it != end; it.increment(ec)) {
    if (ec) break;
    if (!it->is_regular_file(ec)) continue;
    seen.insert(it->path());
    if (IsRealToySubpath(it->path())) {
      if (const auto copy = LoadCached(*it)) {
        RealCopy c;
        c.file = it->path();
        c.id = sp::ReadFigureId(*copy);
        c.variant = sp::ReadFigureVariant(*copy);
        c.uid = uint32_t((*copy)[0]) | (uint32_t((*copy)[1]) << 8) | (uint32_t((*copy)[2]) << 16) |
                (uint32_t((*copy)[3]) << 24);  // RealPortalBridge::UidOf (not linked here)
        // As the games' real portal bridge takes a chase copy (real_portal_bridge.cpp Place): a .dump named exactly
        // "<chase name> <this toy's number>" (any case; a " (2)" copy or another number isn't the toy's own), the
        // chase figure asked with the toy's own id and variant.
        const std::u8string stem8 = c.file.stem().u8string();
        const std::string stem(stem8.begin(), stem8.end());
        char number[16];
        std::snprintf(number, sizeof(number), "%08X", c.uid);
        const bool own_number =
            stem.size() > 9 && stem[stem.size() - 9] == ' ' &&
            std::equal(stem.end() - 8, stem.end(), number, [](char a, char b) {
              return std::toupper(static_cast<unsigned char>(a)) == std::toupper(static_cast<unsigned char>(b));
            });
        if (c.file.extension() == ".dump" && own_number) {
          const sp::SkylanderInfo* twin = sp::ChaseTwinOfFile(c.file, c.id, c.variant);
          if (sp::IsMadeChaseTwin(twin)) c.twin = twin;
        }
        real_copies.push_back(std::move(c));
      }
      continue;
    }
    const auto data = LoadCached(*it);
    if (!data) {
      // A damaged Terrafin was missing from the list and nothing said so (Core of Light #351).
      std::string ext = Utf8(it->path().extension());
      for (char& c : ext) c = char(std::tolower(static_cast<unsigned char>(c)));
      if (ext == ".dump" || ext == ".bin" || ext == ".dmp" || ext == ".sky") {
        unreadable_.push_back(Utf8(it->path().filename()));
      }
      continue;
    }
    Figure f;
    f.id = sp::ReadFigureId(*data);
    f.variant = sp::ReadFigureVariant(*data);
    f.file = it->path();
    f.uid = uint32_t((*data)[0]) | (uint32_t((*data)[1]) << 8) | (uint32_t((*data)[2]) << 16) | (uint32_t((*data)[3]) << 24);
    f.owned = true;
    f.stats = sp::ParseFigureStats(*data);
    f.trap = sp::ReadTrapVillain(*data);
    // UTF-8, not path::string(): that throws for a name outside the Windows code page (#60).
    const std::u8string stem8 = it->path().stem().u8string();
    const std::string stem(stem8.begin(), stem8.end());
    if (const sp::SkylanderInfo* info = sp::FindSkylander(f.id, f.variant)) {
      // Another variant than the real toys' (an emulator's own figure: RPCS3 writes 0 for Trap
      // Team's adventure packs, Core of Light #92): the plain version of the character stands for
      // it (its game, lists, picture), under the file's own name, which can say more (a series
      // figure, another trap shape). FigureDisplayName is empty then.
      const std::string shown = sp::FigureDisplayName(*data);
      f.name = shown.empty() ? stem : sp::DisplayName(shown);
      f.variant = info->variant;
      f.game = std::string(info->game);
      f.category = std::string(info->category);
      f.badge = sp::VersionBadge(*info);
      // A chase figure's file ("Chrome Spyro.dump", Core of Light #195): its data is its base's (the same id and
      // variant), the name, category and "Chase" badge its own; picture, element and lists stay the base's.
      if (const sp::SkylanderInfo* twin = sp::ChaseTwinOfFile(it->path(), f.id, f.variant)) {
        f.name = sp::DisplayName(twin->name);
        f.category = std::string(twin->category);
        f.badge = sp::VersionBadge(*twin);
        f.twin = twin;
      }
      f.element = ElementOf(*info);
      f.character = sp::FavouriteName(*info);
    } else {
      f.name = stem;
      f.category = german_ ? "Unbekannt" : T("Unknown");
    }
    // A chase figure's file owns that figure's card, not its base's (Every Skylander lists both).
    if (!f.twin) have.insert({f.id, f.variant});
    owned_.push_back(std::move(f));
  }
  if (!ec) {
    // Files gone from this folder (deleted, moved, a save's temporary file) leave the cache; other folders' stay.
    const std::wstring root = figures_dir.wstring();
    std::lock_guard<std::mutex> lock(cache_mutex_);
    std::erase_if(file_cache_, [&](const auto& kv) {
      return kv.first.wstring().starts_with(root) && !seen.contains(kv.first);
    });
  }
  // The favourites, as the games' portal menu left them (or this screen).
  favourites_ = sp::LoadFavourites(FavouritesFile());
  // The figures the owner marked as owned without a file of them.
  marked_.clear();
  if (marks_enabled_) {
    std::ifstream in(MarksFile(), std::ios::binary);
    std::string line;
    while (std::getline(in, line)) {
      const size_t tab = line.find('\t');
      if (line.empty() || line[0] == '#' || tab == std::string::npos) continue;
      const long id = std::strtol(line.c_str(), nullptr, 10), variant = std::strtol(line.c_str() + tab + 1, nullptr, 10);
      if (id < 0 || id > 0xFFFF || variant < 0 || variant > 0xFFFF) continue;
      marked_.insert({uint16_t(id), uint16_t(variant)});
    }
  }
  for (const auto& [id, variant] : marked_) {
    const sp::SkylanderInfo* info = sp::FindSkylander(id, variant);
    if (!info || have.contains({id, variant})) continue;
    Figure f;
    f.id = id;
    f.variant = variant;
    f.owned = f.marked = true;
    f.name = sp::DisplayName(info->name);
    f.game = std::string(info->game);
    f.category = std::string(info->category);
    f.badge = sp::VersionBadge(*info);
    f.element = ElementOf(*info);
    f.character = sp::FavouriteName(*info);
    owned_.push_back(std::move(f));
  }
  // The real toys' copies per toy, as the bridge decides: with chase copies of one toy the first by name is the one
  // the game uses, and a toy with a chase copy no longer owns its base figure's card through a plain-named copy (the
  // game writes to the chase copy only; code review 2026-12-10: any eight hex digits, a " (2)" copy, a kept plain
  // copy or a second chase name showed cards the game doesn't use).
  std::sort(real_copies.begin(), real_copies.end(),
            [](const RealCopy& a, const RealCopy& b) { return a.file < b.file; });
  std::set<uint32_t> chase_toys;
  for (const RealCopy& c : real_copies) {
    if (c.twin && chase_toys.insert(c.uid).second) real_twins.emplace(c.twin, c.file);
  }
  for (const RealCopy& c : real_copies) {
    if (chase_toys.contains(c.uid)) continue;
    const sp::SkylanderInfo* info = sp::FindSkylander(c.id, c.variant);
    const bool crystal = info && info->category == "Creation Crystals";
    real_toys.emplace(std::tuple{c.id, c.variant, crystal ? c.uid : 0u}, c.file);
  }
  for (const auto& [key, copy] : real_toys) {
    const auto [toy_id, toy_variant, toy_number] = key;  // the number only of a crystal
    const sp::SkylanderInfo* info = sp::FindSkylander(toy_id, toy_variant);
    if (!info) continue;
    // The catalog's version of it, as for the files above.
    const std::pair<uint16_t, uint16_t> plain{info->id, info->variant};
    if (toy_number) {
      // Its own dump in the folder already is its card; another crystal's isn't.
      const uint32_t number = toy_number;
      if (std::any_of(owned_.begin(), owned_.end(), [&](const Figure& mine) {
            return mine.uid == number && mine.id == plain.first;
          })) {
        continue;
      }
    } else if (have.contains(plain)) {
      continue;
    }
    const auto data = sp::LoadFigureFile(copy);
    if (!data) continue;
    if (!toy_number && marked_.contains(plain)) {
      // Marked as owned before the toy was on the portal: its card is there, the copy knows the rest.
      const auto mine = std::find_if(owned_.begin(), owned_.end(), [&](const Figure& m) {
        return m.marked && m.id == plain.first && m.variant == plain.second;
      });
      if (mine != owned_.end()) {
        mine->stats = sp::ParseFigureStats(*data);
        mine->trap = sp::ReadTrapVillain(*data);
      }
      continue;
    }
    Figure f;
    f.id = plain.first;
    f.variant = plain.second;
    f.uid = toy_number;
    f.owned = true;
    f.stats = sp::ParseFigureStats(*data);
    f.trap = sp::ReadTrapVillain(*data);
    const std::string shown = sp::FigureDisplayName(*data);
    f.name = sp::DisplayName(shown.empty() ? info->name : shown);
    f.game = std::string(info->game);
    f.category = std::string(info->category);
    f.badge = sp::VersionBadge(*info);
    f.element = ElementOf(*info);
    f.character = sp::FavouriteName(*info);
    have.insert(plain);
    owned_.push_back(std::move(f));
  }
  for (const auto& [twin, copy] : real_twins) {
    // A figure file of it already owns its card (as `have` does for the plain figures above).
    if (std::any_of(owned_.begin(), owned_.end(), [&](const Figure& mine) { return mine.twin == twin; })) continue;
    const sp::SkylanderInfo* info = sp::ChaseTwinBase(*twin);
    const auto data = info ? sp::LoadFigureFile(copy) : std::nullopt;
    if (!data) continue;
    Figure f;
    f.id = info->id;
    f.variant = info->variant;
    f.owned = true;
    f.stats = sp::ParseFigureStats(*data);
    f.name = sp::DisplayName(twin->name);
    f.game = std::string(info->game);
    f.category = std::string(twin->category);
    f.badge = sp::VersionBadge(*twin);
    f.twin = twin;
    f.element = ElementOf(*info);
    f.character = sp::FavouriteName(*info);
    owned_.push_back(std::move(f));
  }
  // In release order, then by kind of figure as the catalog orders them, then by name.
  auto game_index = [](const std::string& g) {
    for (size_t i = 0; i < std::size(kGames); ++i) {
      if (g == kGames[i]) return int(i);
    }
    return 99;
  };
  std::stable_sort(owned_.begin(), owned_.end(), [&](const Figure& a, const Figure& b) {
    return std::make_pair(game_index(a.game), a.name) < std::make_pair(game_index(b.game), b.name);
  });
  // The mystery chests of one kind share a card with their number, as in the games' portal menu (Core of Light #290: a
  // collection has dozens of each). Two files of one serial number are copies of one chest.
  std::map<uint16_t, std::set<uint32_t>> chest_numbers;
  for (const Figure& f : owned_) {
    if (f.id == sp::kChestId && !f.file.empty()) chest_numbers[f.variant].insert(f.uid);
  }
  std::set<uint16_t> chest_cards;
  std::erase_if(owned_, [&](Figure& f) {
    const auto numbers = f.id == sp::kChestId ? chest_numbers.find(f.variant) : chest_numbers.end();
    if (numbers == chest_numbers.end()) return false;
    if (!chest_cards.insert(f.variant).second) return true;
    f.chests = int(numbers->second.size());
    f.name = sp::ChestCardName(std::move(f.name));
    return false;
  });
  for (const sp::SkylanderInfo& info : sp::AllSkylanders()) {
    if (info.category == "Unreleased") continue;
    Figure f;
    f.id = info.id;
    f.variant = info.variant;
    f.name = sp::DisplayName(info.name);
    f.game = std::string(info.game);
    f.category = std::string(info.category);
    f.badge = sp::VersionBadge(info);
    f.element = ElementOf(info);
    f.character = sp::FavouriteName(info);
    f.owned = have.contains({info.id, info.variant});
    f.marked = !f.owned && marked_.contains({info.id, info.variant});
    f.owned = f.owned || f.marked;
    // The owner's figure of it, the one played furthest if there are several (a chase figure's file is its own).
    auto pick = [&](Figure& card) {
      for (const Figure& mine : owned_) {
        if (mine.id != card.id || mine.variant != card.variant || mine.twin != card.twin) continue;
        if (!card.stats || (mine.stats && mine.stats->xp > card.stats->xp)) {
          card.stats = mine.stats;
          card.file = mine.file;
        }
      }
    };
    pick(f);
    // The player's crystals of this kind: a card each, under the Imaginator's name (their card stood for the one played
    // furthest). Two files of one number are copies of one crystal.
    if (info.category == "Creation Crystals") {
      std::set<uint32_t> numbers;
      for (const Figure& mine : owned_) {
        if (mine.id != f.id || mine.variant != f.variant || mine.marked || !numbers.insert(mine.uid).second) continue;
        Figure card = mine;
        card.another = numbers.size() > 1;
        catalog_.push_back(std::move(card));
      }
      if (!numbers.empty()) continue;
    }
    const Figure base = f;
    catalog_.push_back(std::move(f));
    // Its chase figures after it, like the portal menu's versions (Core of Light #195): Spyro's Adventure's always,
    // the one-off toys known by a file's name only where such a file is.
    std::vector<const sp::SkylanderInfo*> twins;
    for (const sp::SkylanderInfo& twin : sp::ChaseTwins()) {
      if (sp::ChaseTwinBase(twin) == &info) twins.push_back(&twin);
    }
    for (const sp::SkylanderInfo& twin : sp::FileNameTwins()) {
      if (sp::ChaseTwinBase(twin) != &info) continue;
      if (std::any_of(owned_.begin(), owned_.end(), [&](const Figure& mine) { return mine.twin == &twin; })) {
        twins.push_back(&twin);
      }
    }
    for (const sp::SkylanderInfo* twin : twins) {
      Figure t = base;
      t.name = sp::DisplayName(twin->name);
      t.category = std::string(twin->category);
      t.badge = sp::VersionBadge(*twin);
      t.twin = twin;
      t.stats.reset();
      t.file.clear();
      t.marked = false;
      t.owned = std::any_of(owned_.begin(), owned_.end(), [&](const Figure& mine) { return mine.twin == twin; });
      pick(t);
      catalog_.push_back(std::move(t));
    }
  }
}

fs::path FiguresScreen::MarksFile() const { return figures_dir_.parent_path() / "owned.txt"; }

bool FiguresScreen::Listed(const fs::path& dir, const fs::path& name) {
  // On Windows a name matches in any case, as fs::exists did there.
  auto key = [](const fs::path& n) {
#ifdef _WIN32
    std::wstring w = n.wstring();
    for (wchar_t& c : w) {
      if (c >= L'A' && c <= L'Z') c = wchar_t(c - L'A' + L'a');
    }
    return fs::path(w);
#else
    return n;
#endif
  };
  // While a game runs it writes pictures (StartFigurePictureCache): a listing would miss the new ones.
  if (game_running_) {
    std::error_code ec;
    return fs::exists(dir / name, ec);
  }
  auto it = listings_.find(dir);
  if (it == listings_.end()) {
    std::set<fs::path> names;
    std::error_code ec;
    for (fs::directory_iterator e(dir, ec), end; !ec && e != end; e.increment(ec)) {
      names.insert(key(e->path().filename()));
    }
    it = listings_.emplace(dir, std::move(names)).first;
  }
  return it->second.contains(key(name));
}

std::optional<sp::FigureData> FiguresScreen::LoadCached(const fs::directory_entry& entry) {
  // SaveFigureFileAtomic's temporary file ("figure-<hex>.tmp"), caught in the middle of a save: not a figure.
  {
    std::wstring ext = entry.path().extension().wstring();
    for (wchar_t& c : ext) {
      if (c >= L'A' && c <= L'Z') c = wchar_t(c - L'A' + L'a');
    }
    if (ext == L".tmp") return std::nullopt;
  }
  // Size and time come with the directory listing on Windows (no open), from a stat elsewhere; a symlink's are
  // its own there, so its target's are asked for.
  std::error_code ec;
  const bool link = entry.is_symlink(ec);
  const uintmax_t size = link ? fs::file_size(entry.path(), ec) : entry.file_size(ec);
  if (ec) return ReadFigureShared(entry.path());
  const fs::file_time_type written = link ? fs::last_write_time(entry.path(), ec) : entry.last_write_time(ec);
  if (ec) return ReadFigureShared(entry.path());
  {
    std::lock_guard<std::mutex> lock(cache_mutex_);
    const auto it = file_cache_.find(entry.path());
    // Trusted only if the file was already 3 s old when read: a second write within the same tick of a coarse
    // timestamp (2 s on FAT) keeps the time, so a file read right after a write is read again.
    if (it != file_cache_.end() && it->second.size == size && it->second.written == written &&
        it->second.written + std::chrono::seconds(3) <= it->second.read) {
      return it->second.data;
    }
  }
  const fs::file_time_type read = fs::file_time_type::clock::now();
  // Another size is no figure file (LoadFigureFile says the same): not opened at all.
  std::optional<sp::FigureData> data = size == sp::kFigureSize ? ReadFigureShared(entry.path()) : std::nullopt;
  std::lock_guard<std::mutex> lock(cache_mutex_);
  file_cache_[entry.path()] = CachedFile{written, read, size, data};
  return data;
}

void FiguresScreen::Prewarm(const fs::path& figures_dir) {
  if (prewarm_running_) return;
  if (prewarm_.joinable()) prewarm_.join();
  prewarm_running_ = true;
  prewarm_ = std::thread([this, figures_dir] {
    try {
      std::error_code ec;
      for (fs::recursive_directory_iterator it(figures_dir, ec), end; it != end && !stop_prewarm_; it.increment(ec)) {
        if (ec) break;
        if (it->is_regular_file(ec)) LoadCached(*it);
      }
    } catch (...) {
      // Only a read ahead: Open reads the files itself.
    }
    prewarm_running_ = false;
  });
}

FiguresScreen::~FiguresScreen() {
  stop_prewarm_ = true;
  if (prewarm_.joinable()) prewarm_.join();
}

void FiguresScreen::ToggleMark(const Figure& f) {
  const auto key = std::make_pair(f.id, f.variant);  // f is in one of the lists SaveMarks reads again
  if (!marked_.erase(key)) marked_.insert(key);
  if (!SaveMarks()) return;
  // Not a chase card: it has the same id and variant, comes right after, and takes no mark (review).
  Select([&](const Figure& other) { return other.id == key.first && other.variant == key.second && !other.twin; });
}

bool FiguresScreen::SaveMarks() {
  std::string text = "# Skylanders: Core of Light, the figures marked \"I own it\" (id, variant)\n";
  for (const auto& [id, variant] : marked_) text += std::to_string(id) + "\t" + std::to_string(variant) + "\n";
  std::error_code ec;
  fs::create_directories(MarksFile().parent_path(), ec);
  const fs::path temp = fs::path(MarksFile()) += ".new";
  {
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    out << text;
    if (!out) return false;
  }
  fs::rename(temp, MarksFile(), ec);
  const bool written = !ec;
  const int tab = tab_;
  const bool all = all_;
  const std::string versions = versions_of_;
  Open(figures_dir_);
  tab_ = tab;
  all_ = all;
  versions_of_ = versions;
  return written;
}

void FiguresScreen::OpenGroups() {
  groups_.clear();
  CountGroups();
  for (MarkGroup& g : groups_) g.chosen = MarkGroupPlace(g.name) < kMarkGroupsChosen;
  group_at_ = 0;
  message_.clear();
  grouping_ = !groups_.empty();
}

void FiguresScreen::CountGroups() {
  for (MarkGroup& g : groups_) g.total = g.missing = g.marked = 0;
  for (const Figure& f : catalog_) {
    if (f.twin || f.another || (tab_ >= 0 && f.game != kGames[tab_])) continue;
    const sp::SkylanderInfo* info = sp::FindSkylander(f.id, f.variant);
    if (!info) continue;
    const std::string name = MarkGroupOf(*info);
    auto g = std::find_if(groups_.begin(), groups_.end(), [&](const MarkGroup& have) { return have.name == name; });
    if (g == groups_.end()) g = groups_.insert(groups_.end(), MarkGroup{name});
    ++g->total;
    g->missing += f.owned ? 0 : 1;
    g->marked += f.marked ? 1 : 0;
  }
  std::stable_sort(groups_.begin(), groups_.end(), [](const MarkGroup& a, const MarkGroup& b) {
    return MarkGroupPlace(a.name) < MarkGroupPlace(b.name);
  });
}

// Player 1's file of the games' portal menu (skylanders-portal portal_menu.cpp FavouritesFile):
// the launcher stands for the player at the keyboard or the first pad.
fs::path FiguresScreen::FavouritesFile() const { return figures_dir_ / "portal_menu_favourites_p1.txt"; }

bool FiguresScreen::IsFavourite(const Figure& f) const {
  return !f.character.empty() && sp::HasFavourite(favourites_, f.character);
}

void FiguresScreen::ToggleFavourite(const Figure& f) {
  if (f.character.empty()) return;
  // Read again first: a game running meanwhile may have changed it (its portal menu does the same).
  std::vector<std::string> names = sp::LoadFavourites(FavouritesFile());
  const bool added = sp::ToggleFavourite(names, f.character);
  std::error_code ec;
  fs::create_directories(figures_dir_, ec);
  sp::SaveFavourites(FavouritesFile(), names);
  favourites_ = sp::LoadFavourites(FavouritesFile());
  if (sp::HasFavourite(favourites_, f.character) != added) {
    message_ = german_ ? "Die Favoriten lie\xC3\x9F" "en sich nicht speichern." : T("Could not save the favourites.");
  } else {
    message_ = added ? (german_ ? f.character + " ist jetzt ein Favorit." : f.character + T(" is a favourite now."))
                     : (german_ ? f.character + " ist kein Favorit mehr." : f.character + T(" is no longer a favourite."));
  }
  message_until_ = ImGui::GetTime() + 4.0;
  message_kind_ = NoticeKind::kInfo;
}

const fs::path* FiguresScreen::Picture(const Figure& f) {
  // An Imaginator's own picture, as in the games' portal menu (Core of Light #296).
  if (f.uid && f.category == "Creation Crystals") {
    auto it = imaginator_pictures_.find(f.uid);
    if (it == imaginator_pictures_.end()) {
      it = imaginator_pictures_.emplace(f.uid, sp::FindImaginatorPicture(
          FiguresDir(), f.file, f.stats ? f.stats->nickname : std::string(), f.uid)).first;
    }
    if (!it->second.empty()) return &it->second;
  }
  const auto key = std::make_pair(f.id, f.variant);
  auto it = pictures_.find(key);
  if (it == pictures_.end()) {
    fs::path found;
    char name[32];
    std::snprintf(name, sizeof(name), "%u-%u.png", unsigned(f.id), unsigned(f.variant));
    // The figure's own game first (the owner's wish, 2026-10-22: each figure as its own game shows
    // it, as games.cpp FigurePicture does for the cards), then the newest game, which knows the
    // most characters.
    std::vector<std::string_view> games;
    if (const auto* info = skylanders::portal::FindSkylander(f.id, f.variant)) games.push_back(info->game);
    for (size_t i = std::size(kGames); i-- > 0;) games.push_back(kGames[i]);
    for (const std::string_view game : games) {
      for (const fs::path& root : pictures_dirs_) {
        if (!found.empty()) break;
        const fs::path dir = root / fs::path(std::u8string(game.begin(), game.end()));
        if (Listed(dir, name)) found = dir / name;
      }
    }
    it = pictures_.emplace(key, found).first;
  }
  return it->second.empty() ? nullptr : &it->second;
}

const FiguresScreen::UpgradeTree* FiguresScreen::TreeOf(const Figure& f) {
  const auto key = std::make_pair(f.id, f.variant);
  auto it = trees_.find(key);
  if (it != trees_.end()) return it->second.get();
  std::shared_ptr<UpgradeTree> tree;
  char name[48];
  std::snprintf(name, sizeof(name), "upgrades-%u-%u.txt", unsigned(f.id), unsigned(f.variant));
  // The figure's own game first, as for its picture, then the newest. A later game that knows the
  // figure from an older one can leave the path names and the descriptions empty (Imaginators' and
  // SuperChargers' trees of the first games' Skylanders), so the tree with the most text wins, the
  // earlier one in this order on a tie.
  std::vector<std::string_view> games;
  if (const auto* info = skylanders::portal::FindSkylander(f.id, f.variant)) games.push_back(info->game);
  for (size_t i = std::size(kGames); i-- > 0;) games.push_back(kGames[i]);
  size_t best_text = 0;
  for (size_t at = 0; at < pictures_dirs_.size() * games.size(); ++at) {
    const std::string_view game = games[at % games.size()];
    const fs::path dir = pictures_dirs_[at / games.size()] / fs::path(std::u8string(game.begin(), game.end()));
    std::ifstream in(dir / name, std::ios::binary);
    if (!in) continue;
    auto read = std::make_shared<UpgradeTree>();
    std::string line;
    while (std::getline(in, line)) {
      std::vector<std::string> fields;
      for (size_t at = 0;;) {
        const size_t tab = line.find('\t', at);
        fields.push_back(line.substr(at, tab == std::string::npos ? std::string::npos : tab - at));
        if (tab == std::string::npos) break;
        at = tab + 1;
      }
      if (fields[0] == "P" && fields.size() >= 5) {
        read->paths.push_back({std::atoi(fields[1].c_str()), std::atoi(fields[2].c_str()), fields[3], fields[4], {}});
      } else if (fields[0] == "U" && fields.size() >= 7 && !read->paths.empty()) {
        Upgrade up{fields[1], fields[6], uint32_t(std::strtoul(fields[2].c_str(), nullptr, 10)),
                   std::atoi(fields[3].c_str()), std::atoi(fields[4].c_str()), {}};
        if (!fields[5].empty()) up.picture = dir / fields[5];
        read->paths.back().upgrades.push_back(std::move(up));
      }
    }
    if (read->paths.empty()) continue;
    size_t text = 1;
    for (const auto& path : read->paths) {
      text += !path.name.empty() + !path.description.empty();
      for (const auto& up : path.upgrades) text += !up.name.empty() + !up.description.empty();
    }
    if (text > best_text) {
      best_text = text;
      tree = read;
    }
  }
  return (trees_[key] = tree).get();
}

// As the games' details view (skylanders-portal UpgradeOwned): the two paths share their bits,
// which count for the chosen path; the other one's are its alternate bits.
bool FiguresScreen::Owned(const Figure& f, const UpgradePath& path, const Upgrade& up) const {
  if (up.bit < 0) return true;
  if (!f.stats) return false;
  if (path.kind != 2) return (f.stats->upgrades >> up.bit) & 1;
  const int chosen = sp::UpgradePath(*f.stats);
  if (chosen == 0) return false;
  const int bit = chosen == path.number + 1 ? up.bit : up.alternate_bit;
  return bit >= 0 && ((f.stats->upgrades >> bit) & 1);
}

bool FiguresScreen::CanEdit(const Figure& f) const {
  return edit_enabled_ && !f.file.empty() && KindOf(f) == 0 && f.category != "Items";
}

void FiguresScreen::DrawMessage(float width, float u) {
  if (message_.empty() || ImGui::GetTime() >= message_until_) return;
  DrawNotice(ImGui::GetForegroundDrawList(), bold_, regular_, {width - 40 * u, 18 * u}, true, std::min(560 * u, width - 80 * u), u,
             message_kind_, message_);
}

void FiguresScreen::OpenEdit(const Figure& f) {
  const auto say = [&](const std::string& why) {
    message_ = why;
    message_until_ = ImGui::GetTime() + 5.0;
    message_kind_ = NoticeKind::kInfo;
  };
  // A run is only one while its figures come up by playing.
  if (const RunKind run = games_ ? ActiveRunKind(*games_) : RunKind::kNormal; run == RunKind::kSoulGems || run == RunKind::kNuzlocke) {
    say(run == RunKind::kNuzlocke
            ? (german_ ? "Nicht im Nuzlocke-Durchlauf: Da z\xC3\xA4hlt, was du erspielst."
                       : T("Not during a Nuzlocke run: what counts there is what you earn by playing."))
            : (german_ ? "Nicht im Seelenstein-Durchlauf: Da z\xC3\xA4hlt, was du erspielst."
                       : T("Not during a Soul Gem run: what counts there is what you earn by playing.")));
    return;
  }
  FigureEditPage::Subject subject;
  subject.name = f.name;
  subject.id = f.id;
  subject.file = f.file;
  subject.figures_dir = figures_dir_;
  if (const UpgradeTree* tree = TreeOf(f)) {
    // Which of its row an upgrade is, from its bit on the figure (skylanders-portal figure_edit.h).
    const sp::UpgradeLayout layout = sp::UpgradeLayoutOf(f.id);
    for (const UpgradePath& path : tree->paths) {
      if (path.kind == 2 && (path.number < 0 || path.number > 1)) continue;
      if (path.kind == 2) {
        subject.path_names[path.number] = path.name;
        subject.path_descriptions[path.number] = path.description;
      }
      for (const Upgrade& up : path.upgrades) {
        FigureEditPage::Tile tile{sp::UpgradeRow::kBasic, 0, up.name, up.description, up.cost, up.picture};
        int count = 1;
        switch (path.kind) {
          case 1: tile.n = up.bit - 2; count = layout.basic; break;
          case 2:
            tile.row = path.number ? sp::UpgradeRow::kPath2 : sp::UpgradeRow::kPath1;
            tile.n = up.bit - 2 - layout.basic;
            count = layout.path;
            break;
          case 3: tile.row = sp::UpgradeRow::kSoulGem; break;
          case 4: tile.row = sp::UpgradeRow::kWowPow; break;
          default: count = 0; break;  // the attacks it always has
        }
        if (tile.n < 0 || tile.n >= count) continue;
        // A Wow Pow of several parts is one on the figure.
        if (std::any_of(subject.tiles.begin(), subject.tiles.end(),
                        [&](const FigureEditPage::Tile& t) { return t.row == tile.row && t.n == tile.n; })) {
          continue;
        }
        subject.tiles.push_back(std::move(tile));
      }
    }
  }
  for (const auto& [number, hat] : hats_) {
    if (sp::HatExists(number)) subject.hats.push_back({number, hat.name, hat.bonuses, hat.picture});
  }
  subject.portrait = [this, f](ImDrawList* dl, ImVec2 c, float r) {
    dl->AddCircleFilled(c, r + 5, Rgba(14, 20, 48), 64);
    DrawFace(dl, c, r, f, 255, 255);
  };
  subject.locked = [this] { return AnyGameRuns(); };
  if (const std::string why = edit_page_.Open(std::move(subject)); !why.empty()) {
    say(why);
    return;
  }
  message_.clear();
  edit_figure_ = f;
  editing_ = true;
}

// Back where it was opened, the lists read again when the file was written.
void FiguresScreen::CloseEdit() {
  editing_ = false;
  if (!edit_page_.wrote()) return;
  const int tab = tab_, kind = kind_, selected = selected_, scroll = grid_scroll_, tree_index = tree_index_;
  const bool all = all_, tree = tree_;
  const std::string versions = versions_of_;
  const fs::path file = edit_figure_.file;
  Open(figures_dir_);
  tab_ = tab;
  kind_ = kind;
  all_ = all;
  versions_of_ = versions;
  selected_ = selected;
  grid_scroll_ = scroll;
  Select([&](const Figure& other) { return other.file == file; });
  if (!tree) return;
  for (const Figure& other : owned_) {
    if (other.file != file) continue;
    tree_ = true;
    tree_figure_ = other;
    tree_index_ = tree_index;
  }
}

void FiguresScreen::DrawTree(float width, float height, float u) {
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImGuiIO& io = ImGui::GetIO();
  const UpgradeTree* tree = TreeOf(tree_figure_);
  if (!tree || ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false)) {
    tree_ = false;
    return;
  }
  // Every upgrade in order, for the choice.
  std::vector<std::pair<const UpgradePath*, const Upgrade*>> all;
  for (const auto& path : tree->paths) {
    for (const auto& up : path.upgrades) all.emplace_back(&path, &up);
  }
  if (all.empty()) {
    tree_ = false;
    return;
  }
  // Where each drawn upgrade is, for moving through the tree as it looks (below).
  struct Cell {
    int index;
    float x, y;
  };
  std::vector<Cell> cells;
  DrawPageTitle(dl, bold_, regular_, u, tree_figure_.name, german_ ? "Verbesserungen" : T("Upgrades"));
  const float left = 48 * u, top = 86 * u, bottom = PageBottom(height, u);
  const float panel_w = std::min(380 * u, width * 0.3f);
  const float area_w = width - 2 * left - panel_w - 24 * u;
  const float col_w = area_w * 0.5f;
  const float icon = 48 * u, step = std::min(col_w / 4.0f, 110 * u), row_h = 104 * u;
  // The two paths side by side on the right, the rest on the left, as the games draw the tree.
  float y_left = top, y_right = top;
  int index = 0;
  for (const auto& path : tree->paths) {
    const bool right = path.kind == 2;
    const float x0 = left + (right ? col_w : 0.0f);
    float& y = right ? y_right : y_left;
    if (y + row_h > bottom) {  // no room: skip the rest of this column
      index += int(path.upgrades.size());
      continue;
    }
    std::string label = path.name;
    if (label.empty()) {
      switch (path.kind) {
        case 0: label = german_ ? "Angriffe" : T("Attacks"); break;
        case 1: label = german_ ? "Einfache Verbesserungen" : T("Basic upgrades"); break;
        case 3: label = german_ ? "Seelenstein" : T("Soul Gem"); break;
        case 4: label = "Wow Pow"; break;
        default: label = german_ ? "Pfad" : T("Path"); break;
      }
    }
    Text(dl, bold_, 18 * u, {x0, y}, kDim, Fit(bold_, 18 * u, label, col_w - 16 * u));
    for (size_t k = 0; k < path.upgrades.size(); ++k, ++index) {
      const Upgrade& up = path.upgrades[k];
      const float ix = x0 + float(k) * step;
      const ImVec2 a{ix, y + 26 * u}, b{ix + icon, y + 26 * u + icon};
      const bool owned = Owned(tree_figure_, path, up);
      const bool chosen = index == tree_index_;
      cells.push_back({index, a.x, a.y});
      if (io.MousePos.x >= a.x && io.MousePos.x < a.x + step && io.MousePos.y >= a.y && io.MousePos.y < b.y + 30 * u &&
          (io.MouseDelta.x != 0 || io.MouseDelta.y != 0)) {
        tree_index_ = index;
      }
      if (chosen) dl->AddRectFilled({a.x - 5 * u, a.y - 5 * u}, {b.x + 5 * u, b.y + 5 * u}, Rgba(255, 204, 64, 60), 15 * u);
      dl->AddRectFilled(a, b, owned ? Rgba(52, 84, 160) : Rgba(14, 22, 52), 10 * u);
      const ImTextureID texture = up.picture.empty() ? ImTextureID{} : LoadTexture(up.picture);
      if (texture) {
        dl->AddImageRounded(texture, a, b, {0, 0}, {1, 1}, owned ? kWhite : Rgba(255, 255, 255, 80), 10 * u);
      }
      dl->AddRect(a, b, chosen ? kGold : owned ? Rgba(110, 220, 110) : kEdge, 10 * u, 0, (chosen ? 3.0f : 1.5f) * u);
      Text(dl, regular_, 13 * u, {ix, b.y + 4 * u}, owned ? kWhite : Rgba(150, 160, 190),
           Fit(regular_, 13 * u, up.name, step - 8 * u));
    }
    y += row_h;
  }
  // The d-pad moves to the nearest drawn upgrade in its direction: along a path, between the rows
  // and across to the two paths on the right. An upgrade without room on screen isn't chosen.
  if (!cells.empty()) {
    auto at = [&](int index) -> const Cell* {
      for (const Cell& c : cells) {
        if (c.index == index) return &c;
      }
      return nullptr;
    };
    if (!at(tree_index_)) tree_index_ = cells.front().index;
    // The nearest one on the same row (or column) first, so right goes along a path and on to
    // the path beside it; else the nearest in that direction at all.
    auto move = [&](float dx, float dy) {
      const Cell* from = at(tree_index_);
      const Cell* best = nullptr;
      float best_score = 0;
      for (int pass = 0; pass < 2 && !best; ++pass) {
        for (const Cell& c : cells) {
          const float ox = c.x - from->x, oy = c.y - from->y;
          const float along = ox * dx + oy * dy, across = std::abs(ox * dy - oy * dx);
          if (along < 1.0f || (pass == 0 && across > 8 * u)) continue;
          const float score = along + 2.0f * across;
          if (!best || score < best_score) {
            best = &c;
            best_score = score;
          }
        }
      }
      if (best) tree_index_ = best->index;
    };
    auto pressed = [](ImGuiKey k) { return ImGui::IsKeyPressed(k, true); };
    if (pressed(ImGuiKey_LeftArrow) || pressed(ImGuiKey_GamepadDpadLeft) || pressed(ImGuiKey_GamepadLStickLeft)) {
      move(-1, 0);
    }
    if (pressed(ImGuiKey_RightArrow) || pressed(ImGuiKey_GamepadDpadRight) || pressed(ImGuiKey_GamepadLStickRight)) {
      move(1, 0);
    }
    if (pressed(ImGuiKey_UpArrow) || pressed(ImGuiKey_GamepadDpadUp) || pressed(ImGuiKey_GamepadLStickUp)) move(0, -1);
    if (pressed(ImGuiKey_DownArrow) || pressed(ImGuiKey_GamepadDpadDown) || pressed(ImGuiKey_GamepadLStickDown)) {
      move(0, 1);
    }
  }
  // The chosen upgrade: its picture, name, price, whether it is bought, what it does.
  const auto& [path, up] = all[size_t(std::clamp(tree_index_, 0, int(all.size()) - 1))];
  const float px = width - left - panel_w, x = px + 20 * u, w = panel_w - 40 * u;
  dl->AddRectFilled({px, top}, {px + panel_w, bottom}, kPanel, 18 * u);
  dl->AddRect({px, top}, {px + panel_w, bottom}, kEdge, 18 * u, 0, 2 * u);
  float y = top + 18 * u;
  if (!up->picture.empty()) {
    if (const ImTextureID texture = LoadTexture(up->picture)) {
      const float side = 120 * u;
      dl->AddImageRounded(texture, {px + (panel_w - side) * 0.5f, y}, {px + (panel_w + side) * 0.5f, y + side}, {0, 0},
                          {1, 1}, kWhite, 14 * u);
      y += side + 14 * u;
    }
  }
  Text(dl, bold_, 22 * u, {x, y}, kWhite, up->name, w);
  y += 32 * u;
  const bool owned = Owned(tree_figure_, *path, *up);
  std::string status = owned ? (german_ ? "Gekauft" : T("Bought")) : (german_ ? "Noch nicht gekauft" : T("Not bought yet"));
  if (up->cost) status += "  \xC2\xB7  " + GoldAmount(up->cost, german_);
  Text(dl, regular_, 17 * u, {x, y}, owned ? Rgba(110, 220, 110) : kGold, status, w);
  y += 30 * u;
  Text(dl, regular_, 17 * u, {x, y}, kDim, up->description, w);
  const ImVec2 foot = hint_bar_.Begin(dl, width, height, u);
  float hx = foot.x;
  const float hy = foot.y, hs = hint_bar_.Size();
  if (CanEdit(tree_figure_)) {
    hx = Hint(dl, bold_, hs, {hx, hy}, "X", Rgba(50, 120, 220), german_ ? "Bearbeiten" : T("Edit"));
    if (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceLeft, false) || ImGui::IsKeyPressed(ImGuiKey_X, false)) OpenEdit(tree_figure_);
  } else if (edit_enabled_ && tree_figure_.file.empty() && KindOf(tree_figure_) == 0 &&
             (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceLeft, false) || ImGui::IsKeyPressed(ImGuiKey_X, false))) {
    // A real toy: its values come from a game's copy of it, there is no figure file to change.
    message_ = german_ ? "Nur Figurendateien lassen sich bearbeiten. Das hier ist eine echte Figur, ihre Werte liegen auf ihr selbst."
                       : T("Only figure files can be edited. This one is a real toy, its values are on the toy itself.");
    message_until_ = ImGui::GetTime() + 5.0;
    message_kind_ = NoticeKind::kInfo;
  }
  DrawMessage(width, u);
  hx = Hint(dl, bold_, hs, {hx, hy}, "B", Rgba(200, 60, 60), german_ ? "Zur\xC3\xBC" "ck" : T("Back"));
  hint_bar_.End(hx);
}

std::vector<int> FiguresScreen::Tabs() const {
  std::vector<int> tabs = {kTabEvery};
  // The favourites' tab once there is one (as in the games' portal menu), whichever list is shown.
  if (!favourites_.empty()) tabs.push_back(kTabFavourites);
  for (int g = 0; g < int(std::size(kGames)); ++g) tabs.push_back(g);
  return tabs;
}

int FiguresScreen::VersionsOf(const Figure& f, const std::vector<const Figure*>& all) const {
  // The crystals, traps and items stand for themselves.
  const int kind = KindOf(f);
  if (f.character.empty() || (kind != 0 && kind != kKindVehicles)) return 1;
  return int(std::count_if(all.begin(), all.end(), [&](const Figure* other) {
    return other->character == f.character && KindOf(*other) == kind;
  }));
}

template <typename Is>
void FiguresScreen::Select(Is is) {
  const std::vector<const Figure*> shown = Shown();
  for (size_t i = 0; i < shown.size(); ++i) {
    if (is(*shown[i])) {
      selected_ = int(i);
      return;
    }
  }
  // Behind another version on its card.
  for (const Figure* f : Shown(false)) {
    if (!is(*f)) continue;
    for (size_t i = 0; i < shown.size(); ++i) {
      if (!f->character.empty() && shown[i]->character == f->character) {
        selected_ = int(i);
        return;
      }
    }
  }
}

void FiguresScreen::CloseVersions() {
  const std::string name = std::exchange(versions_of_, {});
  selected_ = 0;
  Select([&](const Figure& f) { return f.character == name; });
}

std::vector<const FiguresScreen::Figure*> FiguresScreen::Shown(bool cards) const {
  std::vector<const Figure*> out;
  const auto& list = all_ ? catalog_ : owned_;
  for (const Figure& f : list) {
    if (tab_ == kTabFavourites && !IsFavourite(f)) continue;
    if (tab_ >= 0 && f.game != kGames[tab_]) continue;
    // The favourites are shown together, whatever they are; a game's figures one kind at a time (Kinds).
    if (tab_ != kTabFavourites && KindOf(f) != kind_) continue;
    out.push_back(&f);
  }
  // A game's figures by element, in the games' order (Magic first, Light and Dark last), the
  // characters without one after them, then the crystals, vehicles and traps; within each as the
  // lists are.
  if (tab_ >= 0 && kind_ != kKindItems) {
    std::stable_sort(out.begin(), out.end(), [](const Figure* a, const Figure* b) {
      auto key = [](const Figure* f) {
        const int kind = KindOf(*f);
        return kind ? 100 - kind : f->element == sp::Element::kNone ? 99 : int(f->element);
      };
      return key(a) < key(b);
    });
  }
  if (!versions_of_.empty()) {
    std::erase_if(out, [&](const Figure* f) { return f->character != versions_of_; });
    return out;
  }
  if (!cards) return out;
  // One card per Skylander, where its first version is: of the ones the owner has, the normal one (Spyro, not Dark
  // Spyro) from the earliest game, as in the portal menu (cakemc and auraoflucario991 on Discord, 2026-12-22; before,
  // the one played most).
  const auto better = [](const Figure* a, const Figure* b) {
    const auto rank = [](const Figure* f) {
      const bool special = f->twin || f->category.find("Variants") != std::string::npos ||
                           f->category == "LightCores" || f->category == "Eon's Elite" || f->category == "Unreleased";
      const int game = int(std::find(std::begin(kGames), std::end(kGames), f->game) - std::begin(kGames));
      return std::make_tuple(f->owned, !special, -game, -int(f->variant));
    };
    return rank(a) > rank(b);
  };
  std::map<std::pair<std::string, int>, size_t> at;
  std::vector<const Figure*> one;
  for (const Figure* f : out) {
    const int kind = KindOf(*f);
    if (f->character.empty() || (kind != 0 && kind != kKindVehicles)) {
      one.push_back(f);
      continue;
    }
    const auto [it, first] = at.emplace(std::make_pair(f->character, kind), one.size());
    if (first) one.push_back(f);
    else if (better(f, one[it->second])) one[it->second] = f;
  }
  return one;
}

const sp::BattleClass* FiguresScreen::ClassOf(const Figure& f) {
  if (f.category != "Creation Crystals") return sp::SenseiBattleClass(f.id);
  return f.stats && f.stats->battle_class ? sp::FindBattleClass(*f.stats->battle_class) : nullptr;
}

int FiguresScreen::KindOf(const Figure& f) {
  // By the toy's number, not the category: the never released ones are all under "Unreleased", the chase vehicles
  // under "Chase Variants".
  if (f.category == "Items") return kKindItems;
  if (f.id >= 210 && f.id <= 220) return kKindTraps;
  if (f.id >= 3220 && f.id <= 3241) return kKindVehicles;
  if (f.id >= 680 && f.id <= 699 || f.category == "Creation Crystals") return kKindCrystals;
  return 0;
}

std::vector<int> FiguresScreen::Kinds() const {
  std::vector<int> out;
  if (tab_ == kTabFavourites) return out;
  for (const Figure& f : all_ ? catalog_ : owned_) {
    if (tab_ >= 0 && f.game != kGames[tab_]) continue;
    const int kind = KindOf(f);
    if (std::find(out.begin(), out.end(), kind) == out.end()) out.push_back(kind);
  }
  // The Skylanders first, then crystals, vehicles, traps and the magic items.
  std::sort(out.begin(), out.end(), std::greater<int>());
  return out;
}

void FiguresScreen::DrawFace(ImDrawList* dl, ImVec2 c, float r, const Figure& f, int grey, int alpha) {
  dl->AddCircleFilled(c, r, FaceColor(f.element, alpha), 64);
  const fs::path* picture = Picture(f);
  if (const ImTextureID texture = picture ? LoadTexture(*picture) : ImTextureID{}) {
    DrawRoundPicture(dl, texture, c, r, Rgba(grey, grey, grey, alpha));
    return;
  }
  // No game has left a picture of it: its first letter.
  const std::string initial = f.name.substr(0, 1);
  Text(dl, bold_, r, {c.x - TextWidth(bold_, r, initial) * 0.5f, c.y - r * 0.6f}, Rgba(255, 255, 255, alpha), initial);
}

void FiguresScreen::Draw(float width, float height) {
  const ImGuiIO& io = ImGui::GetIO();
  ImGui::SetNextWindowPos({0, 0});
  ImGui::SetNextWindowSize({width, height});
  ImGui::Begin("figures", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground |
                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus |
                   ImGuiWindowFlags_NoNav);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float u = UiScale(width, height);
  // The favourites' tab goes with the last favourite: back to every game then.
  const std::vector<int> tab_list = Tabs();
  if (std::find(tab_list.begin(), tab_list.end(), tab_) == tab_list.end()) {
    tab_ = kTabEvery;
    selected_ = 0;
  }
  // A game's tab over that game's dashboard background and in its font (kGames is AllGames' order); every game's
  // over the plain blue.
  const GameFontScope font{tab_ >= 0 ? tab_ : kEveryGame};
  DrawBackdrop(dl, width, height, tab_ >= 0 ? GameBackground(size_t(tab_)) : fs::path(), true);
  if (editing_) {
    if (!edit_page_.Draw(width, height, u)) CloseEdit();
    ImGui::End();
    return;
  }
  if (tree_) {
    DrawTree(width, height, u);
    ImGui::End();
    return;
  }
  if (copying_) {
    DrawCopy(width, height, u);
    ImGui::End();
    return;
  }
  if (board_) {
    DrawBoard(width, height, u);
    ImGui::End();
    return;
  }
  if (managing_) {
    DrawManage(width, height, u);
    ImGui::End();
    return;
  }
  if (grouping_) {
    DrawGroups(width, height, u);
    ImGui::End();
    return;
  }
  // L3 / G: whole groups marked in one go (#297).
  if (marks_enabled_ && (ImGui::IsKeyPressed(ImGuiKey_GamepadL3, false) || ImGui::IsKeyPressed(ImGuiKey_G, false))) {
    OpenGroups();
    ImGui::End();
    return;
  }
  // Back / R: the Rangliste of the profile's figures (#13).
  if (ImGui::IsKeyPressed(ImGuiKey_GamepadBack, false) || ImGui::IsKeyPressed(ImGuiKey_R, false)) {
    board_ = true;
    board_scroll_ = 0;
    ImGui::End();
    return;
  }

  auto pressed = [](ImGuiKey k) { return ImGui::IsKeyPressed(k, true); };
  // Every game, the favourites (once there is one), each game, the magic items.
  const int tabs = int(tab_list.size());
  const int tab_at = int(std::find(tab_list.begin(), tab_list.end(), tab_) - tab_list.begin());
  if (pressed(ImGuiKey_GamepadL1) || pressed(ImGuiKey_Q)) {
    tab_ = tab_list[size_t((tab_at + tabs - 1) % tabs)];
    selected_ = 0;
    versions_of_.clear();
  }
  if (pressed(ImGuiKey_GamepadR1) || pressed(ImGuiKey_E)) {
    tab_ = tab_list[size_t((tab_at + 1) % tabs)];
    selected_ = 0;
    versions_of_.clear();
  }
  if (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceLeft, false) || ImGui::IsKeyPressed(ImGuiKey_X, false) ||
      ImGui::IsKeyPressed(ImGuiKey_A, false)) {
    all_ = !all_;
    selected_ = 0;
  }
  if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false)) {
    if (versions_of_.empty()) {
      open_ = false;
    } else {
      CloseVersions();
    }
  }

  // The tabs, plain words: every game, the favourites, each game, the magic items.
  const float left = 48 * u, right = width - 48 * u, bottom = PageBottom(height, u);
  std::vector<PageTab> words;
  for (int i = 0; i < tabs; ++i) {
    const int kind = tab_list[size_t(i)];
    PageTab word{kind == kTabEvery        ? (german_ ? "Alle Spiele" : T("Every game"))
                 : kind == kTabFavourites ? (german_ ? "Favoriten" : T("Favourites"))
                                          : std::string(kGames[kind]),
                 {},
                 kind >= 0 ? kind : kEveryGame};
    // The collection progress (#43, a launcher setting): how many of the tab's figures are owned.
    if (progress_) {
      int have = 0, total = 0;
      for (const Figure& f : catalog_) {
        // The one-off toys known by a file's name are listed only where such a file is: no part of a total.
        if (f.twin && std::any_of(sp::FileNameTwins().begin(), sp::FileNameTwins().end(),
                                  [&](const sp::SkylanderInfo& t) { return &t == f.twin; })) {
          continue;
        }
        if (f.another) continue;
        if (kind >= 0 && f.game != kGames[kind]) continue;
        if (kind == kTabFavourites && !IsFavourite(f)) continue;
        ++total;
        have += f.owned ? 1 : 0;
      }
      word.count = std::to_string(have) + "/" + std::to_string(total);
    }
    words.push_back(std::move(word));
  }
  if (const int clicked = DrawPageTabs(dl, bold_, {left, 26 * u}, right - left, 21 * u, words, int(std::find(tab_list.begin(), tab_list.end(), tab_) - tab_list.begin()), "LB", "RB");
      clicked >= 0) {
    tab_ = tab_list[size_t(clicked)];
    selected_ = 0;
    versions_of_.clear();
  }

  // What the columns show: the Skylanders, or the tab's traps, vehicles or creation crystals (LT / RT, a click).
  const std::vector<int> kinds = Kinds();
  if (!kinds.empty() && std::find(kinds.begin(), kinds.end(), kind_) == kinds.end()) kind_ = kinds.front();
  if (kinds.size() > 1) {
    const int count = int(kinds.size());
    int at = int(std::find(kinds.begin(), kinds.end(), kind_) - kinds.begin());
    const int before = at;
    if (pressed(ImGuiKey_GamepadL2) || pressed(ImGuiKey_PageUp)) at = (at + count - 1) % count;
    if (pressed(ImGuiKey_GamepadR2) || pressed(ImGuiKey_PageDown)) at = (at + 1) % count;
    std::vector<PageTab> names;
    for (const int k : kinds) {
      names.push_back({k == kKindTraps      ? (german_ ? "Fallen" : T("Traps"))
                       : k == kKindVehicles ? (german_ ? "Fahrzeuge" : T("Vehicles"))
                       : k == kKindCrystals ? (german_ ? "Kristalle" : T("Crystals"))
                       : k == kKindItems    ? (german_ ? "Magische Objekte" : T("Magic items"))
                                            : T("Skylanders"),
                       {}});
    }
    if (german_ && kinds.front() == 0) names.front().name = "Skylander";
    if (const int clicked = DrawPageTabs(dl, bold_, {left, 66 * u}, right - left, 17 * u, names, at, "LT", "RT");
        clicked >= 0) {
      at = clicked;
    }
    if (at != before) {
      selected_ = 0;
      versions_of_.clear();
    }
    kind_ = kinds[size_t(at)];
  }

  // The last version deleted or no longer in this list: back to the cards.
  if (!versions_of_.empty() && Shown().empty()) CloseVersions();
  const std::vector<const Figure*> shown = Shown(), every = Shown(false);
  const int n = int(shown.size());
  const float panel_w = std::min(372 * u, width * 0.31f), px = right - panel_w;
  const float top = (kinds.size() > 1 ? 100 : 72) * u, count_y = bottom - 22 * u;
  const float grid_w = px - left - 40 * u;

  // Where each figure stands: a column per element (its symbol above it), or rows from left to right for the favourites
  // and the magic items, which show their names.
  const bool by_element = !kinds.empty() && kind_ != kKindItems && versions_of_.empty();
  struct Column {
    sp::Element element = sp::Element::kNone;
    std::vector<int> figures;
  };
  std::vector<Column> columns;
  if (by_element) {
    for (int e = int(sp::Element::kNone); e <= int(sp::Element::kKaos); ++e) {
      Column column{sp::Element(e), {}};
      for (int i = 0; i < n; ++i) {
        if (int(shown[size_t(i)]->element) == e) column.figures.push_back(i);
      }
      if (!column.figures.empty()) columns.push_back(std::move(column));
    }
    // Those without an element come last.
    if (columns.size() > 1 && columns.front().element == sp::Element::kNone) {
      std::rotate(columns.begin(), columns.begin() + 1, columns.end());
    }
  } else {
    columns.resize(size_t(std::max(1, int(grid_w / (112 * u)))));
    for (int i = 0; i < n; ++i) columns[size_t(i) % columns.size()].figures.push_back(i);
  }
  const int cols = std::max(1, int(columns.size()));
  int rows = 0;
  for (const Column& column : columns) rows = std::max(rows, int(column.figures.size()));
  // Few columns stay as close together as many.
  const float step = by_element ? std::min(grid_w / float(cols), 92 * u) : grid_w / float(cols);
  const float r = std::min(step * 0.40f, 35 * u);
  const float row_h = by_element ? r * 2.62f : r * 2.0f + 46 * u;
  const float symbols_y = top + 22 * u;
  const float grid_top = by_element ? top + 48 * u : versions_of_.empty() ? top + 8 * u : top + 56 * u;
  if (!versions_of_.empty() && n) {
    Text(dl, bold_, 24 * u, {left + 6 * u, top + 6 * u}, kGold,
         Fit(bold_, 24 * u, versions_of_ + (german_ ? ": Versionen" : T(": versions")), grid_w));
  }
  const int visible = std::max(1, int((count_y - 6 * u - grid_top) / row_h));

  selected_ = std::clamp(selected_, 0, std::max(0, n - 1));
  int col = 0, row = 0;
  const auto locate = [&] {
    for (int c = 0; c < cols && n; ++c) {
      const std::vector<int>& list = columns[size_t(c)].figures;
      const auto it = std::find(list.begin(), list.end(), selected_);
      if (it != list.end()) {
        col = c;
        row = int(it - list.begin());
      }
    }
  };
  locate();
  if (n) {
    const auto choose = [&](int c, int to) {
      c = std::clamp(c, 0, cols - 1);
      const std::vector<int>& list = columns[size_t(c)].figures;
      if (!list.empty()) selected_ = list[size_t(std::clamp(to, 0, int(list.size()) - 1))];
      locate();
    };
    if (pressed(ImGuiKey_LeftArrow) || pressed(ImGuiKey_GamepadDpadLeft) || pressed(ImGuiKey_GamepadLStickLeft)) {
      if (by_element) choose(col - 1, row); else selected_ = std::max(0, selected_ - 1);
      locate();
    }
    if (pressed(ImGuiKey_RightArrow) || pressed(ImGuiKey_GamepadDpadRight) || pressed(ImGuiKey_GamepadLStickRight)) {
      if (by_element) choose(col + 1, row); else selected_ = std::min(n - 1, selected_ + 1);
      locate();
    }
    if (pressed(ImGuiKey_UpArrow) || pressed(ImGuiKey_GamepadDpadUp) || pressed(ImGuiKey_GamepadLStickUp)) {
      choose(col, row - 1);
    }
    if (pressed(ImGuiKey_DownArrow) || pressed(ImGuiKey_GamepadDpadDown) || pressed(ImGuiKey_GamepadLStickDown)) {
      // The last row of the plain rows may be shorter: its last figure then.
      if (!by_element && row + 1 >= int(columns[size_t(col)].figures.size())) selected_ = row + 1 < rows ? n - 1 : selected_;
      else choose(col, row + 1);
      locate();
    }
    if (io.MouseWheel != 0) choose(col, row - int(io.MouseWheel));
    // Home / End: the first and the last of the column.
    if (pressed(ImGuiKey_Home)) choose(col, 0);
    if (pressed(ImGuiKey_End)) choose(col, rows);
  }
  // The rows shown follow the chosen figure only when it leaves them (worked out from the chosen row
  // alone, they jumped under a mouse resting on an upper row: another one under it, chosen, the
  // rows moved again).
  if (row < grid_scroll_) grid_scroll_ = row;
  if (row >= grid_scroll_ + visible) grid_scroll_ = row - visible + 1;
  grid_scroll_ = std::clamp(grid_scroll_, 0, std::max(0, rows - visible));
  if (!n) {
    Text(dl, regular_, 22 * u, {left, grid_top + 10 * u}, kDim,
         tab_ == kTabFavourites && !all_
             ? (german_ ? "Von deinen Favoriten ist keine Figur da (" + ButtonText("X", true, "A") + ": alle Skylander)."
                        : T("None of your favourites is among your figures (") + ButtonText("X", false, "A") + T(": every Skylander)."))
         : all_ ? (german_ ? "Keine Skylander." : T("No Skylanders."))
              : (german_ ? "Noch keine Figuren. Starte ein Spiel und w\xC3\xA4hle im Portal-Men\xC3\xBC einen Skylander, oder stell einen echten auf dein "
                           "Portal: Dann ist er auch hier. Figurendateien, die du schon hast, kommen nach Dokumente\\Skylanders\\Figures."
                         : T("No figures yet. Start a game and pick a Skylander in the portal menu, or put a real one on your portal: then it "
                           "shows up here. Figure files you already have go into Documents\\Skylanders\\Figures.")),
         grid_w);
  }
  const auto middle = [&](int c) { return left + step * (float(c) + 0.5f); };
  // The chosen column: a light band in its element's colour, the element's symbol at its top.
  if (n && by_element) {
    const ImU32 ec = ElementColor(columns[size_t(col)].element);
    dl->AddRectFilled({middle(col) - step * 0.47f, top - 6 * u},
                      {middle(col) + step * 0.47f, grid_top + float(visible) * row_h + 2 * u},
                      (ec & 0x00FFFFFF) | (ImU32(92) << 24), step * 0.47f);
    for (int c = 0; c < cols; ++c) {
      const sp::Element el = columns[size_t(c)].element;
      const ImVec2 at{middle(c), symbols_y};
      const float s = std::min(step * 0.26f, 18 * u);
      dl->AddCircleFilled(at, s * 1.25f, Rgba(8, 14, 36, c == col ? 150 : 110), 32);
      const auto symbol = element_pictures_.find(int(el));
      if (const ImTextureID texture = symbol != element_pictures_.end() ? LoadTexture(symbol->second) : ImTextureID{}) {
        dl->AddImage(texture, {at.x - s, at.y - s}, {at.x + s, at.y + s});
      } else if (el == sp::Element::kNone) {
        DrawPortalEmblem(dl, at, s * 0.9f, kDim, Rgba(20, 28, 60));
      } else if (el == sp::Element::kKaos) {
        DrawKaosMark(dl, at, s);
      } else {
        dl->AddCircleFilled(at, s * 0.62f, ElementColor(el), 24);
      }
    }
  }
  for (int c = 0; c < cols; ++c) {
    const std::vector<int>& list = columns[size_t(c)].figures;
    for (int k = grid_scroll_; k < std::min(int(list.size()), grid_scroll_ + visible); ++k) {
      const int i = list[size_t(k)];
      const Figure& f = *shown[size_t(i)];
      const ImVec2 at{middle(c), grid_top + float(k - grid_scroll_) * row_h + r + 6 * u};
      if (std::abs(io.MousePos.x - at.x) < step * 0.5f && io.MousePos.y >= at.y - r - 4 * u &&
          io.MousePos.y < at.y - r - 4 * u + row_h &&
          (io.MouseDelta.x != 0 || io.MouseDelta.y != 0 || ImGui::IsMouseClicked(ImGuiMouseButton_Left))) {
        selected_ = i;
      }
      const bool chosen = i == selected_;
      // Not owned: faint; owned but never played: slightly greyed (#15).
      const bool fresh = f.owned && !f.played();
      const int alpha = f.owned ? 255 : 95;
      const float size = chosen ? r * 1.08f : r;
      if (chosen) {
        dl->AddCircleFilled(at, size + 7 * u, Rgba(255, 204, 64, 60), 64);
        dl->AddCircleFilled(at, size + 3.5f * u, kGold, 64);
        dl->AddCircleFilled(at, size + 0.5f * u, Rgba(14, 20, 48), 64);
      }
      DrawFace(dl, at, size, f, fresh ? 175 : 255, alpha);
      // A favourite: the star at the portrait's top left; its Soul Gem found in one of the saves: the gem at the
      // bottom right.
      if (IsFavourite(f)) DrawFavouriteStar(dl, {at.x - r * 0.72f, at.y - r * 0.72f}, r * 0.27f, 1.5f * u);
      // What is special about the toy (a Giant, a Swapper ...), at the bottom left, as in the games' portal menu.
      // Imaginators' own figures show their battle class there instead, once the game has left its symbols; they come
      // cut out round, so the Senseis' ring fits them.
      const sp::BattleClass* battle_class = ClassOf(f);
      const auto class_art = battle_class ? class_pictures_.find(battle_class->number) : class_pictures_.end();
      const ImTextureID class_symbol = class_art == class_pictures_.end() ? ImTextureID{} : LoadTexture(class_art->second);
      if (class_symbol) {
        skylanders::menu_draw::DrawToyKindMark(dl, {at.x - r * 0.72f, at.y + r * 0.72f}, r * 0.31f, sp::ToyKind::kSensei,
                                               f.owned ? 255 : 170, class_symbol);
      } else if (const sp::SkylanderInfo* info = sp::FindSkylander(f.id, f.variant); info && !f.character.empty()) {
        const sp::ToyKind kind = sp::ToyKindOf(*info);
        const auto art = kind_pictures_.find(skylanders::menu_draw::ToyKindKey(kind));
        skylanders::menu_draw::DrawToyKindMark(dl, {at.x - r * 0.72f, at.y + r * 0.72f}, r * 0.31f, kind, f.owned ? 255 : 170,
                                               art == kind_pictures_.end() ? ImTextureID{} : LoadTexture(art->second));
      }
      if (GemFound(f)) DrawSoulGem(dl, {at.x + r * 0.74f, at.y + r * 0.70f}, r * 0.27f, f.owned ? 255 : 170);
      // How many versions of it there are behind the card, at the top right.
      if (const int versions = versions_of_.empty() ? VersionsOf(f, every) : 1; versions > 1) {
        const std::string text = "x" + std::to_string(versions);
        const float ts = std::max(11 * u, r * 0.40f), tw = TextWidth(bold_, ts, text), th = ts * 1.24f;
        const ImVec2 mid{at.x + r * 0.76f, at.y - r * 0.74f};
        dl->AddRectFilled({mid.x - tw * 0.5f - 5 * u, mid.y - th * 0.5f}, {mid.x + tw * 0.5f + 5 * u, mid.y + th * 0.5f},
                          Rgba(8, 14, 38, 235), th * 0.5f);
        dl->AddRect({mid.x - tw * 0.5f - 5 * u, mid.y - th * 0.5f}, {mid.x + tw * 0.5f + 5 * u, mid.y + th * 0.5f},
                    Rgba(120, 150, 215, 200), th * 0.5f, 0, 1.2f * u);
        Text(dl, bold_, ts, {mid.x - tw * 0.5f, mid.y - ts * 0.62f}, kWhite, text);
      }
      if (!by_element) {
        const float ts = 15 * u;
        // A name that is too long goes on in a second line, from the last space that fits.
        const std::string label = f.chests > 1 ? f.name + " x" + std::to_string(f.chests) : f.name;
        std::string first = label, second;
        while (TextWidth(bold_, ts, first) > step - 8 * u) {
          const size_t space = first.rfind(' ');
          if (space == std::string::npos || space == 0) break;
          first.resize(space);
          second = label.substr(space + 1);
        }
        float line = at.y + r + 9 * u;
        for (const std::string& part : {first, second}) {
          if (part.empty()) continue;
          // A little too long: smaller letters first, cut only when 12 is still too large.
          const float ps = std::clamp(ts * (step - 8 * u) / std::max(1.0f, TextWidth(bold_, ts, part)), 12 * u, ts);
          const std::string name = Fit(bold_, ps, part, step - 7 * u);
          Text(dl, bold_, ps, {at.x - TextWidth(bold_, ps, name) * 0.5f, line + (ts - ps) * 0.5f},
               chosen ? kGold : Rgba(235, 238, 250, f.owned ? 255 : 150), name);
          line += 17 * u;
        }
      }
    }
  }
  // How far down the rows are, when not all of them fit.
  if (rows > visible) {
    const float x = left + step * float(cols) + 10 * u, y0 = grid_top + 2 * u, y1 = grid_top + float(visible) * row_h - 4 * u;
    const float h = (y1 - y0) * float(visible) / float(rows);
    const float y = y0 + (y1 - y0 - h) * float(grid_scroll_) / float(rows - visible);
    dl->AddRectFilled({x, y0}, {x + 4 * u, y1}, Rgba(120, 136, 184, 60), 2 * u);
    dl->AddRectFilled({x, y}, {x + 4 * u, y + h}, Rgba(150, 162, 198), 2 * u);
  }

  // R3 / F: the chosen figure's character a favourite, or no longer one (#93; R3 / F as in the
  // games' portal menu). On the favourites' tab it leaves the list at once.
  if (n && !shown[selected_]->character.empty() &&
      (ImGui::IsKeyPressed(ImGuiKey_GamepadR3, false) || ImGui::IsKeyPressed(ImGuiKey_F, false))) {
    ToggleFavourite(*shown[selected_]);
  }
  // Y / C: the chosen figure of the owner's into another profile.
  if (n && !shown[selected_]->file.empty() &&
      (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceUp, false) || ImGui::IsKeyPressed(ImGuiKey_Y, false) ||
       ImGui::IsKeyPressed(ImGuiKey_C, false))) {
    copy_targets_.clear();
    for (const Profile& p : LoadProfiles(german_)) {
      if (p.id != ActiveProfile().id) copy_targets_.push_back(p);
    }
    if (copy_targets_.empty()) {
      message_ = german_ ? "Es gibt kein anderes Profil (Profile: Back im Startbildschirm)."
                         : T("There is no other profile yet. Make one under Profiles (Back on the start screen).");
      message_until_ = ImGui::GetTime() + 5.0;
      message_kind_ = NoticeKind::kInfo;
    } else {
      copy_figure_ = *shown[selected_];
      copy_target_ = 0;
      copying_ = true;
    }
  }
  // Start / Del: reset or delete the chosen figure of the owner's (#75), asked first.
  if (n && !shown[selected_]->file.empty() &&
      (ImGui::IsKeyPressed(ImGuiKey_GamepadStart, false) || ImGui::IsKeyPressed(ImGuiKey_Delete, false))) {
    if (AnyGameRuns()) {
      message_ = german_ ? "Erst das Spiel beenden: Es k\xC3\xB6nnte die Figur noch speichern."
                         : T("Close the game first: it could still save this figure.");
      message_until_ = ImGui::GetTime() + 5.0;
      message_kind_ = NoticeKind::kInfo;
    } else {
      manage_figure_ = *shown[selected_];
      manage_choice_ = 0;
      managing_ = true;
    }
  }
  // Y / C on a figure without a file: "I own it", or not any more (not a chase figure: its mark would be its
  // base's). The lists are read again, so nothing of this frame's is used after it.
  if (n && marks_enabled_ && shown[selected_]->file.empty() && !shown[selected_]->twin &&
      (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceUp, false) || ImGui::IsKeyPressed(ImGuiKey_Y, false) ||
       ImGui::IsKeyPressed(ImGuiKey_C, false))) {
    ToggleMark(*shown[selected_]);
    ImGui::End();
    return;
  }
  // A / Enter (or a double click) on a card with several versions: them; else the figure's upgrade tree, if a game left one.
  if (n && versions_of_.empty() && VersionsOf(*shown[selected_], every) > 1) {
    if (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false) || ImGui::IsKeyPressed(ImGuiKey_Enter, false) ||
        ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
      const Figure* chosen = shown[selected_];
      versions_of_ = chosen->character;
      grid_scroll_ = 0;
      const std::vector<const Figure*> versions = Shown();
      selected_ = int(std::find(versions.begin(), versions.end(), chosen) - versions.begin());
      ImGui::End();
      return;
    }
  } else if (n && CanEdit(*shown[selected_]) && !(shown[selected_]->stats && TreeOf(*shown[selected_])) &&
             (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false) || ImGui::IsKeyPressed(ImGuiKey_Enter, false) ||
              ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))) {
    // Never played, or no game has left its upgrades yet: straight to the Edit page.
    OpenEdit(*shown[selected_]);
    ImGui::End();
    return;
  } else if (n && shown[selected_]->stats &&
      (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false) || ImGui::IsKeyPressed(ImGuiKey_Enter, false) ||
       (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)))) {
    if (TreeOf(*shown[selected_])) {
      tree_ = true;
      tree_figure_ = *shown[selected_];
      tree_index_ = 0;
    } else {
      // Say why nothing opens: the games leave a figure's tree once they have shown it.
      message_ = german_ ? "Noch keine Verbesserungen da: Sie kommen, sobald die Figur einmal im Spiel war."
                         : T("No upgrades here yet: they come once the figure has been in the game.");
      message_until_ = ImGui::GetTime() + 5.0;
      message_kind_ = NoticeKind::kInfo;
    }
  }
  // The chosen figure at the right: standing in the stone portal, what the library knows of it below.
  if (n) {
    const Figure& f = *shown[size_t(std::clamp(selected_, 0, n - 1))];
    const float x = px, w = panel_w, cx = px + panel_w * 0.5f;
    const float pr = std::min({142 * u, panel_w * 0.45f, (bottom - 70 * u) * 0.235f});
    const ImVec2 portal{cx, 58 * u + pr * 1.32f};
    const ImVec4 ec = ImGui::ColorConvertU32ToFloat4(ElementColor(f.element));
    const bool item = f.category == "Items";
    const auto pale = [](float v) { return 0.35f + 0.65f * v; };
    const ImU32 light =
        item ? Rgba(168, 226, 255) : ImGui::ColorConvertFloat4ToU32({pale(ec.x), pale(ec.y), pale(ec.z), 1});
    skylanders::menu_draw::DrawStonePortal(dl, portal, pr, light, false, f.element);
    const float big = pr * 0.615f;
    const ImVec2 face{cx, portal.y + pr * 0.05f - big};
    for (int i = 5; i >= 1; --i) dl->AddCircleFilled(face, big + 4 * u * float(i), (light & 0x00FFFFFF) | (13u << 24), 64);
    dl->AddCircleFilled(face, big, Rgba(14, 20, 48), 64);
    DrawFace(dl, face, big, f, 255, f.owned ? 255 : 130);
    skylanders::menu_draw::DrawStonePortal(dl, portal, pr, light, true, f.element);
    float y = portal.y + pr * skylanders::menu_draw::kStonePortalBelow + 14 * u;
    // The element's symbol in front of the name, when a game left one.
    float name_x = x;
    if (const auto symbol = element_pictures_.find(int(f.element)); !item && symbol != element_pictures_.end()) {
      if (const ImTextureID texture = LoadTexture(symbol->second)) {
        dl->AddImage(texture, {x, y + 2 * u}, {x + 40 * u, y + 42 * u});
        name_x = x + 50 * u;
      }
    } else if (!item && f.element == sp::Element::kKaos) {
      DrawKaosMark(dl, {x + 20 * u, y + 22 * u}, 20 * u);
      name_x = x + 50 * u;
    }
    const float beside = x + w - name_x;
    const float name_size =
        std::clamp(30 * u * beside / std::max(1.0f, TextWidth(bold_, 30 * u, f.name)), 19 * u, 30 * u);
    const std::string name = Fit(bold_, name_size, f.name, beside);
    Text(dl, bold_, name_size, {name_x + 1.5f * u, y + (30 * u - name_size) * 0.5f + 2 * u}, Rgba(4, 8, 24, 200), name);
    Text(dl, bold_, name_size, {name_x, y + (30 * u - name_size) * 0.5f}, kWhite, name);
    y += 35 * u;
    // The badge only when it says more than the group ("Trap Masters, Trap Master" said it twice).
    std::string group = Category(f.category, german_);
    if (const std::string badge = f.badge.empty() ? std::string() : Badge(f.badge, german_);
        !item && !badge.empty() && !group.starts_with(badge)) {
      group += ", " + badge;
    }
    if (!f.game.empty() && group != f.game) group += (group.empty() ? "" : ", ") + f.game;  // "SuperChargers, SuperChargers"
    if (f.chests > 1) group = std::to_string(f.chests) + (german_ ? " St\xC3\xBC" "ck, " : T(" of them, ")) + group;
    Text(dl, regular_, 17 * u, {name_x, y}, kDim, Fit(regular_, 17 * u, group, beside));
    y += 32 * u;
    // The Soul Gem of its character: found and in which game, or not found yet.
    if (const auto it = f.character.empty() ? gems_.end() : gems_.find(f.character); it != gems_.end()) {
      GemState best = GemState::kMissing;
      for (const Gem& g : it->second) best = std::max(best, g.state);
      std::string line = best == GemState::kFound   ? (german_ ? "Seelenstein gefunden" : T("Soul Gem found"))
                         : best == GemState::kMaybe ? (german_ ? "Vielleicht gefunden (einer von zwei)"
                                                               : T("Maybe found (one of two)"))
                                                    : (german_ ? "Seelenstein fehlt noch" : T("Soul Gem not found yet"));
      std::string where;
      for (const Gem& g : it->second) {
        if (g.state == best) where += (where.empty() ? "" : ", ") + g.game;
      }
      DrawSoulGem(dl, {x + 14 * u, y + 18 * u}, 13 * u, best == GemState::kFound ? 255 : 90);
      Text(dl, bold_, 18 * u, {x + 40 * u, y - 2 * u}, best == GemState::kFound ? kWhite : kDim,
           Fit(bold_, 18 * u, line, w - 40 * u));
      Text(dl, regular_, 15 * u, {x + 40 * u, y + 20 * u}, kDim, Fit(regular_, 15 * u, where, w - 40 * u));
      y += 52 * u;
    }
    // A trap: the villain caught in it (skylanders-portal trap_villain.h), as Trap Team shows it.
    if (f.trap) {
      const sp::TrapVillain* villain =
          f.trap->villain_id ? sp::FindTrapVillain(f.trap->villain_id, f.trap->variant) : nullptr;
      std::string line;
      if (!villain) {
        line = german_ ? "Leere Falle" : T("Empty trap");
      } else {
        line = (german_ ? "Gefangen: " : T("Caught: ")) + std::string(villain->name);
        if (f.trap->evolved) line += german_ ? " (entwickelt)" : T(" (evolved)");
      }
      Text(dl, bold_, 20 * u, {x, y}, villain ? Rgba(110, 220, 110) : kDim, line, w);
      y += 36 * u;
    }
    const bool grows = !item && KindOf(f) != kKindTraps;
    if (f.stats && grows) {
      const sp::FigureStats& s = *f.stats;
      char text[96];
      std::snprintf(text, sizeof(text), german_ ? "Stufe %u" : T("Level %u"), unsigned(s.level));
      Text(dl, bold_, 24 * u, {x, y}, kGold, text);
      y += 34 * u;
      // The XP bar to the next level.
      const float p = s.next_xp > s.level_xp ? float(s.xp - s.level_xp) / float(s.next_xp - s.level_xp) : 1.0f;
      dl->AddRectFilled({x, y}, {x + w, y + 9 * u}, Rgba(8, 14, 36, 235), 4.5f * u);
      if (p > 0) {
        dl->AddRectFilled({x, y}, {x + std::max(9 * u, w * std::clamp(p, 0.0f, 1.0f)), y + 9 * u}, kGold, 4.5f * u);
      }
      y += 24 * u;
      std::snprintf(text, sizeof(text), s.next_xp ? (german_ ? "%u / %u EP" : T("%u / %u XP")) : german_ ? "%u EP" : T("%u XP"),
                    unsigned(s.xp), unsigned(s.next_xp));
      Text(dl, regular_, 16 * u, {x, y}, kDim, text);
      y += 34 * u;
      // The rows are gathered first and drawn when they fit: with a hat they ran past the panel
      // over the hints (the owner's window, 2026-10-25).
      struct Row {
        std::string label, value;
        const Hat* hat = nullptr;  // its picture and bonuses on a line below
      };
      std::vector<Row> rows;
      auto row = [&](const char* label, const std::string& value) { rows.push_back({label, value}); };
      row(german_ ? "Gold" : T("Gold"), std::to_string(s.gold));
      row(german_ ? "Spielzeit" : T("Play time"), PlayTime(s.play_seconds, german_));
      std::snprintf(text, sizeof(text), "%d", sp::UpgradeCount(s));
      row(german_ ? "Verbesserungen" : T("Upgrades"), text);
      if (const int path = sp::UpgradePath(s)) {
        row(german_ ? "Pfad" : T("Path"), path == 1 ? (german_ ? "erster" : T("first")) : (german_ ? "zweiter" : T("second")));
      }
      // The name given in the game, unless the title says it already (an Imaginator's card is named after it).
      if (!s.nickname.empty() && s.nickname != f.name && sp::DisplayName(s.nickname) != f.name) {
        row(f.category == "Creation Crystals" ? "Imaginator" : german_ ? "Spitzname" : T("Nickname"), s.nickname);
      }
      if (const sp::BattleClass* c = ClassOf(f)) row(german_ ? "Klasse" : T("Class"), german_ ? c->german : T(c->english));
      if (s.hat) {
        // The hat, as the games name it, with its picture and bonuses.
        auto hat = hats_.find(s.hat);
        const std::string name = hat != hats_.end() ? hat->second.name
                                                    : (german_ ? "Nr. " : T("No. ")) + std::to_string(s.hat);
        row(german_ ? "Hut" : T("Hat"), name);
        if (hat != hats_.end()) rows.back().hat = &hat->second;
      }
      // Hero points (Giants' and Swap Force's heroic challenges, 100 at most) and the consoles the
      // figure has been on, as the figure keeps them.
      if (s.hero_points) {
        std::snprintf(text, sizeof(text), "%u / 100", unsigned(s.hero_points));
        row(german_ ? "Heldenpunkte" : T("Hero points"), text);
      }
      if (s.platforms) {
        std::string on;
        static constexpr const char* kPlatforms[] = {"Wii", "Xbox 360", "PS3"};
        for (int bit = 0; bit < 3; ++bit) {
          if (s.platforms & (1 << bit)) on += (on.empty() ? "" : ", ") + std::string(kPlatforms[bit]);
        }
        if (!on.empty()) row(german_ ? "Gespielt auf" : T("Played on"), on);
      }
      if (s.last_played) {
        const std::string day = DayText(s.last_played->day, s.last_played->month, s.last_played->year, german_);
        std::snprintf(text, sizeof(text), "%s", day.c_str());
        row(german_ ? "Zuletzt gespielt" : T("Last played"), text);
      }
      // Fitting them: closer together first, then without the hat's picture line, then the last
      // rows left out.
      const float room = bottom - 26 * u - y;
      float step = 30 * u, hat_h = 52 * u;
      auto need = [&] {
        float h = 0;
        for (const Row& r : rows) h += step + (r.hat ? hat_h : 0);
        return h;
      };
      if (need() > room) step = 24 * u;
      if (need() > room) hat_h = 0;
      while (!rows.empty() && need() > room) rows.pop_back();
      for (const Row& r : rows) {
        Text(dl, RowFont(regular_, r.label), 18 * u, {x, y}, kDim, r.label);
        Text(dl, bold_, 18 * u, {x + w - TextWidth(bold_, 18 * u, r.value), y}, kWhite, r.value);
        y += step;
        if (!r.hat || hat_h == 0) continue;
        float bx = x;
        if (!r.hat->picture.empty()) {
          if (const ImTextureID texture = LoadTexture(r.hat->picture)) {
            dl->AddImageRounded(texture, {x, y}, {x + 44 * u, y + 44 * u}, {0, 0}, {1, 1}, kWhite, 8 * u);
            bx = x + 54 * u;
          }
        }
        if (!r.hat->bonuses.empty()) Text(dl, regular_, 16 * u, {bx, y + 12 * u}, kGold, r.hat->bonuses, x + w - bx);
        y += hat_h;
      }
    } else if (!f.trap && (grows || !f.owned || f.marked)) {
      Text(dl, regular_, 18 * u, {x, y}, kDim,
           f.marked ? (german_ ? "Als \xE2\x80\x9E" "Hab ich\xE2\x80\x9C markiert; im Figurenordner ist keine Datei von ihm. "
                                 "Y nimmt die Markierung zur\xC3\xBC" "ck."
                               : T("Marked \"I own it\"; there is no file of it in the figures folder. Y removes the "
                                 "mark."))
           : f.owned ? (german_ ? "Noch nicht gespielt: Die Figur hat noch keinen Spielstand."
                                : T("Not played yet: the figure has no progress saved."))
                     : !marks_enabled_ || f.twin ? (german_ ? "Nicht in deinem Figurenordner."
                                                 : T("Not in your figures folder."))
                     : (german_ ? "Nicht in deinem Figurenordner. Hast du ihn trotzdem? Y markiert ihn als "
                                  "\xE2\x80\x9E" "Hab ich\xE2\x80\x9C."
                                : T("Not in your figures folder. Do you have it anyway? Y marks it \"I own it\".")),
           w);
    }
    // The file's name at the bottom, below the rows (left out when they fill the panel).
    if (const float file_y = std::max(y + 4 * u, count_y + 2 * u); !f.file.empty() && file_y <= count_y + 3 * u) {
      const std::u8string file = f.file.filename().u8string();
      Text(dl, regular_, 14 * u, {x, file_y}, Rgba(120, 130, 160), std::string(file.begin(), file.end()), w);
    }
  }

  // The count: whose figures they are (profiles.h), how many, how many of them played.
  char count[96];
  const bool items_shown = !kinds.empty() && kind_ == kKindItems;
  if (items_shown && !all_) {
    std::snprintf(count, sizeof(count), n == 1 ? (german_ ? "%d Objekt" : T("%d item")) : (german_ ? "%d Objekte" : T("%d items")), n);
  } else if (all_) {
    const int have = int(std::count_if(every.begin(), every.end(), [](const Figure* f) { return f->owned; }));
    std::snprintf(count, sizeof(count), german_ ? "Alle, %d von %d dabei" : T("All of them, %d of %d owned"), have,
                  int(every.size()));
  } else {
    const int played = int(std::count_if(every.begin(), every.end(), [](const Figure* f) { return f->played(); }));
    std::snprintf(count, sizeof(count),
                  every.size() == 1 ? (german_ ? "%d Figur, %d gespielt" : T("%d figure, %d played"))
                                    : (german_ ? "%d Figuren, %d gespielt" : T("%d figures, %d played")),
                  int(every.size()), played);
  }
  const Profile& profile = ActiveProfile();  // "Profile Main profile": its name says it already
  const std::string counted = (IsMainProfile(profile) ? "" : german_ ? "Profil " : T("Profile ")) + profile.name + texts::Colon() + count;
  Text(dl, regular_, 17 * u, {left, count_y}, kDim, counted);
  if (!unreadable_.empty()) {
    std::string names;
    for (size_t i = 0; i < unreadable_.size() && i < 3; ++i) names += (i ? ", " : "") + unreadable_[i];
    if (unreadable_.size() > 3) names += ", ...";
    // Put together by hand: a file's name can be longer than any buffer.
    std::string line = german_ ? "Nicht lesbar: %s" : T("Not readable: %s");
    if (const size_t at = line.find("%s"); at != std::string::npos) line.replace(at, 2, names);
    const float x = left + TextWidth(regular_, 17 * u, counted) + 28 * u;
    if (const float room = left + grid_w - x; room > 120 * u) {
      Text(dl, regular_, 17 * u, {x, count_y}, kGold, Fit(regular_, 17 * u, line, room));
    }
  }
  DrawMessage(width, u);
  const ImVec2 foot = hint_bar_.Begin(dl, width, height, u);
  float hx = foot.x;
  const float hy = foot.y, hs = hint_bar_.Size();
  if (n && versions_of_.empty() && VersionsOf(*shown[selected_], every) > 1) {
    hx = Hint(dl, bold_, hs, {hx, hy}, "A", Rgba(70, 170, 70), german_ ? "Versionen" : T("Versions"));
  } else if (n && CanEdit(*shown[selected_]) && !(shown[selected_]->stats && TreeOf(*shown[selected_]))) {
    hx = Hint(dl, bold_, hs, {hx, hy}, "A", Rgba(70, 170, 70), german_ ? "Bearbeiten" : T("Edit"));
  } else if (n && shown[selected_]->stats && KindOf(*shown[selected_]) != kKindTraps && shown[selected_]->category != "Items") {
    hx = Hint(dl, bold_, hs, {hx, hy}, "A", Rgba(70, 170, 70), german_ ? "Verbesserungen" : T("Upgrades"));
  }
  hx = Hint(dl, bold_, hs, {hx, hy}, "X", Rgba(50, 120, 220),
            all_        ? (german_ ? "Nur meine" : T("Only mine"))
            : items_shown ? (german_ ? "Alle Objekte" : T("Every item"))
                          : (german_ ? "Alle Skylander" : T("Every Skylander")));
  if (n && ((marks_enabled_ && !shown[selected_]->twin) || !shown[selected_]->file.empty())) {
    const Figure& f = *shown[selected_];
    hx = Hint(dl, bold_, hs, {hx, hy}, "Y", Rgba(220, 180, 40),
              !f.file.empty() ? (german_ ? "In anderes Profil kopieren" : T("Copy to another profile"))
              : f.marked      ? (german_ ? "Hab ich nicht" : T("I don't own it"))
                              : (german_ ? "Hab ich" : T("I own it")));
  }
  if (n && !shown[selected_]->character.empty()) {
    hx = Hint(dl, bold_, hs, {hx, hy}, "R3", Rgba(80, 90, 140),
              IsFavourite(*shown[selected_]) ? (german_ ? "Kein Favorit" : T("Unfavourite"))
                                             : (german_ ? "Favorit" : T("Favourite")),
              "F");
  }
  if (n && !shown[selected_]->file.empty()) {
    hx = Hint(dl, bold_, hs, {hx, hy}, "Start", Rgba(80, 90, 140),
              CanReset(*shown[selected_])
                  ? (german_ ? "Zur\xC3\xBC" "cksetzen / L\xC3\xB6schen" : T("Reset / delete"))
                  : (german_ ? "L\xC3\xB6schen" : T("Delete", "L\xC3\xB6schen")),
              "Del");
  }
  if (marks_enabled_) {
    hx = Hint(dl, bold_, hs, {hx, hy}, "L3", Rgba(80, 90, 140), german_ ? "Gruppen eintragen" : T("Mark groups"), "G");
  }
  hx = Hint(dl, bold_, hs, {hx, hy}, "Back", Rgba(80, 90, 140), german_ ? "Rangliste" : T("Leaderboard"));
  hx = Hint(dl, bold_, hs, {hx, hy}, "B", Rgba(200, 60, 60), german_ ? "Zur\xC3\xBC" "ck" : T("Back"));
  hint_bar_.End(hx);
  ImGui::End();
}

void FiguresScreen::DrawBoard(float width, float height, float u) {
  ImDrawList* dl = ImGui::GetWindowDrawList();
  auto pressed = [](ImGuiKey k) { return ImGui::IsKeyPressed(k, true); };
  if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false) ||
      ImGui::IsKeyPressed(ImGuiKey_GamepadBack, false) || ImGui::IsKeyPressed(ImGuiKey_R, false)) {
    board_ = false;
    return;
  }
  // The profile's figures with progress, the Skylanders only: the files' and the real toys', whose values come from the
  // games' copies of them and who have no file of their own here (Core of Light #334).
  std::vector<const Figure*> mine;
  for (const Figure& f : owned_) {
    if (f.stats && f.element != sp::Element::kNone && KindOf(f) != kKindTraps) mine.push_back(&f);
  }
  struct List {
    const char *de, *en;
  };
  // texts: 1 with 0
  static constexpr List kLists[] = {
      {"Spielzeit", "Play time"},         {"Gold", "Gold"},
      {"Stufe", "Level"},                 {"Verbesserungen", "Upgrades"},
      {"Heldenpunkte", "Hero points"},    {"Zuletzt gespielt", "Last played"},
      {"Bester pro Element", "Best of each element"}, {"Titel", "Titles"},
  };
  constexpr int kCount = int(std::size(kLists));
  if (pressed(ImGuiKey_GamepadL1) || pressed(ImGuiKey_Q) || pressed(ImGuiKey_PageUp)) {
    board_list_ = (board_list_ + kCount - 1) % kCount;
    board_scroll_ = 0;
  }
  if (pressed(ImGuiKey_GamepadR1) || pressed(ImGuiKey_E) || pressed(ImGuiKey_PageDown)) {
    board_list_ = (board_list_ + 1) % kCount;
    board_scroll_ = 0;
  }
  // The list: each figure with the value it is ranked by and how that reads.
  struct Entry {
    const Figure* f;
    double value;
    std::string text, label;
  };
  std::vector<Entry> entries;
  char text[96];
  for (const Figure* f : mine) {
    const sp::FigureStats& s = *f->stats;
    switch (board_list_) {
      case 0:
        if (s.play_seconds) entries.push_back({f, double(s.play_seconds), PlayTime(s.play_seconds, german_), {}});
        break;
      case 1:
        std::snprintf(text, sizeof(text), "%s", GoldAmount(s.gold, german_).c_str());
        if (s.gold) entries.push_back({f, double(s.gold), text, {}});
        break;
      case 2:
        std::snprintf(text, sizeof(text), german_ ? "Stufe %u, %u EP" : T("Level %u, %u XP"),
                      unsigned(s.level), unsigned(s.xp));
        if (s.xp) entries.push_back({f, double(s.xp), text, {}});
        break;
      case 3:
        std::snprintf(text, sizeof(text), "%d", sp::UpgradeCount(s));
        if (sp::UpgradeCount(s)) entries.push_back({f, double(sp::UpgradeCount(s)), text, {}});
        break;
      case 4:
        std::snprintf(text, sizeof(text), "%u / 100", unsigned(s.hero_points));
        if (s.hero_points) entries.push_back({f, double(s.hero_points), text, {}});
        break;
      case 5:
        if (s.last_played) {
          const std::string day = DayText(s.last_played->day, s.last_played->month, s.last_played->year, german_);
          std::snprintf(text, sizeof(text), "%s", day.c_str());
          entries.push_back({f, double(s.last_played->year) * 10000 + s.last_played->month * 100 + s.last_played->day,
                             text, {}});
        }
        break;
      default:
        break;
    }
  }
  if (board_list_ == 6) {
    // Each element's figure with the most XP.
    for (int e = int(sp::Element::kMagic); e <= int(sp::Element::kKaos); ++e) {
      const Figure* best = nullptr;
      for (const Figure* f : mine) {
        if (int(f->element) == e && f->stats->xp && (!best || f->stats->xp > best->stats->xp)) best = f;
      }
      if (!best) continue;
      std::snprintf(text, sizeof(text), german_ ? "Stufe %u, %u EP" : T("Level %u, %u XP"),
                    unsigned(best->stats->level), unsigned(best->stats->xp));
      const sp::Element el = sp::Element(e);
      entries.push_back({best, double(100 - e), text,
                         german_ ? std::string(ElementDe(el)) : T(std::string(sp::ElementName(el)))});
    }
  }
  if (board_list_ == 7) {
    // A title for the profile's best figure in each thing, in this order; a figure can hold several.
    struct Title {
      const char *de, *en;
      double (*score)(const sp::FigureStats&);  // the higher the better; 0 = not in the running
    };
    // texts: 1 with 0
    static constexpr Title kTitles[] = {
        {"Der Veteran", "The Veteran", [](const sp::FigureStats& s) { return double(s.play_seconds); }},
        {"Der Meister", "The Master", [](const sp::FigureStats& s) { return double(s.xp); }},
        {"Der Schatzj" "\xC3\xA4" "ger", "The Treasure Hunter", [](const sp::FigureStats& s) { return double(s.gold); }},
        {"Der T" "\xC3\xBC" "ftler", "The Tinkerer", [](const sp::FigureStats& s) { return double(sp::UpgradeCount(s)); }},
        {"Der Held", "The Hero", [](const sp::FigureStats& s) { return double(s.hero_points); }},
        // On the most consoles (Wii, Xbox 360, PS3), more than one only.
        {"Der Weltenbummler", "The Globetrotter",
         [](const sp::FigureStats& s) {
           const int n = (s.platforms & 1) + (s.platforms >> 1 & 1) + (s.platforms >> 2 & 1);
           return n > 1 ? double(n) : 0.0;
         }},
        // The played figure with the least XP: the one that waits for its turn.
        {"Der Neuling", "The Rookie", [](const sp::FigureStats& s) { return s.xp ? 1e9 - double(s.xp) : 0.0; }},
    };
    for (size_t t = 0; t < std::size(kTitles); ++t) {
      const Figure* best = nullptr;
      double best_score = 0;
      for (const Figure* f : mine) {
        const double score = kTitles[t].score(*f->stats);
        if (score > best_score) {
          best = f;
          best_score = score;
        }
      }
      if (!best) continue;
      const sp::FigureStats& s = *best->stats;
      switch (t) {
        case 0: std::snprintf(text, sizeof(text), "%s", PlayTime(s.play_seconds, german_).c_str()); break;
        case 1:
        case 6:
          std::snprintf(text, sizeof(text), german_ ? "Stufe %u, %u EP" : T("Level %u, %u XP"),
                        unsigned(s.level), unsigned(s.xp));
          break;
        case 2: std::snprintf(text, sizeof(text), "%s", GoldAmount(s.gold, german_).c_str()); break;
        case 3: std::snprintf(text, sizeof(text), german_ ? "%d Verbesserungen" : T("%d Upgrades"), sp::UpgradeCount(s)); break;
        case 4: std::snprintf(text, sizeof(text), german_ ? "%u Heldenpunkte" : T("%u hero points"), unsigned(s.hero_points)); break;
        default:
          std::snprintf(text, sizeof(text), german_ ? "auf %d Konsolen" : T("on %d consoles"), int(best_score));
          break;
      }
      entries.push_back({best, double(100 - int(t)), text, german_ ? kTitles[t].de : T(kTitles[t].en, kTitles[t].de)});
    }
  }
  std::stable_sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) { return a.value > b.value; });

  // The profile in one line: time and gold over all its figures, the element played most.
  {
    uint64_t seconds = 0, gold = 0;
    std::map<sp::Element, uint64_t> by_element;
    for (const Figure* f : mine) {
      seconds += f->stats->play_seconds;
      gold += f->stats->gold;
      by_element[f->element] += f->stats->play_seconds;
    }
    std::string favourite;
    uint64_t most = 0;
    for (const auto& [el, s] : by_element) {
      if (s > most) {
        most = s;
        favourite = german_ ? ElementDe(el) : T(std::string(sp::ElementName(el)));
      }
    }
    std::string line = (german_ ? "Zusammen " : T("In all ")) + PlayTime(uint32_t(std::min<uint64_t>(seconds, UINT32_MAX)), german_) +
                       (german_ ? " gespielt, " : T(" played, ")) + GoldAmount(gold, german_);
    if (!favourite.empty()) line += (german_ ? ", Lieblingselement " : T(", favourite element ")) + favourite;
    DrawPageTitle(dl, bold_, regular_, u, german_ ? "Rangliste" : T("Leaderboard"), line);
  }
  // The lists as tabs.
  const float left = 48 * u, right = width - 48 * u;
  std::vector<PageTab> names;
  for (const List& list : kLists) names.push_back({german_ ? list.de : T(list.en, list.de), {}});
  if (const int clicked = DrawPageTabs(dl, bold_, {left, 74 * u}, right - left, 21 * u, names, board_list_, "LB", "RB");
      clicked >= 0) {
    board_list_ = clicked;
    board_scroll_ = 0;
  }
  // The ranks.
  const float top = 118 * u, row_h = 56 * u, bottom = PageBottom(height, u);
  const int visible = std::max(1, int((bottom - top) / (row_h + 6 * u)));
  const int n = int(entries.size());
  if (pressed(ImGuiKey_DownArrow) || pressed(ImGuiKey_GamepadDpadDown) || pressed(ImGuiKey_GamepadLStickDown)) {
    board_scroll_ = std::min(std::max(0, n - visible), board_scroll_ + 1);
  }
  if (pressed(ImGuiKey_UpArrow) || pressed(ImGuiKey_GamepadDpadUp) || pressed(ImGuiKey_GamepadLStickUp)) {
    board_scroll_ = std::max(0, board_scroll_ - 1);
  }
  if (ImGui::GetIO().MouseWheel != 0) {
    board_scroll_ = std::clamp(board_scroll_ - int(ImGui::GetIO().MouseWheel), 0, std::max(0, n - visible));
  }
  if (!n) {
    Text(dl, regular_, 22 * u, {left, top + 10 * u}, kDim,
         german_ ? "Noch keine Figur mit Fortschritt: einmal spielen, dann steht sie hier."
                 : T("No figure with progress yet: play one, then it shows here."));
  }
  static const ImU32 kMedals[] = {Rgba(255, 204, 64), Rgba(200, 210, 225), Rgba(205, 127, 50)};
  for (int i = board_scroll_; i < n && i < board_scroll_ + visible; ++i) {
    const Entry& en = entries[size_t(i)];
    const float y = top + (i - board_scroll_) * (row_h + 6 * u);
    DrawQuietRow(dl, {left, y}, {right, y + row_h});
    // The place: a medal for the first three.
    const ImVec2 mc{left + 44 * u, y + row_h * 0.5f};
    char place[8];
    std::snprintf(place, sizeof(place), "%d", i + 1);
    if (i < 3 && board_list_ < 6) {
      dl->AddCircleFilled(mc, 19 * u, kMedals[i]);
      Text(dl, bold_, 20 * u, {mc.x - TextWidth(bold_, 20 * u, place) * 0.5f, mc.y - 12 * u}, Rgba(40, 30, 10), place);
    } else if (board_list_ < 6) {
      Text(dl, bold_, 20 * u, {mc.x - TextWidth(bold_, 20 * u, place) * 0.5f, mc.y - 12 * u}, kDim, place);
    }
    const ImVec2 pc{left + 104 * u, y + row_h * 0.5f};
    DrawFace(dl, pc, 24 * u, *en.f, 255, 255);
    float nx = left + 144 * u;
    if (!en.label.empty()) {
      // Titles in gold, elements in their colour; the column as wide as the widest of the list.
      float label_w = 150 * u;
      for (const Entry& other : entries) label_w = std::max(label_w, TextWidth(bold_, 20 * u, other.label) + 20 * u);
      Text(dl, bold_, 20 * u, {nx, y + 16 * u}, board_list_ == 7 ? kGold : ElementColor(en.f->element), en.label);
      nx += label_w;
    }
    Text(dl, bold_, 21 * u, {nx, y + 7 * u}, kWhite, Fit(bold_, 21 * u, en.f->name, right - nx - 320 * u));
    Text(dl, regular_, 15 * u, {nx, y + 32 * u}, kDim, Fit(regular_, 15 * u, en.f->game, right - nx - 320 * u));
    Text(dl, bold_, 21 * u, {right - 28 * u - TextWidth(bold_, 21 * u, en.text), y + 16 * u}, kGold, en.text);
  }
  const ImVec2 foot = hint_bar_.Begin(dl, width, height, u);
  float hx = foot.x;
  const float hy = foot.y, hs = hint_bar_.Size();
  hx = Hint(dl, bold_, hs, {hx, hy}, "B", Rgba(200, 60, 60), german_ ? "Zur" "\xC3\xBC" "ck" : T("Back"));
  hint_bar_.End(hx);
}

bool FiguresScreen::CanReset(const Figure& f) {
  return !f.file.empty() && f.played();
}

// Zurücksetzen (#75): the file backed up first (nothing changes if that fails), then the figure as it
// comes out of the box written over it (StartedOver: the same toy, variant and serial; an Imaginators
// toy keeps its signed blocks; a chase figure gets its level 5 and 2100 gold again, #215). It stays out of the games'
// Shared progress from then on, as one restored from a backup in a game: else it would get its old level back.
// `shares`: a game has Shared progress on, so also when nothing was shared yet. `left_out` false: that didn't work, the
// reset did.
static bool ResetFigureFile(const fs::path& file, const fs::path& figures_dir, bool shares, bool& left_out) {
  const std::optional<sp::FigureData> old = sp::LoadFigureFile(file);
  if (!old) return false;
  if (sp::BackUpFigureFile(file, sp::FigureBackupDir(file, figures_dir)).empty()) return false;
  if (!sp::SaveFigureFileAtomic(file, StartedOver(*old, false, file))) return false;
  left_out = sp::LeaveOutOfSharedProgress({&file, 1}, figures_dir, shares);
  if (!left_out) HubWarn("figure reset: shared_progress.txt is damaged or can't be written, the figure isn't left out");
  return true;
}

void FiguresScreen::DrawManage(float width, float height, float u) {
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImGuiIO& io = ImGui::GetIO();
  auto once = [](ImGuiKey k) { return ImGui::IsKeyPressed(k, false); };
  const Figure& f = manage_figure_;
  // The buttons: Behalten, Zurücksetzen (when it can), Löschen.
  std::vector<int> buttons = {0};
  if (CanReset(f)) buttons.push_back(1);
  buttons.push_back(2);
  const int count = int(buttons.size());
  int at = int(std::find(buttons.begin(), buttons.end(), manage_choice_) - buttons.begin());
  if (at >= count) at = 0;
  if (once(ImGuiKey_GamepadDpadLeft) || once(ImGuiKey_GamepadLStickLeft) || once(ImGuiKey_LeftArrow)) {
    at = (at + count - 1) % count;
  }
  if (once(ImGuiKey_GamepadDpadRight) || once(ImGuiKey_GamepadLStickRight) || once(ImGuiKey_RightArrow)) {
    at = (at + 1) % count;
  }
  const float pw = std::min(760 * u, width - 96 * u), ph = 300 * u;
  const ImVec2 a{(width - pw) * 0.5f, (height - ph) * 0.5f};
  DrawQuestionPanel(dl, width, height, a, {a.x + pw, a.y + ph}, u);
  const float x = a.x + 28 * u, w = pw - 56 * u;
  const std::string title = count == 3 ? (german_ ? "Zur\xC3\xBC" "cksetzen oder l\xC3\xB6schen: " : T("Reset or delete: "))
                                       : (german_ ? "L\xC3\xB6schen: " : T("Delete: "));
  Text(dl, bold_, 26 * u, {x, a.y + 20 * u}, kGold, Fit(bold_, 26 * u, title + f.name, w));
  // A click on a button chooses it and does it, as A would.
  const float bw = (w - 20 * u * float(count - 1)) / float(count), bh = 52 * u, by = a.y + ph - bh - 22 * u;
  bool clicked = false;
  for (int k = 0; k < count; ++k) {
    const ImVec2 p{x + float(k) * (bw + 20 * u), by}, q{p.x + bw, p.y + bh};
    if (io.MousePos.x >= p.x && io.MousePos.x < q.x && io.MousePos.y >= p.y && io.MousePos.y < q.y &&
        ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
      at = k;
      clicked = true;
    }
  }
  manage_choice_ = buttons[size_t(at)];
  static constexpr const char* kWhatEn[] = {
      "Nothing changes.",
      "Back to a new toy: level 1, no gold, upgrades, hat or nickname. The file as it is now is kept in "
      "Backups\\Figures, and the portal menu in the game can put it back (Backups).",
      "The file goes to the recycle bin (it can be restored from there)."};
  static constexpr const char* kWhatDe[] = {
      "Es \xC3\xA4ndert sich nichts.",
      "Zur\xC3\xBC" "ck wie ein neues Spielzeug: Stufe 1, kein Gold, keine Verbesserungen, kein Hut, kein Spitzname. Die "
      "Datei, wie sie jetzt ist, bleibt in Backups\\Figures, und das Portal-Men\xC3\xBC im Spiel kann sie "
      "zur\xC3\xBC" "ckholen (Sicherungen).",
      "Die Datei kommt in den Papierkorb (von dort l\xC3\xA4sst sie sich wiederherstellen)."};
  // A Spyro's Adventure chase variant comes out of its pack at level 5 with 2100 gold, and Reset gives it that (#215).
  static constexpr const char* kChaseResetEn =
      "Back to a new toy: this chase variant starts at level 5 with 2100 gold, no upgrades, hat or nickname. The "
      "file as it is now is kept in Backups\\Figures, and the portal menu in the game can put it back (Backups).";
  static constexpr const char* kChaseResetDe =
      "Zur\xC3\xBC" "ck wie ein neues Spielzeug: Diese seltene Variante beginnt auf Stufe 5 mit 2100 Gold, keine "
      "Verbesserungen, kein Hut, kein Spitzname. Die Datei, wie sie jetzt ist, bleibt in Backups\\Figures, und das "
      "Portal-Men\xC3\xBC im Spiel kann sie zur\xC3\xBC" "ckholen (Sicherungen).";
  const bool chase_reset = manage_choice_ == 1 && sp::IsMadeChaseTwin(f.twin);
  Text(dl, regular_, 20 * u, {x, a.y + 72 * u}, kWhite,
       chase_reset ? (german_ ? kChaseResetDe : T(kChaseResetEn, kChaseResetDe))
                   : (german_ ? kWhatDe[manage_choice_] : T(kWhatEn[manage_choice_], kWhatDe[manage_choice_])),
       w);
  for (int k = 0; k < count; ++k) {
    const int b = buttons[size_t(k)];
    const bool on = k == at;
    const ImVec2 p{x + float(k) * (bw + 20 * u), by}, q{p.x + bw, p.y + bh};
    const std::string label = b == 0   ? (german_ ? "Behalten" : T("Keep it"))
                              : b == 1 ? (german_ ? "Zur\xC3\xBC" "cksetzen" : T("Reset"))
                                       : (german_ ? "L\xC3\xB6schen" : T("Delete", "L\xC3\xB6schen"));
    DrawChoiceButton(dl, bold_, p, q, 22 * u, Fit(bold_, 22 * u, label, bw - 24 * u), on, b != 0);
  }
  const bool go = clicked || once(ImGuiKey_GamepadFaceDown) || once(ImGuiKey_Enter);
  if (go && manage_choice_ != 0) {
    const bool reset = manage_choice_ == 1;
    const std::string name = f.name;
    const fs::path file = f.file;
    bool left_out = true;
    std::vector<fs::path> exes;
    if (reset && games_) {
      for (const Found& g : *games_) exes.push_back(g.exe);
    }
    const bool done = reset ? ResetFigureFile(file, figures_dir_, AnySharesProgress(exes), left_out) : MovePathToTrash(file);
    message_ = reset ? (done ? (german_ ? "Zur\xC3\xBC" "ckgesetzt: " : T("Reset: ")) + name +
                                   (german_ ? " (die alte Datei liegt in Backups\\Figures)"
                                            : T(" (the old file is in Backups\\Figures)"))
                             : (german_ ? "Die Figur lie\xC3\x9F sich nicht zur\xC3\xBC" "cksetzen."
                                        : T("Could not reset the figure.")))
                     : (done ? (german_ ? "Gel\xC3\xB6scht: " : T("Deleted: ")) + name +
                                   (german_ ? " (im Papierkorb)" : T(" (in the recycle bin)"))
                             : (german_ ? "Die Figur lie\xC3\x9F sich nicht l\xC3\xB6schen."
                                        : T("Could not delete the figure.")));
    if (!left_out) {
      message_ += german_ ? ". Die Spiele geben ihr vielleicht wieder den geteilten Fortschritt: shared_progress.txt im "
                            "Figurenordner ist besch\xC3\xA4" "digt oder gesperrt."
                          : T(". The games may give it the shared progress again: shared_progress.txt in the figures folder is "
                            "damaged or locked.");
    }
    message_until_ = ImGui::GetTime() + (left_out ? 6.0 : 12.0);
    message_kind_ = done ? NoticeKind::kGood : NoticeKind::kBad;
    // The lists again (f is gone with them), the same tab and chip; after a reset the same figure
    // chosen, after a delete the one that took its place.
    const int tab = tab_, kind = kind_, selected = selected_;
    const bool all = all_;
    const std::string versions = versions_of_;
    Open(figures_dir_);
    tab_ = tab;
    kind_ = kind;
    all_ = all;
    versions_of_ = versions;
    selected_ = selected;
    if (reset) Select([&](const Figure& other) { return other.file == file; });
  } else if (go || once(ImGuiKey_Escape) || once(ImGuiKey_GamepadFaceRight)) {
    managing_ = false;
  }
  const ImVec2 foot = hint_bar_.Begin(dl, width, height, u);
  float hx = foot.x;
  const float hy = foot.y, hs = hint_bar_.Size();
  hx = Hint(dl, bold_, hs, {hx, hy}, "A", Rgba(70, 170, 70), german_ ? "W\xC3\xA4hlen" : T("Choose"));
  hx = Hint(dl, bold_, hs, {hx, hy}, "B", Rgba(80, 90, 140), german_ ? "Behalten" : T("Keep it"));
  hint_bar_.End(hx);
}

void FiguresScreen::DrawGroups(float width, float height, float u) {
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImGuiIO& io = ImGui::GetIO();
  auto pressed = [](ImGuiKey k) { return ImGui::IsKeyPressed(k, true); };
  auto once = [](ImGuiKey k) { return ImGui::IsKeyPressed(k, false); };
  const int n = int(groups_.size());
  // Two columns once one would get too long.
  const int cols = n > 9 ? 2 : 1, rows = (n + cols - 1) / cols;
  if (pressed(ImGuiKey_UpArrow) || pressed(ImGuiKey_GamepadDpadUp) || pressed(ImGuiKey_GamepadLStickUp)) {
    group_at_ = (group_at_ + n - 1) % n;
  }
  if (pressed(ImGuiKey_DownArrow) || pressed(ImGuiKey_GamepadDpadDown) || pressed(ImGuiKey_GamepadLStickDown)) {
    group_at_ = (group_at_ + 1) % n;
  }
  if (pressed(ImGuiKey_LeftArrow) || pressed(ImGuiKey_GamepadDpadLeft) || pressed(ImGuiKey_GamepadLStickLeft)) {
    if (group_at_ >= rows) group_at_ -= rows;
  }
  if (pressed(ImGuiKey_RightArrow) || pressed(ImGuiKey_GamepadDpadRight) || pressed(ImGuiKey_GamepadLStickRight)) {
    if (cols > 1 && group_at_ < rows) group_at_ = std::min(group_at_ + rows, n - 1);
  }
  // Every game's twelve rows still leave room above the hints.
  const float row = (rows > 10 ? 35 : 38) * u, pw = std::min((cols > 1 ? 860 : 560) * u, width - 96 * u);
  const float ph = 144 * u + row * float(rows);
  const ImVec2 a{(width - pw) * 0.5f, std::max(20 * u, (height - ph) * 0.5f - 20 * u)};
  DrawQuestionPanel(dl, width, height, a, {a.x + pw, a.y + ph}, u);
  const float x = a.x + 28 * u, w = pw - 56 * u;
  const std::string where = tab_ >= 0 ? std::string(kGames[tab_]) : (german_ ? "alle Spiele" : T("every game"));
  Text(dl, bold_, 26 * u, {x, a.y + 20 * u}, kGold,
       Fit(bold_, 26 * u, (german_ ? "Hab ich: ganze Gruppen, " : T("I own it: whole groups, ")) + where, w));
  Text(dl, regular_, 17 * u, {x, a.y + 56 * u}, kDim,
       german_ ? "F\xC3\xBCr deine Sammlung in Core of Light. Figurendateien entstehen dabei nicht."
               : T("For your collection in the launcher. It makes no figure files."),
       w);
  const float cw = (w - (cols > 1 ? 20 * u : 0)) / float(cols), top = a.y + 96 * u;
  bool clicked = false;
  for (int i = 0; i < n; ++i) {
    const MarkGroup& g = groups_[size_t(i)];
    const ImVec2 p{x + float(i / rows) * (cw + 20 * u), top + float(i % rows) * row}, q{p.x + cw, p.y + row - 5 * u};
    if (io.MousePos.x >= p.x && io.MousePos.x < q.x && io.MousePos.y >= p.y && io.MousePos.y < q.y) {
      if (io.MouseDelta.x != 0 || io.MouseDelta.y != 0) group_at_ = i;
      if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        group_at_ = i;
        clicked = true;
      }
    }
    if (i == group_at_) DrawChosenRow(dl, p, q);
    // The box, ticked when the group is chosen.
    const float s = 18 * u, by = (p.y + q.y - s) * 0.5f, bx = p.x + 10 * u;
    dl->AddRectFilled({bx, by}, {bx + s, by + s}, Rgba(8, 14, 36, 235), 4 * u);
    dl->AddRect({bx, by}, {bx + s, by + s}, g.chosen ? kGold : Rgba(120, 150, 215, 200), 4 * u, 0, 1.6f * u);
    if (g.chosen) {
      dl->AddLine({bx + 4 * u, by + 9 * u}, {bx + 8 * u, by + 13 * u}, kGold, 2.6f * u);
      dl->AddLine({bx + 8 * u, by + 13 * u}, {bx + 14 * u, by + 5 * u}, kGold, 2.6f * u);
    }
    const std::string count = std::to_string(g.total - g.missing) + "/" + std::to_string(g.total);
    const float tw = TextWidth(regular_, 17 * u, count);
    Text(dl, regular_, 17 * u, {q.x - tw - 12 * u, p.y + 7 * u}, kDim, count);
    const std::string name = g.name.starts_with("Series ") ? Badge(g.name, german_)
                             : german_ && g.name == "Sidekicks" ? "Erste Mini-Skylander"  // the Minis are a row of their own
                                                                : Category(g.name, german_);
    Text(dl, bold_, 19 * u, {bx + s + 12 * u, p.y + 5 * u}, g.chosen ? kWhite : kDim,
         Fit(bold_, 19 * u, name, cw - tw - s - 48 * u));
  }
  if (clicked || once(ImGuiKey_GamepadFaceDown) || once(ImGuiKey_Enter) || once(ImGuiKey_Space)) {
    groups_[size_t(group_at_)].chosen = !groups_[size_t(group_at_)].chosen;
  }
  int missing = 0, marked = 0;
  for (const MarkGroup& g : groups_) {
    if (!g.chosen) continue;
    missing += g.missing;
    marked += g.marked;
  }
  if (!message_.empty() && ImGui::GetTime() < message_until_) {
    Text(dl, bold_, 18 * u, {x, a.y + ph - 38 * u}, Rgba(110, 220, 110), Fit(bold_, 18 * u, message_, w));
  }
  // X: all of the chosen groups that are still missing; Y: the marks of the chosen groups back (figures with a file stay).
  const bool mark = missing && (once(ImGuiKey_GamepadFaceLeft) || once(ImGuiKey_X));
  const bool unmark = !mark && marked && (once(ImGuiKey_GamepadFaceUp) || once(ImGuiKey_Y) || once(ImGuiKey_C));
  if (mark || unmark) {
    for (const Figure& f : catalog_) {
      if (f.twin || f.another || (tab_ >= 0 && f.game != kGames[tab_]) || (mark ? f.owned : !f.marked)) continue;
      const sp::SkylanderInfo* info = sp::FindSkylander(f.id, f.variant);
      if (!info) continue;
      const std::string name = MarkGroupOf(*info);
      if (std::none_of(groups_.begin(), groups_.end(), [&](const MarkGroup& g) { return g.chosen && g.name == name; })) {
        continue;
      }
      if (mark) marked_.insert({f.id, f.variant}); else marked_.erase({f.id, f.variant});
    }
    const bool saved = SaveMarks();
    grouping_ = true;  // Open closed the page
    CountGroups();
    message_ = !saved ? (german_ ? "Die Liste lie\xC3\x9F sich nicht speichern." : T("The list could not be saved."))
               : mark ? std::to_string(missing) + (german_ ? " eingetragen." : T(" marked as yours."))
                      : std::to_string(marked) + (german_ ? " wieder ausgetragen." : T(" marks removed."));
    message_until_ = ImGui::GetTime() + 5.0;
  } else if (once(ImGuiKey_Escape) || once(ImGuiKey_GamepadFaceRight) || once(ImGuiKey_GamepadL3) || once(ImGuiKey_G)) {
    grouping_ = false;
  }
  const ImVec2 foot = hint_bar_.Begin(dl, width, height, u);
  float hx = foot.x;
  const float hy = foot.y, hs = hint_bar_.Size();
  hx = Hint(dl, bold_, hs, {hx, hy}, "A", Rgba(70, 170, 70), german_ ? "Ausw\xC3\xA4hlen" : T("Choose"));
  if (missing) {
    hx = Hint(dl, bold_, hs, {hx, hy}, "X", Rgba(50, 120, 220),
              ((german_ ? "Hab ich alle (" : T("I own them all (")) + std::to_string(missing) + ")").c_str());
  }
  if (marked) {
    hx = Hint(dl, bold_, hs, {hx, hy}, "Y", Rgba(220, 180, 40),
              ((german_ ? "Wieder austragen (" : T("Remove the marks (")) + std::to_string(marked) + ")").c_str());
  }
  hx = Hint(dl, bold_, hs, {hx, hy}, "B", Rgba(200, 60, 60), german_ ? "Zur\xC3\xBC" "ck" : T("Back"));
  hint_bar_.End(hx);
}

void FiguresScreen::DrawCopy(float width, float height, float u) {
  ImDrawList* dl = ImGui::GetWindowDrawList();
  auto pressed = [](ImGuiKey k) { return ImGui::IsKeyPressed(k, true); };
  const int n = int(copy_targets_.size());
  if (pressed(ImGuiKey_UpArrow) || pressed(ImGuiKey_GamepadDpadUp) || pressed(ImGuiKey_GamepadLStickUp)) {
    copy_target_ = (copy_target_ + n - 1) % n;
  }
  if (pressed(ImGuiKey_DownArrow) || pressed(ImGuiKey_GamepadDpadDown) || pressed(ImGuiKey_GamepadLStickDown)) {
    copy_target_ = (copy_target_ + 1) % n;
  }
  const float pw = std::min(640 * u, width - 96 * u), row = 46 * u;
  const float ph = 120 * u + row * float(n);
  const ImVec2 a{(width - pw) * 0.5f, (height - ph) * 0.5f};
  DrawQuestionPanel(dl, width, height, a, {a.x + pw, a.y + ph}, u);
  Text(dl, bold_, 26 * u, {a.x + 28 * u, a.y + 20 * u}, kGold,
       Fit(bold_, 26 * u, (german_ ? "Kopieren: " : T("Copy: ")) + copy_figure_.name, pw - 56 * u));
  Text(dl, regular_, 18 * u, {a.x + 28 * u, a.y + 58 * u}, kDim,
       german_ ? "In welches Profil? Die Figur bleibt auch hier, wie sie ist."
               : T("To which profile? The figure stays here too, unchanged."));
  for (int i = 0; i < n; ++i) {
    const float y = a.y + 96 * u + row * float(i);
    if (i == copy_target_) {
      DrawChosenRow(dl, {a.x + 20 * u, y - 4 * u}, {a.x + pw - 20 * u, y + row - 10 * u});
    }
    Text(dl, bold_, 22 * u, {a.x + 36 * u, y + 2 * u}, i == copy_target_ ? kWhite : kDim, copy_targets_[size_t(i)].name);
  }
  if (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false) || ImGui::IsKeyPressed(ImGuiKey_Enter, false)) {
    const Profile& target = copy_targets_[size_t(copy_target_)];
    std::error_code ec;
    fs::path rel = fs::relative(copy_figure_.file.parent_path(), figures_dir_, ec);
    if (ec || rel.empty() || rel.u8string().starts_with(u8"..")) rel.clear();
    const fs::path dir = ProfileFiguresDir(target) / rel;
    fs::create_directories(dir, ec);
    const std::u8string stem = copy_figure_.file.stem().u8string();
    fs::path dest = sp::UniqueFigurePath(dir, std::string(stem.begin(), stem.end()));
    // Keep the file's own extension (.sky, .bin) when it isn't .dump.
    if (copy_figure_.file.extension() != ".dump") dest.replace_extension(copy_figure_.file.extension());
    const bool copied = !fs::exists(dest, ec) && fs::copy_file(copy_figure_.file, dest, ec) && !ec;
    message_ = copied ? (german_ ? "Kopiert ins Profil " : T("Copied to the profile ")) + target.name
                      : (german_ ? "Konnte nicht kopieren" : T("Could not copy"));
    message_until_ = ImGui::GetTime() + 5.0;
    message_kind_ = copied ? NoticeKind::kGood : NoticeKind::kBad;
    copying_ = false;
  } else if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false)) {
    copying_ = false;
  }
  const ImVec2 foot = hint_bar_.Begin(dl, width, height, u);
  float hx = foot.x;
  const float hy = foot.y, hs = hint_bar_.Size();
  hx = Hint(dl, bold_, hs, {hx, hy}, "A", Rgba(70, 170, 70), german_ ? "Kopieren" : T("Copy"));
  hx = Hint(dl, bold_, hs, {hx, hy}, "B", Rgba(200, 60, 60), german_ ? "Abbrechen" : T("Cancel"));
  hint_bar_.End(hx);
}

}  // namespace coreoflight
