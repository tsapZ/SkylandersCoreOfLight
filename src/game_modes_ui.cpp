#include "game_modes_ui.h"

#include <algorithm>
#include <cfloat>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <optional>
#include <random>
#include <system_error>

#include "game_font.h"
#include "game_settings.h"
#include "hints.h"
#include "hub_log.h"
#include "imgui.h"
#include "launcher_texts.h"
#include "launcher_style.h"
#include "nxe_art.h"
#include "portal/run_logic.h"
#include "portal/run_way_text.h"
#include "profiles.h"
#include "settings_file.h"
#include "textures.h"

namespace coreoflight {
namespace {

namespace logic = skylanders::portal::run;
namespace way = skylanders::run_way_text;

ImU32 Rgba(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }

const ImU32 kGold = Rgba(255, 204, 64);
const ImU32 kWhite = Rgba(255, 255, 255);
const ImU32 kDim = Rgba(180, 190, 215);
const ImU32 kRed = Rgba(240, 110, 110);

float TextWidth(ImFont* font, float size, const std::string& text) {
  return FontFor(font, text)->CalcTextSizeA(size, FLT_MAX, 0.0f, text.c_str()).x;
}

void Text(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, ImU32 col, const std::string& text, float wrap = 0.0f) {
  dl->AddText(FontFor(font, text), size, pos, col, text.c_str(), nullptr, wrap);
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

// The games' own defaults (portal_rex/run_rules.cpp).
std::map<std::string, std::string> Defaults() {
  return {{"run_soul_gems", "false"}, {"run_nuzlocke", "false"}, {"run_level_random", "true"}, {"run_level_pick", "false"},
          {"run_shop", "false"},      {"run_redraw", "1"},       {"run_team_size", "0"},      {"run_no_healing", "false"},
          {"run_nuzlocke_gems", "false"}, {"run_fall_here", "false"}, {"run_second_chance", "false"},
          {"run_versions_apart", "false"}, {"run_gem_random", "false"}, {"run_items_locked", "false"},
          {"run_seller", "false"},    {"run_shop_missed", "true"}, {"run_gem_finish", "false"},
          {"run_shop_every", "1"},    {"run_star_shards", "true"}, {"run_stars_more", "false"},
          {"run_packs", "0"}};
}

logic::ModeValues ToMode(const std::map<std::string, std::string>& values) { return {values.begin(), values.end()}; }

RunKind KindOf(const std::map<std::string, std::string>& values) { return logic::ModeOf(ToMode(values)); }

bool IsRun(RunKind kind) { return kind == RunKind::kSoulGems || kind == RunKind::kNuzlocke; }

// The profile's mode: its file, else what a game with another mode than normal says in its own settings file, else the
// defaults.
std::map<std::string, std::string> ReadMode(const std::filesystem::path& figures, const std::vector<Found>& found) {
  std::map<std::string, std::string> values = Defaults();
  if (const auto text = ReadAll(figures / "game_mode.txt")) {
    for (const auto& [name, value] : logic::ParseModeFile(*text)) values[name] = value;
    return values;
  }
  for (const Found& f : found) {
    if (logic::ModeOf({f.settings.begin(), f.settings.end()}) == RunKind::kNormal) continue;
    for (auto& [name, value] : values) {
      if (const auto it = f.settings.find(name); it != f.settings.end()) value = it->second;
    }
    break;
  }
  return values;
}

constexpr RunKind kKinds[] = {RunKind::kNormal, RunKind::kChallenge, RunKind::kSoulGems, RunKind::kNuzlocke};

int KindRow(RunKind kind) { return int(std::find(std::begin(kKinds), std::end(kKinds), kind) - std::begin(kKinds)); }

// How many of them the page shows, Nuzlocke being the last.
int KindsShown(RunKind now) { return kNuzlockeOffered || now == RunKind::kNuzlocke ? 4 : 3; }

// What a mode is; a Challenge by the rules it has, or would have.
const char* KindText(RunKind kind, const std::map<std::string, std::string>& values, bool german) {
  return way::ModeText(kind, logic::ChangeMode(ToMode(values), kind)).In(german);
}

// A mode's sign: a portal, a flag, a gem, a broken heart; without the built-in symbols drawn from lines.
void DrawKindSign(ImDrawList* dl, RunKind kind, ImVec2 c, float r, ImU32 col) {
  const int symbol = kind == RunKind::kSoulGems    ? kUiSymbolGem
                     : kind == RunKind::kNuzlocke  ? kUiSymbolNuzlocke
                     : kind == RunKind::kChallenge ? kUiSymbolChallenge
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
  if (kind == RunKind::kChallenge) {
    dl->AddLine({c.x - r * 0.42f, c.y - r * 0.8f}, {c.x - r * 0.42f, c.y + r * 0.85f}, col, line * 1.4f);
    dl->AddTriangleFilled({c.x - r * 0.42f, c.y - r * 0.8f}, {c.x + r * 0.62f, c.y - r * 0.35f}, {c.x - r * 0.42f, c.y + r * 0.1f}, col);
  } else if (kind == RunKind::kSoulGems) {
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

const char* RunKindName(RunKind kind, bool german) { return way::ModeName(kind).In(german); }

std::map<std::string, std::string> ProfileMode(const std::vector<Found>& found) { return ReadMode(FiguresDir(), found); }
std::optional<std::string> ReadModeText(const std::filesystem::path& path) { return ReadAll(path); }
bool ReplaceModeText(const std::filesystem::path& path, const std::string& text) { return ReplaceFileText(path, text); }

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
  return ReplaceFileText(path, text);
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
  code_panel_ = CodePanel::kNone;
  error_.clear();
  option_ = -1;
  group_.reset();
  setup_ = false;
  game_running_ = game_running;
  figures_ = FiguresDir();
  profile_ = IsMainProfile(ActiveProfile()) ? std::string() : ActiveProfile().name;
  values_ = ReadMode(figures_, found);
  kind_ = KindOf(values_);
  kind_row_ = KindRow(kind_);
  ReadRun();
  no_healing_row_ = kNoHealingOffered || values_.at("run_no_healing") == "true";
}

bool GameModesScreen::TakeChanged() {
  const bool changed = changed_;
  changed_ = false;
  return changed;
}

void GameModesScreen::Set(const std::string& name, const std::string& value) {
  values_[name] = value;
  if (!setup_) Store(name + " = " + value);
}

bool GameModesScreen::Store(const std::string& what) {
  const std::filesystem::path path = figures_ / "game_mode.txt";
  std::error_code ec;
  const auto before = ReadAll(path);
  std::string text = before.value_or(std::string());
  // Every setting, so all six games play by the same rules and not by their own settings files; what a newer version
  // wrote stays.
  for (const auto& [setting, now] : values_) text = logic::SetModeLine(text, setting, now);
  // Whoever has a Challenge from here chose it: the games don't tell him that a limit from before made it one
  // (portal/run_logic.h kChallengeTold).
  if (KindOf(values_) == RunKind::kChallenge) text = logic::SetModeLine(text, "challenge_told", "true");
  if ((!before && std::filesystem::exists(path, ec)) || !ReplaceFileText(path, text)) {
    error_ = german_ ? "Der Spielmodus konnte nicht gespeichert werden." : T("The game mode couldn't be saved.");
    HubWarn("game mode: could not write game_mode.txt");
    return false;
  }
  error_.clear();
  changed_ = true;
  HubLog("game mode: " + what);
  return true;
}

void GameModesScreen::ChooseKind(RunKind kind) {
  CancelSetup();
  // The same rule as in the games' portal menu: normal has no rules of its own, a new Challenge starts with a limit.
  for (const auto& [name, value] : logic::ChangeMode(ToMode(values_), kind)) values_[name] = value;
  kind_ = KindOf(values_);
  group_.reset();
  ReadRun();  // first: a run that waited brings its own rules back
  Store(std::string("mode ") + way::ModeName(kind_).english);
  no_healing_row_ = kNoHealingOffered || values_.at("run_no_healing") == "true";
}

// How the chosen mode's run stands, from its file (portal_rex/run_rules.cpp keeps it there).
void GameModesScreen::ReadRun() {
  standing_.clear();
  run_ = {};
  luck_ = 0;
  if (!IsRun(kind_)) return;
  if (setup_) {  // the new run has only its rules yet
    luck_ = setup_luck_;
    if (const way::Line* hint = way::ModeHint(State())) standing_ = hint->In(german_);
    return;
  }
  const std::filesystem::path path = figures_ / (kind_ == RunKind::kNuzlocke ? "nuzlocke_run.txt" : "soul_gem_run.txt");
  const auto text = ReadRunText(path);
  logic::RunState run = logic::ParseRunState(text.value_or(std::string()));
  run.nuzlocke = kind_ == RunKind::kNuzlocke;
  luck_ = run.luck;
  // A run from before the rules were in its file: the ones it goes by now, before another mode takes a limit away. While a game
  // runs the file is its own.
  if (!game_running_ && logic::KeepRules(run, ToMode(values_)) && !ReplaceRunText(path, logic::FormatRunState(run))) {
    HubWarn("game mode: could not note the run's rules");
  }
  for (const auto& [name, value] : logic::WithRules(ToMode(values_), run)) values_[name] = value;
  run_ = way::NumbersOf(run, {}, ToMode(values_));
  const way::PageState state = State();
  const std::string numbers = way::NumbersText(state, german_);
  if (numbers.empty()) {
    standing_ = german_ ? "Noch kein Durchlauf begonnen." : T("No run started yet.");
  } else {
    standing_ = (german_ ? "Dein Durchlauf: " : T("Your run: ")) + numbers;
    if (run.nuzlocke) standing_ += ", " + way::LevelsText(run_.levels, german_);
  }
  if (const way::Line* hint = way::ModeHint(state)) standing_ += std::string("\n") + hint->In(german_);
  if (!run.nuzlocke) return;
  const std::vector<std::string> fallen = logic::SplitList(run.fallen);
  for (size_t i = 0; i < fallen.size(); ++i) {
    standing_ += (i ? ", " : german_ ? "\nGefallen: " : T("\nFallen: ")) + fallen[i];
    // Where and at which level, as the portal menu says it (a run from before that was kept has neither).
    const logic::Grave grave = logic::GraveOf(run, fallen[i]);
    const std::string level = grave.level ? (german_ ? "Stufe " : T("Level ")) + std::to_string(grave.level) : std::string();
    if (!grave.place.empty() || !level.empty()) {
      standing_ += " (" + grave.place + (grave.place.empty() || level.empty() ? "" : ", ") + level + ")";
    }
  }
}

void GameModesScreen::Setup(uint32_t luck) {
  if (!setup_) values_before_ = values_;
  setup_ = true;
  setup_luck_ = luck;
  group_.reset();
  option_ = 0;
  ReadRun();
}

void GameModesScreen::CancelSetup() {
  if (!setup_) return;
  setup_ = false;
  values_ = values_before_;
  kind_ = KindOf(values_);
  group_.reset();
  ReadRun();
  no_healing_row_ = kNoHealingOffered || values_.at("run_no_healing") == "true";
}

void GameModesScreen::StartRun() {
  // The rules first; until the run is new its file says the old ones, and those count.
  if (!setup_ || !Store(std::string("the rules of a new ") + way::ModeName(kind_).english)) return;
  setup_ = false;
  option_ = -1;
  group_.reset();
  NewRun(setup_luck_);
}

void GameModesScreen::NewRun(uint32_t luck) {
  if (game_running_ || !IsRun(kind_)) return;
  const std::filesystem::path path = figures_ / (kind_ == RunKind::kNuzlocke ? "nuzlocke_run.txt" : "soul_gem_run.txt");
  logic::RunState fresh;
  // Drawn here, so a code shared before the first level has it already.
  std::random_device device;
  while (luck == 0) luck = device();
  fresh.luck = luck;
  if (!ReplaceRunText(path, logic::FormatRunState(fresh))) {
    error_ = german_ ? "Der Durchlauf konnte nicht neu begonnen werden." : T("The run couldn't be started again.");
    ReadRun();
    return;
  }
  HubLog(std::string("game mode: a new ") + way::ModeName(kind_).english);
  ReadRun();
}

void GameModesScreen::OpenCode() {
  code_panel_ = CodePanel::kShow;
  code_ = kind_ == RunKind::kNormal ? std::string() : logic::MakeRunCode(ToMode(values_), luck_);
  code_button_ = code_.empty() ? 1 : 0;
  code_note_.clear();
}

void GameModesScreen::PasteCode() {
  const char* clipboard = ImGui::GetClipboardText();
  const std::optional<logic::RunCode> code = logic::ReadRunCode(clipboard ? clipboard : "");
  if (!code) {
    code_note_ = way::kCodeNone.In(german_);
    return;
  }
  if (code->unknown) {
    code_note_ = way::kCodeNewer.In(german_);
    return;
  }
  pasted_ = *code;
  pasted_rules_ = way::RulesText(pasted_.values, german_);
  if (pasted_.seed) pasted_rules_ += std::string("\n") + way::kCodeSameLuck.In(german_);
  code_panel_ = CodePanel::kAsk;
  code_button_ = 0;  // "No" first, as with a new run
  code_note_.clear();
}

void GameModesScreen::PlayCode() {
  code_panel_ = CodePanel::kNone;
  const RunKind kind = logic::ModeOf(pasted_.values);
  if (game_running_ && IsRun(kind)) return;  // the run's file is the game's now; the panel says so
  if (IsRun(kind)) {
    if (!setup_) values_before_ = values_;
    setup_ = true;
  } else {
    CancelSetup();
  }
  for (const auto& [name, value] : pasted_.values) values_[name] = value;
  kind_ = kind;
  kind_row_ = KindRow(kind_);
  option_ = -1;
  group_.reset();
  no_healing_row_ = kNoHealingOffered || values_.at("run_no_healing") == "true";
  if (setup_) {
    Setup(pasted_.seed);  // the code fills in the rules; Start begins the run
    return;
  }
  Store("from a code");
  ReadRun();
}

way::PageState GameModesScreen::State() const {
  return {.values = ToMode(values_), .run = run_, .game = {},
          .stage = setup_ ? way::Stage::kSetup : run_.goes ? way::Stage::kFixed : way::Stage::kOpen};
}

std::vector<GameModesScreen::Row> GameModesScreen::Rows() const {
  const way::PageState state = State();
  const way::Offers offers{.gem_random = kRandomGemsOffered || values_.at("run_gem_random") == "true",
                           .seller = kSellerOffered || values_.at("run_seller") == "true",
                           .no_healing = no_healing_row_,
                           .stars = kStarsOffered};
  std::vector<Row> rows;
  // There is room for the groups also while the run goes: the games' short page has them behind one row.
  const way::Stage stage = setup_ ? way::Stage::kSetup : way::Stage::kOpen;
  for (const way::PageRow id : group_ ? way::GroupRows(*group_, state.values, offers) : way::FirstPage(state.values, offers, stage)) {
    // The modes are on the left, the code and a new run have buttons, and the shop is in the games.
    if (way::KindOf(id) == way::RowKind::kMode || (way::KindOf(id) == way::RowKind::kOpen && id != way::PageRow::kStartRun)) continue;
    rows.push_back({id, way::RowLabel(id, state.values, german_), way::RowValue(id, state.values, german_),
                    way::RowInfo(id, state, german_), way::RowIdle(id, state), way::RowFixed(id, state)});
  }
  return rows;
}

void GameModesScreen::ChooseRow(const Row& row) {
  if (row.id == way::PageRow::kStartRun) {
    StartRun();
    return;
  }
  if (way::KindOf(row.id) != way::RowKind::kGroup) {
    ChangeRow(row, 1);
    return;
  }
  group_ = row.id;
  option_ = 0;
}

bool GameModesScreen::LeaveGroup() {
  if (!group_) return false;
  const way::PageRow from = *group_;
  group_.reset();
  const std::vector<Row> rows = Rows();
  const auto it = std::find_if(rows.begin(), rows.end(), [&](const Row& row) { return row.id == from; });
  option_ = it == rows.end() ? 0 : int(it - rows.begin());
  return true;
}

void GameModesScreen::ChangeRow(const Row& row, int step) {
  if (row.fixed) return;  // the line below the rows says why
  const std::string name(way::SettingOf(row.id));
  const std::string now = values_.at(name);
  if (name == "run_redraw") {
    Set(name, std::to_string(((std::atoi(now.c_str()) + step) % 4 + 4) % 4));  // the games' range: 0..3
  } else if (name == "run_shop_every") {
    Set(name, std::to_string(logic::NextShopEvery(std::atoi(now.c_str()), step)));
  } else if (name == "run_packs") {
    Set(name, std::to_string(logic::NextPackWay(std::atoi(now.c_str()), step, values_.at("run_shop") == "true")));
  } else if (name == "run_team_size") {
    Set(name, std::to_string(logic::NextTeamSize(ToMode(values_), step)));
  } else if (name == "run_no_healing") {
    // Off in a Challenge without a limit: it gets one.
    for (const auto& [setting, value] : logic::SetNoHealing(ToMode(values_), now != "true")) values_[setting] = value;
    Set(name, std::string(values_.at(name)));
  } else {
    Set(name, now == "true" ? "false" : "true");
  }
  ReadRun();  // whether it is over, or nobody new joins, depends on the switches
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
  DrawPageTitle(dl, bold_, regular_, u, german_ ? "Spielmodus" : T("Game mode"));
  const float left = 48 * u;
  std::string whose = profile_.empty() ? (german_ ? "F\xC3\xBCr das Hauptprofil" : T("For the main profile"))
                                       : (german_ ? "F\xC3\xBCr das Profil " : T("For the profile ")) + profile_;
  whose += german_ ? ", in allen sechs Spielen. Ein anderes Profil beh\xC3\xA4lt seinen eigenen Modus."
                   : T(", in all six games. Another profile keeps its own mode.");
  Text(dl, regular_, 19 * u, {left, 78 * u}, kDim, whose, width - 2 * left);

  std::vector<Row> rows = Rows();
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
  const bool can_restart = IsRun(kind_) && !game_running_ && !setup_;
  const int kinds = KindsShown(kind_);
  kind_row_ = std::min(kind_row_, kinds - 1);
  const bool panel_open = ask_new_ || code_panel_ != CodePanel::kNone;  // the page behind it takes nothing
  const bool code_step = up || down || go_left || go_right;
  if (code_panel_ != CodePanel::kNone) {
    // DrawCode below, with the mouse.
  } else if (ask_new_) {
    if (up || down || go_left || go_right) ask_yes_ = !ask_yes_;
    if (back) {
      ask_new_ = false;
    } else if (accept) {
      ask_new_ = false;
      if (ask_yes_) Setup(0);
    }
  } else {
    if (back) {
      if (!LeaveGroup()) {
        open_ = setup_;  // out of a new run's rules first: the run there is goes on
        CancelSetup();
        kind_row_ = KindRow(kind_);
        option_ = -1;
      }
    } else if (can_restart && (once(ImGuiKey_GamepadFaceUp) || once(ImGuiKey_Y))) {
      ask_new_ = true;
      ask_yes_ = false;  // "No" first: a second press by mistake deletes nothing
    } else if (once(ImGuiKey_GamepadFaceLeft) || once(ImGuiKey_X)) {
      OpenCode();
    }
    if (back) {
      // The rows of the page left are gone: nothing more of this frame's keys.
    } else if (option_ < 0) {
      if (up) kind_row_ = (kind_row_ + kinds - 1) % kinds;
      if (down) kind_row_ = (kind_row_ + 1) % kinds;
      if (accept) ChooseKind(kKinds[kind_row_]);
      else if (go_right && !rows.empty()) option_ = 0;
    } else {
      const int n = int(rows.size());
      if (up) option_ = (option_ + n - 1) % n;
      if (down) option_ = (option_ + 1) % n;
      const Row& row = rows[size_t(option_)];
      if (accept || (go_right && way::KindOf(row.id) == way::RowKind::kGroup)) ChooseRow(row);
      else if (go_left && !LeaveGroup()) option_ = -1;
    }
  }
  // A key may have opened or left a group or changed the mode: `option_` counts in the rows there are now.
  rows = Rows();
  option_ = std::min(option_, int(rows.size()) - 1);

  // The modes on the left, the one that is on with a gold frame and "On".
  const float top = 122 * u, bottom = PageBottom(height, u);
  const float col_w = (width - 2 * left - 40 * u) * 0.5f, gap = 12 * u;
  const float mode_h = std::min(136 * u, (bottom - top - float(kinds - 1) * gap) / float(kinds));
  // The name with its text below, in the middle of the card; the text of all of them a little smaller when the longest
  // doesn't fit.
  const float text_x = 122 * u, text_w = col_w - text_x - 20 * u, name_h = 36 * u;
  const auto text_h = [&](int i, float size) {
    const char* text = KindText(kKinds[i], values_, german_);
    return FontFor(regular_, text)->CalcTextSizeA(size, FLT_MAX, text_w, text).y;
  };
  float text_size = 18 * u;
  for (int i = 0; i < kinds; ++i) {
    while (text_size > 13 * u && name_h + text_h(i, text_size) > mode_h - 12 * u) text_size -= 0.5f * u;
  }
  for (int i = 0; i < kinds; ++i) {
    const ImVec2 a{left, top + float(i) * (mode_h + gap)}, b{a.x + col_w, a.y + mode_h};
    if (!panel_open && Over(a, b)) {
      if (moved) {
        kind_row_ = i;
        option_ = -1;
        group_.reset();
      }
      if (clicked) ChooseKind(kKinds[i]);
    }
    const bool on = kKinds[i] == kind_;
    const bool chosen = option_ < 0 && kind_row_ == i;
    dl->AddRectFilled(a, b, chosen ? Rgba(48, 80, 156) : Rgba(20, 34, 78), 18 * u);
    dl->AddRect(a, b, on ? kGold : Rgba(95, 146, 216, chosen ? 220 : 110), 18 * u, 0, (on ? 3 : 2) * u);
    DrawKindSign(dl, kKinds[i], {a.x + 62 * u, a.y + mode_h * 0.5f}, std::min(34 * u, mode_h * 0.33f), kWhite);
    const float x = a.x + text_x, y = a.y + (mode_h - name_h - text_h(i, text_size)) * 0.5f;
    Text(dl, bold_, 25 * u, {x, y}, on ? kGold : kWhite, RunKindName(kKinds[i], german_));
    Text(dl, regular_, text_size, {x, y + name_h}, kDim, KindText(kKinds[i], values_, german_), text_w);
    if (on) {
      const std::string text = german_ ? "An" : T("On", "Aktiv");  // a mode, no switch: "Yes" in some languages otherwise
      Text(dl, bold_, 19 * u, {b.x - 20 * u - TextWidth(bold_, 19 * u, text), a.y + 14 * u}, kGold, text);
    }
  }

  // Its rules on the right.
  const float rx = left + col_w + 40 * u;
  // Lower rows when there are many: the texts below them need their place.
  const float row_gap = (rows.size() > 9 ? 5 : 8) * u;
  const float row_h = std::clamp((bottom - top - 150 * u) / float(std::max<size_t>(rows.size(), 1)) - row_gap, 26 * u, 54 * u);
  float y = top;
  if (group_ || setup_) {  // which group this is, or whose rules
    Text(dl, bold_, 23 * u, {rx + 20 * u, y}, kGold,
         group_ ? way::RowLabel(*group_, ToMode(values_), german_)
                : std::string(way::kNewRun.In(german_)) + texts::Colon() + RunKindName(kind_, german_));
    y += 40 * u;
  }
  for (int i = 0; i < int(rows.size()); ++i, y += row_h + row_gap) {
    const ImVec2 a{rx, y}, b{rx + col_w, y + row_h};
    if (!panel_open && Over(a, b)) {
      if (moved) option_ = i;
      if (clicked) ChooseRow(rows[size_t(i)]);
    }
    DrawRow(dl, a, b, option_ == i);
    const float ty = a.y + (row_h - 21 * u) * 0.5f - 2 * u;
    // A group opens: an arrow behind what it says in short.
    const bool group = way::KindOf(rows[size_t(i)].id) == way::RowKind::kGroup;
    const std::string& value = rows[size_t(i)].value;
    const float arrow = group ? 22 * u : 0, value_size = group ? 18 * u : 21 * u, vw = TextWidth(bold_, value_size, value) + arrow;
    if (group) {
      const float q = 7 * u, ax = b.x - 20 * u, cy = (a.y + b.y) * 0.5f;
      dl->AddTriangleFilled({ax - q, cy - q}, {ax + q * 0.3f, cy}, {ax - q, cy + q}, option_ == i ? kGold : kDim);
    }
    // A long label gets smaller next to its value.
    float size = 21 * u;
    if (const float w = TextWidth(RowFont(regular_, rows[size_t(i)].label), size, rows[size_t(i)].label), room = col_w - vw - 60 * u; w > room) size *= room / w;
    Text(dl, RowFont(regular_, rows[size_t(i)].label), size, {a.x + 20 * u, ty + (21 * u - size) * 0.5f}, rows[size_t(i)].idle ? kDim : kWhite, rows[size_t(i)].label);
    Text(dl, bold_, value_size, {b.x - 20 * u - vw, ty + (21 * u - value_size) * 0.5f}, rows[size_t(i)].fixed ? kWhite : kGold, value);
  }
  y += 12 * u;
  // What the chosen row does; with room for the longest of them, so the run's text below stays put from row to row.
  if (option_ >= 0) {
    float room = 0;
    for (const Row& row : rows) {
      room = std::max(room, FontFor(regular_, row.help)->CalcTextSizeA(18 * u, FLT_MAX, col_w - 40 * u, row.help.c_str()).y);
    }
    Text(dl, regular_, 18 * u, {rx + 20 * u, y}, kDim, rows[size_t(option_)].help, col_w - 40 * u);
    y += room + 10 * u;
  }
  if (const way::Stage stage = State().stage; stage != way::Stage::kOpen) {
    const std::string text = (stage == way::Stage::kSetup ? way::kCountsOnStart : way::kFixed).In(german_);
    Text(dl, regular_, 18 * u, {rx + 20 * u, y}, kGold, text, col_w - 40 * u);
    y += FontFor(regular_, text)->CalcTextSizeA(18 * u, FLT_MAX, col_w - 40 * u, text.c_str()).y + 10 * u;
  }
  if (!standing_.empty()) {
    Text(dl, regular_, 19 * u, {rx + 20 * u, y}, kWhite, standing_, col_w - 40 * u);
    y += regular_->CalcTextSizeA(19 * u, FLT_MAX, col_w - 40 * u, standing_.c_str()).y + 10 * u;
  }
  // The run's purse, once its shop is on.
  if (IsRun(kind_) && run_.begun && values_.at("run_shop") == "true") {
    const float s = 28 * u;
    float x = rx + 20 * u;
    if (const ImTextureID shards = LoadUiTexture(kUiLightShards)) {
      dl->AddImage(shards, {x, y}, {x + s, y + s});
      x += s + 8 * u;
    }
    Text(dl, bold_, 19 * u, {x, y + 3 * u}, kWhite, way::ShardsWord(run_.shards, german_));
    y += s + 10 * u;
  }
  if (game_running_) {
    std::string text = way::kCountsInGame.In(german_);
    if (IsRun(kind_)) {
      text += german_ ? "\nEin neuer Durchlauf geht hier, wenn kein Spiel l\xC3\xA4uft." : T("\nA new run can be started here once no game is running.");
    }
    Text(dl, regular_, 17 * u, {rx + 20 * u, y}, kDim, text, col_w - 40 * u);
  }
  if (!error_.empty()) Text(dl, bold_, 19 * u, {left, bottom - 26 * u}, kRed, error_);

  const ImVec2 foot = hint_bar_.Begin(dl, width, height, u);
  float hx = foot.x;
  const float hy = foot.y, hs = hint_bar_.Size();
  const Row* chosen_row = option_ >= 0 && option_ < int(rows.size()) ? &rows[size_t(option_)] : nullptr;
  if (!chosen_row || !chosen_row->fixed) {
    hx = Hint(dl, bold_, hs, {hx, hy}, "A", Rgba(70, 160, 70),
              !chosen_row || chosen_row->id == way::PageRow::kStartRun ? (german_ ? "W\xC3\xA4hlen" : T("Choose"))
              : way::KindOf(chosen_row->id) == way::RowKind::kGroup    ? (german_ ? "\xC3\x96" "ffnen" : T("Open", "\xC3\x96" "ffnen"))
                                                                       : way::kChange.In(german_));
  }
  if (can_restart) {
    hx = Hint(dl, bold_, hs, {hx, hy}, "Y", Rgba(220, 180, 40), way::kNewRun.In(german_), "Y");
  }
  hx = Hint(dl, bold_, hs, {hx, hy}, "X", Rgba(60, 110, 210), german_ ? "Code teilen" : T("Share a code"), "X");
  hx = Hint(dl, bold_, hs, {hx, hy}, "B", Rgba(200, 60, 60), german_ ? "Zur\xC3\xBC" "ck" : T("Back"));
  hint_bar_.End(hx);

  // Only from the frame after it opened: the press that opened it is not one on its buttons.
  if (panel_open && code_panel_ != CodePanel::kNone) DrawCode(dl, width, height, u, code_step ? 1 : 0, accept, back);

  if (ask_new_) {
    const float pw = std::min(700 * u, width - 2 * left);
    const std::string info = way::NewRunText(State(), german_);
    const float info_h = regular_->CalcTextSizeA(20 * u, FLT_MAX, pw - 56 * u, info.c_str()).y;
    const ImVec2 a{(width - pw) * 0.5f, height * 0.5f - 130 * u}, b{a.x + pw, a.y + 170 * u + info_h};
    DrawQuestionPanel(dl, width, height, a, b, u);
    Text(dl, bold_, 28 * u, {a.x + 28 * u, a.y + 22 * u}, kGold, german_ ? "Neuen Durchlauf starten?" : T("Start a new run?"));
    Text(dl, regular_, 20 * u, {a.x + 28 * u, a.y + 66 * u}, kWhite, info, pw - 56 * u);
    const float by = b.y - 74 * u, bw = (pw - 56 * u - 16 * u) * 0.5f;
    for (int i = 0; i < 2; ++i) {
      const bool yes = i == 1;
      const ImVec2 p{a.x + 28 * u + float(i) * (bw + 16 * u), by}, q{p.x + bw, by + 50 * u};
      if (Over(p, q)) {
        if (moved) ask_yes_ = yes;
        if (clicked) {
          ask_new_ = false;
          if (yes) Setup(0);
        }
      }
      DrawChoiceButton(dl, bold_, p, q, 21 * u, yes ? (german_ ? "Ja, neu anfangen" : T("Yes, start again")) : (german_ ? "Nein" : T("No")),
                       ask_yes_ == yes, yes);
    }
  }
  ImGui::End();
}

// The code to copy and the button for one from the clipboard, or the pasted one's rules with the question.
void GameModesScreen::DrawCode(ImDrawList* dl, float width, float height, float u, int step, bool accept, bool back) {
  const ImGuiIO& io = ImGui::GetIO();
  const bool moved = io.MouseDelta.x != 0 || io.MouseDelta.y != 0;
  const bool clicked = ImGui::IsMouseClicked(ImGuiMouseButton_Left);
  const bool ask = code_panel_ == CodePanel::kAsk;
  const RunKind kind = ask ? logic::ModeOf(pasted_.values) : kind_;
  const bool wait = ask && IsRun(kind) && game_running_;  // a new run needs the games closed
  const bool only_paste = !ask && code_.empty();

  std::string title, info;
  if (ask) {
    title = RunKindName(kind, german_);
    info = pasted_rules_;
    if (!info.empty()) info += "\n\n";
    if (wait) {
      info += way::kCodeWait.In(german_);
    } else {
      const std::filesystem::path path = figures_ / (kind == RunKind::kNuzlocke ? "nuzlocke_run.txt" : "soul_gem_run.txt");
      const bool begun = IsRun(kind) && logic::RunBegun(logic::ParseRunState(ReadRunText(path).value_or(std::string())));
      info += way::CodeQuestion(kind, begun).In(german_);
    }
  } else {
    title = way::kCodeTitle.In(german_);
    info = (only_paste ? way::kCodeNormal : way::kCodeInfo).In(german_);
    if (!only_paste && luck_) info += std::string(" ") + way::kCodeHasLuck.In(german_);
  }

  const float pw = std::min(760 * u, width - 96 * u), in = 28 * u, text_w = pw - 2 * in;
  // Many rules in a low window: smaller text rather than a panel that leaves it.
  float size = 20 * u;
  const auto info_h = [&] { return FontFor(regular_, info.c_str())->CalcTextSizeA(size, FLT_MAX, text_w, info.c_str()).y; };
  const float code_h = ask || only_paste ? 0 : 66 * u, note_h = code_note_.empty() ? 0 : 58 * u, frame_h = 160 * u + code_h + note_h;
  while (size > 13 * u && frame_h + info_h() > height - 40 * u) size -= 0.5f * u;
  const float ph = frame_h + info_h();
  const ImVec2 a{(width - pw) * 0.5f, (height - ph) * 0.5f}, b{a.x + pw, a.y + ph};
  DrawQuestionPanel(dl, width, height, a, b, u);
  Text(dl, bold_, 28 * u, {a.x + in, a.y + 22 * u}, kGold, title);
  float y = a.y + 66 * u;
  Text(dl, regular_, size, {a.x + in, y}, kWhite, info, text_w);
  y += info_h() + 14 * u;
  if (code_h > 0) {
    float cs = 27 * u;
    if (const float w = TextWidth(bold_, cs, code_); w > text_w) cs *= text_w / w;
    Text(dl, bold_, cs, {a.x + in + (text_w - TextWidth(bold_, cs, code_)) * 0.5f, y + (code_h - 14 * u - cs) * 0.5f}, kGold, code_);
    y += code_h;
  }
  if (note_h > 0) Text(dl, regular_, 18 * u, {a.x + in, y}, kWhite, code_note_, text_w);

  // Two buttons: copy and paste, or no and yes; one alone where the other has nothing to do.
  const auto press = [&](int button) {
    if (ask) {
      if (button == 1 && !wait) PlayCode();
      else code_panel_ = CodePanel::kNone;
    } else if (button == 1) {
      PasteCode();
    } else {
      ImGui::SetClipboardText(code_.c_str());
      code_note_ = way::kCodeCopied.In(german_);
    }
  };
  const bool two = !only_paste && !wait;
  if (step && two) code_button_ = 1 - code_button_;
  if (!two) code_button_ = only_paste ? 1 : 0;
  const float by = b.y - 74 * u, bw = two ? (text_w - 16 * u) * 0.5f : text_w;
  int pressed = accept ? code_button_ : -1;
  for (int i = 0; i < 2; ++i) {
    if (!two && i != code_button_) continue;
    const ImVec2 p{a.x + in + (two ? float(i) * (bw + 16 * u) : 0), by}, q{p.x + bw, by + 50 * u};
    if (Over(p, q)) {
      if (moved) code_button_ = i;
      if (clicked) pressed = i;
    }
    const char* label = ask ? (i ? way::kCodeYes.In(german_) : wait ? "OK" : german_ ? "Nein" : T("No"))
                            : (i ? way::kCodePaste : way::kCodeCopy).In(german_);
    DrawChoiceButton(dl, bold_, p, q, 21 * u, label, code_button_ == i);
  }
  if (back) code_panel_ = CodePanel::kNone;
  else if (pressed >= 0) press(pressed);
}

}  // namespace coreoflight
