#include "settings_ui.h"
#include "game_font.h"
#include "launcher_style.h"
#include "hints.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

#include "imgui.h"
#include "imgui_internal.h"  // GetKeyData: how long a key is held (the slider speeds up)
#include "key_names.h"
#include "launcher_texts.h"
#include "nxe_art.h"
#include "portal/key_binds.h"
#include "portal/setting_look.h"
#include "textures.h"

namespace coreoflight {
namespace {

ImU32 Rgba(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }

const ImU32 kGold = Rgba(255, 204, 64);
const ImU32 kWhite = Rgba(255, 255, 255);
const ImU32 kDim = Rgba(180, 190, 215);
const ImU32 kPanel = Rgba(24, 30, 70, 235);
const ImU32 kEdge = Rgba(90, 100, 150);

float TextWidth(ImFont* font, float size, const char* text) {
  return FontFor(font, text)->CalcTextSizeA(size, FLT_MAX, 0.0f, text).x;
}

void Text(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, ImU32 col, const std::string& text,
          float wrap = 0.0f) {
  dl->AddText(FontFor(font, text), size, pos, col, text.c_str(), nullptr, wrap);
}

// `text` cut at its start ("...") to fit `width`: a long folder keeps its end, where its name is.
std::string FitStart(ImFont* font, float size, std::string text, float width) {
  if (TextWidth(font, size, text.c_str()) <= width) return text;
  while (text.size() > 4 && TextWidth(font, size, ("..." + text).c_str()) > width) {
    size_t cut = 1;
    while (cut < text.size() && (static_cast<unsigned char>(text[cut]) & 0xC0) == 0x80) ++cut;
    text.erase(0, cut);
  }
  return "..." + text;
}

// The same cut at its end, for a value in words.
std::string FitEnd(ImFont* font, float size, std::string text, float width) {
  if (TextWidth(font, size, text.c_str()) <= width) return text;
  while (text.size() > 4 && TextWidth(font, size, (text + "...").c_str()) > width) {
    while (text.size() > 1 && (static_cast<unsigned char>(text.back()) & 0xC0) == 0x80) text.pop_back();
    text.pop_back();
  }
  while (!text.empty() && (text.back() == ' ' || text.back() == '(')) text.pop_back();
  return text + "...";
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

bool IsOn(const std::string& v) { return v == "true" || v == "1"; }

namespace look = skylanders::setting_look;
look::Look LookOf(const GameSetting& s) { return look::LookOf(GameCvar(s.cvar), s.en); }

// What a step of the internal resolution does: the same picture at 1x on the left and at `steps` on the right of a gold
// line (kUiResolutionSteps, 1x to 4x two by two). False without the picture.
bool DrawResolutionExample(ImDrawList* dl, ImFont* bold, ImVec2 a, ImVec2 b, float u, int steps, const std::string& name) {
  const ImTextureID sheet = LoadUiTexture(kUiResolutionSteps);
  if (!sheet) return false;
  const auto half = [&](int tile, bool right) {
    const float u0 = float((tile - 1) % 2) * 0.5f, v0 = float((tile - 1) / 2) * 0.5f, mid = (a.x + b.x) * 0.5f;
    // Half a pixel in from the next tile.
    const float in_u = 0.5f / 1280.0f, in_v = 0.5f / 604.0f;
    // A lower field shows the picture's upper part, not a squeezed one.
    const float part = std::min(1.0f, (b.y - a.y) / ((b.x - a.x) * 302.0f / 640.0f));
    dl->AddImageRounded(sheet, {right ? mid : a.x, a.y}, {right ? b.x : mid, b.y}, {u0 + (right ? 0.25f : in_u), v0 + in_v},
                        {u0 + (right ? 0.5f - in_u : 0.25f), v0 + 0.5f * part - in_v}, IM_COL32_WHITE, 10 * u,
                        right ? ImDrawFlags_RoundCornersRight : ImDrawFlags_RoundCornersLeft);
  };
  half(1, false);
  half(std::clamp(steps, 1, 4), true);
  const float mid = (a.x + b.x) * 0.5f, size = 17 * u;
  dl->AddLine({mid, a.y}, {mid, b.y}, kGold, 2 * u);
  const auto tag = [&](const std::string& text, bool right) {
    const float w = TextWidth(bold, size, text.c_str()) + 18 * u, x = right ? b.x - w - 10 * u : a.x + 10 * u;
    dl->AddRectFilled({x, b.y - 36 * u}, {x + w, b.y - 10 * u}, Rgba(10, 20, 53, 225), 7 * u);
    Text(dl, bold, size, {x + 9 * u, b.y - 34 * u}, kWhite, text);
  };
  tag("1x", false);
  tag(name, true);
  return true;
}

bool SameValue(const std::string& option, const std::string& value) { return SameSettingValue(option, value); }

}  // namespace

void SettingsScreen::Init(ImFont* regular, ImFont* bold, bool german) {
  regular_ = regular;
  bold_ = bold;
  german_ = german;
}

void SettingsScreen::Open(const std::string& title, SettingsLoader* loader, std::filesystem::path background,
                          int page) {
  open_ = true;
  title_ = title;
  background_ = std::move(background);
  loader_ = loader;
  edit_.reset();
  all_.reset();
  show_again_ = false;
  page_ = page;  // Draw keeps it within the pages
  row_ = scroll_ = 0;
  wheel_ = 0.0f;
  changes_.clear();
  original_.clear();
  save_failed_ = false;
  confirm_discard_ = false;
  listen_cvar_.clear();  // no key row still waiting from the last time
  message_.clear();
}

void SettingsScreen::NoteChange(const std::string& cvar, const std::string& category, const std::string& type,
                                const std::string& value) {
  const auto original = original_.find(cvar);
  if (original != original_.end() && SameValue(original->second, value)) {
    changes_.erase(cvar);
  } else {
    changes_[cvar] = {category, type, value};
  }
  // All the rows know it too (a hidden one set by a preset shows it when it comes back), and a setting that shows or
  // hides others (Show cheats) makes the shown rows anew at the next frame.
  if (!all_) return;
  for (GameSettingsPage& page : all_->pages) {
    for (GameSetting& s : page.settings) {
      if (s.cvar == cvar) s.value = value;
      if (s.shown_by == cvar) show_again_ = true;
    }
  }
}

void SettingsScreen::Adopt(const std::string& cvar, const std::string& value, bool hand_on) {
  if (!edit_) return;  // still loading: the game reads the file as it is now
  for (const auto& list : {edit_, all_}) {
    if (!list) continue;
    for (GameSettingsPage& page : list->pages) {
      for (GameSetting& s : page.settings) {
        if (s.cvar == cvar) s.value = value;
      }
    }
  }
  changes_.erase(cvar);  // a choice not saved yet gives way to what is in the file now
  original_[cvar] = value;
  if (hand_on) saved_[cvar] = value;
}

std::map<std::string, std::string> SettingsScreen::TakeSaved() { return std::exchange(saved_, {}); }

bool SettingsScreen::TakeSaveFailed() { return std::exchange(save_failed_, false); }

std::string SettingsScreen::TakeAction() { return std::exchange(action_, {}); }

void SettingsScreen::ShowMessage(const std::string& text, NoticeKind kind) {
  message_ = text;
  message_kind_ = kind;
  message_until_ = ImGui::GetTime() + 6.0;
}

void SettingsScreen::SetNote(std::pair<std::string, std::string> title,
                             std::vector<std::pair<std::string, std::string>> lines) {
  note_title_ = std::move(title);
  note_lines_ = std::move(lines);
}

bool SettingsScreen::SetActionLabel(const std::string& cvar, const std::string& en, const std::string& de) {
  if (!edit_) return false;
  for (GameSettingsPage& page : edit_->pages) {
    for (GameSetting& s : page.settings) {
      if (s.cvar != cvar || s.type != "action" || s.options.empty()) continue;
      s.options[0].en = en;
      s.options[0].de = de;
    }
  }
  return true;
}

std::string SettingsScreen::ValueLabel(const GameSetting& s) const {
  if (s.type == "key") {
    if (listen_cvar_ == s.cvar) return german_ ? "Taste dr\xC3\xBC" "cken ..." : T("Press a key ...");
    if (s.value.empty()) return german_ ? "je Spiel anders" : T("different per game");
    return KeysLabel(s.value, german_);
  }
  if (s.value == kDiffersPerGame) return german_ ? "Je nach Spiel" : T("Different per game");
  for (const SettingChoice& o : s.options) {
    if (SameValue(o.value, s.value)) return german_ ? o.de : T(o.en, o.de);
  }
  if (s.options.empty() && s.type == "bool") return IsOn(s.value) ? (german_ ? "An" : T("On")) : (german_ ? "Aus" : T("Off"));
  if (s.slider_max > s.slider_min) return s.value + s.slider_unit;
  if (s.value.empty()) return german_ ? "Eigene Einstellung" : T("Custom");
  return s.value;
}

bool SettingsScreen::Enabled(const GameSetting& s, const GameSetting** needs) const {
  if (s.enabled_by.empty() || !edit_) return true;
  for (const GameSettingsPage& page : edit_->pages) {
    for (const GameSetting& other : page.settings) {
      if (other.cvar != s.enabled_by) continue;
      if (needs) *needs = &other;
      return IsOn(other.value);
    }
  }
  // Left out here (a cheat while Show cheats is off): it still decides, as in the game's own menu, where a row that
  // needs a hidden cheat stays greyed.
  if (all_) {
    for (const GameSettingsPage& page : all_->pages) {
      for (const GameSetting& other : page.settings) {
        if (other.cvar != s.enabled_by) continue;
        if (needs) *needs = &other;
        return IsOn(other.value);
      }
    }
  }
  return true;  // the game doesn't show that setting: nothing to depend on
}

void SettingsScreen::ShowAgain() {
  // A row's name across the two lists: its page and its setting (a preset row, which has none, by its label).
  auto id = [](const GameSettingsPage& p, const GameSetting& s) {
    return p.en + '\n' + (s.cvar.empty() ? "=" + s.en : s.cvar);
  };
  std::map<std::string, std::string> now;
  for (const GameSettingsPage& p : edit_->pages) {
    for (const GameSetting& s : p.settings) now[id(p, s)] = s.value;
  }
  for (GameSettingsPage& p : all_->pages) {
    for (GameSetting& s : p.settings) {
      if (const auto it = now.find(id(p, s)); it != now.end()) s.value = it->second;
    }
  }
  std::string page_name, chosen;
  if (page_ < int(edit_->pages.size())) {
    const GameSettingsPage& p = edit_->pages[size_t(page_)];
    page_name = p.en;
    if (row_ < int(p.settings.size())) chosen = id(p, p.settings[size_t(row_)]);
  }
  edit_ = std::make_shared<GameSettings>(*all_);
  LeaveOutHidden();
  for (int i = 0; i < int(edit_->pages.size()); ++i) {
    const GameSettingsPage& p = edit_->pages[size_t(i)];
    if (p.en != page_name) continue;
    page_ = i;
    row_ = std::min(row_, std::max(0, int(p.settings.size()) - 1));
    for (int r = 0; r < int(p.settings.size()); ++r) {
      if (id(p, p.settings[size_t(r)]) == chosen) row_ = r;
    }
  }
}

void SettingsScreen::LeaveOutHidden() {
  std::vector<std::string> off;
  for (const GameSettingsPage& page : edit_->pages) {
    for (const GameSetting& s : page.settings) {
      if (s.type == "bool" && !IsOn(s.value)) off.push_back(s.cvar);
    }
  }
  for (GameSettingsPage& page : edit_->pages) {
    std::erase_if(page.settings, [&](const GameSetting& s) {
      return !s.shown_by.empty() && std::find(off.begin(), off.end(), s.shown_by) != off.end();
    });
  }
  std::erase_if(edit_->pages, [](const GameSettingsPage& page) { return page.settings.empty(); });
}

void SettingsScreen::Step(int step) {
  if (!edit_ || page_ >= int(edit_->pages.size())) return;
  auto& settings = edit_->pages[page_].settings;
  if (row_ >= int(settings.size())) return;
  GameSetting& s = settings[row_];
  if (!Enabled(s)) return;  // greyed: its enabled_by setting is off
  // A button row (type "action", the launcher's "Problem melden"): A runs it, left / right nothing.
  if (s.type == "action") {
    if (step > 0) action_ = s.cvar;
    return;
  }
  // A key row (#156): A, left / right or a click wait for the key.
  if (s.type == "key") {
    listen_cvar_ = s.cvar;
    listen_since_ = ImGui::GetTime();
    return;
  }
  if (s.slider_max > s.slider_min) {
    SetSlider(s, std::atoi(s.value.c_str()) + step);
    return;
  }
  // A row for all games that opened with "Different per game" keeps that as its last value: a row changed by mistake goes
  // back to it, and the games keep theirs.
  const auto original = original_.find(s.cvar);
  const bool differed = original != original_.end() && original->second == kDiffersPerGame;
  if (!s.options.empty()) {
    const int options = int(s.options.size()), n = options + (differed ? 1 : 0);
    int at = differed && s.value == kDiffersPerGame ? options : -1;
    for (int i = 0; i < options; ++i) {
      if (SameValue(s.options[size_t(i)].value, s.value)) at = i;
    }
    at = at < 0 ? (step > 0 ? (step - 1) % n : n - 1) : (at + step + n) % n;
    Choose(s, at < options ? s.options[size_t(at)].value : std::string(kDiffersPerGame));
  } else if (s.type == "bool") {
    if (differed) {
      static const char* const kValues[] = {"true", "false", kDiffersPerGame};
      const int at = s.value == kDiffersPerGame ? 2 : IsOn(s.value) ? 0 : 1;
      Choose(s, kValues[(at + step + 3) % 3]);
    } else {
      Choose(s, IsOn(s.value) ? "false" : "true");
    }
  }
  // Else a free value: the game's own menu (F10) has it.
}

void SettingsScreen::Choose(GameSetting& s, const std::string& next) {
  s.value = next;
  auto set = [&](const std::string& cvar, const std::string& value, const std::string& category,
                 const std::string& type) {
    NoteChange(cvar, category, type, value);
    // The same setting elsewhere (a preset's half on its own row) shows the new value too.
    for (auto& page : edit_->pages) {
      for (auto& other : page.settings) {
        if (other.cvar == cvar) other.value = value;
      }
    }
  };
  if (s.cvar.empty()) {
    const auto it = s.presets.find(next);
    if (it != s.presets.end()) {
      for (const auto& a : it->second) set(a.cvar, a.value, a.category, a.type);
    }
  } else {
    set(s.cvar, next, s.category, s.type);
  }
  // A preset shows which of its options the settings now match, or none.
  for (auto& page : edit_->pages) {
    for (auto& preset : page.settings) {
      if (!preset.cvar.empty() || preset.presets.empty()) continue;
      preset.value = PresetNow(preset, [&](const std::string& cvar) {
        if (const auto c = changes_.find(cvar); c != changes_.end()) return c->second.value;
        std::string now;
        for (const auto& p : edit_->pages) {
          for (const auto& o : p.settings) {
            if (o.cvar == cvar) now = o.value;
          }
        }
        return now;
      });
    }
  }
  confirm_discard_ = false;
}

void SettingsScreen::SetSlider(GameSetting& s, int value) {
  value = std::clamp(value, s.slider_min, s.slider_max);
  if (std::to_string(value) == s.value) return;
  s.value = std::to_string(value);
  NoteChange(s.cvar, s.category, s.type, s.value);
  confirm_discard_ = false;
}

std::string SettingsScreen::EditedValue(const std::string& cvar) const {
  if (const auto c = changes_.find(cvar); c != changes_.end()) return c->second.value;
  if (!edit_) return {};
  for (const GameSettingsPage& page : edit_->pages) {
    for (const GameSetting& s : page.settings) {
      if (s.cvar == cvar) return s.value;
    }
  }
  return {};
}

void SettingsScreen::ListenForKey() {
  GameSetting* row = nullptr;
  for (GameSettingsPage& page : edit_->pages) {
    for (GameSetting& s : page.settings) {
      if (s.cvar == listen_cvar_) row = &s;
    }
  }
  if (!row) {
    listen_cvar_.clear();
    return;
  }
  if (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false)) {
    listen_cvar_.clear();
    return;
  }
  for (int k = ImGuiKey_NamedKey_BEGIN; k < ImGuiKey_NamedKey_END; ++k) {
    const ImGuiKey key = ImGuiKey(k);
    if (!ImGui::IsKeyPressed(key, false)) continue;
    if (key == ImGuiKey_Escape) {
      listen_cvar_.clear();
      return;
    }
    std::string name = key == ImGuiKey_Delete ? row->key_default : SdkKeyName(key);
    if (name.empty()) continue;  // a controller's, or one the games can't bind
    if (key != ImGuiKey_Delete) {
      // As in the games' own menu: a click only takes the place of a click, and one row has it.
      namespace binds = skylanders::portal::key_binds;
      if (binds::IsClick(name)) {
        // The second half of a double click on the row isn't meant as its key.
        if (ImGui::GetTime() - listen_since_ < 0.4) continue;
        for (GameSettingsPage& page : edit_->pages) {
          for (GameSetting& s : page.settings) {
            if (&s == row || s.cvar.rfind("keybind_", 0) != 0) continue;
            const std::string after = binds::Without(s.value, name);
            if (binds::Split(s.value) == binds::Split(after)) continue;
            s.value = after;
            NoteChange(s.cvar, s.category, s.type == "key" ? "string" : s.type, after);
          }
        }
      }
      name = binds::With(row->value, name);
    }
    row->value = name;
    NoteChange(row->cvar, row->category, row->type == "key" ? "string" : row->type, name);
    confirm_discard_ = false;
    listen_cvar_.clear();
    return;
  }
}

bool SettingsScreen::Save() {
  if (!edit_) return true;
  std::map<std::string, Pending> failed;  // these stay changes: Save again, or Discard
  for (const auto& [cvar, c] : changes_) {
    // A row for all games goes into theirs, not into the launcher's (LauncherUi, from TakeSaved).
    if (!IsForAllGames(cvar) && !WriteGameSetting(edit_->config_file, c.category, cvar, c.type, c.value)) {
      failed.emplace(cvar, c);
      continue;
    }
    saved_[cvar] = c.value;
    original_[cvar] = c.value;
  }
  const bool ok = failed.empty();
  save_failed_ = !ok;
  const size_t n = changes_.size();
  changes_ = std::move(failed);
  confirm_discard_ = false;
  char text[160];
  if (!ok) {
    std::snprintf(text, sizeof(text), "%s", german_ ? "Konnte die Einstellungsdatei nicht schreiben"
                                                    : T("Could not write the settings file"));
  } else if (n) {
    if (german_) {
      std::snprintf(text, sizeof(text), n == 1 ? "1 Einstellung gespeichert" : "%zu Einstellungen gespeichert", n);
    } else {
      std::snprintf(text, sizeof(text), n == 1 ? T("1 setting saved") : T("%zu settings saved"), n);
    }
  } else {
    std::snprintf(text, sizeof(text), "%s", german_ ? "Nichts ge\xC3\xA4ndert" : T("Nothing changed"));
  }
  message_ = text;
  message_kind_ = !ok ? NoticeKind::kBad : n ? NoticeKind::kGood : NoticeKind::kInfo;
  message_until_ = ImGui::GetTime() + (ok ? 3.0 : 6.0);
  return ok;
}

void SettingsScreen::Draw(float width, float height) {
  if (!edit_ && loader_ && loader_->state() == 1) {
    if (auto loaded = loader_->settings()) {
      edit_ = std::make_shared<GameSettings>(*loaded);
      all_ = std::make_shared<GameSettings>(*loaded);
      for (const GameSettingsPage& page : edit_->pages) {
        for (const GameSetting& s : page.settings) {
          if (!s.cvar.empty()) original_.emplace(s.cvar, s.value);
        }
      }
      for (const auto& list : {edit_, all_}) {
        for (GameSettingsPage& page : list->pages) {
          for (GameSetting& s : page.settings) KeepValueAsChoice(s);
          if (list->headings) look::Arrange(page.settings, [](const GameSetting& s) { return LookOf(s).heading; });
        }
      }
      LeaveOutHidden();
    }
  }
  // Show cheats (or another setting that shows rows) changed last frame: the rows as the game's own menu shows them now.
  if (edit_ && all_ && show_again_) {
    show_again_ = false;
    ShowAgain();
  }
  const ImGuiIO& io = ImGui::GetIO();
  ImGui::SetNextWindowPos({0, 0});
  ImGui::SetNextWindowSize({width, height});
  ImGui::Begin("settings", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground |
                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus |
                   ImGuiWindowFlags_NoNav);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float u = UiScale(width, height);
  DrawBackdrop(dl, width, height, background_);
  DrawPageTitle(dl, bold_, regular_, u, title_);

  // While the "save the changes?" question is up (confirm_discard_), only it takes input; while a key row
  // waits for its key (#156), only the key does (Q, Esc or the arrows are keys a player may want).
  const bool listening = edit_ && !listen_cvar_.empty();
  if (listening) ListenForKey();
  const bool asking = confirm_discard_ || listening;
  auto pressed = [asking](ImGuiKey k) { return !asking && ImGui::IsKeyPressed(k, true); };
  const bool back = !listening &&
                    (ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false));
  const float left = 48 * u, top = 74 * u, bottom = PageBottom(height, u);
  if (!edit_) {
    const int state = loader_ ? loader_->state() : -1;
    const char* text = state == 0 ? (german_ ? "Die Einstellungen des Spiels werden gelesen ..."
                                             : T("Reading the game's settings ..."))
                                  : (german_ ? "Das Spiel hat seine Einstellungen nicht genannt (alte Version? Ein "
                                               "Update hilft)."
                                             : T("The game didn't report its settings (an older version? An update helps)."));
    Text(dl, regular_, 24 * u, {left, top + 20 * u}, kDim, text, width - 2 * left);
    const ImVec2 foot = hint_bar_.Begin(dl, width, height, u);
    hint_bar_.End(Hint(dl, bold_, hint_bar_.Size(), foot, "B", Rgba(200, 60, 60), german_ ? "Zur\xC3\xBC" "ck" : T("Back")));
    if (back) open_ = false;
    ImGui::End();
    return;
  }

