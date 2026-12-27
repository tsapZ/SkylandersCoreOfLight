#include "figure_edit_ui.h"

#include "portal/edited_figures.h"

#include <algorithm>
#include <bit>
#include <cfloat>
#include <cmath>
#include <tuple>
#include <utility>

#include "game_font.h"
#include "imgui_internal.h"
#include "portal/figure_stats.h"
#include "launcher_texts.h"
#include "textures.h"

namespace coreoflight {
namespace {

namespace sp = skylanders::portal;

ImU32 Rgba(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }

const ImU32 kGold = Rgba(255, 204, 64);
const ImU32 kWhite = Rgba(255, 255, 255);
const ImU32 kDim = Rgba(180, 190, 215);
const ImU32 kPanel = Rgba(24, 30, 70, 235);
const ImU32 kEdge = Rgba(90, 100, 150);
const ImU32 kGreen = Rgba(110, 220, 110);

float TextWidth(ImFont* font, float size, const std::string& text) {
  return FontFor(font, text)->CalcTextSizeA(size, FLT_MAX, 0.0f, text.c_str()).x;
}
float TextHeight(ImFont* font, float size, const std::string& text, float wrap) {
  return FontFor(font, text)->CalcTextSizeA(size, FLT_MAX, wrap, text.c_str()).y;
}
void Text(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, ImU32 col, const std::string& text, float wrap = 0.0f) {
  dl->AddText(FontFor(font, text), size, pos, col, text.c_str(), nullptr, wrap);
}
std::string Fit(ImFont* font, float size, std::string text, float width) {
  if (TextWidth(font, size, text) <= width) return text;
  while (!text.empty() && TextWidth(font, size, text + "...") > width) {
    text.pop_back();
    while (!text.empty() && (static_cast<unsigned char>(text.back()) & 0xC0) == 0x80) text.pop_back();
  }
  return text + "...";
}

bool Once(ImGuiKey key) { return ImGui::IsKeyPressed(key, false); }
bool Again(ImGuiKey key) { return ImGui::IsKeyPressed(key, true); }
bool Inside(ImVec2 p, ImVec2 a, ImVec2 b) { return p.x >= a.x && p.x < b.x && p.y >= a.y && p.y < b.y; }

struct Way {
  bool left, right, up, down;
};
Way Pressed() {
  return {Again(ImGuiKey_LeftArrow) || Again(ImGuiKey_GamepadDpadLeft) || Again(ImGuiKey_GamepadLStickLeft),
          Again(ImGuiKey_RightArrow) || Again(ImGuiKey_GamepadDpadRight) || Again(ImGuiKey_GamepadLStickRight),
          Again(ImGuiKey_UpArrow) || Again(ImGuiKey_GamepadDpadUp) || Again(ImGuiKey_GamepadLStickUp),
          Again(ImGuiKey_DownArrow) || Again(ImGuiKey_GamepadDpadDown) || Again(ImGuiKey_GamepadLStickDown)};
}
// How long left or right has been held, in seconds: gold runs faster then.
float Held() {
  float longest = 0;
  for (const ImGuiKey key : {ImGuiKey_LeftArrow, ImGuiKey_RightArrow, ImGuiKey_GamepadDpadLeft, ImGuiKey_GamepadDpadRight,
                             ImGuiKey_GamepadLStickLeft, ImGuiKey_GamepadLStickRight}) {
    longest = std::max(longest, ImGui::GetKeyData(key)->DownDuration);
  }
  return longest;
}
bool Accept() { return Once(ImGuiKey_GamepadFaceDown) || Once(ImGuiKey_Enter) || Once(ImGuiKey_KeypadEnter) || Once(ImGuiKey_Space); }
bool Cancel() { return Once(ImGuiKey_GamepadFaceRight) || Once(ImGuiKey_Escape); }

// The arrow of a value, `way` -1 or 1.
void Arrow(ImDrawList* dl, ImVec2 c, float r, int way, ImU32 col) {
  dl->AddTriangleFilled({c.x + float(way) * r, c.y}, {c.x - float(way) * r * 0.7f, c.y - r}, {c.x - float(way) * r * 0.7f, c.y + r}, col);
}

}  // namespace

void FigureEditPage::Init(ImFont* regular, ImFont* bold, bool german) {
  regular_ = regular;
  bold_ = bold;
  german_ = german;
}

std::string FigureEditPage::Open(Subject subject) {
  open_ = wrote_ = false;
  message_.clear();
  mode_ = Mode::kPage;
  at_ = 0;
  if (subject.locked && subject.locked()) {
    return german_ ? "Erst das Spiel beenden: Es k\xC3\xB6nnte die Figur noch speichern." : T("Close the game first: it could still save this figure.");
  }
  switch (file_.Open(subject.file, subject.figures_dir)) {
    case FigureEditFile::Refusal::kNone: break;
    case FigureEditFile::Refusal::kRealToy:
      return german_ ? "Das ist die Kopie eines echten Spielzeugs. Die l\xC3\xA4sst sich nicht bearbeiten." : T("This is a copy of a real toy. Those can't be edited.");
    case FigureEditFile::Refusal::kUnreadable:
      return german_ ? "Die Datei der Figur l\xC3\xA4sst sich nicht lesen." : T("The figure's file can't be read.");
    case FigureEditFile::Refusal::kKind:
      switch (file_.kind()) {
        case sp::EditRefusal::kImaginators:
          return german_ ? "Sensei und Kreationskristalle sind gesch\xC3\xBCtzt und lassen sich hier nicht bearbeiten."
                         : T("Senseis and creation crystals are protected and can't be edited here.");
        case sp::EditRefusal::kVehicle:
          return german_ ? "Fahrzeuge lassen sich noch nicht bearbeiten." : T("Vehicles can't be edited yet.");
        case sp::EditRefusal::kDamaged:
          return german_ ? "Der Spielstand dieser Figur ist besch\xC3\xA4" "digt. Bearbeiten w\xC3\xBCrde ihn verlieren."
                         : T("This figure's save data is damaged. Editing would lose it.");
        case sp::EditRefusal::kCryptoFailed:
          return german_ ? "Die Datei der Figur l\xC3\xA4sst sich nicht lesen." : T("The figure's file can't be read.");
        default: return german_ ? "Nur Skylander lassen sich bearbeiten." : T("Only Skylanders can be edited.");
      }
  }
  subject_ = std::move(subject);
  if (subject_.tiles.empty()) {
    const sp::UpgradeLayout& layout = file_.layout();
    const std::string why = german_ ? "Name und Bild kommen, sobald ein Spiel mit diesem Skylander einmal gestartet ist."
                                    : T("Its name and picture come once a game with this Skylander has been started.");
    const auto add = [&](sp::UpgradeRow row, int count, const std::string& name) {
      for (int n = 0; n < count; ++n) {
        subject_.tiles.push_back({row, n, count > 1 ? name + " " + std::to_string(n + 1) : name, why, 0, {}});
      }
    };
    add(sp::UpgradeRow::kBasic, layout.basic, german_ ? "Verbesserung" : T("Upgrade"));
    add(sp::UpgradeRow::kSoulGem, 1, german_ ? "Seelenstein" : T("Soul Gem"));
    add(sp::UpgradeRow::kPath1, layout.path, german_ ? "Pfad 1," : T("Path 1,"));
    add(sp::UpgradeRow::kPath2, layout.path, german_ ? "Pfad 2," : T("Path 2,"));
  }
  edit_ = file_.now();
  open_ = true;
  return {};
}

void FigureEditPage::Say(NoticeKind kind, const std::string& text) {
  message_ = text;
  message_kind_ = kind;
  message_until_ = ImGui::GetTime() + 5.0;
}

void FigureEditPage::Tell(ImDrawList* dl, float width, float u) {
  if (message_.empty() || ImGui::GetTime() >= message_until_) return;
  DrawNotice(dl, bold_, regular_, {width - 40 * u, 18 * u}, true, std::min(560 * u, width - 80 * u), u, message_kind_, message_);
}

std::vector<FigureEditPage::Row> FigureEditPage::Rows() const {
  if (file_.layout().half) return {Row::kLevel, Row::kGold, Row::kPath};
  std::vector<Row> rows = {Row::kLevel, Row::kGold, Row::kPath, Row::kHat, Row::kNickname};
  if (sp::HasHeroicChallenges(subject_.id)) rows.push_back(Row::kHeroic);
  return rows;
}

std::string FigureEditPage::PathName(int path) const {
  if (path == 0) return german_ ? "Noch keiner" : T("None yet");
  const std::string& name = subject_.path_names[path - 1];
  if (!name.empty()) return name;
  return path == 1 ? (german_ ? "Der erste" : T("The first")) : (german_ ? "Der zweite" : T("The second"));
}

const FigureEditPage::HatChoice* FigureEditPage::HatOf(uint16_t number) const {
  const auto it = std::find_if(subject_.hats.begin(), subject_.hats.end(), [&](const HatChoice& h) { return h.number == number; });
  return it == subject_.hats.end() ? nullptr : &*it;
}

std::string FigureEditPage::Value(Row row) const {
  switch (row) {
    case Row::kLevel: return std::to_string(sp::LevelOf(edit_));
    case Row::kGold: return std::to_string(edit_.gold);
    case Row::kPath: return PathName(edit_.path);
    case Row::kHat: {
      if (!edit_.hat) return german_ ? "Keiner" : T("None", "Keiner");
      const HatChoice* hat = HatOf(edit_.hat);
      return hat ? hat->name : (german_ ? "Nr. " : T("No. ")) + std::to_string(edit_.hat);
    }
    case Row::kNickname: return edit_.nickname.empty() ? (german_ ? "Keiner" : T("None", "Keiner")) : edit_.nickname;
    case Row::kHeroic: {
      const int done = std::popcount(edit_.heroic) + std::popcount(edit_.giants_heroic);
      if (done == 56) return german_ ? "Alle 56 geschafft" : T("All 56 done");
      return std::to_string(done) + (german_ ? " von 56 geschafft" : T(" of 56 done"));
    }
  }
  return {};
}

void FigureEditPage::Step(Row row, int by, bool big) {
  switch (row) {
    case Row::kLevel: sp::SetLevel(edit_, sp::LevelOf(edit_) + by * (big ? 5 : 1)); break;
    case Row::kGold: {
      const int step = big ? 10000 : Held() > 2.5f ? 1000 : 100;
      // Onto whole steps: 1234 goes to 1300 and 1200.
      int gold = edit_.gold;
      gold = by > 0 ? (gold / step + 1) * step : (gold + step - 1) / step * step - step;
      edit_.gold = uint16_t(std::clamp(gold, 0, int(sp::kMaxFigureGold)));
      break;
    }
    case Row::kPath: sp::SetPath(edit_, file_.layout(), (edit_.path + (by > 0 ? 1 : 2)) % 3); break;
    case Row::kHat: {
      const int count = int(subject_.hats.size()) + 1;
      if (count == 1) break;
      int at = 0;  // the place in the list, or where the figure's own number would be
      while (at + 1 < count && subject_.hats[size_t(at)].number <= edit_.hat) ++at;
      if (by < 0 && edit_.hat && !HatOf(edit_.hat)) ++at;
      at = ((at + by * (big ? 10 : 1)) % count + count) % count;
      edit_.hat = at ? subject_.hats[size_t(at - 1)].number : 0;
      break;
    }
    case Row::kNickname: break;
    // All, none, and what the figure has when that is something between.
    case Row::kHeroic: {
      using Both = std::pair<uint32_t, uint32_t>;  // Spyro's Adventure's and Giants' own
      const Both none{0, 0}, had{file_.now().heroic, file_.now().giants_heroic};
      const Both all{sp::kAllHeroicChallenges, sp::kAllGiantsHeroicChallenges}, is{edit_.heroic, edit_.giants_heroic};
      const Both states[3] = {none, had, all};
      const int count = had != none && had != all ? 3 : 2, at = is == none ? 0 : is == all ? count - 1 : 1;
      const int next = (at + (by > 0 ? 1 : count - 1)) % count;
      std::tie(edit_.heroic, edit_.giants_heroic) = count == 3 ? states[next] : next ? all : none;
      break;
    }
  }
}

void FigureEditPage::Press(const Place& place) {
  if (place.tile >= 0) {
    const Tile& tile = subject_.tiles[size_t(place.tile)];
    const bool other_path = (tile.row == sp::UpgradeRow::kPath1 && edit_.path != 1) || (tile.row == sp::UpgradeRow::kPath2 && edit_.path != 2);
    sp::SetUpgrade(edit_, file_.layout(), tile.row, tile.n, other_path || !sp::HasUpgrade(edit_, tile.row, tile.n));
    return;
  }
  switch (place.row) {
    case Row::kPath:
    case Row::kHeroic: Step(place.row, 1, false); break;
    case Row::kHat:
      if (subject_.hats.empty()) {
        Say(NoticeKind::kInfo, german_ ? "Noch keine H\xC3\xBCte da: Sie kommen, sobald ein Spiel lief."
                                       : T("No hats yet: they come once a game has run."));
        break;
      }
      hat_at_ = 0;
      for (size_t i = 0; i < subject_.hats.size(); ++i) {
        if (subject_.hats[i].number == edit_.hat) hat_at_ = int(i) + 1;
      }
      hat_scroll_ = 0;
      mode_ = Mode::kHats;
      break;
    case Row::kNickname:
      name_entry_.Start(edit_.nickname);
      mode_ = Mode::kNickname;
      break;
    default: break;
  }
}

void FigureEditPage::Save() {
  if (!Changed()) return;
  if (subject_.locked && subject_.locked()) {
    Say(NoticeKind::kInfo, german_ ? "Erst das Spiel beenden, dann speichern." : T("Close the game first, then save."));
    return;
  }
  switch (file_.Save(edit_)) {
    case FigureEditFile::Result::kDone:
      wrote_ = true;
      Say(NoticeKind::kGood, german_ ? "Gespeichert. R\xC3\xBC" "ckg\xC3\xA4ngig holt die Figur zur\xC3\xBC" "ck, wie sie vorher war." : T("Saved. Undo brings the figure back as it was before."));
      break;
    case FigureEditFile::Result::kMeanwhile:
      Say(NoticeKind::kBad, german_ ? "Nicht gespeichert: Die Datei hat sich inzwischen ge\xC3\xA4ndert. \xC3\x96" "ffne die Figur neu."
                                    : T("Not saved: the file has since changed. Open the figure again."));
      break;
    case FigureEditFile::Result::kNoBackup:
      Say(NoticeKind::kBad, german_ ? "Nicht gespeichert: Die Sicherung lie\xC3\x9F sich nicht anlegen."
                                    : T("Not saved: the backup could not be made."));
      break;
    default: Say(NoticeKind::kBad, german_ ? "Die Figur lie\xC3\x9F sich nicht speichern." : T("Could not save the figure.")); break;
  }
}

// First what isn't saved yet, then the last save itself.
void FigureEditPage::Undo() {
  if (Changed()) {
    edit_ = file_.now();
    return;
  }
  if (!file_.can_undo()) return;
  if (subject_.locked && subject_.locked()) {
    Say(NoticeKind::kInfo, german_ ? "Erst das Spiel beenden, dann speichern." : T("Close the game first, then save."));
    return;
  }
  const FigureEditFile::Result result = file_.Undo();
  edit_ = file_.now();
  if (result == FigureEditFile::Result::kDone) {
    wrote_ = true;
    Say(NoticeKind::kGood, german_ ? "Die Figur ist wieder wie vorher." : T("The figure is back as it was."));
  } else {
    Say(NoticeKind::kBad, german_ ? "Das ging nicht. Die Sicherung liegt in Backups\\Figures, das Portal-Men\xC3\xBC im Spiel holt sie zur\xC3\xBC" "ck."
                                  : T("That didn't work. The backup is in Backups\\Figures, the portal menu in the game can put it back."));
  }
}

void FigureEditPage::DrawHint(ImDrawList* dl, float& x, float y, const char* button, ImU32 col, const char* label, const char* key) {
  const float size = hint_bar_.Size(), from = x;
  x += HintGlyph(dl, bold_, size, {x, y}, button, col, key) + size * 0.4f;
  Text(dl, bold_, size, {x, y}, kWhite, label);
  x += TextWidth(bold_, size, label);
  HintClickArea({from - size * 0.2f, y - size * 0.25f}, {x + size * 0.3f, y + size * 1.3f}, button);
  x += size * 1.2f;
}

bool FigureEditPage::Draw(float width, float height, float u) {
  if (!open_) return false;
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImGuiIO& io = ImGui::GetIO();
  if (mode_ == Mode::kHats) {
    DrawHats(dl, width, height, u);
    return true;
  }
  // What opens in this frame is drawn from the next one on: the press that opened it would answer it as well.
  const Mode mode = mode_;
  const bool on_page = mode == Mode::kPage;
  DrawPageTitle(dl, bold_, regular_, u, subject_.name, german_ ? "Bearbeiten" : T("Edit"));
  const float left = 48 * u, top = 86 * u, bottom = PageBottom(height, u);
  const float panel_w = std::min(380 * u, width * 0.3f), area_w = width - 2 * left - panel_w - 24 * u;

  // Where everything is: the values as rows, then the upgrades, the basic ones and the Soul Gem over the two paths. Closer together
  // when the window (or handheld mode) has less room.
  const std::vector<Row> rows = Rows();
  std::vector<Place> places;
  const float need = 44 * float(rows.size()) + 12 + 2 * 112;
  const float v = std::min(u, (bottom - top) / need);  // the unit up and down
  float y = top;
  for (const Row row : rows) {
    places.push_back({row, -1, {left, y}, {left + area_w, y + 38 * v}});
    y += 44 * v;
  }
  y += 12 * v;
  const float half_w = area_w * 0.5f, side = std::min(52 * v, half_w * 0.2f), step = std::min(half_w / 4.0f, 104 * u);
  struct Head {
    std::string text;
    ImVec2 at;
    float room;
    bool lit;
  };
  std::vector<Head> heads;
  int seen[5] = {};
  for (size_t i = 0; i < subject_.tiles.size(); ++i) {
    const Tile& tile = subject_.tiles[i];
    const bool lower = tile.row == sp::UpgradeRow::kPath1 || tile.row == sp::UpgradeRow::kPath2;
    float x = left;
    if (tile.row == sp::UpgradeRow::kPath2 || tile.row == sp::UpgradeRow::kSoulGem) x += half_w;
    if (tile.row == sp::UpgradeRow::kWowPow) x += half_w + step * 1.5f;
    const float head_y = y + (lower ? 112 * v : 0.0f);
    int& count = seen[int(tile.row)];
    if (!count) {
      std::string text;
      bool lit = true;
      switch (tile.row) {
        case sp::UpgradeRow::kBasic: text = german_ ? "Einfache Verbesserungen" : T("Basic upgrades"); break;
        case sp::UpgradeRow::kSoulGem: text = german_ ? "Seelenstein" : T("Soul Gem"); break;
        case sp::UpgradeRow::kWowPow: text = "Wow Pow"; break;
        default: {
          const int path = tile.row == sp::UpgradeRow::kPath1 ? 1 : 2;
          const std::string& name = subject_.path_names[path - 1];
          text = name.empty() ? (german_ ? "Pfad " : T("Path ")) + std::to_string(path) : name;
          lit = edit_.path == path;
        }
      }
      const float room = tile.row == sp::UpgradeRow::kSoulGem ? step * 1.5f : half_w;
      heads.push_back({text, {x, head_y}, room - 12 * u, lit});
    }
    x += float(count++) * step;
    places.push_back({Row::kLevel, int(i), {x, head_y + 24 * v}, {x + side, head_y + 24 * v + side}});
  }
  at_ = std::clamp(at_, 0, int(places.size()) - 1);

  // Moving: up and down through the rows and on to the upgrades, there in all four directions; left and right change a row's value.
  if (on_page) {
    const Way way = Pressed();
    const auto nearest = [&](float dx, float dy) {
      const Place& from = places[size_t(at_)];
      int best = -1;
      float best_score = 0;
      for (int pass = 0; pass < 2 && best < 0; ++pass) {
        for (int i = 0; i < int(places.size()); ++i) {
          const float ox = places[size_t(i)].a.x - from.a.x, oy = places[size_t(i)].a.y - from.a.y;
          const float along = ox * dx + oy * dy, across = std::abs(ox * dy - oy * dx);
          if (along < 1.0f || (dy == 0 && (across > 8 * u || places[size_t(i)].tile < 0)) || (pass == 0 && across > 8 * u)) continue;
          const float score = along + (dy == 0 ? 2.0f : 0.5f) * across;
          if (best < 0 || score < best_score) {
            best = i;
            best_score = score;
          }
        }
      }
      if (best >= 0) at_ = best;
    };
    const Place chosen = places[size_t(at_)];
    if (chosen.tile < 0) {
      if (way.up && at_ > 0) --at_;
      if (way.down) ++at_;  // after the last row the first upgrade
      if (way.left) Step(chosen.row, -1, false);
      if (way.right) Step(chosen.row, 1, false);
      if (Again(ImGuiKey_GamepadL1) || Again(ImGuiKey_Q)) Step(chosen.row, -1, true);
      if (Again(ImGuiKey_GamepadR1) || Again(ImGuiKey_E)) Step(chosen.row, 1, true);
    } else {
      if (way.left) nearest(-1, 0);
      if (way.right) nearest(1, 0);
      if (way.down) nearest(0, 1);
      if (way.up) {
        const int before = at_;
        nearest(0, -1);
        if (at_ < int(rows.size()) && at_ != before) at_ = int(rows.size()) - 1;  // the rows from their last one
      }
    }
    at_ = std::clamp(at_, 0, int(places.size()) - 1);
    // The mouse: over something it is chosen, the arrows and a click do what the pad does.
    for (int i = 0; i < int(places.size()); ++i) {
      const Place& p = places[size_t(i)];
      if (!Inside(io.MousePos, p.a, p.b)) continue;
      if (io.MouseDelta.x != 0 || io.MouseDelta.y != 0 || ImGui::IsMouseClicked(ImGuiMouseButton_Left)) at_ = i;
      if (ImGui::IsMouseClicked(ImGuiMouseButton_Left, p.tile < 0 && p.row != Row::kNickname)) {
        const float edge = 44 * u, value_left = p.a.x + area_w * 0.4f;
        if (p.tile < 0 && p.row != Row::kNickname && io.MousePos.x >= p.b.x - edge) {
          Step(p.row, 1, false);
        } else if (p.tile < 0 && p.row != Row::kNickname && io.MousePos.x >= value_left && io.MousePos.x < value_left + edge) {
          Step(p.row, -1, false);
        } else if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
          Press(p);
        }
      }
      if (p.tile < 0 && p.row != Row::kNickname && io.MouseWheel != 0) Step(p.row, io.MouseWheel > 0 ? 1 : -1, false);
    }
    if (mode_ == Mode::kPage && Accept()) Press(places[size_t(at_)]);
    if (Once(ImGuiKey_GamepadStart) || Once(ImGuiKey_S)) Save();
    if (Once(ImGuiKey_GamepadFaceUp) || Once(ImGuiKey_U)) Undo();
    if (mode_ == Mode::kPage && Cancel()) {
      if (Changed()) {
        leave_ = 0;
        mode_ = Mode::kLeave;
      } else {
        open_ = false;
      }
    }
  }

