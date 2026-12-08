#pragma once

// The launcher's own look (morpheus284's concept, #78, CC BY 4.0): the shapes the start screen is drawn from, shared
// with the screens that open over it (Play together first, coop_ui.cpp). All of it is drawn from shapes and text; the
// bar's picture is built into the exe.

#include <functional>

#include "imgui.h"

namespace coreoflight {

// The point `d` along a rounded rectangle's border, clockwise from the end of its top left corner.
ImVec2 AlongRoundedRect(ImVec2 a, ImVec2 b, float r, float d);

// A spark of light with a fading tail, `head` the position of its front along a path (`along(d)` gives the point).
template <typename Along>
void DrawComet(ImDrawList* dl, Along along, float head, float step, int tail, float size) {
  for (int k = tail - 1; k >= 0; --k) {
    const float fade = 1.0f - float(k) / float(tail);
    dl->AddCircleFilled(along(head - float(k) * step), size * (0.35f + 0.65f * fade),
                        IM_COL32(255, 236, 170, int(235 * fade * fade)));
  }
  dl->AddCircleFilled(along(head), size * 2.6f, IM_COL32(255, 215, 110, 55));
}

// The portal emblem in a card's medallion: six petals round a small core.
void DrawPortalEmblem(ImDrawList* dl, ImVec2 c, float radius, ImU32 col, ImU32 core);

// A card's frame: a thick steel-blue rim with a lighter outer edge, a dark line inside it and the navy panel; on the
// chosen card a gold line along the inside of the rim. `r` the corner radius, `s` the scale of the rim.
void DrawCardFrame(ImDrawList* dl, ImVec2 a, ImVec2 b, float r, float s, bool selected);

// A band between two edges (`top(t)` and `bottom(t)` give their y over t = -1 .. 1, x = cx + t * half), in the
// Skylanders logo's own look, with a point at each end.
void DrawTitleBand(ImDrawList* dl, float cx, float half, const std::function<float(float)>& top,
                   const std::function<float(float)>& bottom, float u);

// Gold lettering with a dark brown rim and a soft shadow, as the logo's subtitles.
void GoldText(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, float u, const char* text);

// A screen's name in gold on a straight band (DrawTitleBand), the band's left point at `left`. Returns the band's
// bottom.
float DrawTitleTag(ImDrawList* dl, ImFont* bold, float left, float top, float size, float u, const char* text);

// The bar at the bottom: a long plate with cut corners, a light rim and a dark line inside it (morpheus284's bar).
void DrawBottomBar(ImDrawList* dl, ImVec2 a, ImVec2 b, float u);

}  // namespace coreoflight
