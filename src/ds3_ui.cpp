#include "ds3_ui.h"
#include "launcher_style.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <thread>

#include "game_settings.h"
#include "games.h"
#include "heading.h"
#include "hints.h"
#include "hub_settings.h"
#include "imgui.h"
#include "nxe_art.h"
#include "platform.h"
#include "portal/data_folder.h"
#include "textures.h"

namespace coreoflight {
namespace {

ImU32 Rgba(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }

const ImU32 kGold = Rgba(255, 204, 64);
const ImU32 kWhite = Rgba(255, 255, 255);
const ImU32 kDim = Rgba(180, 190, 215);
const ImU32 kPanel = Rgba(24, 30, 70, 235);
const ImU32 kEdge = Rgba(90, 100, 150);
const ImU32 kGreen = Rgba(120, 200, 90);
const ImU32 kRed = Rgba(240, 110, 110);

float TextWidth(ImFont* font, float size, const std::string& text) {
  return font->CalcTextSizeA(size, FLT_MAX, 0.0f, text.c_str()).x;
}

void Text(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, ImU32 col, const std::string& text, float wrap = 0.0f) {
  dl->AddText(font, size, pos, col, text.c_str(), nullptr, wrap);
}

bool Continuation(char c) { return (static_cast<unsigned char>(c) & 0xC0) == 0x80; }

// Shortens `text` at its end with "..." to fit `width`, a whole UTF-8 character at a time.
std::string Fit(ImFont* font, float size, std::string text, float width) {
  if (TextWidth(font, size, text) <= width) return text;
  while (!text.empty() && TextWidth(font, size, text + "...") > width) {
    while (!text.empty() && Continuation(text.back())) text.pop_back();
    if (!text.empty()) text.pop_back();
  }
  return text + "...";
}

// The same from the front, for a path: its end (the folder's own name) stays.
std::string FitStart(ImFont* font, float size, std::string text, float width) {
  if (TextWidth(font, size, text) <= width) return text;
  while (!text.empty() && TextWidth(font, size, "..." + text) > width) {
    text.erase(0, 1);
    while (!text.empty() && Continuation(text.front())) text.erase(0, 1);
  }
  return "..." + text;
}

// A hint: the controller button or the keyboard key (hints.h), and what it does; a click on it
// presses the button.
float Hint(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, const char* button, ImU32 col, const char* label,
           const char* key = nullptr) {
  const float x = pos.x + HintGlyph(dl, font, size, pos, button, col, key) + size * 0.4f;
  Text(dl, font, size, {x, pos.y}, kWhite, label);
  HintClickArea({pos.x - size * 0.2f, pos.y - size * 0.25f},
                {x + TextWidth(font, size, label) + size * 0.3f, pos.y + size * 1.3f}, button);
  return x + TextWidth(font, size, label) + size * 1.2f;
}

bool Over(ImVec2 a, ImVec2 b) {
  const ImVec2 m = ImGui::GetIO().MousePos;
  return m.x >= a.x && m.x < b.x && m.y >= a.y && m.y < b.y;
}

}  // namespace

void Ds3Screen::Init(ImFont* regular, ImFont* bold, bool german) {
  regular_ = regular;
  bold_ = bold;
  german_ = german;
  browser_.Init(regular, bold, german, true);
  browser_.SetFor3ds(true);
}

void Ds3Screen::Open() {
  open_ = true;
  const std::string chosen = LoadHubSettings().ds3_folder;
  // Nothing chosen yet: Downloads, or in a portable setup the portable folder (#213: the dumps of a portable setup
  // belong next to it, not on the PC's own drive).
  const std::filesystem::path portable = skylanders::PortableFolder();
  folder_ = !chosen.empty() ? FolderFromStored(chosen) : !portable.empty() ? portable : UserDownloadsDir();
  // Where the packages go (Ds3PackageFolder's parent), shown under the dump folder (#213).
  install_folder_ = GamesFolder() / "3DS";
  RefreshInstalled();
  StartScan();
  Ds3LookForUpdates();
}

void Ds3Screen::RefreshInstalled() {
  installed_.clear();
  set_up_.clear();
  for (const Ds3Game& g : Ds3Games()) {
    installed_.push_back(InstalledDs3Version(g));
    set_up_.push_back(!installed_.back().empty() && Ds3SetUp(g));
  }
}

Ds3Screen::Need Ds3Screen::NeedOf(const Ds3Dump& d) const {
  if (installed_.size() <= d.game || installed_[d.game].empty()) return d.supported() ? Need::kPackage : Need::kOtherRegion;
  if (set_up_[d.game]) return Need::kNothing;
  return d.supported() ? Need::kSetup : Need::kOtherRegion;
}

void Ds3Screen::StartScan() {
  // In the background: a big Downloads folder, a slow disk or a network share mustn't hold the
  // window still. A search still running for an older folder just ends unseen.
  auto scan = std::make_shared<Scan>();
  scan->folder = folder_;
  scan_ = scan;
  std::thread([scan] {
    scan->dumps = FindDs3Dumps(scan->folder);
    scan->done = true;
  }).detach();
}

void Ds3Screen::TakeFolder(const std::filesystem::path& folder) {
  folder_ = folder;
  WriteGameSetting(HubSettingsFile(), "Hub", "ds3_folder", "string", StoredFolder(folder_));
  report_count_ = true;
  StartScan();
}

void Ds3Screen::Say(const std::string& text, bool bad) {
  message_ = text;
  message_bad_ = bad;
  message_until_ = ImGui::GetTime() + 8.0;
}

void* Ds3Screen::TakeStartedProcess() {
  void* p = started_;
  started_ = nullptr;
  return p;
}

void Ds3Screen::StartSelected() {
  if (selected_ < 0 || size_t(selected_) >= dumps_.size() || busy_ || started_) return;
  if (install_.running()) {
    Say(german_ ? "Einen Moment, erst wird das Spiel fertig eingerichtet." : "One moment, the game is being set up first.", true);
    return;
  }
  const Ds3Dump& d = dumps_[size_t(selected_)];
  switch (NeedOf(d)) {
    case Need::kOtherRegion:
      Say(german_ ? "Bisher l\xC3\xA4uft nur die europ\xC3\xA4ische Fassung dieses Spiels."
                  : "Only the European edition of this game runs so far.",
          true);
      return;
    case Need::kPackage:
    case Need::kSetup:
      // Everything it needs, then the start (Draw, once the install is done).
      install_dump_ = d;
      start_after_ = true;
      install_.Start(d.game, &d, NeedOf(d) == Need::kPackage, german_);
      return;
    case Need::kNothing:
      break;
  }
  std::string error;
  if (void* p = StartDs3Game(d, german_, error)) {
    started_ = p;
    Say(german_ ? "Das Spiel startet ..." : "The game is starting ...", false);
  } else {
    Say(error, true);
  }
}

void Ds3Screen::UpdateSelected() {
  if (selected_ < 0 || size_t(selected_) >= dumps_.size() || busy_ || started_ || install_.running()) return;
  const Ds3Dump& d = dumps_[size_t(selected_)];
  if (NeedOf(d) == Need::kOtherRegion) {
    Say(german_ ? "Bisher l\xC3\xA4uft nur die europ\xC3\xA4ische Fassung dieses Spiels."
                : "Only the European edition of this game runs so far.",
        true);
    return;
  }
  install_dump_ = d;
  start_after_ = false;
  install_.Start(d.game, &d, true, german_);
}

void Ds3Screen::Draw(float width, float height) {
  // X: the launcher's folder browser on top (pad and keyboard); what it chose becomes the folder.
  if (browser_.is_open()) {
    browser_.Draw(width, height);
    if (const std::filesystem::path chosen = browser_.TakeChosen(); !chosen.empty()) TakeFolder(chosen);
    return;
  }
  ImGui::SetNextWindowPos({0, 0});
  ImGui::SetNextWindowSize({width, height});
  // "3ds", as LauncherUi::Draw names the screen: its slide-in finds the window by that name.
  ImGui::Begin("3ds", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground |
                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNav);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const ImGuiIO& io = ImGui::GetIO();
  const float u = UiScale(width, height);
  DrawBackdrop(dl, width, height, {});
  DrawPageTitle(dl, bold_, regular_, u, german_ ? "3DS-Spiele" : "3DS games");

  // The search, when it's done (for the folder still chosen).
  if (scan_ && scan_->done.load()) {
    if (scan_->folder == folder_) {
      dumps_ = std::move(scan_->dumps);
      selected_ = std::clamp(selected_, 0, std::max(0, int(dumps_.size()) - 1));
      if (report_count_) {
        char line[96];
        std::snprintf(line, sizeof(line), german_ ? "%d Spiel(e) gefunden." : "%d game(s) found.", int(dumps_.size()));
        Say(line, dumps_.empty());
      }
    }
    scan_.reset();
    report_count_ = false;
  }
  const bool searching = scan_ != nullptr;
  // The install, when it's done: its message, what is there now, and the start it was for.
  {
    std::string text;
    bool ok = false;
    if (install_.TakeResult(text, ok)) {
      RefreshInstalled();
      const bool start = ok && start_after_ && !busy_ && !started_;
      start_after_ = false;
      if (start) {
        std::string error;
        if (void* p = StartDs3Game(install_dump_, german_, error)) {
          started_ = p;
          Say(german_ ? "Das Spiel startet ..." : "The game is starting ...", false);
        } else {
          Say(error, true);
        }
      } else {
        Say(text, !ok);
      }
    }
  }
  // The chosen card's game at the top right: its package version, or that it's missing; a newer one on GitHub.
  const int n_dumps = int(dumps_.size());
  const size_t game = n_dumps > 0 ? dumps_[size_t(std::clamp(selected_, 0, n_dumps - 1))].game : Ds3Games().size();
  const std::string installed = game < installed_.size() ? installed_[game] : std::string();
  const std::string newest = Ds3NewestVersion();
  const bool newer = !installed.empty() && installed != "?" && !newest.empty() && VersionLess(installed, newest);
  if (game < Ds3Games().size()) {
    const std::string line = installed.empty() ? (german_ ? "Noch nicht installiert" : "Not installed yet")
                                               : (german_ ? "Version " : "Version ") + installed;
    Text(dl, bold_, 20 * u, {width - 48 * u - TextWidth(bold_, 20 * u, line), 26 * u}, installed.empty() ? kGold : kDim, line);
    if (newer) {
      const std::string note = german_ ? newest + " ist da (Y)" : newest + " is out (Y)";
      Text(dl, regular_, 18 * u, {width - 48 * u - TextWidth(regular_, 18 * u, note), 50 * u}, kGreen, note);
    }
  }
  // Where the dumps are looked for, and where the games get installed (#213); cut at the front: the folder's own name
  // stays.
  const float left = 48 * u;
  {
    const std::string dumps = german_ ? "Dumps aus: " : "Dumps from: ";
    const std::string games = german_ ? "Installiert nach: " : "Installs to: ";
    const float label_w = std::max(TextWidth(regular_, 18 * u, dumps), TextWidth(regular_, 18 * u, games));
    const float path_w = width - 2 * left - label_w;
    Text(dl, regular_, 18 * u, {left, 74 * u}, kDim, dumps);
    Text(dl, regular_, 18 * u, {left + label_w, 74 * u}, kDim, FitStart(regular_, 18 * u, PathUtf8(std::filesystem::path(folder_).make_preferred()), path_w));
    Text(dl, regular_, 18 * u, {left, 98 * u}, kDim, games);
    Text(dl, regular_, 18 * u, {left + label_w, 98 * u}, kDim,
         FitStart(regular_, 18 * u, PathUtf8(std::filesystem::path(install_folder_).make_preferred()), path_w));
  }

  auto pressed = [](ImGuiKey k) { return ImGui::IsKeyPressed(k, true); };
  auto once = [](ImGuiKey k) { return ImGui::IsKeyPressed(k, false); };
  const int n = int(dumps_.size());
  if (once(ImGuiKey_Escape) || once(ImGuiKey_GamepadFaceRight)) open_ = false;
  if (n > 0 && (pressed(ImGuiKey_LeftArrow) || pressed(ImGuiKey_GamepadDpadLeft) || pressed(ImGuiKey_GamepadLStickLeft))) {
    selected_ = std::max(0, selected_ - 1);
  }
  if (n > 0 && (pressed(ImGuiKey_RightArrow) || pressed(ImGuiKey_GamepadDpadRight) || pressed(ImGuiKey_GamepadLStickRight))) {
    selected_ = std::min(n - 1, selected_ + 1);
  }
  if (n > 0 && (once(ImGuiKey_Enter) || once(ImGuiKey_GamepadFaceDown))) StartSelected();
  if (n > 0 && (once(ImGuiKey_Y) || once(ImGuiKey_GamepadFaceUp))) UpdateSelected();
  if (once(ImGuiKey_X) || once(ImGuiKey_GamepadFaceLeft)) browser_.Open(folder_);

  // The cards, as on the start screen: one per dump with the game's own logo and icon, the region, whether it can run.
  // Without any dump the five games as dim cards, and under them what to do.
  const float top = 130 * u, bar_top = PageBottom(height, u) + 6 * u;
  const int cards = n > 0 ? n : int(Ds3Games().size());
  const float gap = 26 * u;
  const float card_w = std::min(262 * u, (width - 2 * left - gap * float(cards - 1)) / float(cards));
  const float room = bar_top - top - (n > 0 ? 56 * u : 118 * u);  // under them the progress, or the hint
  const float card_h = std::min(card_w * 1.62f, room);
  float x = (width - card_w * float(cards) - gap * float(cards - 1)) * 0.5f;
  const float y = top + std::max(0.0f, (room - card_h) * 0.45f);
  for (int i = 0; i < cards; ++i, x += card_w + gap) {
    const Ds3Dump* d = n > 0 ? &dumps_[size_t(i)] : nullptr;
    const size_t game_index = d ? d->game : size_t(i);
    const Ds3Game& g = Ds3Games()[game_index];
    const ImVec2 a{x, y}, b{x + card_w, y + card_h};
    if (d && Over(a, b) && (io.MouseDelta.x != 0 || io.MouseDelta.y != 0)) selected_ = i;
    if (d && Over(a, b) && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
      selected_ = i;
      StartSelected();
    }
    const bool on = d && i == selected_;
    const float s = card_w / 262.0f, mid = x + card_w * 0.5f;
    StoneCard stone;
    const bool framed = StoneCardAt(a, b, &stone);
    if (!framed) {
      DrawCardFrame(dl, a, b, 24 * u, u, on);
      stone.win_a = {a.x + 9 * s, a.y + 9 * s};
      stone.win_b = {b.x - 9 * s, a.y + 9 * s + card_w * 0.5f};
    }
    const ImVec2 wa = stone.win_a, wb = stone.win_b;
    const char region_key = d && d->region ? d->region : '?';
    char key[40];
    std::snprintf(key, sizeof(key), "ds3logo:%zu:%c", game_index, region_key);
    const ImTextureID logo =
        d && !d->logo.rgba.empty() ? LoadTextureRgba(key, d->logo.width, d->logo.height, d->logo.rgba) : ImTextureID{};
    const std::string name = german_ ? g.name_de : g.name_en;
    if (logo) {
      // The logo stands on a plain colour; the window above and below it goes on in the one of its edge there.
      const uint8_t* c = &d->logo.rgba[size_t(d->logo.width / 2) * 4];
      const uint8_t* e = c + size_t(d->logo.width) * size_t(d->logo.height - 1) * 4;
      dl->AddRectFilled(wa, {wb.x, (wa.y + wb.y) * 0.5f}, Rgba(c[0], c[1], c[2]));
      dl->AddRectFilled({wa.x, (wa.y + wb.y) * 0.5f}, wb, Rgba(e[0], e[1], e[2]));
      const float lh = (wb.x - wa.x) * float(d->logo.height) / float(d->logo.width);
      const float ly = std::max(wa.y, (wa.y + wb.y - lh) * 0.5f + 5 * s), shown = std::min(1.0f, (wb.y - ly) / lh);
      dl->AddImage(logo, {wa.x, ly}, {wb.x, ly + lh * shown}, {0, 0}, {1, shown});
    } else {
      dl->AddRectFilledMultiColor(wa, wb, Rgba(34, 58, 108), Rgba(34, 58, 108), Rgba(18, 30, 62), Rgba(18, 30, 62));
      const float name_room = (wb.x - wa.x) * 0.86f;
      float size = 30 * s;
      if (const float w = HeadingWidth(size, name); w > name_room) size *= name_room / w;
      if (!DrawHeading(dl, {mid, (wa.y + wb.y - size) * 0.5f}, size, name, kHeadingLight, d ? 1.0f : 0.6f, 0.18f)) {
        const std::string fit = Fit(bold_, 22 * s, name, name_room);
        Text(dl, bold_, 22 * s, {mid - TextWidth(bold_, 22 * s, fit) * 0.5f, (wa.y + wb.y) * 0.5f - 12 * s}, d ? kWhite : kDim, fit);
      }
    }
    if (framed) {
      DrawStoneFrame(dl, stone);
      if (on) DrawStoneLight(dl, stone, Rgba(255, 205, 90), kWhite, 0.5f + 0.5f * std::sin(float(ImGui::GetTime()) * 3.5f));
    }
    // Under the window: the dump's own icon (48x48) in a round frame, the region and year, the state above the medallion.
    const float state_y = framed ? stone.BottomY(0.866f) - 18 * s : b.y - 40 * s;
    float ty = wb.y + 16 * s;
    if (d) {
      std::snprintf(key, sizeof(key), "ds3:%zu:%c", game_index, region_key);
      const float r = std::min(37 * s, (state_y - ty - 40 * s) * 0.5f);
      if (const ImTextureID t = r > 14 * s ? LoadTextureRgba(key, 48, 48, d->icon) : ImTextureID{}) {
        dl->AddCircleFilled({mid, ty + r}, r + 6 * s, Rgba(16, 30, 64), 48);
        DrawRoundPicture(dl, t, {mid, ty + r}, r, kWhite);
        ty += 2 * r + 12 * s;
      }
    }
    char sub[64];
    const char* region = d ? Ds3RegionName(d->region, german_) : "";
    std::snprintf(sub, sizeof(sub), "%s%s%d", region, *region ? ", " : "", g.year);
    if (ty + 20 * s < state_y) Text(dl, regular_, 17 * s, {mid - TextWidth(regular_, 17 * s, sub) * 0.5f, ty}, kDim, sub);
    const Need need = d ? NeedOf(*d) : Need::kNothing;
    const bool this_one = d && install_.running() && install_dump_.game == d->game;
    const std::string state =
        !d                             ? (german_ ? "Dump fehlt" : "No dump yet")
        : this_one                     ? (install_.setting_up() ? (german_ ? "Wird eingerichtet ..." : "Setting up ...")
                                                                : (german_ ? "Wird geladen ..." : "Downloading ..."))
        : need == Need::kOtherRegion   ? (german_ ? "Nur EU-Fassung" : "Europe only")
        : need == Need::kPackage       ? (german_ ? "Installieren" : "Install")
        : need == Need::kSetup         ? (german_ ? "Einrichten" : "Set up")
                                       : (german_ ? "Bereit" : "Ready");
    const ImU32 state_col = !d                           ? kDim
                            : this_one                   ? kWhite
                            : need == Need::kOtherRegion ? kRed
                            : need == Need::kNothing     ? kGreen
                                                         : kGold;
    Text(dl, bold_, 18 * s, {mid - TextWidth(bold_, 18 * s, state) * 0.5f, state_y}, state_col, state);
  }
  if (n == 0) {
    const std::string head = searching ? (german_ ? "Suche die 3DS-Spiele ..." : "Looking for the 3DS games ...")
                                       : (german_ ? "Hier sind noch keine 3DS-Spiele." : "No 3DS games here yet.");
    const float hint_y = y + card_h + 16 * u;
    Text(dl, bold_, 22 * u, {(width - TextWidth(bold_, 22 * u, head)) * 0.5f, hint_y}, kWhite, head);
    if (!searching) {
      const std::string lines[2] = {
          german_ ? "Lege Dumps deiner eigenen Module (.cci oder .3ds, die europ\xC3\xA4ische Fassung) in den Ordner oben"
                  : "Put dumps of your own cartridges (.cci or .3ds, the European edition) in the folder above",
          german_ ? "oder w\xC3\xA4hle mit X einen anderen. Gesucht wird auch zwei Ordner tief."
                  : "or pick another one with X. Folders two levels down count too."};
      for (int k = 0; k < 2; ++k) {
        const float size = std::min(19 * u, 19 * u * (width - 2 * left) / std::max(1.0f, TextWidth(regular_, 19 * u, lines[k])));
        Text(dl, regular_, size, {(width - TextWidth(regular_, size, lines[k])) * 0.5f, hint_y + (32 + 25 * float(k)) * u}, kDim, lines[k]);
      }
    }
  }

  // Above the hints: the install's progress, or the last message.
  if (install_.running()) {
    const float bw = std::min(620 * u, width - 2 * left);
    const ImVec2 a{(width - bw) * 0.5f, bar_top - 46 * u};
    const float p = std::clamp(install_.progress(), 0.0f, 1.0f);
    const Ds3Game& g = Ds3Games()[install_dump_.game];
    const std::string name = german_ ? g.name_de : g.name_en;
    char line[160];
    if (install_.setting_up()) {
      std::snprintf(line, sizeof(line),
                    german_ ? "%s: die Spieldateien werden aus deinem Dump gemacht ..." : "%s: making the game files from your dump ...",
                    name.c_str());
    } else {
      std::snprintf(line, sizeof(line), german_ ? "%s wird geladen ... %d %%" : "Getting %s ... %d %%", name.c_str(), int(p * 100));
    }
    Text(dl, bold_, 19 * u, {a.x, a.y - 26 * u}, kWhite, line);
    dl->AddRectFilled(a, {a.x + bw, a.y + 12 * u}, Rgba(40, 50, 100), 6 * u);
    dl->AddRectFilled(a, {a.x + bw * p, a.y + 12 * u}, kGreen, 6 * u);
  } else if (!message_.empty() && ImGui::GetTime() < message_until_) {
    const float w = TextWidth(bold_, 19 * u, message_);
    Text(dl, bold_, 19 * u, {(width - w) * 0.5f, bar_top - 40 * u}, message_bad_ ? kRed : kGreen, message_);
  }

  const ImVec2 foot = hint_bar_.Begin(dl, width, height, u);
  float hx = foot.x;
  const float hy = foot.y, hs = hint_bar_.Size();
  if (n > 0) {
    const Need need = NeedOf(dumps_[size_t(std::clamp(selected_, 0, n - 1))]);
    hx = Hint(dl, bold_, hs, {hx, hy}, "A", Rgba(70, 160, 70),
              need == Need::kPackage ? (german_ ? "Installieren" : "Install")
              : need == Need::kSetup ? (german_ ? "Einrichten" : "Set up")
                                     : (german_ ? "Starten" : "Play"));
  }
  if (n > 0 && !installed.empty()) {
    hx = Hint(dl, bold_, hs, {hx, hy}, "Y", Rgba(220, 180, 40),
              newer ? (german_ ? "Aktualisieren" : "Update") : (german_ ? "Neu installieren" : "Reinstall"), "Y");
  }
  hx = Hint(dl, bold_, hs, {hx, hy}, "X", Rgba(50, 120, 220), german_ ? "Ordner w\xC3\xA4hlen" : "Pick folder", "X");
  hx = Hint(dl, bold_, hs, {hx, hy}, "B", Rgba(200, 60, 60), german_ ? "Zur\xC3\xBC" "ck" : "Back");
  hint_bar_.End(hx);
  ImGui::End();
}

}  // namespace coreoflight
