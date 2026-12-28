#include "name_entry.h"

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstdio>

#include "game_font.h"
#include "hints.h"
#include "imgui_internal.h"  // ImTextCharToUtf8, PlatformImeData
#include "launcher_texts.h"
#include "profile_rules.h"

namespace coreoflight {
namespace {

ImU32 Rgba(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }

const ImU32 kGold = Rgba(255, 204, 64);
const ImU32 kWhite = Rgba(255, 255, 255);
const ImU32 kDim = Rgba(180, 190, 215);

float TextWidth(ImFont* font, float size, const std::string& text) {
  return FontFor(font, text)->CalcTextSizeA(size, FLT_MAX, 0.0f, text.c_str()).x;
}

void Text(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, ImU32 col, const std::string& text) {
  dl->AddText(FontFor(font, text), size, pos, col, text.c_str());
}

}  // namespace

void NameEntry::Start(const std::string& name) {
  name_ = name;
  row_ = 1;
  col_ = 0;
  caps_ = name.empty();
}

std::vector<NameEntry::Hint> NameEntry::Hints(bool german) {
  // Who types on a keyboard needs no button for a letter, a space or a capital.
  if (KeyboardHintsShown()) return {{"Start", Rgba(80, 90, 140), german ? "Fertig" : T("Done"), "Enter"}};
  return {{"A", Rgba(70, 170, 70), german ? "Tippen" : T("Type"), nullptr},
          {"X", Rgba(50, 120, 220), german ? "L\xC3\xB6schen" : T("Delete", "L\xC3\xB6schen"), ""},
          {"Y", Rgba(220, 180, 40), german ? "Leerzeichen" : T("Space"), ""},
          {"LB", Rgba(80, 90, 140), german ? "Gro\xC3\x9F / klein" : T("Caps", "Gro\xC3\x9F / klein"), ""},
          {"Start", Rgba(80, 90, 140), german ? "Fertig" : T("Done"), "Enter"}};
}

NameEntry::Result NameEntry::Draw(ImDrawList* dl, ImFont* regular, ImFont* bold, ImVec2 pos, float w, float h, float u,
                                  bool german) {
  const ImGuiIO& io = ImGui::GetIO();
  auto pressed = [](ImGuiKey k) { return ImGui::IsKeyPressed(k, true); };
  auto once = [](ImGuiKey k) { return ImGui::IsKeyPressed(k, false); };
  static const std::vector<std::vector<std::string>> kRowsDe = {
      {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0"},
      {"Q", "W", "E", "R", "T", "Z", "U", "I", "O", "P", "\xC3\x9C"},
      {"A", "S", "D", "F", "G", "H", "J", "K", "L", "\xC3\x96", "\xC3\x84"},
      {"Y", "X", "C", "V", "B", "N", "M", "\xC3\x9F", "-", "."}};
  static const std::vector<std::vector<std::string>> kRowsEn = {
      {"1", "2", "3", "4", "5", "6", "7", "8", "9", "0"},
      {"Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P"},
      {"A", "S", "D", "F", "G", "H", "J", "K", "L", "'"},
      {"Z", "X", "C", "V", "B", "N", "M", "-", "."}};
  const auto& rows = german ? kRowsDe : kRowsEn;
  const int row_count = int(rows.size()) + 1;  // the last: caps, space, delete, done
  auto row_len = [&](int r) { return r < int(rows.size()) ? int(rows[size_t(r)].size()) : 4; };
  // The name's letters (UTF-8), for the limit and for deleting the last one.
  auto letters = [](const std::string& s) {
    int n = 0;
    for (unsigned char c : s) n += (c & 0xC0) != 0x80;
    return n;
  };
  auto type = [&](const std::string& text) {
    if (FitsInAName(text) && letters(name_) + letters(text) <= 15) name_ += text;
  };
  auto erase_last = [&] {
    while (!name_.empty() && (static_cast<unsigned char>(name_.back()) & 0xC0) == 0x80) name_.pop_back();
    if (!name_.empty()) name_.pop_back();
  };
  // A key in the case the capitals switch says (the umlauts too; ß has no capital here).
  auto key_text = [&](const std::string& key) {
    if (caps_) return key;
    if (key == "\xC3\x9C") return std::string("\xC3\xBC");
    if (key == "\xC3\x96") return std::string("\xC3\xB6");
    if (key == "\xC3\x84") return std::string("\xC3\xA4");
    std::string lower = key;
    for (char& c : lower) c = char(std::tolower(static_cast<unsigned char>(c)));
    return lower;
  };
  bool done = false, cancel = false;
  // What a key does; letters turn the capitals off after the first one.
  auto press = [&](int r, int c) {
    if (r < int(rows.size())) {
      const std::string& key = rows[size_t(r)][size_t(c)];
      type(key_text(key));
      if (std::isalpha(static_cast<unsigned char>(key[0])) || static_cast<unsigned char>(key[0]) >= 0x80) {
        caps_ = false;
      }
    } else if (c == 0) {
      caps_ = !caps_;
    } else if (c == 1) {
      type(" ");
    } else if (c == 2) {
      erase_last();
    } else {
      done = true;
    }
  };
  // The pad on the keys.
  const bool up = pressed(ImGuiKey_UpArrow) || pressed(ImGuiKey_GamepadDpadUp) || pressed(ImGuiKey_GamepadLStickUp);
  const bool down =
      pressed(ImGuiKey_DownArrow) || pressed(ImGuiKey_GamepadDpadDown) || pressed(ImGuiKey_GamepadLStickDown);
  auto move_row = [&](int d) {
    const float at = (float(col_) + 0.5f) / float(row_len(row_));
    row_ = (row_ + d + row_count) % row_count;
    col_ = std::clamp(int(at * float(row_len(row_))), 0, row_len(row_) - 1);
  };
  if (up) move_row(-1);
  if (down) move_row(+1);
  if (pressed(ImGuiKey_LeftArrow) || pressed(ImGuiKey_GamepadDpadLeft) || pressed(ImGuiKey_GamepadLStickLeft)) {
    col_ = (col_ + row_len(row_) - 1) % row_len(row_);
  }
  if (pressed(ImGuiKey_RightArrow) || pressed(ImGuiKey_GamepadDpadRight) || pressed(ImGuiKey_GamepadLStickRight)) {
    col_ = (col_ + 1) % row_len(row_);
  }
  if (once(ImGuiKey_GamepadFaceDown)) press(row_, col_);
  if (pressed(ImGuiKey_GamepadFaceLeft)) erase_last();  // held: repeats, to clear a name quickly
  if (once(ImGuiKey_GamepadFaceUp)) type(" ");
  if (once(ImGuiKey_GamepadL1) || once(ImGuiKey_GamepadL3)) caps_ = !caps_;
  if (once(ImGuiKey_GamepadStart) || once(ImGuiKey_Enter) || once(ImGuiKey_KeypadEnter)) done = true;
  if (once(ImGuiKey_Escape) || once(ImGuiKey_GamepadFaceRight)) cancel = true;
  // The keyboard types itself (the arrows still move over the keys).
  for (const ImWchar ch : io.InputQueueCharacters) {
    if (ch < 0x20 || ch == 0x7F) continue;
    char utf8[5] = {};
    ImTextCharToUtf8(utf8, ch);
    type(utf8);
  }
  if (pressed(ImGuiKey_Backspace)) erase_last();

  // The field with the name.
  const float x = pos.x;
  const ImVec2 f0 = pos, f1{x + w, pos.y + 56 * u};
  dl->AddRectFilled(f0, f1, Rgba(8, 14, 40, 235), 12 * u);
  dl->AddRect(f0, f1, Rgba(120, 140, 200), 12 * u, 0, 2 * u);
  Text(dl, bold, 30 * u, {f0.x + 16 * u, f0.y + 10 * u}, kWhite, name_);
  // SDL sends what is typed only while a text field asks for it, as ImGui's own fields do (this one is drawn by
  // hand); asked for anew every frame, so it ends with the page. The place is for an input method's window.
  ImGuiPlatformImeData& ime = ImGui::GetCurrentContext()->PlatformImeData;
  ime.WantVisible = ime.WantTextInput = true;
  ime.InputPos = {f0.x + 18 * u + TextWidth(bold, 30 * u, name_.c_str()), f0.y + 10 * u};
  ime.InputLineHeight = 30 * u;
  ime.ViewportId = ImGui::GetMainViewport()->ID;
  if (std::fmod(ImGui::GetTime(), 1.0) < 0.6) {  // the caret
    const float cx = f0.x + 18 * u + TextWidth(bold, 30 * u, name_.c_str());
    dl->AddRectFilled({cx, f0.y + 12 * u}, {cx + 3 * u, f1.y - 12 * u}, kGold);
  }
  char count[16];
  std::snprintf(count, sizeof(count), "%d / 15", letters(name_));
  Text(dl, regular, 18 * u, {f1.x - TextWidth(regular, 18 * u, count) - 14 * u, f0.y + 17 * u}, kDim, count);
  // The keys: the letter rows, then caps, space, delete, done (wider).
  const float key_gap = 8 * u, top = 78 * u;
  const float key_h = std::min(50 * u, (h - top + key_gap) / float(row_count) - key_gap);
  float ky = pos.y + top;
  for (int r = 0; r < row_count; ++r) {
    const int len = row_len(r);
    const bool special = r == int(rows.size());
    const float widths[4] = {0.18f, 0.42f, 0.18f, 0.22f};
    float kx = x;
    for (int c = 0; c < len; ++c) {
      const float kw = special ? (w - key_gap * 3) * widths[c] : (w - key_gap * 10) / 11.0f;
      const ImVec2 k0{kx, ky}, k1{kx + kw, ky + key_h};
      const bool hover = io.MousePos.x >= k0.x && io.MousePos.x < k1.x && io.MousePos.y >= k0.y && io.MousePos.y < k1.y;
      if (hover && (io.MouseDelta.x != 0 || io.MouseDelta.y != 0)) {
        row_ = r;
        col_ = c;
      }
      if (hover && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        row_ = r;
        col_ = c;
        press(r, c);
      }
      const bool on = r == row_ && c == col_;
      const bool lit = special && c == 0 && caps_;
      dl->AddRectFilled(k0, k1, on ? kGold : lit ? Rgba(70, 90, 160) : Rgba(30, 40, 90, 240), 10 * u);
      std::string label;
      if (!special) {
        label = key_text(rows[size_t(r)][size_t(c)]);
      } else {
        const char* labels_de[4] = {"Gro\xC3\x9F", "Leerzeichen", "L\xC3\xB6schen", "Fertig"};
        const char* labels_en[4] = {"Caps", "Space", "Delete", "Done"};
        label = german ? labels_de[c] : T(labels_en[c], labels_de[c]);
      }
      const float ls = std::min(special ? 22 * u : 26 * u, key_h * 0.6f);
      Text(dl, bold, ls, {k0.x + (kw - TextWidth(bold, ls, label.c_str())) * 0.5f, k0.y + (key_h - ls) * 0.5f - 2 * u},
           on ? Rgba(60, 35, 0) : kWhite, label);
      kx += kw + key_gap;
    }
    ky += key_h + key_gap;
  }
  if (done) name_ = TrimmedName(name_);
  return done ? Result::kDone : cancel ? Result::kCancel : Result::kNone;
}

}  // namespace coreoflight