  const sp::FigureEdit& was = file_.now();
  const auto changed = [&](Row row) {
    switch (row) {
      case Row::kLevel: return edit_.xp != was.xp;
      case Row::kGold: return edit_.gold != was.gold;
      case Row::kPath: return edit_.path != was.path;
      case Row::kHat: return edit_.hat != was.hat;
      case Row::kNickname: return edit_.nickname != was.nickname;
      case Row::kHeroic: return edit_.heroic != was.heroic || edit_.giants_heroic != was.giants_heroic;
    }
    return false;
  };
  for (int i = 0; i < int(rows.size()); ++i) {
    const Place& p = places[size_t(i)];
    const bool chosen = i == at_;
    DrawRow(dl, p.a, p.b, chosen);
    const char* label = "";
    switch (p.row) {
      case Row::kLevel: label = german_ ? "Stufe" : T("Level"); break;
      case Row::kGold: label = german_ ? "Gold" : T("Gold"); break;
      case Row::kPath: label = german_ ? "Pfad" : T("Path"); break;
      case Row::kHat: label = german_ ? "Hut" : T("Hat"); break;
      case Row::kNickname: label = german_ ? "Spitzname" : T("Nickname"); break;
      case Row::kHeroic: label = german_ ? "Heroische Herausforderungen" : T("Heroic Challenges"); break;
    }
    const float size = std::min(20 * u, 24 * v), text_y = (p.a.y + p.b.y - size) * 0.5f - 1 * v;
    Text(dl, RowFont(regular_, label), size, {p.a.x + 18 * u, text_y}, chosen ? kWhite : kDim, label);
    // The value between its arrows, gold while it isn't saved.
    const float x0 = p.a.x + area_w * 0.4f, x1 = p.b.x, room = x1 - x0 - 88 * u, cy = (p.a.y + p.b.y) * 0.5f;
    const std::string value = Fit(bold_, size, Value(p.row), room);
    const float vx = x0 + 44 * u + (room - TextWidth(bold_, size, value)) * 0.5f;
    Text(dl, bold_, size, {vx, text_y}, changed(p.row) ? kGold : kWhite, value);
    if (p.row != Row::kNickname && !(p.row == Row::kHat && subject_.hats.empty())) {
      const ImU32 col = chosen ? kGold : Rgba(130, 144, 190);
      Arrow(dl, {x0 + 22 * u, cy}, 7 * u, -1, col);
      Arrow(dl, {x1 - 22 * u, cy}, 7 * u, 1, col);
    }
  }
  for (const Head& head : heads) {
    const float size = std::min(17 * u, 18 * v);
    Text(dl, bold_, size, head.at, head.lit ? kWhite : kDim, Fit(bold_, size, head.text, head.room));
  }
  for (int i = int(rows.size()); i < int(places.size()); ++i) {
    const Place& p = places[size_t(i)];
    const Tile& tile = subject_.tiles[size_t(p.tile)];
    const bool path = tile.row == sp::UpgradeRow::kPath1 || tile.row == sp::UpgradeRow::kPath2;
    // The other path's bought ones are kept but don't count while it isn't the chosen one, as in the games.
    const bool on = sp::HasUpgrade(edit_, tile.row, tile.n) && (!path || edit_.path == (tile.row == sp::UpgradeRow::kPath1 ? 1 : 2));
    const bool chosen = i == at_;
    const float r = 10 * v;
    if (chosen) dl->AddRectFilled({p.a.x - 5 * v, p.a.y - 5 * v}, {p.b.x + 5 * v, p.b.y + 5 * v}, Rgba(255, 204, 64, 60), 15 * v);
    dl->AddRectFilled(p.a, p.b, on ? Rgba(52, 84, 160) : Rgba(14, 22, 52), r);
    if (const ImTextureID texture = tile.picture.empty() ? ImTextureID{} : LoadTexture(tile.picture)) {
      dl->AddImageRounded(texture, p.a, p.b, {0, 0}, {1, 1}, on ? kWhite : Rgba(255, 255, 255, 80), r);
    } else {
      const std::string number = std::to_string(tile.n + 1);
      const float size = 24 * v;
      Text(dl, bold_, size, {(p.a.x + p.b.x - TextWidth(bold_, size, number)) * 0.5f, (p.a.y + p.b.y - size) * 0.5f - v},
           on ? kWhite : Rgba(120, 132, 170), number);
    }
    dl->AddRect(p.a, p.b, chosen ? kGold : on ? kGreen : kEdge, r, 0, (chosen ? 3.0f : 1.5f) * u);
    if (on) {  // a tick at the corner, so it doesn't hang on the colour alone
      const ImVec2 c{p.b.x - 3 * v, p.a.y + 3 * v};
      const float t = 8 * v;
      dl->AddCircleFilled(c, t, Rgba(24, 92, 44), 24);
      const ImVec2 tick[3] = {{c.x - t * 0.45f, c.y}, {c.x - t * 0.1f, c.y + t * 0.36f}, {c.x + t * 0.5f, c.y - t * 0.34f}};
      dl->AddPolyline(tick, 3, kWhite, 0, 2 * v);
    }
    const float size = 13 * std::min(u, v * 1.05f);
    Text(dl, regular_, size, {p.a.x, p.b.y + 4 * v}, on ? kWhite : Rgba(150, 160, 190), Fit(regular_, size, tile.name, step - 8 * u));
  }
  DrawDetails(dl, {width - left - panel_w, top}, {width - left, bottom}, u, places[size_t(at_)]);

