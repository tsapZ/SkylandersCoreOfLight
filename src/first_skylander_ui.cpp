#include "first_skylander_ui.h"

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstdlib>
#include <random>
#include <system_error>
#include <unordered_set>

#include "game_modes_ui.h"
#include "heading.h"
#include "hints.h"
#include "hub_log.h"
#include "imgui.h"
#include "nxe_art.h"
#include "portal/figure_catalog.h"
#include "portal_rex/element_shape.h"
#include "portal_rex/stone_portal.h"
#include "textures.h"

namespace coreoflight {
namespace {

namespace sp = skylanders::portal;
namespace logic = skylanders::portal::run;
namespace fs = std::filesystem;

constexpr float kPi = 3.14159265f;
// When what happens, in seconds after the choice.
constexpr float kDropAt = 1.25f, kOutAt = 1.4f, kDone = 2.4f;

ImU32 Rgba(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }
ImU32 WithAlpha(ImU32 col, float alpha) {
  return (col & 0x00FFFFFF) | (ImU32(std::clamp(alpha, 0.0f, 1.0f) * 255.0f) << 24);
}

const ImU32 kGold = Rgba(255, 204, 64);
const ImU32 kWhite = Rgba(255, 255, 255);
const ImU32 kDim = Rgba(205, 216, 240);
const ImU32 kRed = Rgba(240, 110, 110);

float TextWidth(ImFont* font, float size, const std::string& text) {
  return font->CalcTextSizeA(size, FLT_MAX, 0.0f, text.c_str()).x;
}

void Centred(ImDrawList* dl, ImFont* font, float size, ImVec2 top, ImU32 col, const std::string& text) {
  const ImVec2 at{top.x - TextWidth(font, size, text) * 0.5f, top.y};
  dl->AddText(font, size, {at.x + 2, at.y + 2}, WithAlpha(Rgba(5, 12, 34), float(col >> 24) / 255.0f * 0.6f), text.c_str());
  dl->AddText(font, size, at, col, text.c_str());
}

float Hint(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, const char* button, ImU32 col, const std::string& label,
           const char* key = nullptr) {
  const float w = HintGlyph(dl, font, size, pos, button, col, key);
  dl->AddText(font, size, {pos.x + w + size * 0.45f, pos.y}, kWhite, label.c_str());
  const float end = pos.x + w + size * 0.45f + TextWidth(font, size, label);
  HintClickArea(pos, {end, pos.y + size * 1.2f}, button);
  return end + size * 1.3f;
}

float Span(float t, float from, float to) { return std::clamp((t - from) / (to - from), 0.0f, 1.0f); }
float Soft(float x) { return x * x * (3 - 2 * x); }
// Comes in a little too far and settles.
float Overshoot(float x) {
  const float s = 1.6f, y = x - 1;
  return y * y * ((s + 1) * y + s) + 1;
}

struct ElementLook {
  const char* de;
  const char* en;
  ImU32 light;  // what its portal shines in
  ImU32 face;   // behind the Skylander's picture
};
ElementLook LookOf(sp::Element element) {
  switch (element) {
    case sp::Element::kMagic: return {"Magie", "Magic", Rgba(206, 150, 255), Rgba(84, 40, 126)};
    case sp::Element::kEarth: return {"Erde", "Earth", Rgba(222, 164, 104), Rgba(104, 56, 22)};
    case sp::Element::kWater: return {"Wasser", "Water", Rgba(120, 194, 255), Rgba(19, 74, 138)};
    case sp::Element::kFire: return {"Feuer", "Fire", Rgba(255, 126, 70), Rgba(150, 30, 14)};
    case sp::Element::kTech: return {"Technik", "Tech", Rgba(255, 182, 52), Rgba(160, 82, 6)};
    case sp::Element::kUndead: return {"Untot", "Undead", Rgba(196, 200, 226), Rgba(64, 60, 92)};
    case sp::Element::kLife: return {"Leben", "Life", Rgba(128, 226, 92), Rgba(30, 104, 34)};
    case sp::Element::kAir: return {"Luft", "Air", Rgba(140, 222, 255), Rgba(28, 104, 160)};
    case sp::Element::kLight: return {"Licht", "Light", Rgba(255, 240, 170), Rgba(140, 116, 36)};
    case sp::Element::kDark: return {"Dunkelheit", "Dark", Rgba(172, 140, 224), Rgba(48, 30, 76)};
    default: return {"Skylander", "Skylander", Rgba(168, 210, 255), Rgba(28, 62, 128)};
  }
}

// A soft round light: `middle` in the centre, nothing at the edge.
void Glow(ImDrawList* dl, ImVec2 c, float r, ImU32 middle) {
  if ((middle >> 24) == 0) return;
  constexpr int kSides = 48;
  const ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
  dl->PrimReserve(kSides * 3, kSides + 1);
  const auto first = dl->_VtxCurrentIdx;
  dl->PrimWriteVtx(c, uv, middle);
  for (int i = 0; i < kSides; ++i) {
    const float a = 2 * kPi * float(i) / kSides;
    dl->PrimWriteVtx({c.x + std::cos(a) * r, c.y + std::sin(a) * r}, uv, middle & 0x00FFFFFF);
  }
  for (int i = 0; i < kSides; ++i) {
    dl->PrimWriteIdx(ImDrawIdx(first));
    dl->PrimWriteIdx(ImDrawIdx(first + 1 + i));
    dl->PrimWriteIdx(ImDrawIdx(first + 1 + (i + 1) % kSides));
  }
}

// Beams out of the middle, turning slowly.
void Beams(ImDrawList* dl, ImVec2 c, float r, ImU32 light, float alpha, float turn) {
  if (alpha <= 0) return;
  const ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
  for (int i = 0; i < 12; ++i) {
    const float a = turn + 2 * kPi * float(i) / 12, half = i % 2 ? 0.05f : 0.09f, len = r * (i % 2 ? 0.75f : 1.0f);
    dl->PrimReserve(3, 3);
    const auto first = dl->_VtxCurrentIdx;
    dl->PrimWriteVtx(c, uv, WithAlpha(light, alpha));
    dl->PrimWriteVtx({c.x + std::cos(a - half) * len, c.y + std::sin(a - half) * len}, uv, light & 0x00FFFFFF);
    dl->PrimWriteVtx({c.x + std::cos(a + half) * len, c.y + std::sin(a + half) * len}, uv, light & 0x00FFFFFF);
    for (int k = 0; k < 3; ++k) dl->PrimWriteIdx(ImDrawIdx(first + k));
  }
}

// The picture of an element's sign a game left (Pictures\<game>\element-<name>.png): this game's, else another's.
// `coin`: Imaginators' glass ball (1) or SuperChargers' medal (2) when one of them has left it, sharper than the plain signs and
// finished coins already; the same kind for every element, as each game leaves all of its signs at once.
fs::path SignOf(sp::Element element, size_t game, int& coin) {
  std::string name(sp::ElementName(element));
  for (char& c : name) c = char(std::tolower(static_cast<unsigned char>(c)));
  const auto look = [&](size_t index) -> fs::path {
    const std::string dir = AllGames()[index].name_en;
    for (const fs::path& figures : {FiguresDir(), MainFiguresDir()}) {
      std::error_code ec;
      const fs::path file =
          figures.parent_path() / "Pictures" / fs::path(std::u8string(dir.begin(), dir.end())) / ("element-" + name + ".png");
      if (fs::exists(file, ec)) return file;
    }
    return {};
  };
  coin = 0;
  if (fs::path ball = look(5); !ball.empty()) {
    coin = 1;
    return ball;
  }
  if (fs::path medal = look(4); !medal.empty()) {
    coin = 2;
    return medal;
  }
  if (const fs::path own = look(game); !own.empty()) return own;
  for (size_t i = AllGames().size(); i-- > 0;) {
    if (const fs::path other = look(i); !other.empty()) return other;
  }
  return {};
}

logic::Random Draws() {
  return [] {
    static std::random_device device;
    return uint32_t(device());
  };
}

// Imaginators' own toys need a figure file of the player's, which the launcher can't promise: there only the Skylanders
// that have a toy from another game can come (the game's portal menu makes those).
std::unordered_set<std::string> PlayableIn(const std::string& game) {
  std::unordered_set<std::string> keys;
  if (game != "Imaginators") return keys;
  for (const sp::SkylanderInfo& sky : sp::AllSkylanders()) {
    if (sky.game != "Imaginators") keys.insert(logic::NameKey(sp::CharacterName(sky)));
  }
  return keys;
}

}  // namespace

void FirstSkylanderScreen::Init(ImFont* regular, ImFont* bold, bool german) {
  regular_ = regular;
  bold_ = bold;
  german_ = german;
}

bool FirstSkylanderScreen::Open(const std::vector<Found>& found, size_t game, bool animations) {
  if (ActiveRunKind(found) != RunKind::kNuzlocke) return false;
  run_file_ = FiguresDir() / "nuzlocke_run.txt";
  std::error_code ec;
  const auto text = ReadRunText(run_file_);
  if (!text && fs::exists(run_file_, ec)) return false;  // can't be read right now: the game says so itself
  const std::string name = AllGames()[game].name_en;
  run_ = logic::ParseRunState(text.value_or(std::string()));
  run_.nuzlocke = true;
  run_.only = PlayableIn(name);
  if (!logic::DealPacks(run_, name, 0, Draws())) return false;
  game_ = game;
  animations_ = animations;
  const auto mode = ProfileMode(found);
  const auto times = mode.find("run_redraw");
  redraws_ = times == mode.end() ? 0u : unsigned(std::max(std::atoi(times->second.c_str()), 0));
  error_.clear();
  chosen_ = -1;
  row_ = 1;
  play_ = false;
  // Kept at once: leaving and coming back must not deal new ones.
  if (!Save()) return false;
  ReadChoices();
  open_ = true;
  return true;
}

bool FirstSkylanderScreen::Save() {
  if (ReplaceRunText(run_file_, logic::FormatRunState(run_))) return true;
  HubWarn("nuzlocke: could not write nuzlocke_run.txt");
  return false;
}

void FirstSkylanderScreen::ReadChoices() {
  choices_.clear();
  const std::string game = AllGames()[game_].name_en;
  for (const std::string& name : logic::SplitList(run_.packs)) {
    Choice choice;
    choice.name = name;
    // The first of the character's figures with a picture; its element from the first one in any case.
    for (const sp::SkylanderInfo& sky : sp::AllSkylanders()) {
      if (logic::NameKey(sp::CharacterName(sky)) != logic::NameKey(name)) continue;
      if (choice.element == sp::Element::kNone) choice.element = sp::FigureElement(sky);
      choice.face = FigurePicture(sky.id, sky.variant, game);
      if (!choice.face.empty()) break;
    }
    choice.sign = SignOf(choice.element, game_, choice.coin);
    choices_.push_back(std::move(choice));
  }
  row_ = std::clamp(row_, 0, std::max(int(choices_.size()) - 1, 0));
}

void FirstSkylanderScreen::Choose(int index) {
  if (index < 0 || index >= int(choices_.size())) return;
  logic::RunState before = run_;
  const std::string name = logic::OpenPack(run_, 0, size_t(index));
  if (name.empty() || !Save()) {
    run_ = std::move(before);
    error_ = german_ ? "Der Durchlauf konnte nicht gespeichert werden." : "The run couldn't be saved.";
    return;
  }
  error_.clear();
  HubLog("nuzlocke: " + name + " is the first Skylander");
  chosen_ = index;
  chosen_at_ = ImGui::GetTime() - (animations_ ? 0.0 : double(kDone));
}

bool FirstSkylanderScreen::TakePlay(size_t& game) {
  if (!play_) return false;
  play_ = false;
  game = game_;
  return true;
}

// One portal with its sign, `t` seconds after the choice (below 0: nothing chosen yet).
void FirstSkylanderScreen::DrawChoice(ImDrawList* dl, int index, float width, float height, float u, float t) {
  const Choice& choice = choices_[size_t(index)];
  const ElementLook look = LookOf(choice.element);
  const bool mine = index == chosen_, on = chosen_ < 0 && index == row_;
  const float go = Soft(Span(t, 0.1f, 0.7f));
  const float n = float(choices_.size()), step = std::min(width * 0.29f, 440 * u);
  const float home = width * 0.5f + (float(index) - (n - 1) * 0.5f) * step;
  // The chosen one comes to the middle, the others leave to their sides.
  const float side = index < chosen_ ? -1.0f : 1.0f;
  const float x = chosen_ < 0 ? home : mine ? home + (width * 0.5f - home) * go : home + side * width * go;
  const float r = std::min(150 * u, step * 0.40f) * (mine ? 1 + 0.35f * go : on ? 1.05f : 1.0f);
  const ImVec2 c{x, height * 0.60f - (mine ? 34 * u * go : 0.0f)};  // room for the name and a line under it
  if (x < -2 * r || x > width + 2 * r) return;
  // The chosen one's symbol comes to the front, where it can be seen to glow.
  const sp::Element lit = mine || on ? choice.element : sp::Element::kNone;
  skylanders::menu_draw::DrawStonePortal(dl, c, r, look.light, false, lit, !animations_);

  const float flash = Span(t, 1.3f, 1.5f) * (1 - Span(t, 1.5f, 2.2f));
  const float big = r * 0.66f;
  if (mine) {
    const ImVec2 middle{c.x, c.y + r * 0.05f - big};
    Beams(dl, middle, r * 2.7f, look.light, Span(t, 1.5f, 1.9f) * 0.42f, animations_ ? t * 0.25f : 0.0f);
    Glow(dl, {c.x, c.y - r * 0.2f}, r * 2.5f, WithAlpha(look.light, flash * 0.9f));
  }
  // The sign over it: still, then faster and faster, then down into the light.
  const float gone = mine ? Span(t, kDropAt, kDropAt + 0.17f) : 0.0f;
  if (gone < 1) {
    const float sway = animations_ && !mine ? std::sin(float(ImGui::GetTime()) * 1.4f + float(index) * 2) * 6 * u : 0.0f;
    const float spin = mine ? Span(t, 0.35f, 1.45f) * Span(t, 0.35f, 1.45f) * kPi * 6 : 0.0f;
    const float size = r * 0.50f * (1 - gone * 0.5f), thin = std::max(std::fabs(std::cos(spin)), 0.05f);
    const ImVec2 s{c.x, c.y - r * 0.92f + sway + gone * r * 0.8f};
    const ImU32 tint = WithAlpha(kWhite, 1 - gone);
    // A stone coin: the element's colour in the cards' frame, its sign on it.
    const ImTextureID ring = choice.coin == 2 ? ImTextureID{} : LoadUiTexture(kUiStoneRing);  // the medal has its own rim
    if (!ring) Glow(dl, s, size * 2.1f, WithAlpha(look.light, (on || mine ? 0.55f : 0.25f) * (1 - gone)));
    if (ring) {
      Glow(dl, s, size * 2.1f, WithAlpha(look.light, (on || mine ? 0.55f : 0.25f) * (1 - gone)));
      dl->AddEllipseFilled(s, {size * thin, size}, WithAlpha(look.face, 1 - gone), 0, 64);
      if (thin > 0.5f) Glow(dl, {s.x, s.y - size * 0.25f}, size * 0.85f * thin, WithAlpha(look.light, 0.55f * (1 - gone)));
    }
    if (const ImTextureID sign = choice.sign.empty() ? ImTextureID{} : LoadTexture(choice.sign)) {
      const float in = choice.coin == 1 ? size * 1.26f : choice.coin == 2 ? size * 1.15f : ring ? size * 1.25f : size;  // the pictures have a wide clear edge
      dl->AddImage(sign, {s.x - in * thin, s.y - in}, {s.x + in * thin, s.y + in}, {0, 0}, {1, 1}, tint);
    } else {
      if (!ring) dl->AddEllipseFilled(s, {size * thin, size}, WithAlpha(look.face, 1 - gone), 0, 48);
      if (thin > 0.4f) {
        skylanders::menu_draw::DrawElementShape(dl, s, size * 0.62f * thin, choice.element, tint, WithAlpha(look.face, 1 - gone),
                                                WithAlpha(look.light, 1 - gone));
      }
    }
    if (ring) {
      const float o = size * 1.2f;
      dl->AddImage(ring, {s.x - o * thin, s.y - o}, {s.x + o * thin, s.y + o}, {0, 0}, {1, 1}, tint);
    }
  }
  if (mine && t > kOutAt) {
    const float p = Overshoot(Span(t, kOutAt, kOutAt + 0.55f)), size = big * (0.35f + 0.65f * p);
    const ImVec2 f{c.x, c.y + r * 0.05f - size * p};
    dl->AddCircleFilled(f, size, look.face, 64);
    if (const ImTextureID face = choice.face.empty() ? ImTextureID{} : LoadTexture(choice.face)) {
      DrawRoundPicture(dl, face, f, size, kWhite);
    } else {  // no game has left its picture yet: its element
      skylanders::menu_draw::DrawElementShape(dl, f, size * 0.62f, choice.element, kWhite, look.face, look.light);
    }
  }
  skylanders::menu_draw::DrawStonePortal(dl, c, r, look.light, true, lit, !animations_);
  if (chosen_ < 0) {
    const char* name = german_ ? look.de : look.en;
    const ImVec2 under{c.x, c.y + r * skylanders::menu_draw::kStonePortalBelow + 16 * u};
    float size = (on ? 46 : 40) * u;
    if (const float w = HeadingWidth(size, name); w > step * 0.92f) size *= step * 0.92f / w;
    if (!DrawHeading(dl, under, size, name, HeadingInkOf(look.light, look.face), on ? 1.0f : 0.82f, -0.10f)) {
      Centred(dl, bold_, 27 * u, under, on ? kGold : kWhite, name);
    }
  }
}

void FirstSkylanderScreen::Draw(float width, float height) {
  ImGui::SetNextWindowPos({0, 0});
  ImGui::SetNextWindowSize({width, height});
  // "firstskylander", as LauncherUi::Draw names the screen: its slide-in finds the window by that name.
  ImGui::Begin("firstskylander", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground |
                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNav);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImGuiIO& io = ImGui::GetIO();
  const float u = UiScale(width, height);
  if (!DrawSky(dl, width, height)) DrawBackdrop(dl, width, height, {});
  dl->AddRectFilled({0, 0}, {width, height}, Rgba(9, 24, 70, 90));

  auto pressed = [](ImGuiKey k) { return ImGui::IsKeyPressed(k, true); };
  auto once = [](ImGuiKey k) { return ImGui::IsKeyPressed(k, false); };
  const bool accept = once(ImGuiKey_Enter) || once(ImGuiKey_Space) || once(ImGuiKey_GamepadFaceDown);
  const bool back = once(ImGuiKey_Escape) || once(ImGuiKey_GamepadFaceRight);
  const int count = int(choices_.size());
  const unsigned left = redraws_ > run_.redrawn ? redraws_ - run_.redrawn : 0;
  const bool was_open = chosen_ < 0;
  if (was_open) {
    if (pressed(ImGuiKey_LeftArrow) || pressed(ImGuiKey_GamepadDpadLeft) || pressed(ImGuiKey_GamepadLStickLeft)) {
      row_ = std::max(row_ - 1, 0);
    }
    if (pressed(ImGuiKey_RightArrow) || pressed(ImGuiKey_GamepadDpadRight) || pressed(ImGuiKey_GamepadLStickRight)) {
      row_ = std::min(row_ + 1, count - 1);
    }
    // The mouse: the third of the screen it is in, between the title and the bar.
    bool clicked = false;
    if (count > 0 && io.MousePos.y > height * 0.2f && io.MousePos.y < PageBottom(height, u)) {
      const float step = std::min(width * 0.29f, 440 * u);
      const int over = int(std::lround((io.MousePos.x - width * 0.5f) / step + float(count - 1) * 0.5f));
      if (over >= 0 && over < count) {
        if (io.MouseDelta.x != 0 || io.MouseDelta.y != 0) row_ = over;
        clicked = ImGui::IsMouseClicked(ImGuiMouseButton_Left);
        if (clicked) row_ = over;
      }
    }
    if (back) {
      open_ = false;
    } else if (accept || clicked) {
      Choose(row_);
    } else if (left && (once(ImGuiKey_GamepadFaceLeft) || once(ImGuiKey_X))) {
      logic::RunState before = run_;
      if (logic::RedrawPacks(run_, AllGames()[game_].name_en, 0, redraws_, Draws()) && Save()) {
        ReadChoices();
      } else {
        run_ = std::move(before);
      }
    }
  }
  const float t = chosen_ < 0 ? -1.0f : float(ImGui::GetTime() - chosen_at_);
  // An impatient press shows the Skylander at once; the next one starts the game.
  if (!was_open && t < kDone && accept) chosen_at_ = ImGui::GetTime() - double(kDone);
  const bool done = t >= kDone;
  if (!was_open && done) {
    if (accept) play_ = true;
    if (accept || back) open_ = false;  // B: back to the start screen, the Skylander stays in the run
  }

  if (chosen_ < 0) {
    const char* title = german_ ? "Dein erster Skylander" : "Your first Skylander";
    if (!DrawHeading(dl, {width * 0.5f, 34 * u}, 58 * u, title, kHeadingLight, 1.0f, 0.28f)) {
      Centred(dl, bold_, 46 * u, {width * 0.5f, 48 * u}, kGold, title);
    }
    Centred(dl, regular_, 22 * u, {width * 0.5f, 122 * u}, kDim,
            german_ ? "Drei Elemente, hinter jedem wartet ein Skylander. W\xC3\xA4hle eins."
                    : "Three elements, a Skylander behind each. Choose one.");
  }
  for (int i = 0; i < count; ++i) {
    if (i != chosen_) DrawChoice(dl, i, width, height, u, t);
  }
  if (chosen_ >= 0 && chosen_ < count) {
    DrawChoice(dl, chosen_, width, height, u, t);
    const float in = Span(t, 2.0f, kDone);
    const std::string& name = choices_[size_t(chosen_)].name;
    const float y = height * 0.60f - 34 * u + std::min(150 * u, width * 0.116f) * 1.35f * skylanders::menu_draw::kStonePortalBelow + 8 * u;
    const ElementLook look = LookOf(choices_[size_t(chosen_)].element);
    if (!DrawHeading(dl, {width * 0.5f, y + 4 * u}, 50 * u, name, HeadingInkOf(look.light, look.face), in, -0.08f)) {
      Centred(dl, bold_, 42 * u, {width * 0.5f, y}, WithAlpha(kGold, in), name);
    }
    Centred(dl, regular_, 22 * u, {width * 0.5f, y + 66 * u}, WithAlpha(kDim, in),
            german_ ? "ist jetzt in deinem Durchlauf." : "joins your run.");
  }
  if (!error_.empty()) Centred(dl, bold_, 20 * u, {width * 0.5f, PageBottom(height, u) - 26 * u}, kRed, error_);

  const ImVec2 foot = hint_bar_.Begin(dl, width, height, u);
  float hx = foot.x;
  const float hs = hint_bar_.Size();
  if (chosen_ < 0) {
    hx = Hint(dl, bold_, hs, {hx, foot.y}, "A", Rgba(70, 160, 70), german_ ? "\xC3\x96" "ffnen" : "Open");
    if (left) {
      const std::string again = german_ ? "Neu ziehen (noch " + std::to_string(left) + "x)" : "Draw again (" + std::to_string(left) + " left)";
      hx = Hint(dl, bold_, hs, {hx, foot.y}, "X", Rgba(50, 120, 220), again, "X");
    }
    hx = Hint(dl, bold_, hs, {hx, foot.y}, "B", Rgba(200, 60, 60), german_ ? "Zur\xC3\xBC" "ck" : "Back");
  } else {
    hx = Hint(dl, bold_, hs, {hx, foot.y}, "A", Rgba(70, 160, 70), done ? (german_ ? "Spielen" : "Play") : (german_ ? "Weiter" : "Skip"));
    if (done) hx = Hint(dl, bold_, hs, {hx, foot.y}, "B", Rgba(200, 60, 60), german_ ? "Zur\xC3\xBC" "ck" : "Back");
  }
  hint_bar_.End(hx);
  ImGui::End();
}

}  // namespace coreoflight
