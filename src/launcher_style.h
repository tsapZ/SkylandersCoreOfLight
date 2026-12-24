#pragma once

// The launcher's own look (morpheus284's concept, #78, CC BY 4.0): the shapes the start screen is drawn from, shared
// with the screens that open over it (Play together first, coop_ui.cpp). All of it is drawn from shapes and text; the
// bar's picture is built into the exe.

#include <functional>
#include <string>
#include <vector>

#include "game_font.h"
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

// The same band in the middle of the window, for the screens whose content is centred.
float DrawTitleTagCentered(ImDrawList* dl, ImFont* bold, float cx, float top, float size, float u, const char* text);

// morpheus284's sky over the whole window (#78, CC BY 4.0, built into the exe), with the light shade at the top and
// the bottom; false (nothing drawn) without it.
bool DrawSky(ImDrawList* dl, float width, float height);
// That shade alone: at the top for the title, at the bottom for the bar.
void DrawSkyShade(ImDrawList* dl, float width, float height);

// morpheus284's stone card (#78, built into the exe): its top (the rim and the picture's window) and its bottom (the
// rim and the medallion) keep their shape at the card's width, the text area between them stretches with its height.
struct StoneCard {
  ImVec2 a, b;
  // Its picture window, from the frame's alpha (2026-11-12): x 6.1-93.9 %, y 3.3-40.3 % of the picture where it is
  // clear. The rim's soft inner shadow (alpha 233 down to 5) lies outside that on the left, right and top, so a
  // picture reaches under it, to where the rim is solid (win_a, win_b): else the window's edge showed the sky through
  // the shadow as a light line (the owner, 2026-11-20). What belongs on the clear window starts at `clear_a`.
  ImVec2 clear_a, win_a, win_b;
  ImVec2 light;                 // the medallion's centre
  float top_h = 0, bottom_h = 0;

  float width() const { return b.x - a.x; }
  // Where a height of the frame's picture (0.80 .. 1, its bottom part) lands on the card.
  float BottomY(float v) const;
};
// The card from `a` to `b`; false where it can't be drawn (no picture, or a card too short for its two ends).
bool StoneCardAt(ImVec2 a, ImVec2 b, StoneCard* card);
// Its frame, over what is in the window.
void DrawStoneFrame(ImDrawList* dl, const StoneCard& card);
// What is in its window: `picture` (a disc's dashboard tile, 420x320) cut to fill it, else `colour` fading into the card. `dim`:
// for a game that isn't there.
void DrawCardPicture(ImDrawList* dl, const StoneCard& card, ImTextureID picture, ImU32 colour, bool dim = false);
// The year small in the window's corner; `s` the card's own scale (its height / 420).
void DrawCardYear(ImDrawList* dl, ImFont* bold, const StoneCard& card, float s, int year);
// The button on the chosen card, for what the bar's Play doesn't say ("Install"): a stone plate as wide on every card
// and in every language, `at` the middle of its top edge, `card_w` the card's width.
void DrawCardButton(ImDrawList* dl, ImFont* bold, ImVec2 at, float card_w, float s, const char* label);
// Each game's colour (its index in AllGames), where a card has no picture.
ImU32 GameColour(size_t game);
// The medallion lit: a soft light round it in `halo`'s colour, the glowing petals over the plain ones in `tint`
// (white: their own gold). `pulse` 0 .. 1.
void DrawStoneLight(ImDrawList* dl, const StoneCard& card, ImU32 halo, ImU32 tint, float pulse);
// Its six petals one by one, clockwise from the top one, each 0 .. 1.
void DrawStonePetals(ImDrawList* dl, const StoneCard& card, const float (&bright)[6]);

// The bar at the bottom: a long plate with cut corners, a light rim and a dark line inside it (morpheus284's bar).
void DrawBottomBar(ImDrawList* dl, ImVec2 a, ImVec2 b, float u);

// A panel of any size with the bar's stone rim and cut corners (its picture in nine pieces); `rim` 1 is the rim as
// thick as in the picture at 110 high. `chosen`: in a soft gold light, with a gold line inside the stone.
void DrawStonePanel(ImDrawList* dl, ImVec2 a, ImVec2 b, float rim, bool chosen = false);

