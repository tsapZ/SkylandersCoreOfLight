#include "game_modes_ui.h"

#include <algorithm>
#include <cfloat>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <optional>
#include <system_error>

#include "game_font.h"
#include "game_settings.h"
#include "hints.h"
#include "hub_log.h"
#include "imgui.h"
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
          {"run_seller", "false"}};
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

const char* KindText(RunKind kind, bool german) {
  switch (kind) {
    case RunKind::kChallenge:
      return german ? "Alle Figuren, aber mit eigenen Regeln." : "Every figure, but with your own rules.";
    case RunKind::kSoulGems:
      return german ? "Erst die Starter. Seelensteine und geschaffte Level bringen neue Skylander."
                    : "Starters first. Soul Gems and finished levels bring new Skylanders.";
    case RunKind::kNuzlocke:
      return german ? "Am Anfang w\xC3\xA4hlst du eins von drei Elementen. Wer f\xC3\xA4llt, ist f\xC3\xBCr den ganzen Durchlauf weg. "
                      "Braucht die aktuellen Versionen der Spiele."
                    : "You start with one of three elements. A Skylander that falls is gone for the whole run. "
                      "Needs the latest version of each game.";
    default:
      return german ? "Alle Figuren sind von Anfang an da." : "Every figure is there from the start.";
  }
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

const char* RunKindName(RunKind kind, bool german) {
  switch (kind) {
    case RunKind::kChallenge: return german ? "Herausforderung" : "Challenge";
    case RunKind::kSoulGems: return german ? "Seelenstein-Durchlauf" : "Soul Gem run";
    case RunKind::kNuzlocke: return "Nuzlocke";
    default: return german ? "Normales Spiel" : "Normal game";
  }
}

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
  game_running_ = game_running;
  figures_ = FiguresDir();
  profile_ = IsMainProfile(ActiveProfile()) ? std::string() : ActiveProfile().name;
  values_ = ReadMode(figures_, found);
  kind_ = KindOf(values_);
  kind_row_ = KindRow(kind_);
  no_healing_row_ = kNoHealingOffered || values_.at("run_no_healing") == "true";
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
  // Whoever has a Challenge from here chose it: the games don't tell him that a limit from before made it one
  // (portal/run_logic.h kChallengeTold).
  if (KindOf(values_) == RunKind::kChallenge) text = logic::SetModeLine(text, "challenge_told", "true");
  if ((!before && std::filesystem::exists(path, ec)) || !ReplaceFileText(path, text)) {
    error_ = german_ ? "Der Spielmodus konnte nicht gespeichert werden." : "The game mode couldn't be saved.";
    HubWarn("game mode: could not write game_mode.txt");
    return;
  }
  error_.clear();
  changed_ = true;
  HubLog("game mode: " + name + " = " + value);
}

void GameModesScreen::ChooseKind(RunKind kind) {
  // The same rule as in the games' portal menu: normal has no rules of its own, a new Challenge starts with a limit.
  for (const auto& [name, value] : logic::ChangeMode(ToMode(values_), kind)) values_[name] = value;
  Set("run_nuzlocke", std::string(values_.at("run_nuzlocke")));
  kind_ = KindOf(values_);
  no_healing_row_ = kNoHealingOffered || values_.at("run_no_healing") == "true";
  ReadRun();
}