  auto& pages = edit_->pages;
  page_ = std::clamp(page_, 0, int(pages.size()) - 1);
  // Page tabs: LB / RB, Q / E, or a click.
  if (pressed(ImGuiKey_GamepadL1) || pressed(ImGuiKey_Q) || pressed(ImGuiKey_PageUp)) {
    page_ = (page_ + int(pages.size()) - 1) % int(pages.size());
    row_ = 0;
  }
  if (pressed(ImGuiKey_GamepadR1) || pressed(ImGuiKey_E) || pressed(ImGuiKey_PageDown)) {
    page_ = (page_ + 1) % int(pages.size());
    row_ = 0;
  }
  std::vector<PageTab> tabs;
  for (const auto& page : pages) tabs.push_back({german_ ? page.de : T(page.en, page.de), {}});
  if (const int clicked = DrawPageTabs(dl, bold_, {left, top}, width - 2 * left, 21 * u, tabs, page_, "LB", "RB");
      clicked >= 0 && !asking) {
    page_ = clicked;
    row_ = 0;
  }

  auto& settings = pages[page_].settings;
  const int n = int(settings.size());
  // The view follows the chosen row when the pad or the keys move it; the mouse wheel only scrolls
  // (the owner, #23: with the wheel every row in between got chosen).
  bool follow = false;
  if (pressed(ImGuiKey_UpArrow) || pressed(ImGuiKey_GamepadDpadUp) || pressed(ImGuiKey_GamepadLStickUp)) {
    row_ = (row_ + n - 1) % n;
    follow = true;
  }
  if (pressed(ImGuiKey_DownArrow) || pressed(ImGuiKey_GamepadDpadDown) || pressed(ImGuiKey_GamepadLStickDown)) {
    row_ = (row_ + 1) % n;
    follow = true;
  }
  row_ = std::clamp(row_, 0, n - 1);
  // A slider moves faster the longer left / right is held (1, then 2, then 5 per step; #24).
  const bool on_slider = settings[row_].slider_max > settings[row_].slider_min;
  auto held_step = [&](std::initializer_list<ImGuiKey> keys) {
    float held = 0.0f;
    for (ImGuiKey k : keys) held = std::max(held, ImGui::GetKeyData(k)->DownDuration);
    return held > 1.6f ? 5 : held > 0.8f ? 2 : 1;
  };
  if (pressed(ImGuiKey_LeftArrow) || pressed(ImGuiKey_GamepadDpadLeft) || pressed(ImGuiKey_GamepadLStickLeft)) {
    Step(on_slider ? -held_step({ImGuiKey_LeftArrow, ImGuiKey_GamepadDpadLeft, ImGuiKey_GamepadLStickLeft}) : -1);
  }
  if (pressed(ImGuiKey_RightArrow) || pressed(ImGuiKey_GamepadDpadRight) || pressed(ImGuiKey_GamepadLStickRight)) {
    Step(on_slider ? held_step({ImGuiKey_RightArrow, ImGuiKey_GamepadDpadRight, ImGuiKey_GamepadLStickRight}) : 1);
  } else if (!asking && !on_slider &&
             (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false))) {
    Step(1);
  }
  // Y as the hint says; S as before.
  if (!asking && (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceUp, false) || ImGui::IsKeyPressed(ImGuiKey_Y, false) ||
                  ImGui::IsKeyPressed(ImGuiKey_S, false))) {
    Save();
  }

  if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) dragging_ = -1;
  // The rows on the left, the chosen one's explanation on the right.
  const float list_top = top + 48 * u;
  const float list_w = std::min(width * 0.50f, 760 * u);
  const float row_h = 45 * u, heading_h = 38 * u;
  const auto row_look = [&](size_t i) { return LookOf(settings[i]); };
  const auto heading_above = [&](int i) {
    return edit_->headings ? look::HeadingAbove(size_t(i), size_t(n), row_look) : look::kNoHeading;
  };
  // How many rows fit from `from` on, and the first row from which the list shows up to `to`: headings take room too.
  std::vector<float> heights(size_t(n), row_h);
  for (int i = 0; i < n; ++i) heights[size_t(i)] += heading_above(i) ? heading_h : 0.0f;
  const float list_h = bottom - list_top - 42 * u;
  const auto fitting = [&](int from) { return int(look::RowsFitting(heights, size_t(from), list_h)); };
  const auto first_for = [&](int to) { return int(look::FirstShowing(heights, size_t(std::max(0, to)), list_h)); };
  // The mouse wheel scrolls the view a row per notch and leaves the choice where it is.
  if (!asking) {
    wheel_ += io.MouseWheel;
    const int steps = int(wheel_);
    wheel_ -= float(steps);
    scroll_ -= steps;
  }
  if (follow) {
    if (row_ < scroll_) scroll_ = row_;
    scroll_ = std::max(scroll_, first_for(std::min(row_, n - 1)));
  }
  scroll_ = std::clamp(scroll_, 0, first_for(n - 1));
  const int first = scroll_, visible = fitting(first);
  // A quiet plate under the rows: the game's logo behind them made them hard to read.
  dl->AddRectFilled({left - 8 * u, list_top - 6 * u}, {width - left + 8 * u, bottom - 12 * u}, Rgba(7, 13, 38, 175), 14 * u);
  float next_y = list_top;
  for (int i = first; i < std::min(n, first + visible); ++i) {
    const GameSetting& s = settings[i];
    const look::HeadingId heading = heading_above(i);
    if (heading) {
      const look::Heading& words = look::kHeadings[heading];
      Text(dl, bold_, 18 * u, {left + 16 * u, next_y + (i > first ? 12 : 4) * u}, Rgba(143, 182, 234), german_ ? words.de : T(words.en, words.de));
      next_y += heading_h;
    }
    const ImVec2 a{left, next_y}, b{left + list_w, next_y + row_h};
    const float line_y = next_y + (row_h - 21 * u) * 0.5f - 1.5f * u;  // the texts' line, their capitals in the middle
    next_y += row_h;
    const bool hovered = !asking && io.MousePos.x >= a.x && io.MousePos.x < b.x && io.MousePos.y >= a.y &&
                         io.MousePos.y < b.y;
    if (hovered && (io.MouseDelta.x != 0 || io.MouseDelta.y != 0)) row_ = i;
    const bool slider = s.slider_max > s.slider_min;
    // A slider's bar on the right of its row: a click or a drag on it sets the value.
    const float bar_w = 220 * u, bar_x1 = b.x - 40 * u, bar_x0 = bar_x1 - bar_w;
    if (slider && Enabled(s) && !asking) {
      const bool on_bar = io.MousePos.x >= bar_x0 - 10 * u && io.MousePos.x <= bar_x1 + 10 * u && io.MousePos.y >= a.y &&
                          io.MousePos.y < b.y;
      if (on_bar && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) dragging_ = i;
      if (dragging_ == i && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        row_ = i;
        const float f = std::clamp((io.MousePos.x - bar_x0) / bar_w, 0.0f, 1.0f);
        SetSlider(settings[i], s.slider_min + int(std::lround(f * float(s.slider_max - s.slider_min))));
      }
    }
    // A left click steps forward, on the "<" left of the value back (Core of Light #172: a tap on
    // the "<" went forward, 30 -> 60 -> 120); see the value's place below.
    const bool left_click = hovered && !slider && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
    if (hovered && !slider && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
      row_ = i;
      Step(-1);
    }
    const bool chosen = i == row_;
    const bool enabled = Enabled(s);
    if (chosen) {
      DrawStoneRow(dl, a, b, u);
    } else if (i > first && !heading && i != row_ + 1) {
      dl->AddLine({a.x + 52 * u, a.y}, {b.x - 16 * u, a.y}, Rgba(130, 165, 240, 40), std::max(1.0f, u));
    }
    const bool changed = !s.cvar.empty() && changes_.count(s.cvar);
    const std::string& label = german_ ? s.de : T(s.en, s.de);
    const ImU32 greyed = chosen ? Rgba(190, 204, 232) : Rgba(110, 118, 150);  // readable on the blue row too
    // Rows after one with the same symbol go without: seven keyboards below each other say nothing.
    if (i == first || heading || std::string_view(LookOf(s).symbol) != LookOf(settings[size_t(i - 1)]).symbol) {
      DrawSettingSymbol(dl, LookOf(s).symbol, {a.x + 30 * u, (a.y + b.y) * 0.5f}, 21 * u,
                        !enabled ? greyed : chosen ? kWhite : Rgba(176, 200, 240));
    }
    Text(dl, chosen ? bold_ : RowFont(regular_, label), 21 * u, {a.x + 52 * u, line_y}, !enabled ? greyed : changed ? kGold : kWhite, label);
    float vs = 21 * u;
    if (slider) {
      const float f = float(std::atoi(s.value.c_str()) - s.slider_min) / float(s.slider_max - s.slider_min);
      const float cy = (a.y + b.y) * 0.5f;
      dl->AddRectFilled({bar_x0, cy - 4 * u}, {bar_x1, cy + 4 * u}, Rgba(30, 38, 80), 4 * u);
      dl->AddRectFilled({bar_x0, cy - 4 * u}, {bar_x0 + bar_w * f, cy + 4 * u}, enabled ? kGold : greyed, 4 * u);
      dl->AddCircleFilled({bar_x0 + bar_w * f, cy}, (chosen ? 10 : 8) * u, enabled ? kWhite : greyed);
      const std::string value = ValueLabel(s);
      Text(dl, bold_, vs, {bar_x0 - 18 * u - TextWidth(bold_, vs, value.c_str()), line_y}, enabled ? kGold : greyed,
           value);
      continue;
    }
    // The value keeps clear of the label (a folder's path is long).
    const float room = list_w - TextWidth(bold_, 21 * u, label.c_str()) - 150 * u;
    std::string value = ValueLabel(s);
    if (s.type == "action") {
      value = FitStart(bold_, vs, value, std::max(room, 80 * u));
    } else {
      while (vs > 16 * u && TextWidth(bold_, vs, value.c_str()) > room) vs -= u;
      value = FitEnd(bold_, vs, value, std::max(room, 80 * u));
    }
    const float vw = TextWidth(bold_, vs, value.c_str());
    const float vx = b.x - 40 * u - vw;
    if (left_click) {
      row_ = i;
      // The "<" is drawn at vx - 28u: a click from there to the value counts as the "<".
      const bool on_back_arrow = io.MousePos.x >= vx - 40 * u && io.MousePos.x < vx - 4 * u;
      Step(on_back_arrow ? -1 : 1);
    }
    if (s.type == "bool" && s.options.empty() && s.value != kDiffersPerGame) {
      // On and off as a switch, as in the games' menus; the words stand beside the explanation.
      DrawSwitch(dl, {b.x - 40 * u, (a.y + b.y) * 0.5f}, 23 * u, IsOn(s.value), enabled);
      continue;
    }
    Text(dl, bold_, vs, {vx, line_y + (21 * u - vs) * 0.5f}, enabled ? kGold : greyed, value);
    if (chosen && enabled && s.type != "action" && (!s.options.empty() || s.type == "bool")) {
      Text(dl, bold_, 21 * u, {vx - 24 * u, line_y}, kGold, "<");
      Text(dl, bold_, 21 * u, {b.x - 33 * u, line_y}, kGold, ">");
    }
  }
  // Small arrows at the list's right end when rows are hidden above or below: the launcher's
  // settings go on past the screen (export and import at the end), which nothing showed before.
  const float arrow_x = left + list_w - 26 * u;
  if (first > 0) {
    const float ay = list_top - 6 * u;
    dl->AddTriangleFilled({arrow_x - 9 * u, ay}, {arrow_x + 9 * u, ay}, {arrow_x, ay - 10 * u}, kDim);
  }
  if (first + visible < n) {
    const float ay = next_y + 4 * u;
    dl->AddTriangleFilled({arrow_x - 9 * u, ay}, {arrow_x + 9 * u, ay}, {arrow_x, ay + 10 * u}, kDim);
  }
  // The explanation.
  const float px = left + list_w + 34 * u, pw = width - px - left;
  if (pw > 160 * u && row_ < n) {
    const GameSetting& s = settings[row_];
    DrawStonePanel(dl, {px - 4 * u, list_top - 6 * u}, {px + pw + 6 * u, bottom - 10 * u}, 0.7f * u);
    const std::string& name = german_ ? s.de : T(s.en, s.de);
    float info_y = list_top + 16 * u;  // where the title's line begins
    bool shown = false;
    std::string help = german_ ? s.help_de : T(s.help_en, s.help_de);
    if (const GameSetting* needs = nullptr; !Enabled(s, &needs) && needs) {
      help = (german_ ? "Nur mit \xE2\x80\x9E" + needs->de + "\xE2\x80\x9C an. " : T("Only with \"") + T(needs->en, needs->de) + T("\" on. ")) + help;
    }
    const bool differs = s.value == kDiffersPerGame;
    if (differs) {
      help = (german_ ? "Deine Spiele haben hier verschiedene Werte und behalten sie, bis du einen w\xC3\xA4hlst.\n\n"
                      : T("Your games have different values here and keep them until you choose one.\n\n")) + help;
    }
    const bool on_off = s.type == "bool" && s.options.empty();
    const int values = on_off ? 2 : s.type == "action" || s.type == "key" ? 0 : int(s.options.size());
    const auto value_text = [&](int i) {
      return on_off ? std::string(i ? (german_ ? "An" : T("On")) : (german_ ? "Aus" : T("Off")))
                    : (german_ ? s.options[size_t(i)].de : T(s.options[size_t(i)].en, s.options[size_t(i)].de));
    };
    const auto value_w = [&](int i) { return std::max(TextWidth(bold_, 17 * u, value_text(i).c_str()) + 26 * u, 62 * u); };
    // How high the values will be, so the text leaves them room: it gets smaller until every one of them fits.
    float values_h = values > 0 ? 32 * u : 0.0f;
    for (int i = 0, x = 0; i < values; ++i) {
      if (x > 0 && float(x) + value_w(i) > pw - 40 * u) {
        x = 0;
        values_h += 40 * u;
      }
      x += int(value_w(i) + 9 * u);
    }
    float help_size = 20 * u;
    const auto help_height = [&] { return regular_->CalcTextSizeA(help_size, FLT_MAX, pw - 40 * u, help.c_str()).y; };
    while (help_size > 15 * u && info_y + 80 * u + help_height() + 18 * u + values_h > bottom - 38 * u) help_size -= 0.5f * u;
    const float help_h = help_height();
    // The example takes what the text and two lines of values leave.
    const float picture_h = std::min({(pw - 40 * u) * 302.0f / 640.0f, 250 * u, bottom - info_y - help_h - 204 * u});
    if (GameCvar(s.cvar) == "resolution_scale" && !differs && picture_h > 90 * u) {
      shown = DrawResolutionExample(dl, bold_, {px + 20 * u, info_y + 4 * u}, {px + pw - 20 * u, info_y + 4 * u + picture_h}, u,
                                    std::atoi(s.value.c_str()), ValueLabel(s));
      if (shown) info_y += picture_h + 20 * u;
    }
    if (!shown) {
      // The row's symbol in morpheus284's ring, the title beside it.
      const ImVec2 c{px + 50 * u, info_y + 34 * u};
      dl->AddCircleFilled(c, 27 * u, Rgba(30, 66, 134));
      if (const ImTextureID ring = LoadUiTexture(kUiStoneRing)) {
        dl->AddImage(ring, {c.x - 32 * u, c.y - 32 * u}, {c.x + 32 * u, c.y + 32 * u});
      } else {
        dl->AddCircle(c, 28 * u, Rgba(118, 176, 236), 0, 3 * u);
      }
      DrawSettingSymbol(dl, LookOf(s).symbol, c, 29 * u, kWhite);
      const float room = pw - 114 * u, one = TextWidth(bold_, 24 * u, name.c_str());
      Text(dl, bold_, 24 * u, {px + 94 * u, info_y + (one > room ? 6 : 19) * u}, kWhite, name, room);
      info_y += 38 * u;
    } else {
      Text(dl, bold_, 24 * u, {px + 20 * u, info_y}, kWhite, name, pw - 40 * u);
    }
    const float help_y = info_y + 42 * u;
    Text(dl, regular_, help_size, {px + 20 * u, help_y}, kDim, help, pw - 40 * u);
    // Every value under the explanation, the current one lit: a click sets it.
    float values_y = help_y + help_h + 18 * u;
    int now = on_off && !differs ? (IsOn(s.value) ? 1 : 0) : -1;
    for (int i = 0; !on_off && i < values; ++i) {
      if (SameValue(s.options[size_t(i)].value, s.value)) now = i;
    }
    float vx = px + 20 * u;
    int wanted = -1;
    for (int i = 0; i < values; ++i) {
      const std::string text = value_text(i);
      const float size = 17 * u, w = value_w(i);
      if (vx + w > px + pw - 20 * u && vx > px + 21 * u) {
        vx = px + 20 * u;
        values_y += 40 * u;
      }
      const ImVec2 p{vx, values_y}, q{vx + w, values_y + 32 * u};
      if (q.y > bottom - 24 * u) break;  // no room: the row itself steps through them
      const bool over = !asking && Enabled(s) && io.MousePos.x >= p.x && io.MousePos.x < q.x && io.MousePos.y >= p.y && io.MousePos.y < q.y;
      dl->AddRectFilled(p, q, i == now ? Rgba(47, 99, 184) : over ? Rgba(38, 62, 118) : Rgba(20, 36, 76), 8 * u);
      if (i == now) dl->AddRect(p, q, kGold, 8 * u, 0, 2 * u);
      Text(dl, bold_, size, {p.x + (w - TextWidth(bold_, size, text.c_str())) * 0.5f, p.y + 5 * u}, i == now ? kGold : kDim, text);
      if (over && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) wanted = i;
      vx = q.x + 9 * u;
    }
    if (values > 0) values_y += 32 * u;
    // The note at the bottom (the launcher's "what's new"), below the help when there is room.
    if (!note_lines_.empty()) {
      const float line_size = 18 * u, wrap = pw - 64 * u;
      const float help_bottom = values_y;
      // As many lines as there is room for, the first ones matter most; fewer than three are left out.
      const float room = bottom - 54 * u - help_bottom;
      float note_h = 34 * u;
      size_t shown_lines = 0;
      for (const auto& [en, de] : note_lines_) {
        const float h = regular_->CalcTextSizeA(line_size, FLT_MAX, wrap, (german_ ? de : T(en, de)).c_str()).y + 8 * u;
        if (note_h + h >= room) break;
        note_h += h;
        ++shown_lines;
      }
      float ny = bottom - 30 * u - note_h;
      if (shown_lines >= std::min<size_t>(3, note_lines_.size())) {
        dl->AddLine({px + 20 * u, ny - 14 * u}, {px + pw - 20 * u, ny - 14 * u}, kEdge, 1.5f * u);
        Text(dl, bold_, 20 * u, {px + 20 * u, ny}, kGold, german_ ? note_title_.second : T(note_title_.first),
             pw - 40 * u);
        ny += 34 * u;
        for (size_t i = 0; i < shown_lines; ++i) {
          const std::string line = german_ ? note_lines_[i].second : T(note_lines_[i].first);
          dl->AddCircleFilled({px + 28 * u, ny + line_size * 0.55f}, 3 * u, kGold);
          Text(dl, regular_, line_size, {px + 40 * u, ny}, kDim, line, wrap);
          ny += regular_->CalcTextSizeA(line_size, FLT_MAX, wrap, line.c_str()).y + 8 * u;
        }
      }
    }
    if (wanted >= 0 && wanted != now) {
      Choose(settings[size_t(row_)], on_off ? std::string(wanted ? "true" : "false") : s.options[size_t(wanted)].value);
    }
  }

  // Hints, a message, and B: back. With unsaved changes B asks: A saves and closes, X throws the
  // changes away and closes, B goes on editing (a double B used to lose them).
  const ImVec2 foot = hint_bar_.Begin(dl, width, height, u);
  float hx = foot.x;
  const float hy = foot.y, hs = hint_bar_.Size();
  if (listening) {
    hx = left + 20 * u;
    // A key row waits (#156): the footer says how to leave it; the save question below is not this.
    Text(dl, regular_, 20 * u, {hx, hy + 2 * u}, kDim,
         german_ ? "Die gew\xC3\xBCnschte Taste dr\xC3\xBC" "cken. Esc: die alte behalten, Entf: Standard."
                 : T("Press the key you want. Esc: keep the old one, Delete: the default."));
  } else if (!confirm_discard_) {
    hx = Hint(dl, bold_, hs, {hx, hy}, "LB/RB", Rgba(80, 90, 140), german_ ? "Seite" : T("Page"));
    hx = Hint(dl, bold_, hs, {hx, hy}, "A", Rgba(70, 170, 70), german_ ? "\xC3\x84ndern" : T("Change"));
    hx = Hint(dl, bold_, hs, {hx, hy}, "Y", Rgba(220, 180, 40), german_ ? "Speichern" : T("Save", "Speichern"));
    hx = Hint(dl, bold_, hs, {hx, hy}, "B", Rgba(200, 60, 60), german_ ? "Zur\xC3\xBC" "ck" : T("Back"));
    hint_bar_.End(hx);
    if (back) {
      if (!changes_.empty()) {
        confirm_discard_ = true;
      } else {
        open_ = false;
      }
    }
  } else {
    const float pw = std::min(620 * u, width - 96 * u), ph = 200 * u;
    const ImVec2 a{(width - pw) * 0.5f, (height - ph) * 0.5f}, b{a.x + pw, a.y + ph};
    DrawQuestionPanel(dl, width, height, a, b, u);
    Text(dl, bold_, 28 * u, {a.x + 28 * u, a.y + 22 * u}, kGold,
         german_ ? "\xC3\x84nderungen speichern?" : T("Save changes?"));
    // Whole sentences with the right number ("Einstellung(en) geändert, noch nicht gespeichert"
    // wasn't one, the owner 2026-11-06).
    char text[160];
    const size_t n = changes_.size();
    if (german_) {
      std::snprintf(text, sizeof(text),
                    n == 1 ? "Du hast 1 Einstellung ge\xC3\xA4ndert und noch nicht gespeichert."
                           : "Du hast %zu Einstellungen ge\xC3\xA4ndert und noch nicht gespeichert.",
                    n);
    } else {
      std::snprintf(text, sizeof(text),
                    n == 1 ? T("You changed 1 setting and haven't saved it yet.")
                           : T("You changed %zu settings and haven't saved them yet."),
                    n);
    }
    Text(dl, regular_, 20 * u, {a.x + 28 * u, a.y + 70 * u}, kWhite, text, pw - 56 * u);
    float bx = a.x + 28 * u;
    const float by = b.y - 52 * u;
    bx = Hint(dl, bold_, 22 * u, {bx, by}, "A", Rgba(70, 170, 70), german_ ? "Speichern" : T("Save", "Speichern"));
    bx = Hint(dl, bold_, 22 * u, {bx, by}, "X", Rgba(50, 120, 220), german_ ? "Verwerfen" : T("Discard"));
    bx = Hint(dl, bold_, 22 * u, {bx, by}, "B", Rgba(200, 60, 60), german_ ? "Weiter bearbeiten" : T("Keep editing"));
    if (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false) || ImGui::IsKeyPressed(ImGuiKey_Enter, false)) {
      open_ = !Save();  // not written: the screen stays, with the message and the changes
    } else if (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceLeft, false) || ImGui::IsKeyPressed(ImGuiKey_X, false)) {
      changes_.clear();
      confirm_discard_ = false;
      open_ = false;
    } else if (back) {
      confirm_discard_ = false;
    }
  }
  if (!message_.empty() && ImGui::GetTime() < message_until_) {
    // Higher than on the other pages: two lines still end above the tabs instead of cutting through their names.
    DrawNotice(ImGui::GetForegroundDrawList(), bold_, regular_, {width - 40 * u, 3 * u}, true, std::min(560 * u, width - 80 * u), u,
               message_kind_, message_);
  }
  // The file these rows are saved in; the page for all games writes the games' own files, so there it would mislead.
  if (settings.empty() || !IsForAllGames(settings.front().cvar)) {
    const std::u8string file = edit_->config_file.u8string();
    Text(dl, regular_, 15 * u, {left, bottom - 16 * u}, Rgba(120, 130, 160), std::string(file.begin(), file.end()));
  }
  ImGui::End();
}

}  // namespace coreoflight
