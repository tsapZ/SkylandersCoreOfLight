#pragma once

// The co-op lobby's row of seats (coop_ui.cpp): the start screen's stone cards (launcher_style.h), one per player. The
// medallion says how far a player is: dark = free, petals lighting up one after another = codes on their way, gold =
// in, red = the connection dropped. A seat being invited shows its back with one thing to do at a time. Only drawing
// and clicks here; what a button does is the screen's.

#include <string>
#include <vector>

#include "imgui.h"

namespace coreoflight {

struct SeatLook {
  // What the card shows: the open window with the sky behind it, a player, or its back with the steps. A change turns
  // the card round.
  enum class Face { kFree, kPlayer, kSteps };
  enum class Light { kOff, kTurning, kOn, kLost };
  struct Button {
    const char* glyph = "A";  // the controller's button
    const char* key = nullptr;  // the keyboard's (nullptr: the launcher's usual key for that button)
    ImU32 color = 0;
    std::string label;
    enum class State { kNow, kLater, kDone } state = State::kNow;  // what to do next, possible as well, done
  };

  Face face = Face::kFree;
  Light light = Light::kOff;
  std::string name;  // large
  std::string line1, line2;
  ImU32 line2_color = 0;  // 0: as line1
  ImTextureID picture{};  // round in the window; without one the portal emblem
  bool host = false;      // the game runs at this player's: a gold ring round the picture
  // The back: "Player 3, step 1 of 2", the thing to do, a word on what went wrong.
  std::string step, todo, problem;
  std::vector<Button> buttons;
};

class SeatRow {
 public:
  struct Click {
    int seat = -1;
    int button = -1;  // -1: the card itself
  };
  // The cards come in anew with the next Draw (the screen opened).
  void Reset() { seats_.clear(); }
  // The row in the middle between `top` and `bottom`; `chosen` is raised (-1: none). `u` the screen's size unit.
  Click Draw(ImDrawList* dl, ImFont* regular, ImFont* bold, float width, float top, float bottom, float u,
             const std::vector<SeatLook>& looks, int chosen, bool animations);

 private:
  struct Seat {
    SeatLook now, before;   // `before`: what the card showed until it turned
    double turned = -100;   // when it began to turn
    double lit = -100;      // when the player came in
    float lift = 0;         // 0 .. 1, raised
  };
  std::vector<Seat> seats_;
  double opened_ = 0;
};

// Text in the middle, broken into lines at `wrap`; returns the y under its last line.
float CenteredText(ImDrawList* dl, ImFont* font, float size, float cx, float y, float wrap, ImU32 color,
                   const std::string& text, float line_height = 1.25f);

}  // namespace coreoflight