// How the chosen mode's run stands, from its file (portal_rex/run_rules.cpp keeps it there).
void GameModesScreen::ReadRun() {
  standing_.clear();
  run_begun_ = run_gems_ = false;
  if (!IsRun(kind_)) return;
  const auto text = ReadRunText(figures_ / (kind_ == RunKind::kNuzlocke ? "nuzlocke_run.txt" : "soul_gem_run.txt"));
  const logic::RunState run = logic::ParseRunState(text.value_or(std::string()));
  run_begun_ = logic::RunBegun(run);
  run_gems_ = run.gems;
  const size_t open = logic::SplitList(run.open).size(), levels = logic::SplitList(run.done).size();
  const std::vector<std::string> fallen = logic::SplitList(run.fallen);
  if (open == 0 && levels == 0 && fallen.empty()) {
    standing_ = german_ ? "Noch kein Durchlauf begonnen." : "No run started yet.";
    return;
  }
  char line[256];
  if (kind_ == RunKind::kNuzlocke) {
    std::snprintf(line, sizeof(line),
                  german_ ? "Dein Durchlauf: %zu Skylander dabei, %zu gefallen, %zu Level geschafft."
                          : "Your run: %zu Skylanders alive, %zu fallen, %zu levels done.",
                  open, fallen.size(), levels);
    standing_ = line;
    for (size_t i = 0; i < fallen.size(); ++i) {
      standing_ += (i ? ", " : german_ ? "\nGefallen: " : "\nFallen: ") + fallen[i];
      // Where and at which level, as the portal menu says it (a run from before that was kept has neither).
      const logic::Grave grave = logic::GraveOf(run, fallen[i]);
      const std::string level = grave.level ? (german_ ? "Stufe " : "Level ") + std::to_string(grave.level) : std::string();
      if (!grave.place.empty() || !level.empty()) {
        standing_ += " (" + grave.place + (grave.place.empty() || level.empty() ? "" : ", ") + level + ")";
      }
    }
  } else {
    std::snprintf(line, sizeof(line),
                  german_ ? "Dein Durchlauf: %zu Skylander frei, %zu Level geschafft."
                          : "Your run: %zu Skylanders free, %zu levels done.",
                  open, levels);
    standing_ = line;
  }
}

void GameModesScreen::NewRun(uint32_t seed) {
  if (game_running_ || !IsRun(kind_)) return;
  const std::filesystem::path path = figures_ / (kind_ == RunKind::kNuzlocke ? "nuzlocke_run.txt" : "soul_gem_run.txt");
  logic::RunState fresh;
  fresh.seed = seed;
  if (!ReplaceRunText(path, logic::FormatRunState(fresh))) {
    error_ = german_ ? "Der Durchlauf konnte nicht neu begonnen werden." : "The run couldn't be started again.";
    return;
  }
  HubLog(std::string("game mode: a new ") + RunKindName(kind_, false));
  ReadRun();
}

void GameModesScreen::OpenCode() {
  code_panel_ = CodePanel::kShow;
  code_ = kind_ == RunKind::kNormal ? std::string() : logic::MakeRunCode(ToMode(values_));
  code_button_ = code_.empty() ? 1 : 0;
  code_note_.clear();
}

void GameModesScreen::PasteCode() {
  const char* clipboard = ImGui::GetClipboardText();
  const std::optional<logic::RunCode> code = logic::ReadRunCode(clipboard ? clipboard : "");
  if (!code) {
    code_note_ = german_ ? "In der Zwischenablage ist kein g\xC3\xBCltiger Code. Kopiere ihn noch einmal ganz."
                         : "There is no valid code on the clipboard. Copy the whole code again.";
    return;
  }
  if (code->unknown) {
    code_note_ = german_ ? "Dieser Code hat Regeln, die dein Core of Light noch nicht kennt. Hol dir zuerst das Update."
                         : "This code has rules your Core of Light doesn't know yet. Get the update first.";
    return;
  }
  pasted_ = *code;
  // The page as it would be with these rules.
  GameModesScreen page = *this;
  for (const auto& [name, value] : pasted_.values) page.values_[name] = value;
  page.kind_ = KindOf(page.values_);
  page.no_healing_row_ = kNoHealingOffered || page.values_.at("run_no_healing") == "true";
  page.run_begun_ = false;
  pasted_rules_.clear();
  for (const Row& row : page.Rows()) pasted_rules_ += row.label + ": " + row.value + "\n";
  if (pasted_.seed) {
    pasted_rules_ += german_ ? "Gleiches Gl\xC3\xBC" "ck wie bei deinem Freund\n" : "The same luck as your friend\n";
  }
  if (!pasted_rules_.empty()) pasted_rules_.pop_back();
  code_panel_ = CodePanel::kAsk;
  code_button_ = 0;  // "No" first, as with a new run
  code_note_.clear();
}

