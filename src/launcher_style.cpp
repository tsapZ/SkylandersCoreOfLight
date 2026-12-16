#include "launcher_style.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <functional>
#include <vector>

#include "imgui.h"
#include "imgui_internal.h"
#include "textures.h"

// The shapes of the start screen (moved here from launcher_ui.cpp unchanged, 2026-12-08), for every screen.

namespace coreoflight {
namespace {

ImU32 Rgba(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }

const ImU32 kGold = Rgba(255, 204, 64);

void Text(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, ImU32 col, const char* text) {
  dl->AddText(font, size, pos, col, text);
}

float TextWidth(ImFont* font, float size, const char* text) { return font->CalcTextSizeA(size, FLT_MAX, 0.0f, text).x; }

}  // namespace

// The point `d` along a rounded rectangle's border, clockwise from the end of its top left corner.
ImVec2 AlongRoundedRect(ImVec2 a, ImVec2 b, float r, float d) {
  const float w = b.x - a.x - 2 * r, h = b.y - a.y - 2 * r, q = 1.5707963f * r;
  const float total = 2 * (w + h) + 4 * q;
  d = std::fmod(d, total);
  if (d < 0) d += total;
  if (d < w) return {a.x + r + d, a.y};
  d -= w;
  if (d < q) return {b.x - r + std::sin(d / r) * r, a.y + r - std::cos(d / r) * r};
  d -= q;
  if (d < h) return {b.x, a.y + r + d};
  d -= h;
  if (d < q) return {b.x - r + std::cos(d / r) * r, b.y - r + std::sin(d / r) * r};
  d -= q;
  if (d < w) return {b.x - r - d, b.y};
  d -= w;
  if (d < q) return {a.x + r - std::sin(d / r) * r, b.y - r + std::cos(d / r) * r};
  d -= q;
  if (d < h) return {a.x, b.y - r - d};
  d -= h;
  return {a.x + r - std::cos(d / r) * r, a.y + r - std::sin(d / r) * r};
}

// The portal emblem in a card's medallion: six petals round a small core.
void DrawPortalEmblem(ImDrawList* dl, ImVec2 c, float radius, ImU32 col, ImU32 core) {
  for (int k = 0; k < 6; ++k) {
    const float a = float(k) * 1.0471976f - 1.5707963f;
    const ImVec2 p{c.x + std::cos(a) * radius * 0.52f, c.y + std::sin(a) * radius * 0.52f};
    dl->AddEllipseFilled(p, {radius * 0.48f, radius * 0.24f}, col, a, 24);
  }
  dl->AddCircleFilled(c, radius * 0.3f, core, 20);
  dl->AddCircleFilled(c, radius * 0.16f, col, 16);
}

// A card's frame as in the concept: a thick steel-blue rim with a lighter outer edge, a dark line
// inside it and the navy panel; on the chosen card a gold line along the inside of the rim.
void DrawCardFrame(ImDrawList* dl, ImVec2 a, ImVec2 b, float r, float s, bool selected) {
  dl->AddRectFilled(a, b, Rgba(118, 160, 222), r);
  dl->AddRectFilled({a.x + 2 * s, a.y + 2 * s}, {b.x - 2 * s, b.y - 2 * s}, Rgba(70, 110, 178), r - 2 * s);
  dl->AddRectFilledMultiColor({a.x + r, a.y + 2 * s}, {b.x - r, a.y + 5 * s}, Rgba(150, 190, 240, 120),
                              Rgba(150, 190, 240, 120), Rgba(150, 190, 240, 0), Rgba(150, 190, 240, 0));
  dl->AddRectFilled({a.x + 7 * s, a.y + 7 * s}, {b.x - 7 * s, b.y - 7 * s}, Rgba(14, 26, 58), r - 7 * s);
  dl->AddRectFilled({a.x + 8.5f * s, a.y + 8.5f * s}, {b.x - 8.5f * s, b.y - 8.5f * s}, Rgba(30, 50, 92),
                    r - 8.5f * s);
  dl->AddRect(a, b, Rgba(20, 44, 96, 200), r, 0, 1.5f * s);
  if (selected) {
    dl->AddRect({a.x + 7.5f * s, a.y + 7.5f * s}, {b.x - 7.5f * s, b.y - 7.5f * s}, kGold, r - 7.5f * s, 0, 3 * s);
  }
}

// A band between two edges (`top(t)` and `bottom(t)` give their y over t = -1 .. 1, x = cx + t * half), in
// the Skylanders logo's own look (the owner, 2026-11-16, on stone strips and separately drawn points: "als
// hätte ich das mit Paint gemacht"): one closed outline (the top edge, the right point, the bottom edge, the
// left point), a navy fill that gets lighter towards the top, drawn as one mesh (no seams between pieces), a
// soft shadow under it, and a light blue rim with a thin dark line inside, as round the logo's letters.
void DrawTitleBand(ImDrawList* dl, float cx, float half, const std::function<float(float)>& top,
                   const std::function<float(float)>& bottom, float u) {
  constexpr int kSteps = 64;
  const float tip = (bottom(-1.0f) - top(-1.0f)) * 0.45f;
  auto mid = [&](float t) { return (top(t) + bottom(t)) * 0.5f; };
  auto outline = [&](float in) {  // `in`: how far inside the band's edge
    std::vector<ImVec2> pts;
    pts.reserve(2 * kSteps + 4);
    for (int i = 0; i <= kSteps; ++i) {
      const float t = -1.0f + 2.0f * i / kSteps;
      pts.push_back({cx + t * half, top(t) + in});
    }
    pts.push_back({cx + half + tip - in * 1.8f, mid(1.0f)});
    for (int i = kSteps; i >= 0; --i) {
      const float t = -1.0f + 2.0f * i / kSteps;
      pts.push_back({cx + t * half, bottom(t) - in});
    }
    pts.push_back({cx - half - tip + in * 1.8f, mid(-1.0f)});
    return pts;
  };
  std::vector<ImVec2> shadow = outline(0);
  for (ImVec2& p : shadow) p.y += 5 * u;
  dl->AddPolyline(shadow.data(), int(shadow.size()), Rgba(0, 8, 28, 80), ImDrawFlags_Closed, 10 * u);
  // The fill: a strip of quads from the top edge (lighter) to the bottom edge, the two points as triangles.
  const ImU32 light = Rgba(44, 84, 156), dark = Rgba(14, 32, 78), middle = Rgba(28, 58, 117);
  const ImVec2 uv = dl->_Data->TexUvWhitePixel;
  dl->PrimReserve(kSteps * 6 + 6, (kSteps + 1) * 2 + 2);
  const unsigned base = dl->_VtxCurrentIdx;
  for (int i = 0; i <= kSteps; ++i) {
    const float t = -1.0f + 2.0f * i / kSteps;
    dl->PrimWriteVtx({cx + t * half, top(t)}, uv, light);
    dl->PrimWriteVtx({cx + t * half, bottom(t)}, uv, dark);
  }
  dl->PrimWriteVtx({cx + half + tip, mid(1.0f)}, uv, middle);
  dl->PrimWriteVtx({cx - half - tip, mid(-1.0f)}, uv, middle);
  for (int i = 0; i < kSteps; ++i) {
    const unsigned a = base + unsigned(i) * 2;
    for (const unsigned k : {a, a + 2, a + 3, a, a + 3, a + 1}) dl->PrimWriteIdx(ImDrawIdx(k));
  }
  const unsigned tips = base + (kSteps + 1) * 2, last = base + kSteps * 2;
  for (const unsigned k : {last, tips, last + 1, base, base + 1, tips + 1}) dl->PrimWriteIdx(ImDrawIdx(k));
  // The rim over the fill's edge, then a thin dark line inside it.
  const std::vector<ImVec2> rim = outline(0), inner = outline(4.2f * u);
  dl->AddPolyline(rim.data(), int(rim.size()), Rgba(156, 210, 250), ImDrawFlags_Closed, 4.5f * u);
  dl->AddPolyline(inner.data(), int(inner.size()), Rgba(8, 20, 52, 210), ImDrawFlags_Closed, 1.6f * u);
}

// Gold lettering with a dark brown rim and a soft shadow, as the logo's subtitles.
void GoldText(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, float u, const char* text) {
  Text(dl, font, size, {pos.x + 1.5f * u, pos.y + 3 * u}, Rgba(0, 8, 28, 140), text);
  for (int k = 0; k < 8; ++k) {
    const float a = float(k) * 0.7853982f;
    Text(dl, font, size, {pos.x + std::cos(a) * 1.6f * u, pos.y + std::sin(a) * 1.6f * u}, Rgba(64, 34, 0), text);
  }
  Text(dl, font, size, pos, kGold, text);
}

// A screen's name on a straight band: as the start screen's plate without the logo (DrawTitlePlate), left-aligned.
float DrawTitleTag(ImDrawList* dl, ImFont* bold, float left, float top, float size, float u, const char* text) {
  const float tw = TextWidth(bold, size, text), h = size * 1.48f, half = tw * 0.5f + size * 0.74f;
  const float cx = left + h * 0.45f + half;
  DrawTitleBand(dl, cx, half, [&](float) { return top; }, [&](float) { return top + h; }, u);
  GoldText(dl, bold, size, {cx - tw * 0.5f, top + (h - size) * 0.5f}, u, text);
  return top + h;
}

float DrawTitleTagCentered(ImDrawList* dl, ImFont* bold, float cx, float top, float size, float u, const char* text) {
  const float tw = TextWidth(bold, size, text), h = size * 1.48f, half = tw * 0.5f + size * 0.74f;
  DrawTitleBand(dl, cx, half, [&](float) { return top; }, [&](float) { return top + h; }, u);
  GoldText(dl, bold, size, {cx - tw * 0.5f, top + (h - size) * 0.5f}, u, text);
  return top + h;
}

void DrawSkyShade(ImDrawList* dl, float width, float height) {
  dl->AddRectFilledMultiColor({0, 0}, {width, height * 0.28f}, Rgba(6, 16, 44, 80), Rgba(6, 16, 44, 80),
                              Rgba(6, 16, 44, 0), Rgba(6, 16, 44, 0));
  dl->AddRectFilledMultiColor({0, height * 0.72f}, {width, height}, Rgba(4, 10, 30, 0), Rgba(4, 10, 30, 0),
                              Rgba(4, 10, 30, 150), Rgba(4, 10, 30, 150));
}

bool DrawSky(ImDrawList* dl, float width, float height) {
  const ImTextureID art = LoadUiTexture(kUiBackground);
  if (!art) return false;
  const float scale = std::max(width / 1920.0f, height / 1080.0f), bw = 1920 * scale, bh = 1080 * scale;
  dl->AddImage(art, {(width - bw) * 0.5f, (height - bh) * 0.5f}, {(width + bw) * 0.5f, (height + bh) * 0.5f});
  DrawSkyShade(dl, width, height);
  return true;
}

namespace {
constexpr float kFrameAspect = 959.0f / 491.0f;   // card_base.png's height / width
constexpr float kTopV = 0.42f, kBottomV = 0.80f;  // where its stretchable middle begins and ends
// The medallion's inner circle: 42.5-57.5 % across, 89.8-98.5 % down the picture, where card_base and card_light match
// but for the glow. Cut round, not as the rectangle around it: outside the circle card_light differs from card_base
// (light specks at the corners, a darker box below the rim), which showed as a rectangle round the light (the owner,
// 2026-11-20).
constexpr float kLightU0 = 0.425f, kLightU1 = 0.575f, kLightV0 = 0.898f, kLightV1 = 0.985f;
}  // namespace

float StoneCard::BottomY(float v) const { return b.y - bottom_h + (v - kBottomV) / (1.0f - kBottomV) * bottom_h; }

bool StoneCardAt(ImVec2 a, ImVec2 b, StoneCard* card) {
  if (!LoadUiTexture(kUiCardBase)) return false;
  const float w = b.x - a.x, h = b.y - a.y, frame_h = w * kFrameAspect;
  card->a = a;
  card->b = b;
  card->top_h = frame_h * kTopV;
  card->bottom_h = frame_h * (1.0f - kBottomV);
  card->clear_a = {a.x + 0.061f * w, a.y + 0.033f * frame_h};
  card->win_a = {a.x + 0.049f * w, a.y + 0.026f * frame_h};
  card->win_b = {a.x + 0.951f * w, a.y + 0.403f * frame_h};
  card->light = {a.x + w * 0.5f, card->BottomY(0.942f)};
  return h > card->top_h + card->bottom_h;
}

void DrawStoneFrame(ImDrawList* dl, const StoneCard& card) {
  const ImTextureID frame = LoadUiTexture(kUiCardBase);
  if (!frame) return;
  const ImVec2 a = card.a, b = card.b;
  const float y1 = a.y + card.top_h, y2 = b.y - card.bottom_h;
  dl->AddImage(frame, a, {b.x, y1}, {0, 0}, {1, kTopV});
  dl->AddImage(frame, {a.x, y1}, {b.x, y2}, {0, kTopV}, {1, kBottomV});
  dl->AddImage(frame, {a.x, y2}, b, {0, kBottomV}, {1, 1});
}

void DrawStoneLight(ImDrawList* dl, const StoneCard& card, ImU32 halo, ImU32 tint, float pulse) {
  const float w = card.width();
  for (int k = 5; k > 0; --k) {
    dl->AddCircleFilled(card.light, w * (0.06f + 0.022f * k),
                        (halo & ~IM_COL32_A_MASK) | (ImU32(8 + 9 * pulse) << IM_COL32_A_SHIFT), 40);
  }
  if (const ImTextureID lit = LoadUiTexture(kUiCardLight)) {
    const ImVec2 a{card.a.x + w * kLightU0, card.BottomY(kLightV0)}, b{card.a.x + w * kLightU1, card.BottomY(kLightV1)};
    dl->AddImageRounded(lit, a, b, {kLightU0, kLightV0}, {kLightU1, kLightV1},
                        (tint & ~IM_COL32_A_MASK) | (ImU32(255 * (0.55f + 0.45f * pulse)) << IM_COL32_A_SHIFT),
                        0.5f * std::min(b.x - a.x, b.y - a.y), ImDrawFlags_RoundCornersAll);
  }
}

void DrawStonePetals(ImDrawList* dl, const StoneCard& card, const float (&bright)[6]) {
  const ImTextureID lit = LoadUiTexture(kUiCardLight);
  if (!lit) return;
  const float w = card.width();
  const ImVec2 c{card.a.x + w * 0.5f, (card.BottomY(kLightV0) + card.BottomY(kLightV1)) * 0.5f};
  const ImVec2 r{w * (kLightU1 - kLightU0) * 0.5f, (card.BottomY(kLightV1) - card.BottomY(kLightV0)) * 0.5f};
  const ImVec2 uv{0.5f, (kLightV0 + kLightV1) * 0.5f}, ur{(kLightU1 - kLightU0) * 0.5f, (kLightV1 - kLightV0) * 0.5f};
  constexpr int kSteps = 8;  // per petal, a sixth of the circle
  dl->PushTexture(lit);
  for (int k = 0; k < 6; ++k) {
    const int alpha = int(255 * std::clamp(bright[k], 0.0f, 1.0f));
    if (!alpha) continue;
    const ImU32 col = IM_COL32(255, 255, 255, alpha);
    dl->PrimReserve(kSteps * 3, kSteps + 2);
    const unsigned base = dl->_VtxCurrentIdx;
    dl->PrimWriteVtx(c, uv, col);
    for (int i = 0; i <= kSteps; ++i) {
      const float t = (float(k) - 0.5f + float(i) / float(kSteps)) * 1.0471976f;  // 0: up, clockwise
      const float sx = std::sin(t), sy = -std::cos(t);
      dl->PrimWriteVtx({c.x + sx * r.x, c.y + sy * r.y}, {uv.x + sx * ur.x, uv.y + sy * ur.y}, col);
    }
    for (int i = 0; i < kSteps; ++i) {
      for (const unsigned v : {base, base + 1 + unsigned(i), base + 2 + unsigned(i)}) dl->PrimWriteIdx(ImDrawIdx(v));
    }
  }
  dl->PopTexture();
}

// The bar at the bottom: a long plate with cut corners, a light rim and a dark line inside it.
void DrawBottomBar(ImDrawList* dl, ImVec2 a, ImVec2 b, float u) {
  // morpheus284's bar (#78, CC BY 4.0, built into the exe): its cut ends (the outer 3 % of the
  // picture, 1811x110) keep their shape at the bar's height, the middle stretches.
  if (const ImTextureID bar = LoadUiTexture(kUiOptionBar)) {
    constexpr float kCap = 0.03f;
    const float cap = kCap * (1811.0f / 110.0f) * (b.y - a.y);
    if (b.x - a.x > 2 * cap) {
      dl->AddImage(bar, a, {a.x + cap, b.y}, {0, 0}, {kCap, 1});
      dl->AddImage(bar, {a.x + cap, a.y}, {b.x - cap, b.y}, {kCap, 0}, {1 - kCap, 1});
      dl->AddImage(bar, {b.x - cap, a.y}, b, {1 - kCap, 0}, {1, 1});
      return;
    }
  }
  const float c = (b.y - a.y) * 0.32f;
  const ImVec2 pts[8] = {{a.x, a.y + c}, {a.x + c, a.y}, {b.x - c, a.y}, {b.x, a.y + c},
                         {b.x, b.y - c}, {b.x - c, b.y}, {a.x + c, b.y}, {a.x, b.y - c}};
  dl->AddConvexPolyFilled(pts, 8, Rgba(26, 50, 100, 242));
  dl->AddPolyline(pts, 8, Rgba(118, 160, 222), ImDrawFlags_Closed, 5 * u);
  ImVec2 inner[8];
  const ImVec2 m{(a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f};
  for (int i = 0; i < 8; ++i) {
    const float dx = pts[i].x < m.x ? 7 * u : -7 * u, dy = pts[i].y < m.y ? 7 * u : -7 * u;
    inner[i] = {pts[i].x + dx, pts[i].y + dy};
  }
  dl->AddPolyline(inner, 8, Rgba(10, 24, 56, 200), ImDrawFlags_Closed, 2 * u);
  dl->AddLine({a.x + c + 4 * u, a.y + 3 * u}, {b.x - c - 4 * u, a.y + 3 * u}, Rgba(190, 220, 250, 110), 1.5f * u);
}

}  // namespace coreoflight