  if (mode == Mode::kNickname) {
    DrawNickname(dl, width, height, u);
    return true;
  }
  if (mode == Mode::kLeave) {
    DrawLeave(dl, width, height, u);
    return open_;
  }
  const Place& chosen = places[size_t(at_)];
  const ImVec2 foot = hint_bar_.Begin(dl, width, height, u);
  float hx = foot.x;
  if (chosen.tile >= 0) {
    DrawHint(dl, hx, foot.y, "A", Rgba(70, 170, 70), german_ ? "An / aus" : T("On / off"));
  } else if (chosen.row != Row::kLevel && chosen.row != Row::kGold) {
    DrawHint(dl, hx, foot.y, "A", Rgba(70, 170, 70),
             chosen.row == Row::kPath || chosen.row == Row::kHeroic ? (german_ ? "Wechseln" : T("Change")) : chosen.row == Row::kHat ? (german_ ? "Alle H\xC3\xBCte" : T("All hats"))
                                                                                                   : (german_ ? "Eingeben" : T("Type")));
  }
  if (chosen.tile < 0 && (chosen.row == Row::kLevel || chosen.row == Row::kGold || chosen.row == Row::kHat)) {
    DrawHint(dl, hx, foot.y, "LB/RB", Rgba(80, 90, 140), german_ ? "Gro\xC3\x9F" "e Schritte" : T("Big steps"));
  }
  if (Changed()) DrawHint(dl, hx, foot.y, "Start", Rgba(80, 90, 140), german_ ? "Speichern" : T("Save", "Speichern"), "S");
  if (Changed() || file_.can_undo()) DrawHint(dl, hx, foot.y, "Y", Rgba(220, 180, 40), german_ ? "R\xC3\xBC" "ckg\xC3\xA4ngig" : T("Undo"), "U");
  DrawHint(dl, hx, foot.y, "B", Rgba(200, 60, 60), german_ ? "Zur\xC3\xBC" "ck" : T("Back"));
  hint_bar_.End(hx);
  Tell(ImGui::GetForegroundDrawList(), width, u);
  return open_;
}

