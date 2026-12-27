#include "ds3_ui.h"
#include "game_font.h"
#include "launcher_style.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <thread>

#include "achievements.h"
#include "ds3_settings.h"
#include "figures_ui.h"
#include "game_settings.h"
#include "games.h"
#include "heading.h"
#include "hints.h"
#include "hub_settings.h"
#include "imgui.h"
#include "launcher_texts.h"
#include "nxe_art.h"
#include "platform.h"
#include "portal/data_folder.h"
#include "profiles.h"
#include "textures.h"

namespace coreoflight {
namespace {

ImU32 Rgba(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }

const ImU32 kGold = Rgba(255, 204, 64);
const ImU32 kWhite = Rgba(255, 255, 255);
const ImU32 kDim = Rgba(180, 190, 215);
const ImU32 kGreen = Rgba(110, 220, 110);
const ImU32 kRed = Rgba(240, 90, 90);
const ImU32 kLine = Rgba(226, 234, 248);

float TextWidth(ImFont* font, float size, const std::string& text) {
  return FontFor(font, text)->CalcTextSizeA(size, FLT_MAX, 0.0f, text.c_str()).x;
}

void Text(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, ImU32 col, const std::string& text, float wrap = 0.0f) {
  dl->AddText(FontFor(font, text), size, pos, col, text.c_str(), nullptr, wrap);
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

// A logo's plain ground cleared, so it stands on the card's own picture: from the edges inwards, as far as the colour hardly
// changes; the logo's rim there half see-through by how near the ground its colour is.
void ClearGround(Ds3Logo& logo) {
  const int w = logo.width, h = logo.height;
  if (w < 2 || h < 2 || logo.rgba.size() < size_t(w) * size_t(h) * 4) return;
  const auto apart = [&](const uint8_t* a, const uint8_t* b) {
    return std::max({std::abs(a[0] - b[0]), std::abs(a[1] - b[1]), std::abs(a[2] - b[2])});
  };
  const std::vector<uint8_t> from = logo.rgba;
  std::vector<int> ground(size_t(w) * size_t(h), -1);  // the edge pixel each cleared one came from
  std::vector<int> open;
  const auto start = [&](int x, int y) {
    const int i = y * w + x;
    if (ground[size_t(i)] < 0) ground[size_t(i)] = i, open.push_back(i);
  };
  for (int x = 0; x < w; ++x) start(x, 0), start(x, h - 1);
  for (int y = 0; y < h; ++y) start(0, y), start(w - 1, y);
  while (!open.empty()) {
    const int i = open.back();
    open.pop_back();
    logo.rgba[size_t(i) * 4 + 3] = 0;
    const int x = i % w, y = i / w, seed = ground[size_t(i)];
    for (const auto& [nx, ny] : {std::pair{x - 1, y}, {x + 1, y}, {x, y - 1}, {x, y + 1}}) {
      if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
      const int n = ny * w + nx;
      if (ground[size_t(n)] >= 0) continue;
      const int off = apart(&from[size_t(n) * 4], &from[size_t(seed) * 4]);
      if (off <= 26) {
        ground[size_t(n)] = seed;
        open.push_back(n);
      } else {
        logo.rgba[size_t(n) * 4 + 3] = uint8_t(std::min<int>(logo.rgba[size_t(n) * 4 + 3], std::min(255, off * 3)));
      }
    }
  }
}

std::string PlayKey(const Ds3Game& game) { return std::string("3ds:") + game.code; }

}  // namespace

void Ds3Screen::Init(ImFont* regular, ImFont* bold, bool german) {
  regular_ = regular;
  bold_ = bold;
  german_ = german;
  browser_.Init(regular, bold, german, true);
  browser_.SetFor3ds(true);
  settings_.Init(regular, bold, german);
}

void Ds3Screen::Open() {
  open_ = true;
  const HubSettings hub = LoadHubSettings();
  const std::string chosen = hub.ds3_folder;
  animations_ = hub.animations;
  // Nothing chosen yet: Downloads, or in a portable setup the portable folder (#213: the dumps of a portable setup
  // belong next to it, not on the PC's own drive).
  const std::filesystem::path portable = skylanders::PortableFolder();
  folder_ = !chosen.empty() ? FolderFromStored(chosen) : !portable.empty() ? portable : UserDownloadsDir();
  // Where the packages go (Ds3PackageFolder's parent), shown under the dump folder (#213).
  install_folder_ = GamesFolder() / "3DS";
  RefreshInstalled();
  MakeCards();
  StartScan();
  Ds3LookForUpdates();
}

void Ds3Screen::RefreshInstalled() {
  installed_.clear();
  set_up_.clear();
  play_seconds_.clear();
  last_saved_.clear();
  heroes_.clear();
  for (size_t i = 0; i < Ds3Games().size(); ++i) heroes_.push_back(FigurePicture(AllGames()[i].hero_id, AllGames()[i].hero_variant));
  const Profile profile = ActiveProfile();
  for (const Ds3Game& g : Ds3Games()) {
    play_seconds_.push_back(PlaySeconds(profile, PlayKey(g)));
    uint64_t newest = 0;
    std::error_code ec;
    for (std::filesystem::recursive_directory_iterator it(Ds3TitleFolder(g) / "savedata", ec), end; !ec && it != end; it.increment(ec)) {
      std::error_code file_ec;
      if (it->is_regular_file(file_ec)) newest = std::max(newest, PathFileTimeTicks(it->path()));
    }
    last_saved_.push_back(newest);
    installed_.push_back(InstalledDs3Version(g));
    set_up_.push_back(!installed_.back().empty() && Ds3SetUp(g));
  }
}

const Ds3Dump* Ds3Screen::DumpOf(int card) const {
  if (card < 0 || size_t(card) >= cards_.size()) return nullptr;
  const int dump = cards_[size_t(card)].dump;
  return dump >= 0 && size_t(dump) < dumps_.size() ? &dumps_[size_t(dump)] : nullptr;
}

// All five games, by year, each with its dump (a card per region when there are more); without one its card says so.
void Ds3Screen::MakeCards() {
  const size_t chosen = size_t(selected_) < cards_.size() ? cards_[size_t(selected_)].game : 0;
  const bool first = cards_.empty();
  cards_.clear();
  for (size_t g = 0; g < Ds3Games().size(); ++g) {
    bool any = false;
    for (size_t d = 0; d < dumps_.size(); ++d) {
      if (dumps_[d].game == g) cards_.push_back({g, int(d)}), any = true;
    }
    if (!any) cards_.push_back({g, -1});
  }
  selected_ = 0;
  for (size_t i = cards_.size(); i-- > 0;) {
    if (cards_[i].game == chosen) selected_ = int(i);
  }
  // At first, and while the chosen game has no dump: the first game that has one.
  if (first || !DumpOf(selected_)) {
    for (size_t i = cards_.size(); i-- > 0;) {
      if (cards_[i].dump >= 0) selected_ = int(i);
    }
  }
  lift_.assign(cards_.size(), 0.0f);
}

void Ds3Screen::OpenSettings() {
  const Ds3Dump* d = DumpOf(selected_);
  if (!d || installed_[d->game].empty()) {
    Say(german_ ? "Erst installieren, dann gibt es hier etwas einzustellen." : T("Install it first, then you can change its settings."), true);
    return;
  }
  const Ds3Game& g = Ds3Games()[d->game];
  const std::string newest = Ds3NewestVersion();
  const bool newer = installed_[d->game] != "?" && !newest.empty() && VersionLess(installed_[d->game], newest);
  settings_file_ = Ds3TitleFolder(g) / "settings.ini";
  settings_loader_.SetReady(Ds3Settings(g, installed_[d->game], newer ? newest : std::string(), folder_, install_folder_));
  settings_.Open(std::string(german_ ? g.name_de : g.name_en) + " (3DS)", &settings_loader_, GameBackground(d->game));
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
    for (Ds3Dump& d : scan->dumps) ClearGround(d.logo);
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
  if (busy_ || started_) return;
  if (!DumpOf(selected_)) {  // as a game without its disc on the start screen
    browser_.Open(folder_);
    return;
  }
  if (install_.running()) {
    Say(german_ ? "Einen Moment, erst wird das Spiel fertig eingerichtet." : T("One moment, the game is being set up first."), true);
    return;
  }
  const Ds3Dump& d = *DumpOf(selected_);
  switch (NeedOf(d)) {
    case Need::kOtherRegion:
      Say(german_ ? "Bisher l\xC3\xA4uft nur die europ\xC3\xA4ische Fassung dieses Spiels."
                  : T("Only the European edition of this game runs so far."),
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
    started_key_ = PlayKey(Ds3Games()[d.game]);
    Say(german_ ? "Das Spiel startet ..." : T("The game is starting ..."), false);
  } else {
    Say(error, true);
  }
}

void Ds3Screen::UpdateSelected() {
  if (!DumpOf(selected_) || busy_ || started_ || install_.running()) return;
  const Ds3Dump& d = *DumpOf(selected_);
  if (NeedOf(d) == Need::kOtherRegion) {
    Say(german_ ? "Bisher l\xC3\xA4uft nur die europ\xC3\xA4ische Fassung dieses Spiels."
                : T("Only the European edition of this game runs so far."),
        true);
    return;
  }
  install_dump_ = d;
  start_after_ = false;
  install_.Start(d.game, &d, true, german_);
}

// A card as the start screen has them: the game's logo in the window, its Skylander, where it is from and how long it was
// played, then its state and its save above the medallion.
void Ds3Screen::DrawCard(ImDrawList* dl, const Card& card, ImVec2 a, ImVec2 b, bool on) {
  const Ds3Game& g = Ds3Games()[card.game];
  const Ds3Dump* d = card.dump >= 0 ? &dumps_[size_t(card.dump)] : nullptr;
  const float w = b.x - a.x, h = b.y - a.y, s = h / 420.0f, mid = a.x + w * 0.5f;
  const std::string name = german_ ? g.name_de : g.name_en;
  StoneCard stone;
  const bool framed = StoneCardAt(a, b, &stone);
  if (!framed) {
    DrawCardFrame(dl, a, b, 26 * s, s, on);
    stone.win_a = stone.clear_a = {a.x + 9 * s, a.y + 9 * s};
    stone.win_b = {b.x - 9 * s, a.y + 9 * s + w * 0.76f};
  }
  const ImVec2 wa = stone.win_a, wb = stone.win_b;
  // The logo: the Xbox 360 game's tile when its disc is set up (the same logo, sharper), else the one from the cartridge's banner
  // on the game's colour, else its name.
  const std::filesystem::path tile_file = GameTile(card.game);
  const ImTextureID tile = tile_file.empty() ? ImTextureID{} : LoadTexture(tile_file);
  DrawCardPicture(dl, stone, tile, GameColour(card.game), !d && tile);
  const char region_key = d && d->region ? d->region : '?';
  char key[40];
  std::snprintf(key, sizeof(key), "ds3logo:%zu:%c", card.game, region_key);
  if (!tile) {
    const ImTextureID logo =
        d && !d->logo.rgba.empty() ? LoadTextureRgba(key, d->logo.width, d->logo.height, d->logo.rgba) : ImTextureID{};
    if (logo) {
      const float lh = (wb.x - wa.x) * float(d->logo.height) / float(d->logo.width), ly = (wa.y + wb.y - lh) * 0.5f + 6 * s;
      dl->AddImage(logo, {wa.x, ly}, {wb.x, ly + lh});
    } else {
      const float room = (wb.x - wa.x) * 0.86f;
      float size = 34 * s;
      if (const float hw = HeadingWidth(size, name); hw > room) size *= room / hw;
      if (!DrawHeading(dl, {mid, (wa.y + wb.y - size) * 0.5f}, size, name, kHeadingLight, d ? 1.0f : 0.6f, 0.18f)) {
        const std::string fit = Fit(bold_, 24 * s, name, room);
        Text(dl, bold_, 24 * s, {mid - TextWidth(bold_, 24 * s, fit) * 0.5f, (wa.y + wb.y) * 0.5f - 13 * s}, d ? kWhite : kDim, fit);
      }
    }
  }
  if (framed) {
    DrawCardYear(dl, bold_, stone, s, g.year);
    DrawStoneFrame(dl, stone);
    if (on) DrawStoneLight(dl, stone, Rgba(255, 205, 90), kWhite, animations_ ? 0.5f + 0.5f * std::sin(float(ImGui::GetTime()) * 3.5f) : 1.0f);
  }
  // The game's hero as on the start screen, once a game has left its picture; else the cartridge's icon (48x48).
  float ty = wb.y + 18 * s;
  const float side = std::min(74 * s, b.y - 126 * s - ty - 4 * s);
  if (side >= 36 * s) {
    ImTextureID face = heroes_[card.game].empty() ? ImTextureID{} : LoadTexture(heroes_[card.game]);
    std::snprintf(key, sizeof(key), "ds3:%zu:%c", card.game, region_key);
    if (!face && d && !d->icon.empty()) face = LoadTextureRgba(key, 48, 48, d->icon);
    if (face) {
      const ImVec2 c{mid, ty + side * 0.5f};
      dl->AddCircleFilled(c, side * 0.5f + 7 * s, Rgba(16, 30, 64), 48);
      DrawRoundPicture(dl, face, c, side * 0.5f, d ? kWhite : Rgba(255, 255, 255, 90));
      ty += side + 14 * s;
    }
  }
  const std::string& installed = installed_[card.game];
  std::vector<std::string> lines;
  if (d) lines.push_back(std::string("Nintendo 3DS, ") + Ds3RegionName(d->region, german_));
  if (d && !installed.empty()) {
    const uint64_t minutes = play_seconds_[card.game] / 60, hours = minutes / 60;
    char line[64];
    if (!play_seconds_[card.game]) {
      std::snprintf(line, sizeof(line), "%s", german_ ? "Noch nicht gespielt" : T("Not played yet"));
    } else if (hours) {
      std::snprintf(line, sizeof(line), german_ ? "Gespielt %llu Std. %llu Min." : T("Played %llu h %llu min"), (unsigned long long)hours,
                    (unsigned long long)(minutes % 60));
    } else if (minutes) {
      std::snprintf(line, sizeof(line), german_ ? "Gespielt %llu Min." : T("Played %llu min"), (unsigned long long)minutes);
    } else {
      std::snprintf(line, sizeof(line), "%s", german_ ? "Gespielt < 1 Min." : T("Played < 1 min"));
    }
    lines.push_back(line);
  }
  // What a card needs before it can start.
  const Need need = d ? NeedOf(*d) : Need::kPackage;
  const bool this_one = d && install_.running() && install_dump_.game == d->game;
  const char* go = nullptr;
  if (on && !this_one) {
    go = !d                         ? (german_ ? "Ordner w\xC3\xA4hlen" : T("Pick the folder"))
         : need == Need::kPackage   ? (german_ ? "Installieren" : T("Install"))
         : need == Need::kSetup     ? (german_ ? "Einrichten" : T("Set up"))
                                    : nullptr;
  }
  const float lines_end = b.y - (go ? 146 : 96) * s;
  for (const std::string& line : lines) {
    if (ty + 18 * s > lines_end) break;
    const std::string fit = Fit(regular_, 16.5f * s, line, w - 36 * s);
    Text(dl, regular_, 16.5f * s, {mid - TextWidth(regular_, 16.5f * s, fit) * 0.5f, ty}, kLine, fit);
    ty += 21 * s;
  }
  const std::string newest = Ds3NewestVersion();
  const bool newer = !installed.empty() && installed != "?" && !newest.empty() && VersionLess(installed, newest);
  const std::string state =
      !d                             ? (german_ ? "Dump fehlt" : T("No dump yet"))
      : this_one                     ? (install_.setting_up() ? (german_ ? "Wird eingerichtet ..." : T("Setting up ..."))
                                                              : (german_ ? "Wird geladen ..." : T("Downloading ...")))
      : need == Need::kOtherRegion   ? (german_ ? "Nur die EU-Fassung l\xC3\xA4uft" : T("Only the EU edition runs"))
      : need == Need::kPackage       ? (german_ ? "Nicht installiert" : T("Not installed"))
      : need == Need::kSetup         ? (german_ ? "Noch nicht eingerichtet" : T("Not set up yet"))
      : newer                        ? (german_ ? "Bereit  \xC2\xB7  Update verf\xC3\xBC" "gbar" : T("Ready  \xC2\xB7  update available"))
                                     : (german_ ? "Bereit" : T("Ready"));
  const ImU32 state_col = need == Need::kOtherRegion && d ? kRed : need == Need::kNothing ? (newer ? kGold : kGreen) : this_one ? kWhite : kDim;
  Text(dl, regular_, 16.5f * s, {a.x + 30 * s, b.y - 88 * s}, state_col, Fit(regular_, 16.5f * s, state, w - 48 * s));
  if (d && last_saved_[card.game]) {
    const std::string when = (german_ ? "Zuletzt gespeichert " : T("Last saved ")) + FileTimeDate(last_saved_[card.game], german_);
    Text(dl, regular_, 13.5f * s, {a.x + 30 * s, b.y - 66 * s}, kLine, Fit(regular_, 13.5f * s, when, w - 48 * s));
  }
  if (go) DrawCardButton(dl, bold_, {mid, b.y - 142 * s}, b.x - a.x, s, go);
}

void Ds3Screen::Draw(float width, float height) {
  // The install, when it's done: its message, what is there now, and the start it was for.
  {
    std::string text;
    bool ok = false;
    if (install_.TakeResult(text, ok)) {
      RefreshInstalled();
      if (settings_.is_open()) settings_.ShowMessage(text);
      const bool start = ok && start_after_ && !busy_ && !started_;
      start_after_ = false;
      if (start) {
        std::string error;
        if (void* p = StartDs3Game(install_dump_, german_, error)) {
          started_ = p;
          started_key_ = PlayKey(Ds3Games()[install_dump_.game]);
          Say(german_ ? "Das Spiel startet ..." : T("The game is starting ..."), false);
        } else {
          Say(error, true);
        }
      } else {
        Say(text, !ok);
      }
    }
  }
  // X: the launcher's folder browser on top (pad and keyboard); what it chose becomes the folder.
  if (browser_.is_open()) {
    browser_.Draw(width, height);
    if (const std::filesystem::path chosen = browser_.TakeChosen(); !chosen.empty()) {
      TakeFolder(chosen);
      if (settings_.is_open()) {
        const std::string label = PathUtf8(std::filesystem::path(folder_).make_preferred());
        settings_.SetActionLabel(kDs3Folder, label, label);
      }
    }
    return;
  }
  // Y: a game's settings, the screen the Xbox 360 games have.
  if (settings_.is_open()) {
    settings_.Draw(width, height);
    // A corner chosen here counts, also when the small screen was dragged somewhere else in the game before.
    if (settings_.TakeSaved().contains("pip_corner") && !settings_file_.empty()) {
      WriteGameSetting(settings_file_, "", "pip_x", "int", "-1");
      WriteGameSetting(settings_file_, "", "pip_y", "int", "-1");
    }
    const std::string action = settings_.TakeAction();
    if (action == kDs3Folder) browser_.Open(folder_);
    if (action == kDs3Update) {
      UpdateSelected();
      settings_.ShowMessage(install_.running() ? (german_ ? "Wird geladen ..." : T("Downloading ...")) : message_);
    }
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
  if (!DrawSky(dl, width, height)) DrawBackdrop(dl, width, height, {});
  const char* title = german_ ? "3DS-Spiele" : T("3DS games");
  if (!DrawHeading(dl, {width * 0.5f, 34 * u}, 62 * u, title, kHeadingLight, 1.0f, 0.24f)) DrawPageTitle(dl, bold_, regular_, u, title);

  // The search, when it's done (for the folder still chosen).
  if (scan_ && scan_->done.load()) {
    if (scan_->folder == folder_) {
      dumps_ = std::move(scan_->dumps);
      MakeCards();
      if (report_count_) {
        char line[96];
        std::snprintf(line, sizeof(line), german_ ? "%d Spiel(e) gefunden." : T("%d game(s) found."), int(dumps_.size()));
        Say(line, dumps_.empty());
      }
    }
    scan_.reset();
    report_count_ = false;
  }
  const bool searching = scan_ != nullptr;

  auto pressed = [](ImGuiKey k) { return ImGui::IsKeyPressed(k, true); };
  auto once = [](ImGuiKey k) { return ImGui::IsKeyPressed(k, false); };
  const int n = int(cards_.size());
  if (once(ImGuiKey_Escape) || once(ImGuiKey_GamepadFaceRight)) open_ = false;
  if (pressed(ImGuiKey_LeftArrow) || pressed(ImGuiKey_GamepadDpadLeft) || pressed(ImGuiKey_GamepadLStickLeft)) selected_ = (selected_ + n - 1) % n;
  if (pressed(ImGuiKey_RightArrow) || pressed(ImGuiKey_GamepadDpadRight) || pressed(ImGuiKey_GamepadLStickRight)) selected_ = (selected_ + 1) % n;

  // The cards, laid out as on the start screen.
  const float gap = 22 * u, bar_top = PageBottom(height, u) + 6 * u;
  const float area_top = 138 * u, area_bottom = bar_top - 62 * u;  // under them the progress, or a message
  float card_w = std::min((width - 96 * u - gap * float(n - 1)) / float(n), 300 * u), card_h = card_w * 1.9f;
  if (const float room = area_bottom - area_top; room > 0 && card_h > room) {
    card_w *= room / card_h;
    card_h = room;
  }
  const float x0 = (width - card_w * float(n) - gap * float(n - 1)) * 0.5f, y0 = area_top + (area_bottom - area_top - card_h) * 0.5f;
  bool clicked = false;
  for (int i = 0; i < n; ++i) {
    const float x = x0 + float(i) * (card_w + gap);
    const bool over = Over({x, y0}, {x + card_w, y0 + card_h});
    if (over && (io.MouseDelta.x != 0 || io.MouseDelta.y != 0)) selected_ = i;
    if (over && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) selected_ = i, clicked = true;
    if (over && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) selected_ = i, OpenSettings();
    const float target = i == selected_ ? 1.0f : 0.0f;
    float& lift = lift_[size_t(i)];
    lift = animations_ ? lift + (target - lift) * std::min(1.0f, io.DeltaTime * 12.0f) : target;
    const float y = y0 - lift * 12 * u;
    DrawCard(dl, cards_[size_t(i)], {x, y}, {x + card_w, y + card_h}, i == selected_);
  }
  const Ds3Dump* chosen = DumpOf(selected_);
  const std::string installed = chosen ? installed_[chosen->game] : std::string(), newest = Ds3NewestVersion();
  const bool newer = !installed.empty() && installed != "?" && !newest.empty() && VersionLess(installed, newest);
  if (clicked || once(ImGuiKey_Enter) || once(ImGuiKey_Space) || once(ImGuiKey_GamepadFaceDown)) StartSelected();
  if (once(ImGuiKey_Tab) || once(ImGuiKey_GamepadFaceUp)) OpenSettings();
  if (newer && (once(ImGuiKey_U) || once(ImGuiKey_GamepadL1))) UpdateSelected();
  if (once(ImGuiKey_X) || once(ImGuiKey_GamepadFaceLeft)) browser_.Open(folder_);

  // Between the cards and the bar: the install's progress, the last message, or what to do without any dump.
  if (install_.running()) {
    const float bw = std::min(620 * u, width - 96 * u);
    const ImVec2 a{(width - bw) * 0.5f, bar_top - 24 * u};
    const float p = std::clamp(install_.progress(), 0.0f, 1.0f);
    const Ds3Game& g = Ds3Games()[install_dump_.game];
    const std::string name = german_ ? g.name_de : g.name_en;
    char line[160];
    if (install_.setting_up()) {
      std::snprintf(line, sizeof(line),
                    german_ ? "%s: Die Spieldateien werden aus deinem Dump gemacht ..." : T("%s: making the game files from your dump ..."),
                    name.c_str());
    } else {
      std::snprintf(line, sizeof(line), german_ ? "%s wird geladen ... %d %%" : T("Getting %s ... %d %%"), name.c_str(), int(p * 100));
    }
    Text(dl, bold_, 19 * u, {(width - TextWidth(bold_, 19 * u, line)) * 0.5f, a.y - 28 * u}, kWhite, line);
    dl->AddRectFilled(a, {a.x + bw, a.y + 12 * u}, Rgba(20, 30, 70, 220), 6 * u);
    dl->AddRectFilled(a, {a.x + bw * p, a.y + 12 * u}, kGold, 6 * u);
  } else {
    if (!message_.empty() && ImGui::GetTime() < message_until_) {
      DrawNotice(ImGui::GetForegroundDrawList(), bold_, regular_, {width - 40 * u, 18 * u}, true, std::min(560 * u, width - 80 * u), u,
                 message_bad_ ? NoticeKind::kBad : NoticeKind::kGood, message_);
    }
    const std::string line =
        !dumps_.empty()   ? std::string()
        : searching         ? (german_ ? "Suche die 3DS-Spiele ..." : T("Looking for the 3DS games ..."))
                            : folder_.empty()
            ? (german_ ? "W\xC3\xA4hle den Ordner mit Dumps deiner eigenen Module (.cci oder .3ds, europ\xC3\xA4ische Fassung)."
                       : T("Pick the folder with dumps of your own cartridges (.cci or .3ds, European edition)."))
            : (german_ ? "Lege Dumps deiner eigenen Module (.cci oder .3ds, europ\xC3\xA4ische Fassung) in den Ordner unten "
                         "oder w\xC3\xA4hle einen anderen."
                       : T("Put dumps of your own cartridges (.cci or .3ds, European edition) in the folder below or pick another one."));
    if (!line.empty()) {
      const float size = std::min(19 * u, 19 * u * (width - 130 * u) / std::max(1.0f, TextWidth(bold_, 19 * u, line)));
      const float w = TextWidth(bold_, size, line), y = bar_top - 42 * u;
      dl->AddRectFilled({(width - w) * 0.5f - 18 * u, y - 6 * u}, {(width + w) * 0.5f + 18 * u, y + size + 10 * u}, Rgba(14, 22, 54, 200), 16 * u);
      Text(dl, bold_, size, {(width - w) * 0.5f, y}, kWhite, line);
    }
  }

  const ImVec2 foot = hint_bar_.Begin(dl, width, height, u);
  float hx = foot.x;
  const float hy = foot.y, hs = hint_bar_.Size();
  const Need need = chosen ? NeedOf(*chosen) : Need::kOtherRegion;
  hx = Hint(dl, bold_, hs, {hx, hy}, "A", Rgba(70, 170, 70),
            !chosen                  ? (german_ ? "Ordner w\xC3\xA4hlen" : T("Pick the folder"))
            : need == Need::kPackage ? (german_ ? "Installieren" : T("Install"))
            : need == Need::kSetup   ? (german_ ? "Einrichten" : T("Set up"))
                                     : (german_ ? "Starten" : T("Play")));
  if (!installed.empty()) hx = Hint(dl, bold_, hs, {hx, hy}, "Y", Rgba(220, 180, 40), german_ ? "Spiel einstellen" : T("Game settings"), "Tab");
  if (newer) hx = Hint(dl, bold_, hs, {hx, hy}, "LB", Rgba(80, 90, 140), german_ ? "Aktualisieren" : T("Update"), "U");
  if (chosen) hx = Hint(dl, bold_, hs, {hx, hy}, "X", Rgba(50, 120, 220), german_ ? "Ordner w\xC3\xA4hlen" : T("Pick the folder"), "X");
  hx = Hint(dl, bold_, hs, {hx, hy}, "B", Rgba(200, 60, 60), german_ ? "Zur\xC3\xBC" "ck" : T("Back"));
  hint_bar_.End(hx);
  // Where the dumps are looked for (#213), small under the bar as the launcher's version on the start screen; where the games
  // go is in their settings.
  if (!folder_.empty()) {
    const std::string where = FitStart(regular_, 12.5f * u, PathUtf8(std::filesystem::path(folder_).make_preferred()), width * 0.6f);
    const std::string corner = (german_ ? "Dumps aus " : T("Dumps from ")) + where;
    Text(dl, regular_, 12.5f * u, {width - 52 * u - TextWidth(regular_, 12.5f * u, corner), height - 26 * u}, Rgba(170, 190, 225, 190), corner);
  }
  ImGui::End();
}

}  // namespace coreoflight
