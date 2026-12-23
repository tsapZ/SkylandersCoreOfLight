#pragma once

// A profile's name typed with the pad (name_entry.cpp): the field and an on-screen keyboard under it, used by the profiles
// page (X) and by the first start's name page (setup_ui.h). The pad moves over the keys, A types the key, X deletes, Y
// types a space, LB switches capitals, Start is done, B cancels. A keyboard types straight into it (Enter done, Esc
// cancels), the mouse clicks the keys. At most 15 letters, as the games take it for the player's name.

#include <string>
#include <vector>

#include "imgui.h"

namespace coreoflight {

class NameEntry {
 public:
  enum class Result { kNone, kDone, kCancel };
  // Begins with this name, the pad on the first letter key.
  void Start(const std::string& name);
  // Takes this frame's input and draws the field at `pos`, `w` wide, with the keys under it, all at most `h` high.
  // kDone: name() is what was typed, without spaces around it; it can be empty, which the caller decides about.
  Result Draw(ImDrawList* dl, ImFont* regular, ImFont* bold, ImVec2 pos, float w, float h, float u, bool german);
  const std::string& name() const { return name_; }

  // Its hints for the screen's bar, in order (B is the screen's own).
  struct Hint {
    const char* button;
    ImU32 col;
    const char* label;
    const char* key;  // hints.h HintGlyph
  };
  static std::vector<Hint> Hints(bool german);

 private:
  std::string name_;
  int row_ = 1, col_ = 0;  // the key the pad is on
  bool caps_ = true;       // on for the first letter
};

}  // namespace coreoflight