// The Skylander, what the chosen place is about, and at the bottom whether it is saved.
void FigureEditPage::DrawDetails(ImDrawList* dl, ImVec2 a, ImVec2 b, float u, const Place& place) {
  dl->AddRectFilled(a, b, kPanel, 18 * u);
  dl->AddRect(a, b, kEdge, 18 * u, 0, 2 * u);
  const float x = a.x + 20 * u, w = b.x - a.x - 40 * u;
  const float radius = std::min(62 * u, (b.y - a.y) * 0.14f);
  if (subject_.portrait) subject_.portrait(dl, {(a.x + b.x) * 0.5f, a.y + 18 * u + radius}, radius);
  float y = a.y + 18 * u + 2 * radius + 16 * u;

  std::string title, status, text;
  ImU32 status_col = kGold;
  std::filesystem::path picture;
  if (place.tile >= 0) {
    const Tile& tile = subject_.tiles[size_t(place.tile)];
    title = tile.name;
    text = tile.description;
    const int path = tile.row == sp::UpgradeRow::kPath1 ? 1 : tile.row == sp::UpgradeRow::kPath2 ? 2 : 0;
    const bool have = sp::HasUpgrade(edit_, tile.row, tile.n), counts = have && (!path || edit_.path == path);
    status = counts ? (german_ ? "Freigeschaltet" : T("Unlocked"))
             : have ? (german_ ? "Freigeschaltet, aber der andere Pfad gilt" : T("Unlocked, but the other path counts"))
                    : (german_ ? "Noch nicht freigeschaltet" : T("Not unlocked yet"));
    if (counts) status_col = kGreen;
    if (tile.cost) status += "  \xC2\xB7  " + std::to_string(tile.cost) + (german_ ? " Gold" : T(" Gold"));
  } else {
    switch (place.row) {
      case Row::kLevel: {
        const int level = sp::LevelOf(edit_);
        title = (german_ ? "Stufe " : T("Level ")) + std::to_string(level);
        status = std::to_string(edit_.xp) + (german_ ? " EP" : T(" XP"));
        text = level > 15   ? (german_ ? "Spyro's Adventure zeigt h\xC3\xB6" "chstens Stufe 10, Giants 15."
                                       : T("Spyro's Adventure shows level 10 at most, Giants 15."))
               : level > 10 ? (german_ ? "Spyro's Adventure zeigt h\xC3\xB6" "chstens Stufe 10." : T("Spyro's Adventure shows level 10 at most."))
                            : (german_ ? "Alle Spiele zusammen gehen bis Stufe 20." : T("All games together go up to level 20."));
        break;
      }
      case Row::kGold:
        title = german_ ? "Gold" : T("Gold");
        status = std::to_string(edit_.gold);
        text = german_ ? "Mehr als 65000 tr\xC3\xA4gt eine Figur in keinem Spiel." : T("No game lets a figure carry more than 65000.");
        break;
      case Row::kPath:
        title = PathName(edit_.path);
        text = edit_.path ? subject_.path_descriptions[edit_.path - 1] : std::string();
        status = german_ ? "Wechseln beh\xC3\xA4lt, was auf dem anderen Pfad gekauft ist." : T("Changing keeps what was bought on the other path.");
        break;
      case Row::kHat: {
        title = Value(Row::kHat);
        const HatChoice* hat = HatOf(edit_.hat);
        if (hat) {
          status = hat->bonuses;
          picture = hat->picture;
        }
        text = subject_.hats.empty() ? (german_ ? "Noch keine H\xC3\xBCte da: Sie kommen, sobald ein Spiel lief."
                                                : T("No hats yet: they come once a game has run."))
               : edit_.hat > 45      ? (german_ ? "Ein Spiel, das \xC3\xA4lter ist als der Hut, zeigt ihn nicht." : T("A game older than the hat doesn't show it."))
                                     : std::string();
        break;
      }
      case Row::kNickname:
        title = Value(Row::kNickname);
        text = german_ ? "Der Name \xC3\xBC" "ber der Figur im Spiel, h\xC3\xB6" "chstens 15 Zeichen." : T("The name over the figure in the game, 15 letters at most.");
        break;
      case Row::kHeroic:
        title = german_ ? "Heroische Herausforderungen" : T("Heroic Challenges");
        status = Value(Row::kHeroic);
        text = german_ ? "Die 32 aus Spyro's Adventure und die 24 aus Giants, mit ihren Boni. Stufe, Gold und Hut bleiben."
                       : T("The 32 of Spyro's Adventure and the 24 of Giants, with their bonuses. Level, gold and hat stay.");
        break;
    }
  }
  // The line at the very bottom first: the rest gets what is left over it.
  const bool cheat = skylanders::portal::EditsProgress(file_.now(), edit_);  // hat and nickname alone don't
  const std::string foot = Changed() ? std::string(german_ ? "Noch nicht gespeichert. Davor wird die Figur gesichert." : T("Not saved yet. The figure is backed up first.")) +
                                           (!cheat ? "" : german_ ? " Danach z\xC3\xA4hlt sie in den Spielen als Cheat." : T(" After that it counts as a cheat in the games."))
                           : file_.can_undo() ? (german_ ? "Gespeichert. Die Sicherung liegt bereit." : T("Saved. The backup is there."))
                                              : std::string();
  float end = b.y - 16 * u;
  if (!foot.empty()) {
    end -= TextHeight(regular_, 16 * u, foot, w);
    Text(dl, regular_, 16 * u, {x, end}, Changed() ? kGold : kGreen, foot, w);
    dl->AddLine({x, end - 9 * u}, {x + w, end - 9 * u}, Rgba(120, 136, 184, 90), u);
    end -= 16 * u;
  }
  if (!picture.empty()) {
    if (const ImTextureID texture = LoadTexture(picture)) {
      const float s = 84 * u;
      if (y + s + 60 * u < end) {
        dl->AddImageRounded(texture, {(a.x + b.x - s) * 0.5f, y}, {(a.x + b.x + s) * 0.5f, y + s}, {0, 0}, {1, 1}, kWhite, 12 * u);
        y += s + 10 * u;
      }
    }
  }
  dl->PushClipRect({a.x, y - 4 * u}, {b.x, std::max(y, end)}, true);
  Text(dl, bold_, 22 * u, {x, y}, kWhite, title, w);
  y += TextHeight(bold_, 22 * u, title, w) + 6 * u;
  if (!status.empty()) {
    Text(dl, regular_, 17 * u, {x, y}, status_col, status, w);
    y += TextHeight(regular_, 17 * u, status, w) + 10 * u;
  }
  Text(dl, regular_, 17 * u, {x, y}, kDim, text, w);
  dl->PopClipRect();
}

