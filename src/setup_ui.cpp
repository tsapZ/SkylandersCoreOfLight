#include "setup_ui.h"
#include "game_font.h"
#include "launcher_style.h"
#include "hints.h"

#ifdef _WIN32
#include <windows.h>
#endif

#include <algorithm>
#include <cfloat>
#include <cstdio>
#include <mutex>
#include <optional>
#include <system_error>
#include <utility>

#include "game_settings.h"
#include "hub_settings.h"
#include "imgui.h"
#include "launcher_texts.h"
#include "nxe_art.h"
#include "platform.h"
#include "profiles.h"
#include "profiles_ui.h"  // DrawProfilePicture

namespace coreoflight {
namespace {

namespace fs = std::filesystem;

ImU32 Rgba(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }

const ImU32 kGold = Rgba(255, 204, 64);
const ImU32 kWhite = Rgba(255, 255, 255);
const ImU32 kDim = Rgba(180, 190, 215);
const ImU32 kPanel = Rgba(24, 30, 70, 235);
const ImU32 kEdge = Rgba(90, 100, 150);
const ImU32 kGreen = Rgba(110, 220, 110);
const ImU32 kRed = Rgba(240, 110, 110);

// What a game takes once installed (its exe and libraries, about 80 MB), and the room the disc
// import keeps free on top (disc_import.cpp kSpareBytes).
constexpr uint64_t kInstallBytes = 150ull << 20;
constexpr uint64_t kSpareBytes = 256ull << 20;

float TextWidth(ImFont* font, float size, const std::string& text) {
  return FontFor(font, text)->CalcTextSizeA(size, FLT_MAX, 0.0f, text.c_str()).x;
}

void Text(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, ImU32 col, const std::string& text,
          float wrap = 0.0f) {
  dl->AddText(FontFor(font, text), size, pos, col, text.c_str(), nullptr, wrap);
}

// `text` cut with "..." in front so it fits `width` (a long path keeps its end).
std::string FitStart(ImFont* font, float size, std::string text, float width) {
  if (TextWidth(font, size, text) <= width) return text;
  while (text.size() > 4 && TextWidth(font, size, "..." + text) > width) {
    size_t cut = 1;
    while (cut < text.size() && (static_cast<unsigned char>(text[cut]) & 0xC0) == 0x80) ++cut;
    text.erase(0, cut);
  }
  return "..." + text;
}

// `text` wrapped to `width`, cut with "..." at its end when it is higher than `height` (a sentence keeps its beginning).
std::string FitLines(ImFont* font, float size, std::string text, float width, float height) {
  const auto fits = [&](const std::string& t) { return FontFor(font, t)->CalcTextSizeA(size, FLT_MAX, width, t.c_str()).y <= height; };
  if (fits(text)) return text;
  while (text.size() > 4) {
    size_t end = text.size() - 1;
    while (end > 0 && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80) --end;
    text.resize(end);
    if (fits(text + "...")) break;
  }
  return text + "...";
}

// A hint: the controller button or the keyboard key (hints.h), and what it does.
float Hint(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, const char* button, ImU32 col,
           const std::string& label, const char* key = nullptr) {
  const float x = pos.x + HintGlyph(dl, font, size, pos, button, col, key) + size * 0.4f;
  Text(dl, font, size, {x, pos.y}, kWhite, label);
  HintClickArea({pos.x - size * 0.2f, pos.y - size * 0.25f}, {x + TextWidth(font, size, label) + size * 0.3f, pos.y + size * 1.3f},
                button);  // a click on it presses the button (hints.h)
  return x + TextWidth(font, size, label) + size * 1.2f;
}

std::string Utf8(const fs::path& p) {
  const std::u8string u8 = p.u8string();
  return std::string(u8.begin(), u8.end());
}

std::string Gigabytes(uint64_t bytes, bool german) {
  char text[32];
  std::snprintf(text, sizeof(text), "%.1f GB", double(bytes) / double(1ull << 30));
  std::string out = text;
  if (german) std::replace(out.begin(), out.end(), '.', ',');
  return out;
}

// Bytes free for this user on the drive `path` is on (its nearest existing folder), or nullopt.
std::optional<uint64_t> FreeBytes(fs::path path) { return FreeDiskBytes(path); }

bool Pressed(ImGuiKey key) { return ImGui::IsKeyPressed(key, true); }
bool Once(ImGuiKey key) { return ImGui::IsKeyPressed(key, false); }
bool Up() { return Pressed(ImGuiKey_UpArrow) || Pressed(ImGuiKey_GamepadDpadUp) || Pressed(ImGuiKey_GamepadLStickUp); }
bool Down() {
  return Pressed(ImGuiKey_DownArrow) || Pressed(ImGuiKey_GamepadDpadDown) || Pressed(ImGuiKey_GamepadLStickDown);
}
bool Left() {
  return Once(ImGuiKey_LeftArrow) || Once(ImGuiKey_GamepadDpadLeft) || Once(ImGuiKey_GamepadLStickLeft);
}
bool Right() {
  return Once(ImGuiKey_RightArrow) || Once(ImGuiKey_GamepadDpadRight) || Once(ImGuiKey_GamepadLStickRight);
}
bool Accept() { return Once(ImGuiKey_Enter) || Once(ImGuiKey_KeypadEnter) || Once(ImGuiKey_GamepadFaceDown); }
bool Back() { return Once(ImGuiKey_Escape) || Once(ImGuiKey_GamepadFaceRight); }

void Title(ImDrawList* dl, ImFont* bold, float u, const char* title) {
  DrawPageTitle(dl, bold, bold, u, title);
}

// A button row: the chosen one on the blue plate, its text gold.
void Button(ImDrawList* dl, ImFont* bold, float u, float x, float y, float w, const std::string& label, bool chosen,
            bool enabled = true) {
  DrawRow(dl, {x, y}, {x + w, y + 46 * u}, chosen && enabled);
  const ImU32 col = !enabled ? kDim : chosen ? kGold : kWhite;
  Text(dl, bold, 22 * u, {x + (w - TextWidth(bold, 22 * u, label)) * 0.5f, y + 10 * u}, col, label);
}

}  // namespace

void SetupScreen::Init(ImFont* regular, ImFont* bold, bool german) {
  regular_ = regular;
  bold_ = bold;
  german_ = german;
}

void SetupScreen::Open(bool ask_name, bool name_required) {
  open_ = true;
  page_ = Page::kWelcome;
  ask_name_ = ask_name;
  name_required_ = name_required;
  only_name_ = leave_after_name_ = only_discs_ = false;
  name_.clear();
  selected_ = 2;  // "Next": the hint for A says so, and on the row above it A changed the language
  rows_.assign(AllGames().size(), Row{});
  search_.reset();
  taken_ = 0;
  pending_disc_.clear();
  current_ = -1;
  stopping_ = false;
  job_ = {};
  FindGameFolders();
}

void SetupScreen::OpenDiscs() {
  Open();
  page_ = Page::kDiscs;
  selected_ = 0;
  only_discs_ = true;
}

bool SetupScreen::Mouse(int index, ImVec2 a, ImVec2 b) {
  const ImGuiIO& io = ImGui::GetIO();
  if (io.MousePos.x < a.x || io.MousePos.x >= b.x || io.MousePos.y < a.y || io.MousePos.y >= b.y) return false;
  // Only when it moves: a resting one would hold the choice against the controller.
  if (io.MouseDelta.x != 0 || io.MouseDelta.y != 0) selected_ = index;
  if (!ImGui::IsMouseClicked(ImGuiMouseButton_Left)) return false;
  selected_ = index;
  return true;
}

void SetupScreen::OpenForName() {
  Open(true, true);
  only_name_ = true;
  AskName(true);
}

void SetupScreen::AskName(bool leave_after) {
  page_ = Page::kName;
  leave_after_name_ = leave_after;
  name_missing_ = -1;
  name_entry_.Start(name_entry_.name());  // what was typed before going back
}

void SetupScreen::FindGameFolders() {
  folders_ = {std::filesystem::path()};
  folder_ = 0;
#ifdef _WIN32
  wchar_t windows[MAX_PATH] = L"";
  GetWindowsDirectoryW(windows, MAX_PATH);
  const std::wstring system_drive = std::filesystem::path(windows).root_name().wstring();
  const DWORD drives = GetLogicalDrives();
  for (int d = 0; d < 26; ++d) {
    if (!(drives & (1u << d))) continue;
    const std::wstring root = std::wstring(1, wchar_t(L'A' + d)) + L":\\";
    if (GetDriveTypeW(root.c_str()) != DRIVE_FIXED || root.substr(0, 2) == system_drive) continue;
    const std::filesystem::path dir = std::filesystem::path(root) / L"Skylanders Recompiled";
    // Only a drive the folder can go on: under Wine / Proton Z: is the Linux root, not writable.
    std::error_code ec;
    if (!std::filesystem::is_directory(dir, ec)) {
      const std::wstring probe = root + L"coreoflight-probe.tmp";
      const HANDLE file = CreateFileW(probe.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                      FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
      if (file == INVALID_HANDLE_VALUE) continue;
      CloseHandle(file);
    }
    folders_.push_back(dir);
  }
#else
  const std::string home = EnvVarUtf8("HOME");
  if (!home.empty()) {
    folders_.push_back(PathFromUtf8(home) / "Games" / "Skylanders Recompiled");
  }
#endif
  // One set before (an earlier setup, coreoflight.ini, --install_dir) is chosen, and kept.
  if (GamesFolderChosen()) {
    const auto it = std::find(folders_.begin(), folders_.end(), GamesFolder());
    if (it == folders_.end()) folders_.push_back(GamesFolder());
    folder_ = int(std::find(folders_.begin(), folders_.end(), GamesFolder()) - folders_.begin());
  }
}

void SetupScreen::ChooseGameFolder(int choice) {
  if (folders_.empty()) return;
  folder_ = (choice + int(folders_.size())) % int(folders_.size());
  const std::filesystem::path& dir = folders_[size_t(folder_)];
  SetInstallDir(dir);
  std::error_code ec;
  std::filesystem::create_directories(HubSettingsFile().parent_path(), ec);  // a first start: not there yet
  WriteGameSetting(HubSettingsFile(), "Hub", "games_dir", "string", StoredFolder(dir));
}

void SetupScreen::UseGamesFolder(const std::filesystem::path& dir) {
  auto it = std::find(folders_.begin(), folders_.end(), dir);
  if (it == folders_.end()) it = folders_.insert(folders_.end(), dir);
  folder_ = int(it - folders_.begin());
}

SetupScreen::Job SetupScreen::TakeJob() { return std::exchange(job_, Job{}); }
std::string SetupScreen::TakeLanguage() { return std::exchange(language_, {}); }
std::string SetupScreen::TakeName() { return std::exchange(name_, {}); }
bool SetupScreen::TakeFinished() { return std::exchange(finished_, false); }

// The discs the search has found since the last look: the first disc of each game, with its size.
void SetupScreen::TakeSearchResults() {
  if (!search_) return;
  std::vector<FoundDisc> found;
  {
    std::lock_guard lock(search_->mutex);
    for (; taken_ < search_->found.size(); ++taken_) found.push_back(search_->found[taken_]);
  }
  for (const FoundDisc& d : found) {
    // A disc chosen by hand comes back first (StartDiscSearch's `discs`), once its worker has read it.
    const bool picked = !pending_disc_.empty() && d.disc == pending_disc_;
    if (picked) pending_disc_.clear();
    if (d.unreadable) {
      if (picked) {
        message_ = NotADiscText(d.why, german_);
      }
      continue;
    }
    // Imaginators' PS3 disc isn't one to set up (its languages come later, in the settings).
    if (d.game < 0 || d.languages || size_t(d.game) >= rows_.size()) {
      if (picked) {
        if (const int other = GameForTitleId(d.title_id); other >= 0) {
          const Game& g = AllGames()[size_t(other)];
          message_ = german_ ? "Das ist " + std::string(g.name_de) + ", aber eine Fassung, die hier nicht l\xC3\xA4uft. Welche Discs gehen, steht auf der "
                               "GitHub-Seite des Spiels."
                             : texts::Fill(T("That's %s, but an edition that doesn't run here. The game's page on GitHub lists the discs that do."),
                                           {g.name_en});
        } else {
          message_ = german_ ? "Das ist keines der sechs Spiele." : T("That isn't one of the six games.");
        }
      }
      continue;
    }
    Row& r = rows_[size_t(d.game)];
    if (picked) {
      r.disc = d.disc;
      r.bytes = d.bytes;
      r.automatic = false;
      if (r.state != State::kReady) {
        r.state = State::kFound;
        r.chosen = true;
      }
      message_.clear();
      if (pick_for_ >= 0 && size_t(pick_for_) != size_t(d.game)) {
        const Game& g = AllGames()[size_t(d.game)];
        message_ = (german_ ? "Das ist die Disc von " : T("That is the disc of ")) +
                   std::string(german_ ? g.name_de : g.name_en) +
                   (german_ ? ": dort eingetragen." : T(": filled in there."));
      }
      selected_ = d.game;
      pick_for_ = -1;
      continue;
    }
    if (!r.disc.empty() || r.state == State::kReady) continue;
    r.disc = d.disc;
    r.bytes = d.bytes;
    r.state = State::kFound;
    r.chosen = true;
    r.automatic = true;
  }
}

void SetupScreen::AddDisc(const std::filesystem::path& disc) {
  // Dropped on the window before: on to the discs, the name first when there is none yet.
  if (page_ == Page::kWelcome && ask_name_) AskName(false);
  else if (page_ == Page::kWelcome) page_ = Page::kDiscs;
  if (page_ == Page::kName) leave_after_name_ = false;
  else if (page_ != Page::kDiscs) return;
  // Read by the search's worker, not here: its default.xex and whole tree can be large and slow, and
  // the look in the folder beside it then reuses this result instead of reading the disc again.
  message_.clear();
  pending_disc_ = disc;
  // The other games' discs are often next to it: its folder and the one above, one level down.
  const fs::path folder = disc.parent_path();
  const fs::path above = folder.has_relative_path() ? folder.parent_path() : folder;
  if (search_) search_->stop = true;
  search_ = StartDiscSearch({{above, 1}}, {disc});
  taken_ = 0;
  nearby_ = true;
}

void SetupScreen::Draw(float width, float height, const Launcher& launcher) {
  ImGui::SetNextWindowPos({0, 0});
  ImGui::SetNextWindowSize({width, height});
  ImGui::Begin("setup", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground |
                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus |
                   ImGuiWindowFlags_NoNav);
  // The games already there (installed, their disc checked): nothing to do for them.
  for (size_t i = 0; i < rows_.size() && launcher.found && i < launcher.found->size(); ++i) {
    const Found& f = (*launcher.found)[i];
    Row& r = rows_[i];
    if ((r.state == State::kNoDisc || r.state == State::kFound) && !f.exe.empty() &&
        f.disc.load() == DiscState::kMatches) {
      r.state = State::kReady;
      r.chosen = false;
    }
  }
  switch (page_) {
    case Page::kWelcome:
      DrawWelcome(width, height);
      break;
    case Page::kName:
      DrawName(width, height);
      break;
    case Page::kDiscs:
      TakeSearchResults();
      DrawDiscs(width, height, launcher);
      break;
    case Page::kWork:
    case Page::kDone:
      Advance(launcher);
      DrawWork(width, height, launcher);
      break;
  }
  ImGui::End();
}

void SetupScreen::DrawWelcome(float width, float height) {
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float u = UiScale(width, height);
  DrawBackdrop(dl, width, height, {});
  Title(dl, bold_, u, german_ ? "Willkommen" : T("Welcome"));
  const float left = 48 * u, wrap = std::min(width - 2 * left, 900 * u);
  Text(dl, regular_, 24 * u, {left, 92 * u}, kWhite,
       german_ ? "Hier spielst du alle sechs Skylanders-Spiele der Xbox 360 auf dem PC. Du w\xC3\xA4hlst deine Discs aus oder l\xC3\xA4sst den "
                 "PC danach durchsuchen. Core of Light zeigt, wie viel Platz sie brauchen, und richtet die Spiele ein. Das "
                 "dauert ein paar Minuten pro Spiel."
               : T("Here you play all six Xbox 360 Skylanders games on the PC. You choose your discs, or have the PC searched for "
                 "them. Core of Light shows how much room they need and sets the games up. That takes a few minutes for each."),
       left + wrap);
  Text(dl, regular_, 20 * u, {left, 214 * u}, kDim,
       german_ ? "Du brauchst deine eigenen Discs. Ein PC-Laufwerk kann sie nicht lesen, eine Xbox 360 schon: Installiere das Spiel "
                 "dort auf einen USB-Stick und w\xC3\xA4hl es hier aus. Eine ISO (eine Datei mit der ganzen Disc) oder ein entpackter "
                 "Ordner geht auch."
               : T("You need your own discs. A PC drive can't read them, an Xbox 360 can: install the game there to a USB drive and "
                 "choose it here. An ISO (one file with the whole disc) or an unpacked folder works too."),
       left + wrap);
  // The language, left / right.
  const float y = 286 * u;
  const std::string label = german_ ? "Sprache" : T("Language");
  Text(dl, bold_, 24 * u, {left, y + 9 * u}, kWhite, label);
  const float bx = left + 260 * u;
  bool clicked = Mouse(0, {bx, y}, {bx + 200 * u, y + 46 * u});
  Button(dl, bold_, u, bx, y, 200 * u, "<  " + (german_ ? "Deutsch" : texts::Language().empty() ? "English" : texts::OwnName(texts::Language())) + "  >", selected_ == 0);
  // Where the saves and figures go (the owner's call, 2026-10-24): one folder for every game,
  // Documents\Skylanders unless another is picked here (A: the folder browser).
  {
    const float dy = y + 70 * u;
    Text(dl, bold_, 24 * u, {left, dy + 9 * u}, kWhite, german_ ? "Spielst\xC3\xA4nde" : T("Game data"));
    std::string en, de;
    DataFolderLabels(en, de);
    const std::string where = german_ ? de : T(en, de);
    const float w = std::min(width - bx - left, 760 * u);
    clicked = Mouse(1, {bx, dy}, {bx + w, dy + 46 * u}) || clicked;
    // Shortened at the front in the font the button draws with (a long path ran past it).
    Button(dl, bold_, u, bx, dy, w, FitStart(bold_, 22 * u, where, w - 48 * u), selected_ == 1);
    Text(dl, regular_, 18 * u, {bx, dy + 58 * u}, kDim,
         german_ ? "Spielst\xC3\xA4nde, Erfolge und Figuren aller Spiele."
                 : T("Saves, achievements and figures of every game."));
  }
  const std::string next = ask_name_ ? (german_ ? "Weiter: dein Name" : T("Next: your name"))
                                     : (german_ ? "Weiter: deine Discs" : T("Next: your discs"));
  clicked = Mouse(2, {left, y + 180 * u}, {left + 380 * u, y + 226 * u}) || clicked;
  Button(dl, bold_, u, left, y + 180 * u, 380 * u, next, selected_ == 2);
  if (Up() && selected_ > 0) --selected_;
  if (Down() && selected_ < 2) ++selected_;
  const bool accept = Accept() || clicked;
  if (selected_ == 0 && (Left() || Right() || accept)) {
    const std::vector<std::string> all = texts::Languages();
    const std::string now = german_ ? "german" : texts::Language().empty() ? "english" : texts::Language();
    const size_t at = size_t(std::find(all.begin(), all.end(), now) - all.begin());
    const std::string picked = all[(at + (Left() ? all.size() - 1 : 1)) % all.size()];
    german_ = picked == "german";
    SetMenuLanguage(picked);
    // Back on the language the system's gives (what "auto" showed): "auto" again, so the games set
    // up from here keep following the system's language, also a French one (#239, code review
    // 2026-12-13: a toggle there and back used to leave "english" for good).
    language_ = picked == MenuLanguage(HubSettings()) ? "auto" : picked;
  } else if (selected_ == 1 && accept) {
    job_ = {Job::Kind::kPickDataFolder, 0, {}};
  } else if (selected_ == 2 && accept) {
    if (ask_name_) {
      AskName(false);
    } else {
      page_ = Page::kDiscs;
      selected_ = 0;
    }
  }
  if (Back()) {
    // The discs can be skipped, the name can't.
    if (ask_name_ && name_required_) {
      AskName(true);
    } else {
      finished_ = true;
      open_ = false;
    }
  }
  const ImVec2 foot = hint_bar_.Begin(dl, width, height, u);
  float hx = foot.x;
  const float hy = foot.y, hs = hint_bar_.Size();
  hx = Hint(dl, bold_, hs, {hx, hy}, "A", Rgba(70, 160, 70),
            selected_ == 0   ? (german_ ? "Sprache wechseln" : T("Change language"))
            : selected_ == 1 ? (german_ ? "Anderer Ordner" : T("Another folder"))
                             : (german_ ? "Weiter" : T("Next")));
  hx = Hint(dl, bold_, hs, {hx, hy}, "B", Rgba(200, 60, 60), german_ ? "\xC3\x9C" "berspringen" : T("Skip"));
  hint_bar_.End(hx);
}

// The main profile's name (the owner, 2026-12-23): asked for once, at the very first start. The page never suggests one,
// and the name goes nowhere but into the profile (LauncherUi, from TakeName).
void SetupScreen::DrawName(float width, float height) {
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float u = UiScale(width, height);
  DrawBackdrop(dl, width, height, {});
  Title(dl, bold_, u, german_ ? "Dein Name" : T("Your name"));
  const float w = std::min(720 * u, width - 96 * u), x = (width - w) * 0.5f;
  const std::string about = german_ ? "So hei\xC3\x9Ft dein Profil. Jedes Profil hat eigene Spielst\xC3\xA4nde, eigene Figuren und einen "
                                      "eigenen Spielmodus."
                                    : T("This is the name of your profile. Each profile has its own saves, figures and game mode.");
  float y = 84 * u;
  // Without a name the line right above the field says so, not one at the bottom, away from where the player looks.
  const bool missing = name_missing_ >= 0 && ImGui::GetTime() - name_missing_ < 4.0;
  Text(dl, missing ? bold_ : regular_, 20 * u, {x, y}, missing ? kRed : kWhite,
       missing ? (german_ ? "Gib bitte einen Namen ein." : T("Please enter a name.")) : about, w);
  y += regular_->CalcTextSizeA(20 * u, FLT_MAX, w, about.c_str()).y + 14 * u;
  // Its picture so far, where there is room beside the keys.
  if (x > 200 * u) {
    const ImVec2 c{x * 0.5f, y + 60 * u};
    DrawProfilePicture(dl, ActiveProfile(), c, 60 * u);
    dl->AddCircle(c, 60 * u, kGold, 64, 2.5f * u);
  }
  const float note = PageBottom(height, u) - 30 * u;
  const NameEntry::Result result =
      name_entry_.Draw(dl, regular_, bold_, {x, y}, w, std::min(400 * u, note - 10 * u - y), u, german_);
  Text(dl, regular_, 18 * u, {x, note}, kDim,
       german_ ? "Name und Bild lassen sich sp\xC3\xA4ter unter Profile \xC3\xA4ndern."
               : T("You can change the name and the picture later under Profiles."));
  if (result == NameEntry::Result::kDone && name_entry_.name().empty()) {
    name_missing_ = ImGui::GetTime();
  } else if (result == NameEntry::Result::kDone) {
    name_ = name_entry_.name();
    ask_name_ = false;
    if (!leave_after_name_) {
      page_ = Page::kDiscs;
      selected_ = 0;
    } else {
      finished_ = !only_name_;  // with only the name asked for, the setup itself wasn't seen
      open_ = false;
    }
  } else if (result == NameEntry::Result::kCancel && !only_name_) {
    page_ = Page::kWelcome;
    selected_ = 2;
  }
  const ImVec2 foot = hint_bar_.Begin(dl, width, height, u);
  float hx = foot.x;
  const float hy = foot.y, hs = hint_bar_.Size();
  for (const NameEntry::Hint& hint : NameEntry::Hints(german_)) {
    hx = Hint(dl, bold_, hs, {hx, hy}, hint.button, hint.col, hint.label, hint.key);
  }
  if (!only_name_) hx = Hint(dl, bold_, hs, {hx, hy}, "B", Rgba(200, 60, 60), german_ ? "Zur\xC3\xBC" "ck" : T("Back"));
  hint_bar_.End(hx);
}

void SetupScreen::DrawDiscs(float width, float height, const Launcher& launcher) {
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float u = UiScale(width, height);
  DrawBackdrop(dl, width, height, {});
  Title(dl, bold_, u, german_ ? "Deine Discs" : T("Your discs"));
  const float left = 48 * u, right = width - 48 * u;
  // Nothing is looked for unasked (the owner, 2026-10-23): A on a game chooses its disc, then its
  // folder and the one above are looked through for the others; Y searches the whole PC.
  // How far the search is.
  {
    const int folders = search_ ? search_->folders.load() : 0, isos = search_ ? search_->isos.load() : 0,
              unpacked = search_ ? search_->unpacked.load() : 0;
    const bool done = search_ && search_->done;
    int games = 0;
    for (const Row& r : rows_) games += r.state != State::kNoDisc ? 1 : 0;
    char text[240];
    const std::string a = ButtonText("A", german_);
    if (!search_) {
      std::snprintf(text, sizeof(text),
                    german_ ? "%s auf einem Spiel: seine Disc w\xC3\xA4hlen (ISO oder entpackter Ordner). Die anderen sucht Core of Light dann im selben Ordner."
                            : T("%s on a game: choose its disc (ISO or unpacked folder). Core of Light then looks for the others in the same folder."),
                    a.c_str());
    } else if (done && nearby_) {
      std::snprintf(text, sizeof(text), german_ ? "Im selben Ordner gesucht: %d von 6 Spielen zugeordnet. Stimmt eines nicht, w\xC3\xA4hlt %s darauf eine andere Disc."
                                                : T("Searched the same folder: %d of 6 games filled in. If one is wrong, %s on it picks another disc."),
                    games, a.c_str());
    } else if (done) {
      std::snprintf(text, sizeof(text), german_ ? "Suche fertig: %d ISOs, %d entpackte Discs, %d von 6 Spielen gefunden"
                                                : T("Search done: %d ISOs, %d unpacked discs, %d of 6 games found"),
                    isos, unpacked, games);
    } else {
      std::snprintf(text, sizeof(text), german_ ? "Suche l\xC3\xA4uft ...  %d Ordner, %d ISOs, %d entpackte Discs"
                                                : T("Searching ...  %d folders, %d ISOs, %d unpacked discs"),
                    folders, isos, unpacked);
    }
    Text(dl, regular_, 20 * u, {left, 70 * u}, done || !search_ ? kDim : kGold, text);
  }
  // One row per game.
  const int n = int(rows_.size());
  // Six games and the folder row: a little lower than they'd like, so the button stays above the hints.
  const float row_h = 52 * u, top = 106 * u;
  bool clicked = false, clicked_box = false;
  for (int i = 0; i < n; ++i) {
    const Row& r = rows_[size_t(i)];
    const Game& g = AllGames()[size_t(i)];
    const float y = top + i * (row_h + 4 * u);
    const bool on_row = Mouse(i, {left, y}, {right, y + row_h});
    clicked_box = clicked_box || (on_row && r.state == State::kFound && ImGui::GetIO().MousePos.x < left + 52 * u);
    clicked = clicked || on_row;
    const bool chosen_row = selected_ == i;
    DrawRow(dl, {left, y}, {right, y + row_h}, chosen_row);
    // The check box: chosen to be set up.
    const float bx = left + 18 * u, by = y + row_h * 0.5f - 13 * u;
    if (r.state == State::kFound) {
      dl->AddRect({bx, by}, {bx + 26 * u, by + 26 * u}, kWhite, 5 * u, 0, 2.0f * u);
      if (r.chosen) dl->AddRectFilled({bx + 6 * u, by + 6 * u}, {bx + 20 * u, by + 20 * u}, kGold, 3 * u);
    }
    char year[8];
    std::snprintf(year, sizeof(year), "%d", g.year);
    Text(dl, bold_, 18 * u, {left + 60 * u, y + 4 * u}, kDim, year);
    Text(dl, bold_, 24 * u, {left + 60 * u, y + 20 * u}, kWhite, german_ ? g.name_de : g.name_en);
    const float sx = left + 360 * u;
    std::string state;
    ImU32 col = kDim;
    switch (r.state) {
      case State::kReady:
        state = german_ ? "Schon eingerichtet" : T("Already set up");
        col = kGreen;
        break;
      case State::kFound: {
        // the size first, the path in what is left (a long path keeps its end)
        const std::string size = Gigabytes(r.bytes, german_);
        col = r.chosen ? kWhite : kDim;
        Text(dl, bold_, 20 * u, {sx, y + 17 * u}, col, size);
        float px = sx + TextWidth(bold_, 20 * u, size) + 16 * u;
        if (r.automatic) {
          const std::string tag = german_ ? "automatisch erkannt" : T("found automatically");
          Text(dl, bold_, 16 * u, {px, y + 21 * u}, kGold, tag);
          px += TextWidth(bold_, 16 * u, tag) + 14 * u;
        }
        Text(dl, regular_, 18 * u, {px, y + 19 * u}, kDim, FitStart(regular_, 18 * u, Utf8(r.disc), right - px - 18 * u));
        break;
      }
      default:
        state = !search_ ? (german_ ? "Noch keine Disc" : T("No disc yet"))
                : search_->done ? (german_ ? "Keine Disc gefunden" : T("No disc found"))
                                : (german_ ? "Wird gesucht ..." : T("Looking ..."));
        if (!search_ || search_->done) {
          state += "  \xC2\xB7  " + ButtonText("A", german_) + (german_ ? ": Disc w\xC3\xA4hlen" : T(": choose its disc"));
        }
        break;
    }
    if (!state.empty()) {
      Text(dl, regular_, 20 * u, {sx, y + 17 * u}, col, FitStart(regular_, 20 * u, state, right - sx - 18 * u));
    }
  }
  // The room the chosen ones need, and what is free where they go. A game that is installed already stays in its folder,
  // which can be on another drive than the games folder: counted per drive, shown is the first one without the room.
  struct Drive {
    std::string name;
    uint64_t needed = 0;
    std::optional<uint64_t> free;
    bool Room() const { return !free || *free >= needed; }
  };
  std::vector<Drive> drives;
  for (size_t i = 0; i < rows_.size(); ++i) {
    if (!rows_[i].chosen) continue;
    const fs::path folder = launcher.found && i < launcher.found->size() && !(*launcher.found)[i].exe.empty()
                                ? (*launcher.found)[i].exe.parent_path()
                                : GamesFolder();
    const std::string name = Utf8(folder.root_name());
    auto it = std::find_if(drives.begin(), drives.end(), [&](const Drive& d) { return d.name == name; });
    if (it == drives.end()) it = drives.insert(drives.end(), Drive{name, kSpareBytes, FreeBytes(folder)});
    it->needed += rows_[i].bytes + kInstallBytes;
  }
  const auto full = std::find_if(drives.begin(), drives.end(), [](const Drive& d) { return !d.Room(); });
  const bool room = full == drives.end();
  const Drive shown = !room ? *full : drives.empty() ? Drive{} : drives.front();
  const uint64_t needed = shown.needed;
  const std::optional<uint64_t> free = shown.free;
  const std::string& drive = shown.name;
  {
    const float y = top + n * (row_h + 4 * u);
    clicked = Mouse(n, {left, y}, {right, y + row_h}) || clicked;
    const bool on = selected_ == n;
    DrawRow(dl, {left, y}, {right, y + row_h}, on);
    Text(dl, bold_, 22 * u, {left + 22 * u, y + 17 * u}, kWhite, german_ ? "Spiele-Ordner" : T("Games folder"));
    const bool standard = folder_ <= 0 || folders_.empty();
    const std::string where = (standard ? (german_ ? "Standard: " : T("Default: ")) : std::string()) + Utf8(GamesFolder());
    const std::optional<uint64_t> folder_free = FreeBytes(GamesFolder());
    const std::string room_text = folder_free ? "  \xC2\xB7  " + Gigabytes(*folder_free, german_) + (german_ ? " frei" : T(" free"))
                                              : std::string();
    const std::string value = (on && folders_.size() > 1 ? "<  " : "") + where + room_text + (on && folders_.size() > 1 ? "  >" : "");
    Text(dl, regular_, 20 * u, {left + 360 * u, y + 17 * u}, on ? kGold : kDim,
         FitStart(regular_, 20 * u, value, right - left - 380 * u));
  }
  const float sy = top + (n + 1) * (row_h + 4 * u) + 10 * u;
  if (needed) {
    const std::string text = (german_ ? "Braucht " : T("Needs ")) + Gigabytes(needed, german_) + "  \xC2\xB7  " +
                             (free ? (german_ ? "frei auf " : T("free on ")) + drive + " " + Gigabytes(*free, german_)
                                   : std::string());
    Text(dl, bold_, 22 * u, {left, sy}, room ? kGreen : kRed, text);
    if (!room) {
      Text(dl, regular_, 19 * u, {left, sy + 30 * u}, kRed,
           german_ ? "Nicht genug Platz: W\xC3\xA4hle weniger Spiele oder unter Spiele-Ordner ein anderes Laufwerk."
                   : T("Not enough room: choose fewer games, or another drive under Games folder."));
    }
  }
  int chosen = 0;
  for (const Row& r : rows_) chosen += r.chosen ? 1 : 0;
  const std::string go = chosen ? (german_ ? "Einrichten" : T("Set up"))
                                : (german_ ? "Ohne Disc weiter" : T("Continue without a disc"));
  const float go_y = sy + (room ? 44 : 64) * u;
  if (!message_.empty()) {  // two or three lines for why a file is no disc, level with the button
    const float mx = left + 340 * u, wrap = right - mx;
    const float lines = regular_->CalcTextSizeA(19 * u, FLT_MAX, wrap, message_.c_str()).y;
    Text(dl, regular_, 19 * u, {mx, std::max(go_y + 26 * u - lines * 0.5f, sy + 24 * u)}, kRed, message_, wrap);
  }
  clicked = Mouse(n + 1, {left, go_y}, {left + 320 * u, go_y + 46 * u}) || clicked;
  Button(dl, bold_, u, left, go_y, 320 * u, go, selected_ == n + 1, room);

  if (Up() && selected_ > 0) --selected_;
  if (Down() && selected_ < n + 1) ++selected_;
  if (selected_ == n && (Left() || Right())) ChooseGameFolder(folder_ + (Left() ? -1 : 1));
  if (Accept() || (clicked && !clicked_box)) {
    if (selected_ == n) {
      job_ = {Job::Kind::kPickFolder, 0, {}};  // any folder (left / right: the suggestions)
    } else if (selected_ < n) {
      if (rows_[size_t(selected_)].state != State::kReady) {
        job_ = {Job::Kind::kPickDisc, size_t(selected_), {}};
        pick_for_ = selected_;
        message_.clear();
      }
    } else if (room) {
      if (search_) search_->stop = true;
      if (!chosen) {
        finished_ = true;
        open_ = false;
      } else {
        for (Row& r : rows_) {
          if (r.chosen) r.state = State::kWaiting;
        }
        page_ = Page::kWork;
      }
    }
  }
  if ((Once(ImGuiKey_GamepadFaceLeft) || Once(ImGuiKey_X) || clicked_box) && selected_ < n) {  // on / off
    Row& r = rows_[size_t(selected_)];
    if (r.state == State::kFound) r.chosen = !r.chosen;
  }
  if (Once(ImGuiKey_GamepadFaceUp) || Once(ImGuiKey_Y)) {  // search again
    if (search_) search_->stop = true;
    for (Row& r : rows_) {
      if (r.state == State::kFound && r.automatic) r = Row{};
    }
    search_ = StartDiscSearch();
    taken_ = 0;
    nearby_ = false;
  }
  if (Back()) {
    if (only_discs_) {
      if (search_) search_->stop = true;
      open_ = false;
    } else {
      page_ = Page::kWelcome;
      selected_ = 2;
    }
  }
  const ImVec2 foot = hint_bar_.Begin(dl, width, height, u);
  float hx = foot.x;
  const float hy = foot.y, hs = hint_bar_.Size();
  hx = Hint(dl, bold_, hs, {hx, hy}, "A", Rgba(70, 160, 70),
            selected_ < n ? (german_ ? "Disc w\xC3\xA4hlen" : T("Choose its disc"))
            : selected_ == n ? (german_ ? "Anderer Ordner" : T("Another folder"))
                             : go);
  hx = Hint(dl, bold_, hs, {hx, hy}, "X", Rgba(60, 110, 220), german_ ? "An / aus" : T("On / off"));
  hx = Hint(dl, bold_, hs, {hx, hy}, "Y", Rgba(200, 170, 40), german_ ? "Ganzen PC durchsuchen" : T("Search the whole PC"));
  hx = Hint(dl, bold_, hs, {hx, hy}, "B", Rgba(200, 60, 60), german_ ? "Zur\xC3\xBC" "ck" : T("Back"));
  hint_bar_.End(hx);
}

// The queue: each chosen game installed (when it isn't) and its disc set up, one after the other.
// A step is handed to the launcher as a Job; its end is seen in the launcher's state.
void SetupScreen::Advance(const Launcher& launcher) {
  if (job_.kind != Job::Kind::kNone || page_ != Page::kWork || !launcher.found || !launcher.import) return;
  const std::vector<Found>& found = *launcher.found;
  if (current_ >= 0 && size_t(current_) < rows_.size() && size_t(current_) < found.size()) {
    Row& r = rows_[size_t(current_)];
    if (r.state == State::kInstalling) {
      if (launcher.installing) return;
      if (found[size_t(current_)].exe.empty()) {
        r.state = State::kFailed;
        r.note = launcher.install_note;
        if (r.note.empty()) {
          r.note = german_ ? "Das Spiel lie\xC3\x9F sich nicht installieren. Versuch es auf seiner Karte noch einmal."
                           : T("The game couldn't be installed. Try again on its card.");
        }
        current_ = -1;
      } else {
        r.state = State::kImporting;
        job_ = {Job::Kind::kImport, size_t(current_), r.disc};
        return;
      }
    } else if (r.state == State::kImporting) {
      const DiscImport::Phase phase = launcher.import->phase();
      if (launcher.import->running() || phase == DiscImport::Phase::kReading ||
          phase == DiscImport::Phase::kUnpacking) {
        return;
      }
      // A damaged copy is set up, but its row says so instead of "Ready to play".
      r.state = phase == DiscImport::Phase::kDone && !launcher.import->damaged() ? State::kDone : State::kFailed;
      r.note = launcher.import->message();
      current_ = -1;
    }
  }
  if (current_ >= 0) return;
  for (size_t i = 0; i < rows_.size() && i < found.size() && !stopping_; ++i) {
    Row& r = rows_[i];
    if (r.state != State::kWaiting) continue;
    // Its download isn't known yet, but GitHub is being asked: the row waits.
    if (found[i].exe.empty() && launcher.checking && (!launcher.setups || i >= launcher.setups->size() || (*launcher.setups)[i].empty())) return;
    current_ = int(i);
    if (found[i].exe.empty()) {
      if (!launcher.setups || i >= launcher.setups->size() || (*launcher.setups)[i].empty()) {
        r.state = State::kFailed;
        r.note = german_ ? "Keine Verbindung zu GitHub, deshalb l\xC3\xA4sst sich das Spiel nicht herunterladen. Pr\xC3\xBC" "f deine Internetverbindung und "
                           "versuch es auf seiner Karte noch einmal."
                         : T("No connection to GitHub, so the game can't be downloaded. Check your internet connection and try again on its card.");
        current_ = -1;
        continue;
      }
      r.state = State::kInstalling;
      job_ = {Job::Kind::kInstall, i, {}};
    } else {
      r.state = State::kImporting;
      job_ = {Job::Kind::kImport, i, r.disc};
    }
    return;
  }
  page_ = Page::kDone;
}

void SetupScreen::DrawWork(float width, float height, const Launcher& launcher) {
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float u = UiScale(width, height);
  DrawBackdrop(dl, width, height, {});
  const bool done = page_ == Page::kDone;
  Title(dl, bold_, u, done ? (german_ ? "Fertig" : T("Done")) : (german_ ? "Einrichten" : T("Setting up")));
  const float left = 48 * u, right = width - 48 * u;
  float y = 84 * u;
  int ok = 0, failed = 0;
  for (size_t i = 0; i < rows_.size(); ++i) {
    const Row& r = rows_[i];
    if (r.state != State::kWaiting && r.state != State::kInstalling && r.state != State::kImporting &&
        r.state != State::kDone && r.state != State::kFailed) {
      continue;
    }
    const Game& g = AllGames()[i];
    const float row_h = 62 * u;
    DrawRow(dl, {left, y}, {right, y + row_h}, int(i) == current_);
    Text(dl, bold_, 24 * u, {left + 20 * u, y + 17 * u}, kWhite, german_ ? g.name_de : g.name_en);
    const float sx = left + 340 * u;
    std::string state;
    ImU32 col = kDim;
    switch (r.state) {
      case State::kWaiting:
        state = stopping_ ? (german_ ? "Abgebrochen" : T("Stopped")) : (german_ ? "Wartet" : T("Waiting"));
        break;
      case State::kInstalling:
        state = german_ ? "Wird installiert ..." : T("Installing ...");
        col = kGold;
        break;
      case State::kImporting: {
        const float p = std::clamp(launcher.import ? launcher.import->progress() : 0.0f, 0.0f, 1.0f);
        char text[64];
        std::snprintf(text, sizeof(text), german_ ? "Disc wird eingelesen ...  %d %%" : T("Setting up the disc ...  %d %%"),
                      int(p * 100));
        state = text;
        col = kGold;
        const float bar_x = sx, bar_w = right - sx - 24 * u;
        dl->AddRectFilled({bar_x, y + 44 * u}, {bar_x + bar_w, y + 52 * u}, Rgba(40, 50, 100), 4 * u);
        dl->AddRectFilled({bar_x, y + 44 * u}, {bar_x + bar_w * p, y + 52 * u}, kGold, 4 * u);
        break;
      }
      case State::kDone:
        state = german_ ? "Bereit zum Spielen" : T("Ready to play");
        col = kGreen;
        ++ok;
        break;
      default:  // a sentence or two: two lines, and its beginning says what is wrong
        ++failed;
        Text(dl, regular_, 18 * u, {sx, y + 9 * u}, kRed, FitLines(regular_, 18 * u, r.note, right - sx - 24 * u, 46 * u), right - sx - 24 * u);
        break;
    }
    // Beside the name; higher only over the bar of a disc being set up.
    const float text_y = y + (r.state == State::kImporting ? 12 : 19) * u;
    if (!state.empty()) Text(dl, regular_, 20 * u, {sx, text_y}, col, FitStart(regular_, 20 * u, state, right - sx - 24 * u));
    y += row_h + 8 * u;
  }
  const ImVec2 foot = hint_bar_.Begin(dl, width, height, u);
  float hx = foot.x;
  const float hy = foot.y, hs = hint_bar_.Size();
  if (done) {
    const std::string a = ButtonText("A", german_);
    char text[240];
    const char* ready = german_ ? (ok == 1 ? "1 Spiel ist bereit" : ok ? "%d Spiele sind bereit" : "Kein Spiel ist bereit")
                                : (ok == 1 ? T("1 game is ready") : ok ? T("%d games are ready") : T("No game is ready"));
    char first[64];
    std::snprintf(first, sizeof(first), ready, ok);
    std::snprintf(text, sizeof(text), german_ ? "%s%s. %s: zu den Spielen" : T("%s%s. %s: to the games"), first,
                  failed ? (german_ ? "; bei den roten hat es nicht geklappt, versuch es auf ihrer Karte noch einmal"
                                    : T("; the red ones failed, try again on their card"))
                         : "",
                  a.c_str());
    Text(dl, bold_, 22 * u, {left, y + 16 * u}, ok ? kGreen : kDim, text, right);
    // A player moved the disc into the game folder, thinking it is played from there (Core of Light #322).
    if (ok && y + 80 * u < foot.y) {
      Text(dl, regular_, 20 * u, {left, y + 48 * u}, kDim,
           german_ ? "Die Disc-Datei wird zum Spielen nicht mehr gebraucht, sie kann liegen, wo du willst."
                   : T("The disc file isn't needed to play any more, keep it wherever you like."),
           right);
    }
    if (Accept() || Back()) {
      finished_ = true;
      open_ = false;
    }
    hx = Hint(dl, bold_, hs, {hx, hy}, "A", Rgba(70, 160, 70), german_ ? "Zu den Spielen" : T("To the games"));
  } else {
    if (Back() && !stopping_) {
      // Stops after the step running now: the disc being unpacked stops at once (it isn't set up then).
      stopping_ = true;
      if (job_.kind == Job::Kind::kImport) {
        // Not begun yet (the launcher unpacks an update first): the row ends here, or it took the result of an older disc.
        Row& r = rows_[size_t(current_)];
        r.state = State::kFailed;
        r.note = german_ ? "Abgebrochen" : T("Stopped");
        current_ = -1;
        job_ = {};
      } else if (current_ >= 0 && rows_[size_t(current_)].state == State::kImporting) {
        job_ = {Job::Kind::kCancel, 0, {}};
      }
    }
    hx = Hint(dl, bold_, hs, {hx, hy}, "B", Rgba(200, 60, 60),
         stopping_ ? (german_ ? "Wird angehalten ..." : T("Stopping ...")) : (german_ ? "Abbrechen" : T("Stop")));
  }
  hint_bar_.End(hx);
}

}  // namespace coreoflight
