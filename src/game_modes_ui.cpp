#include "game_modes_ui.h"

#include <algorithm>
#include <cfloat>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <optional>
#include <system_error>

#include "game_settings.h"
#include "hints.h"
#include "hub_log.h"
#include "imgui.h"
#include "launcher_style.h"
#include "nxe_art.h"
#include "portal/run_logic.h"
#include "profiles.h"
#include "textures.h"

namespace coreoflight {
namespace {

namespace logic = skylanders::portal::run;

ImU32 Rgba(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }

const ImU32 kGold = Rgba(255, 204, 64);
const ImU32 kWhite = Rgba(255, 255, 255);
const ImU32 kDim = Rgba(180, 190, 215);
const ImU32 kRed = Rgba(240, 110, 110);

float TextWidth(ImFont* font, float size, const std::string& text) {
  return font->CalcTextSizeA(size, FLT_MAX, 0.0f, text.c_str()).x;
}

void Text(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, ImU32 col, const std::string& text, float wrap = 0.0f) {
  dl->AddText(font, size, pos, col, text.c_str(), nullptr, wrap);
}

bool Over(ImVec2 a, ImVec2 b) {
  const ImVec2 m = ImGui::GetIO().MousePos;
  return m.x >= a.x && m.x < b.x && m.y >= a.y && m.y < b.y;
}

float Hint(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, const char* button, ImU32 col, const char* label,
           const char* key = nullptr) {
  const float w = HintGlyph(dl, font, size, pos, button, col, key);
  Text(dl, font, size, {pos.x + w + size * 0.45f, pos.y}, kWhite, label);
  const float end = pos.x + w + size * 0.45f + TextWidth(font, size, label);
  HintClickArea(pos, {end, pos.y + size * 1.2f}, button);
  return end + size * 1.3f;
}

std::optional<std::string> ReadAll(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in.is_open()) return std::nullopt;
  return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

// Through a temporary file, so a full disk or a power cut doesn't leave half a file.
bool Replace(const std::filesystem::path& path, const std::string& text) {
  std::error_code ec;
  std::filesystem::create_directories(path.parent_path(), ec);
  const std::filesystem::path temp = std::filesystem::path(path) += ".new";
  {
    std::ofstream out(temp, std::ios::binary | std::ios::trunc);
    out << text;
    out.close();
    if (!out) {
      std::filesystem::remove(temp, ec);
      return false;
    }
  }
  std::filesystem::rename(temp, path, ec);
  if (ec) {
    std::error_code ignored;
    std::filesystem::remove(temp, ignored);
  }
  return !ec;
}

// The games' own defaults (portal_rex/run_rules.cpp).
std::map<std::string, std::string> Defaults() {
  return {{"run_soul_gems", "false"}, {"run_nuzlocke", "false"}, {"run_level_random", "true"}, {"run_level_pick", "false"},
          {"run_shop", "false"},      {"run_redraw", "1"},       {"run_team_size", "0"}};
}

// The profile's mode: its file, else what a game with a run on says in its own settings file, else the defaults.
std::map<std::string, std::string> ReadMode(const std::filesystem::path& figures, const std::vector<Found>& found) {
  std::map<std::string, std::string> values = Defaults();
  if (const auto text = ReadAll(figures / "game_mode.txt")) {
    for (const auto& [name, value] : logic::ParseModeFile(*text)) values[name] = value;
    return values;
  }
  for (const Found& f : found) {
    const auto run = f.settings.find("run_soul_gems");
    if (run == f.settings.end() || run->second != "true") continue;
    for (auto& [name, value] : values) {
      if (const auto it = f.settings.find(name); it != f.settings.end()) value = it->second;
    }
    break;
  }
  return values;
}

RunKind KindOf(const std::map<std::string, std::string>& values) {
  if (values.at("run_nuzlocke") == "true") return RunKind::kNuzlocke;
  return values.at("run_soul_gems") == "true" ? RunKind::kSoulGems : RunKind::kNormal;
}

constexpr RunKind kKinds[] = {RunKind::kNormal, RunKind::kSoulGems, RunKind::kNuzlocke};

// How many of them the page shows, Nuzlocke being the last.
int KindsShown(RunKind now) { return kNuzlockeOffered || now == RunKind::kNuzlocke ? 3 : 2; }

const char* KindText(RunKind kind, bool german) {
  switch (kind) {
    case RunKind::kSoulGems:
      return german ? "Erst die Starter. Seelensteine und geschaffte Level bringen neue Skylanders."
                    : "Starters first. Soul Gems and finished levels bring new Skylanders.";
    case RunKind::kNuzlocke:
      return german ? "Am Anfang w\xC3\xA4hlst du eins von drei Elementen. Wer f\xC3\xA4llt, ist f\xC3\xBCr den ganzen Durchlauf weg."
                    : "You start with one of three elements. A Skylander that falls is gone for the whole run.";
    default:
      return german ? "Alle Figuren sind von Anfang an da." : "Every figure is there from the start.";
  }
}

// A mode's sign: a portal, a gem, a broken heart; without the built-in symbols drawn from lines.
void DrawKindSign(ImDrawList* dl, RunKind kind, ImVec2 c, float r, ImU32 col) {
  const int symbol = kind == RunKind::kSoulGems   ? kUiSymbolGem
                     : kind == RunKind::kNuzlocke ? kUiSymbolNuzlocke
                                                  : kUiSymbolPortal;
  // The normal game: the portal with the Skylander played last, as the start screen's Figures place.
  if (kind == RunKind::kNormal) {
    static std::filesystem::path last;
    static double looked = -100;
    if (ImGui::GetTime() > looked + 10.0) {
      looked = ImGui::GetTime();
      last = LastPlayedPicture();
    }
    const ImTextureID ring = LoadUiTexture(kUiStoneRing), face = last.empty() ? ImTextureID{} : LoadTexture(last);
    if (ring && face) {
      const float in = r * 1.06f, o = in * 1.2f;
      dl->AddCircleFilled(c, in, Rgba(24, 44, 88), 48);
      DrawSkylanderOnPortal(dl, face, c, in);
      dl->AddImage(ring, {c.x - o, c.y - o}, {c.x + o, c.y + o});
      return;
    }
  }
  if (const ImTextureID texture = LoadUiTexture(symbol)) {
    const float half = r * 1.4f;
    dl->AddImage(texture, {c.x - half, c.y - half}, {c.x + half, c.y + half});
    return;
  }
  const float line = r * 0.13f;
  if (kind == RunKind::kSoulGems) {
    const ImVec2 gem[] = {{c.x, c.y - r}, {c.x + r * 0.62f, c.y - r * 0.35f}, {c.x + r * 0.62f, c.y + r * 0.35f},
                          {c.x, c.y + r}, {c.x - r * 0.62f, c.y + r * 0.35f}, {c.x - r * 0.62f, c.y - r * 0.35f}};
    dl->AddConvexPolyFilled(gem, 6, Rgba(168, 74, 228));
    dl->AddTriangleFilled(gem[0], gem[5], {c.x, c.y}, Rgba(206, 128, 250));
    dl->AddTriangleFilled(gem[0], {c.x, c.y}, gem[1], Rgba(186, 98, 240));
    dl->AddPolyline(gem, 6, col, ImDrawFlags_Closed, line);
  } else if (kind == RunKind::kNuzlocke) {
    dl->AddCircle({c.x, c.y - r * 0.18f}, r * 0.74f, col, 40, line);
    dl->AddCircleFilled({c.x - r * 0.29f, c.y - r * 0.14f}, r * 0.17f, col);
    dl->AddCircleFilled({c.x + r * 0.29f, c.y - r * 0.14f}, r * 0.17f, col);
    for (int i = -1; i <= 1; ++i) {
      const float x = c.x + float(i) * r * 0.24f;
      dl->AddLine({x, c.y + r * 0.56f}, {x, c.y + r * 0.95f}, col, line);
    }
  } else {
    DrawPortalEmblem(dl, c, r * 0.9f, col, Rgba(26, 46, 96));
  }
}

}  // namespace

const char* RunKindName(RunKind kind, bool german) {
  switch (kind) {
    case RunKind::kSoulGems: return german ? "Seelenstein-Durchlauf" : "Soul Gem run";
    case RunKind::kNuzlocke: return "Nuzlocke";
    default: return german ? "Normales Spiel" : "Normal game";
  }
}

std::map<std::string, std::string> ProfileMode(const std::vector<Found>& found) { return ReadMode(FiguresDir(), found); }
std::optional<std::string> ReadModeText(const std::filesystem::path& path) { return ReadAll(path); }
bool ReplaceModeText(const std::filesystem::path& path, const std::string& text) { return Replace(path, text); }

std::optional<std::string> ReadRunText(const std::filesystem::path& path) {
  auto text = ReadAll(path);
  if (!text || logic::IsWholeRunText(*text)) return text;
  auto copy = ReadAll(std::filesystem::path(path) += ".bak");
  const bool use = copy && logic::IsWholeRunText(*copy);
  HubWarn(std::string("game mode: the run file is damaged, ") + (use ? "its copy is used" : "no whole copy of it"));
  return use ? copy : text;
}

bool ReplaceRunText(const std::filesystem::path& path, const std::string& text) {
  if (const auto before = ReadAll(path); before && logic::IsWholeRunText(*before)) {
    std::error_code ec;
    std::filesystem::copy_file(path, std::filesystem::path(path) += ".bak",
                               std::filesystem::copy_options::overwrite_existing, ec);
  }
  return Replace(path, text);
}

RunKind ActiveRunKind(const std::vector<Found>& found) { return KindOf(ReadMode(FiguresDir(), found)); }

void GameModesScreen::Init(ImFont* regular, ImFont* bold, bool german) {
  regular_ = regular;
  bold_ = bold;
  german_ = german;
}

void GameModesScreen::Open(const std::vector<Found>& found, bool game_running) {
  open_ = true;
  ask_new_ = false;
  error_.clear();
  option_ = -1;
  game_running_ = game_running;
  figures_ = FiguresDir();
  profile_ = IsMainProfile(ActiveProfile()) ? std::string() : ActiveProfile().name;
  values_ = ReadMode(figures_, found);
  kind_ = KindOf(values_);
  kind_row_ = int(kind_);
  ReadRun();
}

bool GameModesScreen::TakeChanged() {
  const bool changed = changed_;
  changed_ = false;
  return changed;
}

void GameModesScreen::Set(const std::string& name, const std::string& value) {
  const std::filesystem::path path = figures_ / "game_mode.txt";
  std::error_code ec;
  const auto before = ReadAll(path);
  std::string text = before.value_or(std::string());
  values_[name] = value;
  // Every setting, so all six games play by the same rules and not by their own settings files; what a newer version
  // wrote stays.
  for (const auto& [setting, now] : values_) text = logic::SetModeLine(text, setting, now);
  if ((!before && std::filesystem::exists(path, ec)) || !Replace(path, text)) {
    error_ = german_ ? "Der Spielmodus konnte nicht gespeichert werden." : "The game mode couldn't be saved.";
    HubWarn("game mode: could not write game_mode.txt");
    return;
  }
  error_.clear();
  changed_ = true;
  HubLog("game mode: " + name + " = " + value);
}

void GameModesScreen::ChooseKind(RunKind kind) {
  values_["run_soul_gems"] = kind == RunKind::kSoulGems ? "true" : "false";
  Set("run_nuzlocke", kind == RunKind::kNuzlocke ? "true" : "false");
  kind_ = kind;
  ReadRun();
}

// How the chosen mode's run stands, from its file (portal_rex/run_rules.cpp keeps it there).
void GameModesScreen::ReadRun() {
  standing_.clear();
  if (kind_ == RunKind::kNormal) return;
  const auto text = ReadRunText(figures_ / (kind_ == RunKind::kNuzlocke ? "nuzlocke_run.txt" : "soul_gem_run.txt"));
  const logic::RunState run = logic::ParseRunState(text.value_or(std::string()));
  const size_t open = logic::SplitList(run.open).size(), levels = logic::SplitList(run.done).size();
  const std::vector<std::string> fallen = logic::SplitList(run.fallen);
  if (open == 0 && levels == 0 && fallen.empty()) {
    standing_ = german_ ? "Noch kein Durchlauf begonnen." : "No run started yet.";
    return;
  }
  char line[256];
  if (kind_ == RunKind::kNuzlocke) {
    std::snprintf(line, sizeof(line),
                  german_ ? "Dein Durchlauf: %zu Skylanders dabei, %zu gefallen, %zu Level geschafft."
                          : "Your run: %zu Skylanders alive, %zu fallen, %zu levels done.",
                  open, fallen.size(), levels);
    standing_ = line;
    for (size_t i = 0; i < fallen.size(); ++i) {
      standing_ += (i ? ", " : german_ ? "\nGefallen: " : "\nFallen: ") + fallen[i];
      // Where and at which level, as the portal menu says it (a run from before that was kept has neither).
      const logic::Grave grave = logic::GraveOf(run, fallen[i]);
      const std::string level = grave.level ? "Level " + std::to_string(grave.level) : std::string();
      if (!grave.place.empty() || !level.empty()) {
        standing_ += " (" + grave.place + (grave.place.empty() || level.empty() ? "" : ", ") + level + ")";
      }
    }
  } else {
    std::snprintf(line, sizeof(line),
                  german_ ? "Dein Durchlauf: %zu Skylanders frei, %zu Level geschafft."
                          : "Your run: %zu Skylanders free, %zu levels done.",
                  open, levels);
    standing_ = line;
  }
}

void GameModesScreen::NewRun() {
  if (game_running_ || kind_ == RunKind::kNormal) return;
  const std::filesystem::path path = figures_ / (kind_ == RunKind::kNuzlocke ? "nuzlocke_run.txt" : "soul_gem_run.txt");
  if (!ReplaceRunText(path, logic::FormatRunState({}))) {
    error_ = german_ ? "Der Durchlauf konnte nicht neu begonnen werden." : "The run couldn't be started again.";
    return;
  }
  HubLog(std::string("game mode: a new ") + RunKindName(kind_, false));
  ReadRun();
}

std::vector<GameModesScreen::Row> GameModesScreen::Rows() const {
  std::vector<Row> rows;
  const auto on_off = [&](const char* name) {
    return std::string(values_.at(name) == "true" ? (german_ ? "An" : "On") : (german_ ? "Aus" : "Off"));
  };
  if (kind_ != RunKind::kNormal) {
    rows.push_back({"run_level_random", german_ ? "Nach einem Level: zuf\xC3\xA4lliger Skylander" : "After a level: a random Skylander",
                    on_off("run_level_random")});
    rows.push_back({"run_level_pick", german_ ? "Nach einem Level: einen aus drei w\xC3\xA4hlen" : "After a level: pick one of three",
                    on_off("run_level_pick")});
    rows.push_back({"run_shop", german_ ? "M\xC3\xBCnzen und ein Shop" : "Coins and a shop", on_off("run_shop")});
  }
  if (kind_ == RunKind::kNuzlocke) {
    const std::string times = values_.at("run_redraw");
    rows.push_back({"run_redraw", german_ ? "Die drei Elemente neu ziehen" : "Draw the three elements again",
                    times == "0" ? (german_ ? "Nie" : "Never") : times + "x"});
  }
  const std::string team = values_.at("run_team_size");
  rows.push_back({"run_team_size", german_ ? "Teamgr\xC3\xB6\xC3\x9F" "e pro Level" : "Team size per level",
                  team == "0" ? (german_ ? "Kein Limit" : "No limit") : team});
  return rows;
}

void GameModesScreen::ChangeRow(const Row& row, int step) {
  const std::string name = row.setting;
  const std::string now = values_.at(name);
  if (name == "run_redraw" || name == "run_team_size") {
    const int count = name == "run_redraw" ? 4 : 7;  // the games' ranges: 0..3 and 0..6
    Set(name, std::to_string(((std::atoi(now.c_str()) + step) % count + count) % count));
  } else {
    Set(name, now == "true" ? "false" : "true");
  }
}

void GameModesScreen::Draw(float width, float height) {
  ImGui::SetNextWindowPos({0, 0});
  ImGui::SetNextWindowSize({width, height});
  // "modes", as LauncherUi::Draw names the screen: its slide-in finds the window by that name.
  ImGui::Begin("modes", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground |
                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNav);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImGuiIO& io = ImGui::GetIO();
  const float u = UiScale(width, height);
  const bool moved = io.MouseDelta.x != 0 || io.MouseDelta.y != 0;
  const bool clicked = ImGui::IsMouseClicked(ImGuiMouseButton_Left);
  DrawBackdrop(dl, width, height, {});
  DrawPageTitle(dl, bold_, regular_, u, german_ ? "Spielmodus" : "Game modes");
  const float left = 48 * u;
  std::string whose = profile_.empty() ? (german_ ? "F\xC3\xBCr das Hauptprofil" : "For the main profile")
                                       : (german_ ? "F\xC3\xBCr das Profil " : "For the profile ") + profile_;
  whose += german_ ? ", in allen sechs Spielen. Ein anderes Profil beh\xC3\xA4lt seinen eigenen Modus."
                   : ", in all six games. Another profile keeps its own mode.";
  Text(dl, regular_, 19 * u, {left, 78 * u}, kDim, whose, width - 2 * left);

  const std::vector<Row> rows = Rows();
  option_ = std::min(option_, int(rows.size()) - 1);
  auto pressed = [](ImGuiKey k) { return ImGui::IsKeyPressed(k, true); };
  auto once = [](ImGuiKey k) { return ImGui::IsKeyPressed(k, false); };
  const bool up = pressed(ImGuiKey_UpArrow) || pressed(ImGuiKey_GamepadDpadUp) || pressed(ImGuiKey_GamepadLStickUp);
  const bool down = pressed(ImGuiKey_DownArrow) || pressed(ImGuiKey_GamepadDpadDown) || pressed(ImGuiKey_GamepadLStickDown);
  const bool go_left = pressed(ImGuiKey_LeftArrow) || pressed(ImGuiKey_GamepadDpadLeft) || pressed(ImGuiKey_GamepadLStickLeft);
  const bool go_right =
      pressed(ImGuiKey_RightArrow) || pressed(ImGuiKey_GamepadDpadRight) || pressed(ImGuiKey_GamepadLStickRight);
  const bool accept = once(ImGuiKey_Enter) || once(ImGuiKey_Space) || once(ImGuiKey_GamepadFaceDown);
  const bool back = once(ImGuiKey_Escape) || once(ImGuiKey_GamepadFaceRight);
  const bool can_restart = kind_ != RunKind::kNormal && !game_running_;
  const int kinds = KindsShown(kind_);
  kind_row_ = std::min(kind_row_, kinds - 1);
  if (ask_new_) {
    if (up || down || go_left || go_right) ask_yes_ = !ask_yes_;
    if (back) {
      ask_new_ = false;
    } else if (accept) {
      ask_new_ = false;
      if (ask_yes_) NewRun();
    }
  } else {
    if (back) open_ = false;
    if (can_restart && (once(ImGuiKey_GamepadFaceUp) || once(ImGuiKey_Y))) {
      ask_new_ = true;
      ask_yes_ = false;  // "No" first: a second press by mistake deletes nothing
    }
    if (option_ < 0) {
      if (up) kind_row_ = (kind_row_ + kinds - 1) % kinds;
      if (down) kind_row_ = (kind_row_ + 1) % kinds;
      if (accept) ChooseKind(kKinds[kind_row_]);
      else if (go_right && !rows.empty()) option_ = 0;
    } else {
      const int n = int(rows.size());
      if (up) option_ = (option_ + n - 1) % n;
      if (down) option_ = (option_ + 1) % n;
      if (accept) ChangeRow(rows[size_t(option_)], 1);
      else if (go_left) option_ = -1;
    }
  }

  // The modes on the left, the one that is on with a gold frame and "On".
  const float top = 122 * u, bottom = PageBottom(height, u);
  const float col_w = (width - 2 * left - 40 * u) * 0.5f, gap = 16 * u;
  const float mode_h = std::min(136 * u, (bottom - top - 2 * gap) / 3);
  for (int i = 0; i < kinds; ++i) {
    const ImVec2 a{left, top + float(i) * (mode_h + gap)}, b{a.x + col_w, a.y + mode_h};
    if (!ask_new_ && Over(a, b)) {
      if (moved) {
        kind_row_ = i;
        option_ = -1;
      }
      if (clicked) ChooseKind(kKinds[i]);
    }
    const bool on = kKinds[i] == kind_;
    const bool chosen = option_ < 0 && kind_row_ == i;
    dl->AddRectFilled(a, b, chosen ? Rgba(48, 80, 156) : Rgba(20, 34, 78), 18 * u);
    dl->AddRect(a, b, on ? kGold : Rgba(95, 146, 216, chosen ? 220 : 110), 18 * u, 0, (on ? 3 : 2) * u);
    DrawKindSign(dl, kKinds[i], {a.x + 62 * u, a.y + mode_h * 0.5f}, 34 * u, kWhite);
    const float x = a.x + 122 * u;
    Text(dl, bold_, 25 * u, {x, a.y + mode_h * 0.5f - 44 * u}, on ? kGold : kWhite, RunKindName(kKinds[i], german_));
    Text(dl, regular_, 18 * u, {x, a.y + mode_h * 0.5f - 8 * u}, kDim, KindText(kKinds[i], german_), b.x - x - 20 * u);
    if (on) {
      const std::string text = german_ ? "An" : "On";
      Text(dl, bold_, 19 * u, {b.x - 20 * u - TextWidth(bold_, 19 * u, text), a.y + 14 * u}, kGold, text);
    }
  }

  // Its rules on the right.
  const float rx = left + col_w + 40 * u, row_h = 54 * u;
  float y = top;
  for (int i = 0; i < int(rows.size()); ++i, y += row_h + 8 * u) {
    const ImVec2 a{rx, y}, b{rx + col_w, y + row_h};
    if (!ask_new_ && Over(a, b)) {
      if (moved) option_ = i;
      if (clicked) ChangeRow(rows[size_t(i)], 1);
    }
    DrawRow(dl, a, b, option_ == i);
    const float ty = a.y + (row_h - 21 * u) * 0.5f - 2 * u;
    const std::string& value = rows[size_t(i)].value;
    const float vw = TextWidth(bold_, 21 * u, value);
    // A long label gets smaller next to its value.
    float size = 21 * u;
    if (const float w = TextWidth(regular_, size, rows[size_t(i)].label), room = col_w - vw - 60 * u; w > room) size *= room / w;
    Text(dl, regular_, size, {a.x + 20 * u, ty + (21 * u - size) * 0.5f}, kWhite, rows[size_t(i)].label);
    Text(dl, bold_, 21 * u, {b.x - 20 * u - vw, ty}, kGold, value);
  }
  y += 12 * u;
  if (!standing_.empty()) {
    Text(dl, regular_, 19 * u, {rx + 20 * u, y}, kWhite, standing_, col_w - 40 * u);
    y += regular_->CalcTextSizeA(19 * u, FLT_MAX, col_w - 40 * u, standing_.c_str()).y + 10 * u;
  }
  if (kind_ != RunKind::kNormal && game_running_) {
    Text(dl, regular_, 17 * u, {rx + 20 * u, y}, kDim,
         german_ ? "Ein neuer Durchlauf geht hier, wenn kein Spiel l\xC3\xA4uft." : "A new run can be started here once no game is running.",
         col_w - 40 * u);
  }
  if (!error_.empty()) Text(dl, bold_, 19 * u, {left, bottom - 26 * u}, kRed, error_);

  const ImVec2 foot = hint_bar_.Begin(dl, width, height, u);
  float hx = foot.x;
  const float hy = foot.y, hs = hint_bar_.Size();
  hx = Hint(dl, bold_, hs, {hx, hy}, "A", Rgba(70, 160, 70),
            option_ < 0 ? (german_ ? "W\xC3\xA4hlen" : "Choose") : (german_ ? "\xC3\x84ndern" : "Change"));
  if (can_restart) {
    hx = Hint(dl, bold_, hs, {hx, hy}, "Y", Rgba(220, 180, 40), german_ ? "Neuer Durchlauf" : "Start a new run", "Y");
  }
  hx = Hint(dl, bold_, hs, {hx, hy}, "B", Rgba(200, 60, 60), german_ ? "Zur\xC3\xBC" "ck" : "Back");
  hint_bar_.End(hx);

  if (ask_new_) {
    const float pw = std::min(700 * u, width - 2 * left);
    const std::string info = german_ ? "Der jetzige Durchlauf wird gel\xC3\xB6scht, f\xC3\xBCr alle sechs Spiele. Das l\xC3\xA4sst sich nicht "
                                       "r\xC3\xBC" "ckg\xC3\xA4ngig machen. Spielst\xC3\xA4nde und Figuren bleiben."
                                     : "The run you have now is deleted, for all six games. This can't be undone. Saves and "
                                       "figures stay.";
    const float info_h = regular_->CalcTextSizeA(20 * u, FLT_MAX, pw - 56 * u, info.c_str()).y;
    const ImVec2 a{(width - pw) * 0.5f, height * 0.5f - 130 * u}, b{a.x + pw, a.y + 170 * u + info_h};
    DrawQuestionPanel(dl, width, height, a, b, u);
    Text(dl, bold_, 28 * u, {a.x + 28 * u, a.y + 22 * u}, kGold, german_ ? "Neuen Durchlauf starten?" : "Start a new run?");
    Text(dl, regular_, 20 * u, {a.x + 28 * u, a.y + 66 * u}, kWhite, info, pw - 56 * u);
    const float by = b.y - 74 * u, bw = (pw - 56 * u - 16 * u) * 0.5f;
    for (int i = 0; i < 2; ++i) {
      const bool yes = i == 1;
      const ImVec2 p{a.x + 28 * u + float(i) * (bw + 16 * u), by}, q{p.x + bw, by + 50 * u};
      if (Over(p, q)) {
        if (moved) ask_yes_ = yes;
        if (clicked) {
          ask_new_ = false;
          if (yes) NewRun();
        }
      }
      DrawChoiceButton(dl, bold_, p, q, 21 * u, yes ? (german_ ? "Ja, neu anfangen" : "Yes, start again") : (german_ ? "Nein" : "No"),
                       ask_yes_ == yes, yes);
    }
  }
  ImGui::End();
}

}  // namespace coreoflight