void GameModesScreen::PlayCode() {
  code_panel_ = CodePanel::kNone;
  const RunKind kind = logic::ModeOf(pasted_.values);
  if (game_running_ && IsRun(kind)) return;  // the run's file is the game's now; the panel says so
  for (const auto& [name, value] : pasted_.values) values_[name] = value;
  Set("run_nuzlocke", std::string(values_.at("run_nuzlocke")));
  if (!error_.empty()) return;
  HubLog("game mode: from a code");
  kind_ = kind;
  kind_row_ = KindRow(kind_);
  option_ = -1;
  no_healing_row_ = kNoHealingOffered || values_.at("run_no_healing") == "true";
  ReadRun();
  NewRun(pasted_.seed);
}

std::vector<GameModesScreen::Row> GameModesScreen::Rows() const {
  std::vector<Row> rows;
  if (kind_ == RunKind::kNormal) return rows;  // no rules at all (the owner, 2026-12-24); with one it is a Challenge
  const auto on_off = [&](const char* name) {
    return std::string(values_.at(name) == "true" ? (german_ ? "An" : "On") : (german_ ? "Aus" : "Off"));
  };
  if (kind_ == RunKind::kNuzlocke) {
    // The names of the games' portal menu; whole sentences here, where the line is wide enough.
    namespace way = skylanders::run_way_text;
    const bool gems = values_.at("run_nuzlocke_gems") == "true";
    const char* info;
    if (run_begun_ && run_gems_ != gems) {
      info = german_ ? "Gilt ab dem n\xC3\xA4" "chsten Durchlauf, dieser bleibt, wie er ist."
                     : "Counts from your next run on, this one stays as it is.";
    } else if (gems) {
      info = german_ ? "Seelensteine bringen ihre Skylander. Wer keinen hat, kommt mit neu geschafften Leveln."
                     : "Soul Gems bring their Skylanders. Those without one come with newly finished levels.";
    } else {
      info = german_ ? "Neu geschaffte Level bringen neue Skylander, Seelensteine nicht."
                     : "Newly finished levels bring new Skylanders, Soul Gems don't.";
    }
    rows.push_back({"run_nuzlocke_gems", way::kTitle.In(german_), (gems ? way::kGems : way::kLevels).In(german_), info});
  }
  // The gems of a Soul Gem run only: a Nuzlocke run's bring nobody. First, as in the games' menu.
  if (kind_ == RunKind::kSoulGems && (kRandomGemsOffered || values_.at("run_gem_random") == "true")) {
    rows.push_back({"run_gem_random",
                    german_ ? "Zuf\xC3\xA4lliger Skylander im Seelenstein" : "Random Skylander in a Soul Gem",
                    on_off("run_gem_random"),
                    german_ ? "Ein Seelenstein bringt irgendeinen Skylander statt seinen eigenen. Wer in welchem steckt, steht pro "
                              "Durchlauf fest."
                            : "A Soul Gem brings any Skylander instead of its own. Who is in which gem is decided once per run."});
  }
  if (IsRun(kind_)) {
    rows.push_back({"run_level_random", german_ ? "Nach einem Level: zuf\xC3\xA4lliger Skylander" : "After a level: a random Skylander",
                    on_off("run_level_random"),
                    german_ ? "Neu geschaffte Level bringen zuf\xC3\xA4llige neue Skylander."
                            : "Newly finished levels bring new Skylanders at random."});
    rows.push_back({"run_level_pick", german_ ? "Nach einem Level: einen aus drei w\xC3\xA4hlen" : "After a level: pick one of three",
                    on_off("run_level_pick"),
                    german_ ? "Nach einem neu geschafften Level w\xC3\xA4hlst du einen von drei Skylandern oder M\xC3\xBCnzen."
                            : "After a newly finished level you choose one of three Skylanders, or coins."});
    rows.push_back({"run_shop", german_ ? "M\xC3\xBCnzen und ein Shop" : "Coins and a shop", on_off("run_shop"),
                    german_ ? "Neu geschaffte Level bringen M\xC3\xBCnzen. Damit kaufst du Skylander im Portal-Men\xC3\xBC."
                            : "Newly finished levels bring coins. Buy Skylanders with them in the portal menu."});
    // The seller only knows a Soul Gem run so far (skylanders-portal, the games' menu has the same row).
    if (kind_ == RunKind::kSoulGems && values_.at("run_shop") == "true" &&
        (kSellerOffered || values_.at("run_seller") == "true")) {
      rows.push_back({"run_seller", skylanders::run_way_text::kSeller.In(german_), on_off("run_seller"),
                      german_ ? "Im Hub steht jemand, der dir die Skylander auch verkauft. Der Shop im Portal-Men\xC3\xBC bleibt offen."
                              : "Somebody in the hub sells you the Skylanders too. The shop in the portal menu stays open."});
    }
    rows.push_back({"run_items_locked", skylanders::run_way_text::kItemsLocked.In(german_), on_off("run_items_locked"),
                    german_ ? "Auch Fallen und Kreationskristalle. Jedes neu geschaffte Level schaltet einige davon frei. "
                              "Abenteuer-Packs, Troph\xC3\xA4" "en und Fahrzeuge sind immer offen."
                            : "Traps and creation crystals too. Every newly finished level unlocks some. Adventure Packs, trophies "
                              "and vehicles are always open."});
  }
  if (kind_ == RunKind::kNuzlocke) {
    namespace way = skylanders::run_way_text;
    const std::string times = values_.at("run_redraw");
    rows.push_back({"run_redraw", german_ ? "Die drei Elemente neu ziehen" : "Draw the three elements again",
                    times == "0" ? (german_ ? "Nie" : "Never") : times + "x",
                    german_ ? "So oft darfst du am Anfang drei andere Elemente ziehen."
                            : "How often you may draw three other elements at the start."});
    rows.push_back({"run_fall_here", way::kFallHere.In(german_), on_off("run_fall_here"),
                    german_ ? "Wer f\xC3\xA4" "llt, ist nur in diesem Spiel weg und in den anderen f\xC3\xBC" "nf noch da. Gilt ab dem "
                              "n\xC3\xA4" "chsten, der f\xC3\xA4" "llt."
                            : "Whoever falls is gone in that game only and still there in the other five. Counts from the next "
                              "one that falls."});
    rows.push_back({"run_second_chance", way::kSecondChance.In(german_), on_off("run_second_chance"),
                    german_ ? "Wer als Erster f\xC3\xA4" "llt, bleibt im Durchlauf. Das geht einmal pro Durchlauf, in allen sechs "
                              "Spielen zusammen."
                            : "The first one to fall stays in the run. Once per run, all six games together."});
    rows.push_back({"run_versions_apart", way::kVersionsApart.In(german_), on_off("run_versions_apart"),
                    german_ ? "Serie 2, LightCore, Legend\xC3\xA4" "r und so weiter fallen einzeln. Aus: Mit einem sind alle Versionen "
                              "dieses Skylanders weg."
                            : "Series 2, LightCore, Legendary and so on fall on their own. Off: with one of them, every version of "
                              "that Skylander is gone."});
  }
  const std::string team = values_.at("run_team_size");
  rows.push_back({"run_team_size", german_ ? "Verschiedene Skylander pro Level" : "Different Skylanders per level",
                  team == "0" ? (german_ ? "Kein Limit" : "No limit") : (german_ ? "h\xC3\xB6" "chstens " : "at most ") + team,
                  german_ ? "So viele verschiedene Skylander darf jeder Spieler in einem Level einsetzen."
                          : "How many different Skylanders each player may use in one level."});
  if (no_healing_row_) {
    rows.push_back({"run_no_healing", german_ ? "Keine Heilung" : "No healing", on_off("run_no_healing"),
                    german_ ? "Schaden bleibt von Level zu Level, Essen heilt niemanden."
                            : "Damage stays from level to level, food heals nobody."});
  }
  return rows;
}