// Every hat the games have left, with its picture, name and bonuses.
void FigureEditPage::DrawHats(ImDrawList* dl, float width, float height, float u) {
  const ImGuiIO& io = ImGui::GetIO();
  DrawPageTitle(dl, bold_, regular_, u, subject_.name, german_ ? "Hut w\xC3\xA4hlen" : T("Choose a hat"));
  const float left = 48 * u, top = 86 * u, bottom = PageBottom(height, u) - 50 * u, right = width - left;
  const int count = int(subject_.hats.size()) + 1;
  const int cols = std::max(3, int((right - left - 14 * u) / (92 * u)));
  const float cell = (right - left - 14 * u) / float(cols), side = std::min(76 * u, cell - 12 * u), row_h = side + 12 * u;
  const int rows = (count + cols - 1) / cols, visible = std::max(1, int((bottom - top) / row_h));
  const Way way = Pressed();
  if (way.left && hat_at_ > 0) --hat_at_;
  if (way.right && hat_at_ < count - 1) ++hat_at_;
  if (way.up && hat_at_ >= cols) hat_at_ -= cols;
  if (way.down) hat_at_ = hat_at_ / cols == rows - 1 ? hat_at_ : std::min(hat_at_ + cols, count - 1);
  const int page = visible * cols;
  if (Again(ImGuiKey_GamepadL1) || Again(ImGuiKey_Q) || Again(ImGuiKey_PageUp)) hat_at_ = std::max(hat_at_ - page, hat_at_ % cols);
  if (Again(ImGuiKey_GamepadR1) || Again(ImGuiKey_E) || Again(ImGuiKey_PageDown)) hat_at_ = std::min(hat_at_ + page, count - 1);
  const bool moved = way.left || way.right || way.up || way.down || hat_scroll_ == 0;
  const int wheel = io.MouseWheel > 0 ? -1 : io.MouseWheel < 0 ? 1 : 0;
  const int most = std::max(0, rows - visible);
  hat_scroll_ = std::clamp(hat_scroll_ + wheel, 0, most);
  if (!wheel && (moved || Again(ImGuiKey_GamepadL1) || Again(ImGuiKey_GamepadR1) || Again(ImGuiKey_Q) || Again(ImGuiKey_E) ||
                 Again(ImGuiKey_PageUp) || Again(ImGuiKey_PageDown))) {
    hat_scroll_ = std::clamp(hat_scroll_, std::max(0, hat_at_ / cols - visible + 1), std::max(0, hat_at_ / cols));
  }
  bool take = Accept();
  for (int i = hat_scroll_ * cols; i < std::min(count, (hat_scroll_ + visible) * cols); ++i) {
    const ImVec2 a{left + float(i % cols) * cell, top + float(i / cols - hat_scroll_) * row_h}, b{a.x + side, a.y + side};
    if (Inside(io.MousePos, a, b)) {
      if (io.MouseDelta.x != 0 || io.MouseDelta.y != 0) hat_at_ = i;
      if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        hat_at_ = i;
        take = true;
      }
    }
    const HatChoice* hat = i ? &subject_.hats[size_t(i - 1)] : nullptr;
    const bool chosen = i == hat_at_, worn = (hat ? hat->number : 0) == edit_.hat;
    if (chosen) dl->AddRectFilled({a.x - 4 * u, a.y - 4 * u}, {b.x + 4 * u, b.y + 4 * u}, Rgba(255, 204, 64, 60), 14 * u);
    dl->AddRectFilled(a, b, Rgba(20, 30, 70, 235), 10 * u);
    const ImTextureID texture = hat && !hat->picture.empty() ? LoadTexture(hat->picture) : ImTextureID{};
    if (texture) {
      dl->AddImageRounded(texture, a, b, {0, 0}, {1, 1}, kWhite, 10 * u);
    } else if (hat) {
      Text(dl, regular_, 13 * u, {a.x + 6 * u, a.y + 6 * u}, kDim, hat->name, side - 10 * u);
    } else {
      const std::string none = german_ ? "Keiner" : T("None", "Keiner");
      Text(dl, bold_, 17 * u, {(a.x + b.x - TextWidth(bold_, 17 * u, none)) * 0.5f, (a.y + b.y - 17 * u) * 0.5f}, kWhite, none);
    }
    dl->AddRect(a, b, chosen ? kGold : worn ? kGreen : kEdge, 10 * u, 0, (chosen ? 3.0f : 1.5f) * u);
  }
  if (most > 0) {
    const float x = right - 4 * u, y0 = top, y1 = top + float(visible) * row_h - 12 * u, h = (y1 - y0) * float(visible) / float(rows);
    const float y = y0 + (y1 - y0 - h) * float(hat_scroll_) / float(most);
    dl->AddRectFilled({x, y0}, {x + 4 * u, y1}, Rgba(120, 136, 184, 60), 2 * u);
    dl->AddRectFilled({x, y}, {x + 4 * u, y + h}, Rgba(150, 162, 198), 2 * u);
  }
  const HatChoice* hat = hat_at_ ? &subject_.hats[size_t(hat_at_ - 1)] : nullptr;
  const std::string name = hat ? hat->name : (german_ ? "Kein Hut" : T("No hat"));
  Text(dl, bold_, 24 * u, {left, bottom + 10 * u}, kWhite, name);
  if (hat) {
    const float bx = left + TextWidth(bold_, 24 * u, name) + 20 * u;
    Text(dl, regular_, 18 * u, {bx, bottom + 14 * u}, kGold, Fit(regular_, 18 * u, hat->bonuses, right - bx));
  }
  if (take) {
    edit_.hat = hat ? hat->number : uint16_t(0);
    mode_ = Mode::kPage;
  } else if (Cancel()) {
    mode_ = Mode::kPage;
  }
  const ImVec2 foot = hint_bar_.Begin(dl, width, height, u);
  float hx = foot.x;
  DrawHint(dl, hx, foot.y, "A", Rgba(70, 170, 70), german_ ? "Aufsetzen" : T("Put on"));
  if (most > 0) DrawHint(dl, hx, foot.y, "LB/RB", Rgba(80, 90, 140), german_ ? "Seite" : T("Page"));
  DrawHint(dl, hx, foot.y, "B", Rgba(200, 60, 60), german_ ? "Zur\xC3\xBC" "ck" : T("Back"));
  hint_bar_.End(hx);
}

