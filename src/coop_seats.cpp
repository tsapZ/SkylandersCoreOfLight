#include "coop_seats.h"

#include <algorithm>
#include <cfloat>
#include <cmath>

#include "game_font.h"
#include "hints.h"
#include "imgui_internal.h"
#include "launcher_style.h"

namespace coreoflight {
namespace {

const ImU32 kGold = IM_COL32(255, 204, 64, 255);
const ImU32 kWhite = IM_COL32(255, 255, 255, 255);
const ImU32 kDim = IM_COL32(180, 190, 215, 255);
const ImU32 kGreen = IM_COL32(120, 200, 90, 255);
const ImU32 kRed = IM_COL32(250, 130, 120, 255);
const ImU32 kOtherRing = IM_COL32(143, 208, 248, 255);

constexpr double kTurn = 0.3;   // a card turning round
constexpr double kCome = 0.35;  // a card coming in as the screen opens
constexpr double kRun = 0.8;    // the light from the first seat to the one who just came in

float TextWidth(ImFont* font, float size, const std::string& text) {
  return FontFor(font, text)->CalcTextSizeA(size, FLT_MAX, 0.0f, text.c_str()).x;
}

// The size at which `text` fits `width`, at most `size`.
float FitSize(ImFont* font, float size, const std::string& text, float width) {
  const float w = TextWidth(font, size, text);
  return w > width && w > 0 ? size * width / w : size;
}

bool Inside(ImVec2 p, ImVec2 a, ImVec2 b) { return p.x >= a.x && p.x < b.x && p.y >= a.y && p.y < b.y; }

ImU32 WithAlpha(ImU32 color, float alpha) {
  const ImU32 a = (color >> IM_COL32_A_SHIFT) & 0xFF;
  return (color & ~IM_COL32_A_MASK) | (ImU32(float(a) * alpha) << IM_COL32_A_SHIFT);
}

// What was drawn since `from` (a vertex count), squeezed round `cx`, moved down and faded: how a card turns and comes
// in, its texts and pictures with it.
void Bend(ImDrawList* dl, int from, float cx, float squeeze, float down, float alpha) {
  for (int i = from; i < dl->VtxBuffer.Size; ++i) {
    ImDrawVert& v = dl->VtxBuffer[i];
    v.pos.x = cx + (v.pos.x - cx) * squeeze;
    v.pos.y += down;
    if (alpha < 1.0f) v.col = WithAlpha(v.col, alpha);
  }
}

// A wide button, its glyph and label in the middle; the mouse over it makes it lighter. `s` the card's scale.
void DrawButton(ImDrawList* dl, ImFont* bold, ImVec2 a, ImVec2 b, const SeatLook::Button& button, bool hover, float s) {
  const float h = b.y - a.y, r = h * 0.5f;
  const bool done = button.state == SeatLook::Button::State::kDone;
  if (button.state == SeatLook::Button::State::kNow) {
    dl->AddRectFilled(a, b, hover ? IM_COL32(92, 136, 212, 255) : IM_COL32(63, 105, 180, 255), r);
    dl->AddRect(a, b, IM_COL32(160, 205, 245, 150), r, 0, 1.5f * s);
  } else {
    if (hover) dl->AddRectFilled(a, b, IM_COL32(63, 105, 180, 110), r);
    dl->AddRect(a, b, done ? WithAlpha(kGreen, 0.7f) : IM_COL32(90, 120, 180, 255), r, 0, 1.5f * s);
  }
  const ImU32 color = button.state == SeatLook::Button::State::kNow ? kWhite : done ? kGreen : kDim;
  const float pad = 14 * s;
  float size = 18 * s;
  auto width = [&](float at) {
    return HintGlyphWidth(bold, at, button.glyph, button.key) + at * 0.45f + TextWidth(bold, at, button.label);
  };
  if (const float w = width(size); w > b.x - a.x - 2 * pad) size *= (b.x - a.x - 2 * pad) / w;
  const float x = (a.x + b.x - width(size)) * 0.5f, y = a.y + (h - size) * 0.5f;
  const float glyph = HintGlyph(dl, bold, size, {x, y}, button.glyph, button.color, button.key);
  dl->AddText(FontFor(bold, button.label), size, {x + glyph + size * 0.45f, y}, color, button.label.c_str());
}

// One card; `hover` the button under the mouse. Returns the buttons' places.
std::vector<std::pair<ImVec2, ImVec2>> DrawSeat(ImDrawList* dl, ImFont* regular, ImFont* bold, const StoneCard& card,
                                                bool framed, const SeatLook& look, float s, float glow, bool animations,
                                                ImVec2 mouse) {
  const float w = card.width(), cx = card.a.x + w * 0.5f, t = float(ImGui::GetTime());
  const float left = card.a.x + w * 0.09f, right = card.b.x - w * 0.09f, wrap = right - left;
  if (!framed) DrawCardFrame(dl, card.a, card.b, 26 * s, s, false);
  if (look.face == SeatLook::Face::kPlayer) {
    // The player's round picture in the window, the sky dimmed a little behind it.
    dl->AddRectFilledMultiColor(card.win_a, card.win_b, IM_COL32(16, 34, 84, 90), IM_COL32(16, 34, 84, 90),
                                IM_COL32(16, 34, 84, 190), IM_COL32(16, 34, 84, 190));
    const ImVec2 c{cx, (card.win_a.y + card.win_b.y) * 0.5f};
    const float r = std::min(card.win_b.x - card.win_a.x, card.win_b.y - card.win_a.y) * 0.36f;
    const bool lost = look.light == SeatLook::Light::kLost;
    dl->AddCircleFilled(c, r, IM_COL32(36, 60, 120, 255), 48);
    if (look.picture) {
      dl->AddImageRounded(look.picture, {c.x - r, c.y - r}, {c.x + r, c.y + r}, {0, 0}, {1, 1},
                          lost ? IM_COL32(120, 120, 130, 255) : kWhite, r);
    } else {
      DrawPortalEmblem(dl, c, r * 0.78f,
                       lost        ? IM_COL32(120, 125, 140, 255)
                       : look.host ? IM_COL32(255, 225, 120, 255)
                                   : IM_COL32(168, 205, 250, 255),
                       IM_COL32(36, 60, 120, 255));
    }
    dl->AddCircle(c, r, lost ? IM_COL32(130, 130, 140, 255) : look.host ? kGold : kOtherRing, 48, 4 * s);
  }
  if (framed) DrawStoneFrame(dl, card);
  std::vector<std::pair<ImVec2, ImVec2>> places;
  auto buttons = [&](float y) {
    for (const SeatLook::Button& button : look.buttons) {
      const ImVec2 a{left, y}, b{right, y + 44 * s};
      DrawButton(dl, bold, a, b, button, Inside(mouse, a, b), s);
      places.emplace_back(a, b);
      y += 56 * s;
    }
  };
  if (look.face == SeatLook::Face::kSteps) {
    // The back: a plain panel instead of the window, one thing to do.
    const ImVec2 pa{card.a.x + w * 0.05f, card.a.y + w * 0.058f}, pb{card.b.x - w * 0.05f, card.BottomY(0.885f)};
    const int from = dl->VtxBuffer.Size;
    dl->AddRectFilled(pa, pb, kWhite, 15 * s);
    ImGui::ShadeVertsLinearColorGradientKeepAlpha(dl, from, dl->VtxBuffer.Size, {0, pa.y}, {0, pb.y},
                                                  IM_COL32(40, 72, 134, 255), IM_COL32(26, 45, 88, 255));
    float y = pa.y + 18 * s;
    y = CenteredText(dl, regular, FitSize(regular, 15 * s, look.step, wrap), cx, y, wrap, kDim, look.step) + 10 * s;
    y = CenteredText(dl, bold, 20 * s, cx, y, wrap, kWhite, look.todo) + 16 * s;
    // The buttons under it, at the same height on both steps.
    y = std::max(y, pa.y + 138 * s);
    buttons(y);
    if (!look.problem.empty()) {
      CenteredText(dl, bold, 15 * s, cx, y + 56 * s * float(look.buttons.size()) + 2 * s, wrap, kRed, look.problem);
    }
  } else {
    float y = card.win_b.y + 18 * s;
    const bool free = look.face == SeatLook::Face::kFree;
    const float ns = FitSize(bold, 23 * s, look.name, wrap);
    y = CenteredText(dl, bold, ns, cx, y, 0, free ? kDim : kWhite, look.name) + 4 * s;
    if (!look.line1.empty()) y = CenteredText(dl, regular, 17 * s, cx, y, wrap, kDim, look.line1) + 1 * s;
    if (!look.line2.empty()) {
      y = CenteredText(dl, regular, 17 * s, cx, y, wrap, look.line2_color ? look.line2_color : kDim, look.line2);
    }
    if (!look.buttons.empty()) {
      buttons(card.BottomY(0.885f) - 56 * s * float(look.buttons.size()));
    }
  }
  if (framed) {
    const float pulse = animations ? 0.5f + 0.5f * std::sin(t * 3.5f) : 1.0f;
    if (look.light == SeatLook::Light::kOn && glow > 0) {
      DrawStoneLight(dl, card, IM_COL32(255, 205, 90, 255), kWhite, pulse * glow);
    } else if (look.light == SeatLook::Light::kLost) {
      DrawStoneLight(dl, card, IM_COL32(240, 70, 60, 255), IM_COL32(255, 92, 84, 255), pulse);
    } else if (look.light == SeatLook::Light::kTurning) {
      // The petals light up one after another, round and round; without animations half of them stay lit.
      float bright[6];
      for (int k = 0; k < 6; ++k) {
        const float behind = std::fmod(t * 5.0f - float(k) + 600.0f, 6.0f);
        bright[k] = animations ? std::max(0.0f, 1.0f - behind / 4.0f) : k < 3 ? 1.0f : 0.0f;
      }
      DrawStonePetals(dl, card, bright);
    }
  } else if (look.light != SeatLook::Light::kOff) {
    dl->AddCircleFilled({cx, card.b.y}, 9 * s,
                        look.light == SeatLook::Light::kOn     ? kGold
                        : look.light == SeatLook::Light::kLost ? kRed
                                                               : kOtherRing,
                        24);
  }
  return places;
}

}  // namespace

float CenteredText(ImDrawList* dl, ImFont* font, float size, float cx, float y, float wrap, ImU32 color,
                   const std::string& text, float line_height) {
  font = FontFor(font, text);
  const char* at = text.c_str();
  const char* const end = at + text.size();
  while (at < end) {
    const char* stop = wrap > 0 ? font->CalcWordWrapPosition(size, at, end, wrap) : end;
    if (stop == at) ++stop;  // a word wider than the line: at least one letter of it
    const float w = font->CalcTextSizeA(size, FLT_MAX, 0.0f, at, stop).x;
    dl->AddText(font, size, {cx - w * 0.5f, y}, color, at, stop);
    y += size * line_height;
    at = stop;
    while (at < end && *at == ' ') ++at;
  }
  return y;
}

SeatRow::Click SeatRow::Draw(ImDrawList* dl, ImFont* regular, ImFont* bold, float width, float top, float bottom,
                             float u, const std::vector<SeatLook>& looks, int chosen, bool animations) {
  const double now = ImGui::GetTime();
  const ImGuiIO& io = ImGui::GetIO();
  const int count = int(looks.size());
  Click click;
  if (!count || u <= 0) return click;
  if (int(seats_.size()) != count) {
    seats_.assign(size_t(count), Seat{});
    for (int i = 0; i < count; ++i) {
      seats_[i].now = looks[i];
      seats_[i].lift = i == chosen ? 1.0f : 0.0f;
    }
    opened_ = now;
  }
  // Four cards as wide as the start screen's, two a little wider and further apart; narrower in a narrow window, never
  // so wide that a card's two ends don't fit its height.
  const float gap = (count > 2 ? 32.0f : 56.0f) * u, raise = 14 * u;
  const float h = std::min(bottom - top - raise, 412 * u);
  const float w = std::min({(width - 80 * u - gap * float(count - 1)) / float(count), (count > 2 ? 211.0f : 232.0f) * u,
                            h / 1.5f});
  if (w <= 0 || h <= 0) return click;
  const float s = w / 206.0f;
  const float x0 = (width - w * float(count) - gap * float(count - 1)) * 0.5f;
  const float y0 = top + raise + (bottom - top - raise - h) * 0.5f;
  std::vector<StoneCard> cards(static_cast<size_t>(count));
  for (int i = 0; i < count; ++i) {
    Seat& seat = seats_[i];
    const SeatLook& look = looks[i];
    if (look.face != seat.now.face) {
      seat.before = seat.now;
      seat.turned = now;
    }
    if (look.light == SeatLook::Light::kOn && seat.now.light != SeatLook::Light::kOn) seat.lit = now;
    seat.now = look;
    const float target = i == chosen ? 1.0f : 0.0f;
    seat.lift = animations ? seat.lift + (target - seat.lift) * std::min(1.0f, io.DeltaTime * 14.0f) : target;

    const float x = x0 + float(i) * (w + gap), y = y0 - raise * seat.lift;
    StoneCard& card = cards[i];
    const bool framed = StoneCardAt({x, y}, {x + w, y + h}, &card);
    const double turn = animations ? (now - seat.turned) / kTurn : 1.0;
    const bool old_side = turn < 0.5;
    const float squeeze = turn < 1.0 ? std::max(0.02f, std::abs(std::cos(float(turn) * 3.14159265f))) : 1.0f;
    const double come = animations ? std::clamp((now - opened_ - 0.05 * i) / kCome, 0.0, 1.0) : 1.0;
    const float eased = 1.0f - float((1.0 - come) * (1.0 - come));
    // Gold once the light has run over from the first seat.
    const double ran = animations && i > 0 ? (now - seat.lit) / kRun : 2.0;
    const float glow = float(std::clamp((ran - 0.85) / 0.3, 0.0, 1.0));
    const int from = dl->VtxBuffer.Size;
    const auto places = DrawSeat(dl, regular, bold, card, framed, old_side ? seat.before : seat.now, s, glow, animations,
                                 turn < 1.0 ? ImVec2{-1, -1} : io.MousePos);
    if (squeeze < 1.0f || eased < 1.0f) Bend(dl, from, x + w * 0.5f, squeeze, (1.0f - eased) * 60 * u, eased);
    if (turn >= 1.0 && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && Inside(io.MousePos, card.a, card.b)) {
      click.seat = i;
      for (size_t k = 0; k < places.size(); ++k) {
        if (Inside(io.MousePos, places[k].first, places[k].second)) click.button = int(k);
      }
    }
  }
  // The light running along the row to whoever just came in.
  if (animations) {
    for (int i = 1; i < count; ++i) {
      const double ran = (now - seats_[i].lit) / kRun;
      if (ran < 0 || ran >= 1.0) continue;
      const ImVec2 a = cards[0].light, b = cards[i].light;
      auto along = [&](float d) {
        const float f = std::clamp(d, 0.0f, 1.0f);
        return ImVec2{a.x + (b.x - a.x) * f, a.y + (b.y - a.y) * f};
      };
      const float head = float(ran * ran * (3.0 - 2.0 * ran));
      DrawComet(dl, along, head, 0.012f, 16, 5 * u);
    }
  }
  return click;
}

}  // namespace coreoflight