void GameModesScreen::ChangeRow(const Row& row, int step) {
  const std::string name = row.setting;
  const std::string now = values_.at(name);
  if (name == "run_redraw") {
    Set(name, std::to_string(((std::atoi(now.c_str()) + step) % 4 + 4) % 4));  // the games' range: 0..3
  } else if (name == "run_team_size") {
    Set(name, std::to_string(logic::NextTeamSize(ToMode(values_), step)));
  } else if (name == "run_no_healing") {
    // Off in a Challenge without a limit: it gets one.
    for (const auto& [setting, value] : logic::SetNoHealing(ToMode(values_), now != "true")) values_[setting] = value;
    Set(name, std::string(values_.at(name)));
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
  const bool can_restart = IsRun(kind_) && !game_running_;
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
      if (ask_yes_) NewRun();
    }
  } else {
    if (back) open_ = false;
    if (can_restart && (once(ImGuiKey_GamepadFaceUp) || once(ImGuiKey_Y))) {
      ask_new_ = true;
      ask_yes_ = false;  // "No" first: a second press by mistake deletes nothing
    } else if (once(ImGuiKey_GamepadFaceLeft) || once(ImGuiKey_X)) {
      OpenCode();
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
  const float col_w = (width - 2 * left - 40 * u) * 0.5f, gap = 12 * u;
  const float mode_h = std::min(136 * u, (bottom - top - float(kinds - 1) * gap) / float(kinds));
  // The name with its text below, in the middle of the card; the text of all of them a little smaller when the longest
  // doesn't fit.
  const float text_x = 122 * u, text_w = col_w - text_x - 20 * u, name_h = 36 * u;
  const auto text_h = [&](int i, float size) {
    const char* text = KindText(kKinds[i], german_);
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
    Text(dl, regular_, text_size, {x, y + name_h}, kDim, KindText(kKinds[i], german_), text_w);
    if (on) {
      const std::string text = german_ ? "An" : "On";
      Text(dl, bold_, 19 * u, {b.x - 20 * u - TextWidth(bold_, 19 * u, text), a.y + 14 * u}, kGold, text);
    }
  }

  // Its rules on the right.
  const float rx = left + col_w + 40 * u;
  // Lower rows when there are many: the texts below them need their place.
  const float row_gap = (rows.size() > 9 ? 5 : 8) * u;
  const float row_h = std::clamp((bottom - top - 150 * u) / float(std::max<size_t>(rows.size(), 1)) - row_gap, 26 * u, 54 * u);
  float y = top;
  for (int i = 0; i < int(rows.size()); ++i, y += row_h + row_gap) {
    const ImVec2 a{rx, y}, b{rx + col_w, y + row_h};
    if (!panel_open && Over(a, b)) {
      if (moved) option_ = i;
      if (clicked) ChangeRow(rows[size_t(i)], 1);
    }
    DrawRow(dl, a, b, option_ == i);
    const float ty = a.y + (row_h - 21 * u) * 0.5f - 2 * u;
    const std::string& value = rows[size_t(i)].value;
    const float vw = TextWidth(bold_, 21 * u, value);
    // A long label gets smaller next to its value.
    float size = 21 * u;
    if (const float w = TextWidth(RowFont(regular_, rows[size_t(i)].label), size, rows[size_t(i)].label), room = col_w - vw - 60 * u; w > room) size *= room / w;
    Text(dl, RowFont(regular_, rows[size_t(i)].label), size, {a.x + 20 * u, ty + (21 * u - size) * 0.5f}, kWhite, rows[size_t(i)].label);
    Text(dl, bold_, 21 * u, {b.x - 20 * u - vw, ty}, kGold, value);
  }
  y += 12 * u;
  // What the chosen row does; with room for the longest of them, so the run's text below stays put from row to row.
  if (option_ >= 0) {
    float room = 0;
    for (const Row& row : rows) {
      room = std::max(room, FontFor(regular_, row.help)->CalcTextSizeA(18 * u, FLT_MAX, col_w - 40 * u, row.help).y);
    }
    Text(dl, regular_, 18 * u, {rx + 20 * u, y}, kDim, rows[size_t(option_)].help, col_w - 40 * u);
    y += room + 10 * u;
  }
  if (!standing_.empty()) {
    Text(dl, regular_, 19 * u, {rx + 20 * u, y}, kWhite, standing_, col_w - 40 * u);
    y += regular_->CalcTextSizeA(19 * u, FLT_MAX, col_w - 40 * u, standing_.c_str()).y + 10 * u;
  }
  if (IsRun(kind_) && game_running_) {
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
  hx = Hint(dl, bold_, hs, {hx, hy}, "X", Rgba(60, 110, 210), german_ ? "Code teilen" : "Share a code", "X");
  hx = Hint(dl, bold_, hs, {hx, hy}, "B", Rgba(200, 60, 60), german_ ? "Zur\xC3\xBC" "ck" : "Back");
  hint_bar_.End(hx);

  // Only from the frame after it opened: the press that opened it is not one on its buttons.
  if (panel_open && code_panel_ != CodePanel::kNone) DrawCode(dl, width, height, u, code_step ? 1 : 0, accept, back);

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
      info += german_ ? "Beende zuerst das Spiel, dann kannst du damit anfangen." : "Close the game first, then you can start with it.";
    } else if (IsRun(kind)) {
      const std::filesystem::path path = figures_ / (kind == RunKind::kNuzlocke ? "nuzlocke_run.txt" : "soul_gem_run.txt");
      const bool begun = logic::RunBegun(logic::ParseRunState(ReadRunText(path).value_or(std::string())));
      info += begun ? (german_ ? "Damit f\xC3\xA4ngst du neu an: Der Durchlauf, den du hast, wird f\xC3\xBCr alle sechs Spiele gel\xC3\xB6scht. "
                                 "Spielst\xC3\xA4nde und Figuren bleiben."
                               : "You start again with it: the run you have is deleted, for all six games. Saves and figures stay.")
                    : (german_ ? "Damit f\xC3\xA4ngst du einen neuen Durchlauf an." : "You start a new run with it.");
    } else {
      info += german_ ? "Gilt ab dem n\xC3\xA4" "chsten Level." : "Counts from the next level on.";
    }
  } else {
    title = german_ ? "Regeln als Code teilen" : "Share the rules as a code";
    info = only_paste ? (german_ ? "Das normale Spiel hat keine Regeln zum Teilen. Hast du einen Code von einem Freund kopiert, f\xC3\xBCge ihn hier ein."
                                 : "The normal game has no rules to share. If you copied a friend's code, paste it here.")
                      : (german_ ? "Wer diesen Code einf\xC3\xBCgt, spielt mit denselben Regeln. Dein Durchlauf und deine Figuren stecken nicht darin."
                                 : "Whoever pastes this code plays by the same rules. Your run and your figures are not in it.");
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
      code_note_ = german_ ? "Kopiert. F\xC3\xBCg ihn zum Beispiel bei Discord ein." : "Copied. Paste it on Discord, for example.";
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
    const char* label = ask ? (i ? (german_ ? "Ja, damit spielen" : "Yes, play with it") : wait ? "OK" : (german_ ? "Nein" : "No"))
                            : (i ? (german_ ? "Code einf\xC3\xBCgen" : "Paste a code") : (german_ ? "Code kopieren" : "Copy the code"));
    DrawChoiceButton(dl, bold_, p, q, 21 * u, label, code_button_ == i);
  }
  if (back) code_panel_ = CodePanel::kNone;
  else if (pressed >= 0) press(pressed);
}

}  // namespace coreoflight