void FigureEditPage::DrawNickname(ImDrawList* dl, float width, float height, float u) {
  const float pw = std::min(760 * u, width - 96 * u), ph = 500 * u;
  const ImVec2 a{(width - pw) * 0.5f, std::max(20 * u, (height - ph) * 0.5f - 30 * u)};
  DrawQuestionPanel(dl, width, height, a, {a.x + pw, a.y + ph}, u);
  const float x = a.x + 28 * u, w = pw - 56 * u;
  Text(dl, bold_, 26 * u, {x, a.y + 22 * u}, kGold, german_ ? "Spitzname" : T("Nickname"));
  const NameEntry::Result result = name_entry_.Draw(dl, regular_, bold_, {x, a.y + 68 * u}, w, 400 * u, u, german_);
  if (result == NameEntry::Result::kDone) {
    if (sp::NicknameFits(name_entry_.name())) {
      edit_.nickname = name_entry_.name();
      mode_ = Mode::kPage;
    } else {
      Say(NoticeKind::kInfo, german_ ? "Ein Zeichen davon kennt das Spiel nicht." : T("The game doesn't know one of these letters."));
    }
  } else if (result == NameEntry::Result::kCancel) {
    mode_ = Mode::kPage;
  }
  const ImVec2 foot = hint_bar_.Begin(dl, width, height, u);
  float hx = foot.x;
  for (const NameEntry::Hint& hint : NameEntry::Hints(german_)) DrawHint(dl, hx, foot.y, hint.button, hint.col, hint.label, hint.key);
  DrawHint(dl, hx, foot.y, "B", Rgba(200, 60, 60), german_ ? "Abbrechen" : T("Cancel"));
  hint_bar_.End(hx);
  Tell(ImGui::GetForegroundDrawList(), width, u);
}

