#pragma once
// The launcher's own heading letters (assets/ui/heading, made by tools/heading): heavy, chipped block letters in the look of the
// games' subtitles, drawn by us. Only capitals; a text with anything else (or a build without the picture) isn't drawn, and the
// caller uses its usual font.

#include "imgui.h"

#include <string_view>

namespace coreoflight {

// A letter's colours from its top to its bottom.
struct HeadingInk {
  ImU32 top, upper, middle, lower, bottom;
};
extern const HeadingInk kHeadingLight;  // the launcher's own: light to fire
// One made from a bright colour and a dark one of the same kind (an element's).
HeadingInk HeadingInkOf(ImU32 bright, ImU32 dark);

// The width of `text` (UTF-8, any case) with letters `size` high, 0 when it can't be drawn.
float HeadingWidth(float size, std::string_view text);
// Draws it centred on `top.x`, the letters' top at `top.y`. `arch`: how much lower the ends stand than the middle, in letter
// heights. False when it can't be drawn.
bool DrawHeading(ImDrawList* dl, ImVec2 top, float size, std::string_view text, const HeadingInk& ink = kHeadingLight,
                 float alpha = 1.0f, float arch = 0.0f);

}  // namespace coreoflight