// A message ("Update installed", "The download failed"): a small stone panel with a symbol for its kind, over whatever
// is there. Its top corner is at `corner`, the right one when `right`, and it grows down as far as the text needs, at
// most `most` wide. With `progress` 0 .. 1 a bar under the text. Returns its bottom.
enum class NoticeKind { kInfo, kGood, kBad, kBusy };
void DrawNoticeSymbol(ImDrawList* dl, NoticeKind kind, ImVec2 centre, float radius);
float DrawNotice(ImDrawList* dl, ImFont* bold, ImFont* regular, ImVec2 corner, bool right, float most, float u, NoticeKind kind,
                 const std::string& text, float progress = -1.0f);

// The pieces every page over the start screen is made of (the look of the games' portal menu, 2026-12-22): words as
// tabs, one framed panel, the chosen row on a blue plate, the hints in the stone bar.

// The y where a page's content ends: the bar and some air are below it.
float PageBottom(float height, float u);

// Tabs as plain words, the chosen one gold, between the buttons that change them ("LB" and "RB"; none when empty).
// `count` is a small number behind a word. They get smaller when they don't fit `room`. Returns the tab clicked, or -1;
// `end` gets where they end.
struct PageTab {
  std::string name, count;
  int game = kSamePage;  // whose name it is, in that game's font (game_font.h)
};
int DrawPageTabs(ImDrawList* dl, ImFont* bold, ImVec2 pos, float room, float size, const std::vector<PageTab>& tabs,
                 int chosen, const char* previous, const char* next, float* end = nullptr);

// The plate behind the chosen row of a list, and a quiet one behind the others.
void DrawChosenRow(ImDrawList* dl, ImVec2 a, ImVec2 b);
void DrawQuietRow(ImDrawList* dl, ImVec2 a, ImVec2 b);
// The settings' chosen row: morpheus284's stone bar in a soft gold light; and a row's small symbol, strokes on a field
// of 24 x 24 (skylanders-portal portal/setting_look.h).
void DrawStoneRow(ImDrawList* dl, ImVec2 a, ImVec2 b, float u);
void DrawSettingSymbol(ImDrawList* dl, const char* symbol, ImVec2 centre, float size, ImU32 colour);
inline void DrawRow(ImDrawList* dl, ImVec2 a, ImVec2 b, bool chosen) {
  if (chosen) DrawChosenRow(dl, a, b); else DrawQuietRow(dl, a, b);
}

// A page's name at the top left, gold; `sub` small and dim behind it.
void DrawPageTitle(ImDrawList* dl, ImFont* bold, ImFont* regular, float u, const std::string& title,
                   const std::string& sub = {});

// A Skylander's round picture on a small stone portal, in a round place of radius `r`.
void DrawSkylanderOnPortal(ImDrawList* dl, ImTextureID face, ImVec2 c, float r);

// A question over the page: everything behind it dark, a framed panel from `a` to `b`.
void DrawQuestionPanel(ImDrawList* dl, float width, float height, ImVec2 a, ImVec2 b, float u);

// The plate of a button on such a panel: sunk into the stone, blue with a gold rim under the mouse.
void DrawPanelButton(ImDrawList* dl, ImVec2 a, ImVec2 b, bool over);

// A button of a question: blue when chosen, red when it is one that takes something away.
void DrawChoiceButton(ImDrawList* dl, ImFont* bold, ImVec2 a, ImVec2 b, float size, const std::string& label, bool chosen,
                      bool takes_away = false);

// An on/off switch, `right` the middle of its right end.
void DrawSwitch(ImDrawList* dl, ImVec2 right, float h, bool on, bool enabled);

// The hints at the bottom, in the middle of the stone bar. Begin draws the bar and says where the first hint goes, End
// takes where the last one ended: the next frame is centred by it, and smaller when the hints don't fit.
class HintBar {
 public:
  ImVec2 Begin(ImDrawList* dl, float width, float height, float u);
  float Size() const { return size_; }
  void End(float x);

 private:
  float full_ = 0;  // the hints' width at their full size, from the last frame
  float room_ = 0, x_ = 0, size_ = 0, fit_ = 1;
};

}  // namespace coreoflight