void FigureEditPage::DrawLeave(ImDrawList* dl, float width, float height, float u) {
  const ImGuiIO& io = ImGui::GetIO();
  const float pw = std::min(760 * u, width - 96 * u), ph = 220 * u;
  const ImVec2 a{(width - pw) * 0.5f, (height - ph) * 0.5f};
  DrawQuestionPanel(dl, width, height, a, {a.x + pw, a.y + ph}, u);
  const float x = a.x + 28 * u, w = pw - 56 * u;
  Text(dl, bold_, 26 * u, {x, a.y + 20 * u}, kGold, german_ ? "\xC3\x84nderungen speichern?" : T("Save the changes?"));
  Text(dl, regular_, 20 * u, {x, a.y + 66 * u}, kWhite,
       german_ ? "Die Figur, wie sie jetzt ist, wird vorher gesichert." : T("The figure as it is now is backed up first."), w);
  const Way way = Pressed();
  if (way.left) leave_ = (leave_ + 2) % 3;
  if (way.right) leave_ = (leave_ + 1) % 3;
  const std::string labels[3] = {german_ ? "Speichern" : T("Save", "Speichern"), german_ ? "Verwerfen" : T("Don't save"), german_ ? "Weiter bearbeiten" : T("Keep editing")};
  const float bw = (w - 40 * u) / 3.0f, bh = 52 * u, by = a.y + ph - bh - 22 * u;
  bool go = Accept();
  for (int k = 0; k < 3; ++k) {
    const ImVec2 p{x + float(k) * (bw + 20 * u), by}, q{p.x + bw, p.y + bh};
    if (Inside(io.MousePos, p, q) && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
      leave_ = k;
      go = true;
    }
  }
  for (int k = 0; k < 3; ++k) {
    const ImVec2 p{x + float(k) * (bw + 20 * u), by}, q{p.x + bw, p.y + bh};
    DrawChoiceButton(dl, bold_, p, q, 22 * u, Fit(bold_, 22 * u, labels[k], bw - 24 * u), k == leave_, k == 1);
  }
  if (go && leave_ == 0) {
    Save();
    mode_ = Mode::kPage;
    if (!Changed()) open_ = false;  // it couldn't be saved: the page says why
  } else if (go && leave_ == 1) {
    open_ = false;
  } else if (go || Cancel()) {
    mode_ = Mode::kPage;
  }
  const ImVec2 foot = hint_bar_.Begin(dl, width, height, u);
  float hx = foot.x;
  DrawHint(dl, hx, foot.y, "A", Rgba(70, 170, 70), german_ ? "W\xC3\xA4hlen" : T("Choose"));
  DrawHint(dl, hx, foot.y, "B", Rgba(200, 60, 60), german_ ? "Weiter bearbeiten" : T("Keep editing"));
  hint_bar_.End(hx);
}

}  // namespace coreoflight
