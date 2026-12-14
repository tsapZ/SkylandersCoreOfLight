#include "file_browser.h"
#include "hints.h"

#ifdef _WIN32
#include <windows.h>
#include <shlobj.h>
#endif

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <set>
#include <system_error>
#include <utility>

#include "disc_search.h"
#include "games.h"
#include "imgui.h"
#include "nxe_art.h"
#include "platform.h"
#include "portal/data_folder.h"
#include "menu_language.h"

namespace coreoflight {
namespace {

namespace fs = std::filesystem;

ImU32 Rgba(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }

const ImU32 kGold = Rgba(255, 204, 64);
const ImU32 kWhite = Rgba(255, 255, 255);
const ImU32 kDim = Rgba(180, 190, 215);
const ImU32 kPanel = Rgba(24, 30, 70, 235);
const ImU32 kEdge = Rgba(90, 100, 150);

float TextWidth(ImFont* font, float size, const std::string& text) {
  return font->CalcTextSizeA(size, FLT_MAX, 0.0f, text.c_str()).x;
}

void Text(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, ImU32 col, const std::string& text) {
  dl->AddText(font, size, pos, col, text.c_str());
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

// A hint: the controller button or the keyboard key (hints.h), and what it does.
float Hint(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, const char* button, ImU32 col,
           const char* label, const char* key = nullptr) {
  const float x = pos.x + HintGlyph(dl, font, size, pos, button, col, key) + size * 0.4f;
  Text(dl, font, size, {x, pos.y}, kWhite, label);
  HintClickArea({pos.x - size * 0.2f, pos.y - size * 0.25f}, {x + TextWidth(font, size, label) + size * 0.3f, pos.y + size * 1.3f},
                button);  // a click on it presses the button (hints.h)
  return x + TextWidth(font, size, label) + size * 1.2f;
}

std::string Utf8(const fs::path& p) { return PathUtf8(p); }

bool IsFile(const fs::path& p) {
  std::error_code ec;
  return fs::is_regular_file(p, ec);
}

std::string LowerAscii(std::string_view s) {
  std::string out(s);
  for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return out;
}

bool LessNoCase(std::string_view a, std::string_view b) {
  const size_t n = std::min(a.size(), b.size());
  for (size_t i = 0; i < n; ++i) {
    const unsigned char ca = static_cast<unsigned char>(std::tolower(static_cast<unsigned char>(a[i])));
    const unsigned char cb = static_cast<unsigned char>(std::tolower(static_cast<unsigned char>(b[i])));
    if (ca != cb) return ca < cb;
  }
  return a.size() < b.size();
}

}  // namespace

void FileBrowser::StartSearch() {
  StopSearch();
  search_ = StartDiscSearch();
  searching_view_ = true;
  listed_found_ = 0;
  ListSearch();
}

void FileBrowser::StopSearch() {
  if (search_) search_->stop = true;
}

void FileBrowser::ListSearch() {
  if (listed_found_ == 0) {
    entries_.clear();
    selected_ = 0;
    folder_.clear();
  }
  if (!search_) return;
  std::lock_guard lock(search_->mutex);
  for (; listed_found_ < search_->found.size(); ++listed_found_) {
    const FoundDisc& d = search_->found[listed_found_];
    if (d.game < 0) continue;  // another disc or version: counted, not offered
    const Game& g = AllGames()[size_t(d.game)];
    const std::string name = std::string(Tr(g.name_en, g.name_de)) +
                             (d.languages ? Tr(" (PS3 disc, for its languages)", " (PS3-Disc, f\xC3\xBCr die Sprache)") : "");
    entries_.push_back({Entry::Kind::kFound, name + "  \xC2\xB7  " + Utf8(d.disc), d.disc});
  }
}

void FileBrowser::Init(ImFont* regular, ImFont* bold, bool german, bool folders_only) {
  regular_ = regular;
  bold_ = bold;
  german_ = german;
  folders_only_ = folders_only;
}

void FileBrowser::Open(const fs::path& folder) {
  open_ = true;
  chosen_.clear();
  message_.clear();
  StopSearch();
  searching_view_ = false;
  fs::path start = folder;
  if (start.empty()) start = last_folder_;
  if (start.empty()) start = folders_only_ ? skylanders::DocumentsFolder() : UserDownloadsDir();
  std::error_code ec;
  if (!start.empty() && !fs::is_directory(start, ec)) start = fs::path();  // gone: the drives and places
  List(start);
}

fs::path FileBrowser::TakeChosen() { return std::exchange(chosen_, {}); }

void FileBrowser::List(const fs::path& folder) {
  entries_.clear();
  selected_ = scroll_ = 0;
  folder_ = folder;
  if (folder.empty()) {
    // The disc search first, then the usual places, then every drive.
    if (!folders_only_ && !for_backup_) {
      entries_.push_back({Entry::Kind::kSearch,
                          Tr("Find my discs (Downloads, Desktop, Documents and the drives)", "Discs suchen (Downloads, Desktop, Dokumente und die Laufwerke)"),
                          {}});
    }
#ifdef _WIN32
    // Under Wine / Proton (SteamOS) the Linux home folder: WINEHOMEDIR is "\??\Z:\home\<user>".
    if (folders_only_) {
      wchar_t home[MAX_PATH] = L"";
      const DWORD length = GetEnvironmentVariableW(L"WINEHOMEDIR", home, MAX_PATH);
      std::wstring path(home, length < MAX_PATH ? length : 0);
      if (path.starts_with(L"\\??\\")) path = path.substr(4);
      if (!path.empty()) path = RealFolder(fs::path(path)).wstring();  // Z:\var\home rather than the /home link
      std::error_code ec;
      if (!path.empty() && fs::is_directory(path, ec)) {
        entries_.push_back({Entry::Kind::kPlace, TrF("Linux: home folder  %s", "Linux: Pers\xC3\xB6nlicher Ordner  %s", Utf8(fs::path(path))),
                            fs::path(path)});
      }
    }
    const std::pair<fs::path, const char*> places[] = {
        {UserDownloadsDir(), Tr("Downloads", "Downloads")},
        {DesktopDir(), Tr("Desktop", "Desktop")},
        {skylanders::DocumentsFolder(), Tr("Documents", "Dokumente")},
    };
    for (const auto& [p, name] : places) {
      if (!p.empty()) entries_.push_back({Entry::Kind::kPlace, name, p});
    }
    const DWORD drives = GetLogicalDrives();
    for (int d = 0; d < 26; ++d) {
      if (!(drives & (1u << d))) continue;
      const std::wstring root = std::wstring(1, wchar_t(L'A' + d)) + L":\\";
      wchar_t label[MAX_PATH] = L"";
      GetVolumeInformationW(root.c_str(), label, MAX_PATH, nullptr, nullptr, nullptr, nullptr, 0);
      std::string name = Utf8(fs::path(root));
      if (label[0]) name += "  " + Utf8(fs::path(label));
      entries_.push_back({Entry::Kind::kPlace, name, fs::path(root)});
    }
#else
    std::set<std::string> seen;
    auto add_place = [&](const std::string& label, const fs::path& p) {
      std::error_code ec;
      if (p.empty() || !fs::is_directory(p, ec)) return;
      if (!seen.insert(PathUtf8(p)).second) return;
      entries_.push_back({Entry::Kind::kPlace, label, p});
    };
    const std::string home = EnvVarUtf8("HOME");
    if (!home.empty()) {
      add_place(TrF("Home  %s", "Pers\xC3\xB6nlicher Ordner  %s", home), PathFromUtf8(home));
    }
    add_place("Downloads", UserDownloadsDir());
    add_place("Desktop", DesktopDir());
    add_place(Tr("Documents", "Dokumente"), skylanders::DocumentsFolder());
    for (const fs::path& mount_root : {fs::path("/run/media"), fs::path("/media"), fs::path("/mnt")}) {
      std::error_code outer_ec;
      for (fs::directory_iterator it(mount_root, fs::directory_options::skip_permission_denied, outer_ec), end;
           !outer_ec && it != end; it.increment(outer_ec)) {
        std::error_code type_ec;
        if (!it->is_directory(type_ec)) continue;
        if (mount_root == "/run/media") {
          std::error_code inner_ec;
          for (fs::directory_iterator sub(it->path(), fs::directory_options::skip_permission_denied, inner_ec), sub_end;
               !inner_ec && sub != sub_end; sub.increment(inner_ec)) {
            std::error_code sub_type_ec;
            if (sub->is_directory(sub_type_ec)) add_place(PathUtf8(sub->path()), sub->path());
          }
        } else {
          add_place(PathUtf8(it->path()), it->path());
        }
      }
    }
    add_place("/", fs::path("/"));
#endif
    return;
  }
  entries_.push_back({Entry::Kind::kUp, Tr(".. (one level up)", ".. (eine Ebene h\xC3\xB6her)"), {}});
  // Choosing the games folder: this one, as the second entry in every folder.
  if (folders_only_) {
    entries_.push_back({Entry::Kind::kThisFolder,
                        for_wiiu_      ? Tr("Convert this Wii U game", "Dieses Wii-U-Spiel umwandeln")
                        : for_3ds_ ? Tr("Use this folder for the 3DS games", "Diesen Ordner f\xC3\xBCr die 3DS-Spiele nehmen")
                        : for_figures_ ? Tr("Check and import this folder", "Diesen Ordner pr\xC3\xBC" "fen und importieren")
                        : for_data_  ? Tr("Put the Skylanders data folder here", "Hier den Ordner Skylanders f\xC3\xBCr die Spieldaten nehmen")
                                     : Tr("Use this folder for the games", "Diesen Ordner f\xC3\xBCr die Spiele nehmen"),
                        folder});
  }
  // A folder with an unpacked disc can be taken as it is.
  if (!folders_only_ && !for_backup_ && IsFile(folder / "default.xex")) {
    entries_.push_back({Entry::Kind::kThisFolder,
                        Tr("Take this folder (an unpacked disc)", "Diesen Ordner einlesen (entpackte Disc)"),
                        folder});
  }
  std::vector<std::pair<std::string, fs::path>> folders, isos;
  std::error_code ec;
  for (fs::directory_iterator it(folder, fs::directory_options::skip_permission_denied, ec), end; it != end;
       it.increment(ec)) {
    if (ec) break;
    std::error_code type_ec;
    const fs::path p = it->path();
    const std::string name = PathUtf8(p.filename());
    if (name.empty() || name[0] == '$' || name[0] == '.') continue;  // system or hidden folders
    if (it->is_directory(type_ec)) {
#ifdef _WIN32
      DWORD attributes = GetFileAttributesW(p.c_str());
      if (attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_HIDDEN)) continue;
#endif
      folders.emplace_back(name, p);
    } else {
      const std::string ext = LowerAscii(PathUtf8(p.extension()));
      // An export of "Meine Daten exportieren" (data_transfer.h) instead of a disc in that mode; for the Wii U figures
      // Cemu's compressed Wii U games (.wua, wua_unpack.h, #166) next to the folders.
      if (for_wiiu_ ? ext == ".wua" : ext == (for_backup_ ? ".zip" : ".iso") && !folders_only_) {
        isos.emplace_back(name, p);
      }
    }
  }
  auto by_name = [](const auto& a, const auto& b) { return LessNoCase(a.first, b.first); };
  std::sort(folders.begin(), folders.end(), by_name);
  std::sort(isos.begin(), isos.end(), by_name);
  // The discs first: what the owner is looking for.
  for (const auto& [name, p] : isos) entries_.push_back({Entry::Kind::kIso, name, p});
  for (const auto& [name, p] : folders) entries_.push_back({Entry::Kind::kFolder, name, p});
  // The first disc chosen (the unpacked one here, else the first ISO); for a folder the first one
  // in it, or "this folder" when it has none.
  if (folders_only_) {
    selected_ = entries_.size() > 2 ? 2 : 1;
  } else if (!isos.empty() || (entries_.size() > 1 && entries_[1].kind == Entry::Kind::kThisFolder)) {
    selected_ = 1;
  }
}

// `e` is a copy: List() clears entries_, which a reference into it would point into (opening a
// folder then listed the drives instead, now and then).
void FileBrowser::Choose(Entry e) {
  switch (e.kind) {
    case Entry::Kind::kUp: {
      const fs::path parent = folder_.parent_path();
      List(parent == folder_ ? fs::path() : parent);  // above a drive: the drives
      break;
    }
    case Entry::Kind::kFolder:
    case Entry::Kind::kPlace:
      List(e.path);
      break;
    case Entry::Kind::kSearch:
      StartSearch();
      break;
    case Entry::Kind::kThisFolder:
    case Entry::Kind::kIso:
    case Entry::Kind::kFound:
      chosen_ = e.path;
      last_folder_ = e.path.parent_path();
      StopSearch();
      searching_view_ = false;
      open_ = false;
      break;
  }
}

void FileBrowser::Draw(float width, float height) {
  const ImGuiIO& io = ImGui::GetIO();
  ImGui::SetNextWindowPos({0, 0});
  ImGui::SetNextWindowSize({width, height});
  ImGui::Begin("files", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground |
                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus |
                   ImGuiWindowFlags_NoNav);
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float u = UiScale(width, height);
  DrawBackdrop(dl, width, height, {}, true);
  if (folders_only_) {
    Text(dl, bold_, 22 * u, {48 * u, 34 * u}, kDim,
         for_wiiu_ == 1 ? Tr("SUPERCHARGERS: WII U FIGURES", "SUPERCHARGERS: WII-U-FIGUREN")
         : for_wiiu_    ? Tr("IMAGINATORS: WII U FIGURES", "IMAGINATORS: WII-U-FIGUREN")
         : for_3ds_ ? Tr("3DS FOLDER", "3DS-ORDNER")
         : for_figures_ ? Tr("IMAGINATORS FIGURES", "IMAGINATORS-FIGUREN")
         : for_data_  ? Tr("DATA FOLDER", "SPIELDATEN-ORDNER")
                      : Tr("GAMES FOLDER", "SPIELE-ORDNER"));
    Text(dl, bold_, 40 * u, {46 * u, 56 * u}, kGold,
         for_wiiu_      ? Tr("Where is your Wii U copy of the game?", "Wo liegt deine Wii-U-Version des Spiels?")
         : for_3ds_ ? Tr("Where are your 3DS dumps?", "Wo liegen deine 3DS-Dumps?")
         : for_figures_ ? Tr("Which folder has the figure files?", "Welcher Ordner hat die Figurendateien?")
         : for_data_  ? Tr("Where should saves and figures go?", "Wohin mit Spielst\xC3\xA4nden und Figuren?")
                      : Tr("Where are your games?", "Wo liegen deine Spiele?"));
  } else {
    Text(dl, bold_, 22 * u, {48 * u, 34 * u}, kDim,
         for_backup_     ? Tr("IMPORT MY DATA", "MEINE DATEN IMPORTIEREN")
         : for_sc_language_ ? Tr("SUPERCHARGERS LANGUAGE", "SUPERCHARGERS-SPRACHE")
         : for_language_ ? Tr("IMAGINATORS LANGUAGE", "IMAGINATORS-SPRACHE")
                         : Tr("ADD A DISC", "DISC EINLESEN"));
    Text(dl, bold_, 40 * u, {46 * u, 56 * u}, kGold,
         for_backup_     ? Tr("Choose the file you exported", "W\xC3\xA4hle die Datei deines Exports")
         : for_sc_language_ ? Tr("Choose an Xbox 360 disc of SuperChargers with the language", "W\xC3\xA4hle eine Xbox-360-Disc von SuperChargers mit der Sprache")
         : for_language_ ? Tr("Choose your PS3 disc of Imaginators", "W\xC3\xA4hle deine PS3-Disc von Imaginators")
                         : Tr("Choose your disc (ISO or unpacked folder)", "W\xC3\xA4hle deine Disc (ISO oder entpackter Ordner)"));
  }
  const float left = 48 * u, top = 128 * u;
  std::string where = folder_.empty() ? Tr("This PC", "Dieser PC") : Utf8(folder_);
  if (searching_view_ && search_) {
    ListSearch();
    const int folders = search_->folders.load(), isos = search_->isos.load(),
              unpacked = search_->unpacked.load();
    const int discs = int(entries_.size());
    char status[260];
    // "1 Ordner", "2 ISO-Dateien": the right word for the number, no "Disc(s)".
    const std::string iso_files = TrNF(isos, "%d ISO file", "%d ISO files", "%d ISO-Datei", "%d ISO-Dateien", isos);
    const std::string unpacked_discs = TrNF(unpacked, "%d unpacked disc", "%d unpacked discs", "%d entpackte Disc",
                                            "%d entpackte Discs", unpacked);
    if (!search_->done) {
      std::snprintf(status, sizeof(status),
                    Tr("Looking for discs ... %d folders, %s and %s searched", "Suche nach Discs ... %d Ordner, %s und %s durchsucht"),
                    folders, iso_files.c_str(), unpacked_discs.c_str());
    } else {
      const std::string found =
          discs ? TrNF(discs, "%d Skylanders disc", "%d Skylanders discs", "%d Skylanders-Disc", "%d Skylanders-Discs",
                       discs)
                : std::string(Tr("no Skylanders disc", "keine Skylanders-Disc"));
      const std::string seen =
          TrF("%s and %s in %s", "%s und %s in %s", iso_files, unpacked_discs,
              TrNF(folders, "%d folder", "%d folders", "%d Ordner", "%d Ordnern", folders));
      std::snprintf(status, sizeof(status), Tr("Done: found %s, searched %s", "Fertig: %s gefunden, %s durchsucht"),
                    found.c_str(), seen.c_str());
    }
    where = status;
  }
  Text(dl, regular_, 20 * u, {left, top}, kDim, FitStart(regular_, 20 * u, where, width - 2 * left));

  auto pressed = [](ImGuiKey k) { return ImGui::IsKeyPressed(k, true); };
  auto once = [](ImGuiKey k) { return ImGui::IsKeyPressed(k, false); };
  const int n = int(entries_.size());
  const float list_top = top + 40 * u, row_h = 44 * u, bottom = height - 80 * u;
  const int rows = std::max(1, int((bottom - list_top) / row_h));
  if (pressed(ImGuiKey_UpArrow) || pressed(ImGuiKey_GamepadDpadUp) || pressed(ImGuiKey_GamepadLStickUp)) {
    selected_ = std::max(0, selected_ - 1);
  }
  if (pressed(ImGuiKey_DownArrow) || pressed(ImGuiKey_GamepadDpadDown) || pressed(ImGuiKey_GamepadLStickDown)) {
    selected_ = std::min(n - 1, selected_ + 1);
  }
  if (pressed(ImGuiKey_PageUp) || pressed(ImGuiKey_GamepadL1)) selected_ = std::max(0, selected_ - rows);
  if (pressed(ImGuiKey_PageDown) || pressed(ImGuiKey_GamepadR1)) selected_ = std::min(n - 1, selected_ + rows);
  if (io.MouseWheel != 0) selected_ = std::clamp(selected_ - int(io.MouseWheel) * 3, 0, std::max(0, n - 1));
  // The view follows the chosen entry only when it leaves it (centred on it, the list jumped under
  // a resting mouse).
  if (selected_ < scroll_) scroll_ = selected_;
  if (selected_ >= scroll_ + rows) scroll_ = selected_ - rows + 1;
  scroll_ = std::clamp(scroll_, 0, std::max(0, n - rows));
  const int first = scroll_;
  int clicked = -1;
  for (int i = first; i < std::min(n, first + rows); ++i) {
    const Entry& e = entries_[i];
    const ImVec2 a{left, list_top + float(i - first) * row_h}, b{width - left, a.y + row_h - 6 * u};
    const bool over = io.MousePos.x >= a.x && io.MousePos.x < b.x && io.MousePos.y >= a.y && io.MousePos.y < b.y;
    if (over && (io.MouseDelta.x != 0 || io.MouseDelta.y != 0)) selected_ = i;
    if (over && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
      if (selected_ == i) clicked = i;
      selected_ = i;
    }
    const bool chosen = i == selected_;
    dl->AddRectFilled(a, b, chosen ? Rgba(60, 70, 140, 240) : kPanel, 12 * u);
    if (chosen) dl->AddRect(a, b, kGold, 12 * u, 0, 2.5f * u);
    // A small symbol: a disc for an ISO or an unpacked disc, a folder for the others.
    const ImVec2 c{a.x + 26 * u, (a.y + b.y) * 0.5f};
    if (e.kind == Entry::Kind::kIso || e.kind == Entry::Kind::kThisFolder || e.kind == Entry::Kind::kFound) {
      dl->AddCircleFilled(c, 13 * u, Rgba(200, 210, 235), 24);
      dl->AddCircleFilled(c, 4 * u, Rgba(40, 50, 90), 12);
    } else if (e.kind == Entry::Kind::kSearch) {
      // A magnifying glass.
      dl->AddCircle({c.x - 3 * u, c.y - 3 * u}, 9 * u, kGold, 24, 3 * u);
      dl->AddLine({c.x + 4 * u, c.y + 4 * u}, {c.x + 12 * u, c.y + 12 * u}, kGold, 4 * u);
    } else if (e.kind != Entry::Kind::kUp) {
      dl->AddRectFilled({c.x - 13 * u, c.y - 8 * u}, {c.x + 13 * u, c.y + 10 * u}, Rgba(230, 180, 70), 3 * u);
      dl->AddRectFilled({c.x - 13 * u, c.y - 12 * u}, {c.x - 2 * u, c.y - 6 * u}, Rgba(230, 180, 70), 2 * u);
    }
    const bool disc = e.kind == Entry::Kind::kIso || e.kind == Entry::Kind::kThisFolder || e.kind == Entry::Kind::kFound;
    const ImU32 col = disc || e.kind == Entry::Kind::kSearch ? kGold : kWhite;
    const bool bold = e.kind == Entry::Kind::kIso || e.kind == Entry::Kind::kFound || e.kind == Entry::Kind::kSearch;
    Text(dl, bold ? bold_ : regular_, 20 * u, {a.x + 54 * u, a.y + 9 * u}, col,
         FitStart(regular_, 20 * u, e.label, b.x - a.x - 70 * u));
  }
  if (searching_view_ && n == 0) {
    Text(dl, regular_, 19 * u, {left, list_top + row_h * 0.4f}, kDim,
         search_ && search_->done
             ? Tr("No Skylanders disc found. B: choose a folder yourself.", "Keine Skylanders-Disc gefunden. B: selbst einen Ordner w\xC3\xA4hlen.")
             : Tr("One moment ...", "Einen Moment ..."));
  } else if (n <= (folders_only_ ? 2 : 1) && !folder_.empty()) {
    Text(dl, regular_, 19 * u, {left, list_top + row_h * (folders_only_ ? 2.2f : 1.2f)}, kDim,
         folders_only_ ? Tr("No folders here.", "Hier sind keine Ordner.")
                       : Tr("No ISO files and no folders here.", "Hier sind keine ISO-Dateien und keine Ordner."));
  }
  if (n && (clicked >= 0 || once(ImGuiKey_Enter) || once(ImGuiKey_GamepadFaceDown))) {
    Choose(entries_[clicked >= 0 ? clicked : selected_]);
  } else if (!folders_only_ && !for_backup_ && (once(ImGuiKey_GamepadFaceUp) || once(ImGuiKey_Y))) {
    StartSearch();  // Y: look for the discs from anywhere
  } else if (searching_view_ && (once(ImGuiKey_Backspace) || once(ImGuiKey_GamepadFaceRight))) {
    // B in the results: back to the drives and places.
    StopSearch();
    searching_view_ = false;
    List({});
  } else if (once(ImGuiKey_Backspace) || once(ImGuiKey_GamepadFaceRight)) {
    // B: one level up; above the drives it closes.
    if (folder_.empty()) {
      open_ = false;
    } else {
      Choose({Entry::Kind::kUp, {}, {}});
    }
  } else if (once(ImGuiKey_Escape)) {
    StopSearch();
    searching_view_ = false;
    open_ = false;
  }
  float hx = left;
  const float hy = height - 52 * u;
  if (folders_only_) {
    hx = Hint(dl, bold_, 22 * u, {hx, hy}, "A", Rgba(70, 170, 70), Tr("Open / use", "\xC3\x96" "ffnen / nehmen"));
    hx = Hint(dl, bold_, 22 * u, {hx, hy}, "B", Rgba(200, 60, 60), Tr("Back", "Zur\xC3\xBC" "ck"));
    hx = Hint(dl, bold_, 22 * u, {hx, hy}, "LB/RB", Rgba(80, 90, 140), Tr("Page", "Seite"));
    Text(dl, regular_, 18 * u, {hx, hy + 2 * u}, kDim,
         // Core of Light #173: a player took this for the Xbox 360 game's folder; say which copy it wants.
         for_wiiu_ ? Tr("The Wii U version, not the Xbox 360 one: Cemu's .wua or the folder with content\\archives.", "Die Wii-U-Version, nicht die von der Xbox 360: Cemus .wua oder der Ordner mit content\\archives.")
         : for_3ds_ ? Tr("Dumps of your cartridges (.cci, .3ds) here and two folders down are found.", "Dumps deiner Module (.cci, .3ds) hier und zwei Ordner tiefer werden gefunden.")
         : for_figures_ ? Tr("Subfolders count too. Imaginators checks every file itself; only real ones come in.", "Unterordner z\xC3\xA4hlen mit. Imaginators pr\xC3\xBC" "ft jede Datei selbst; nur echte kommen dazu.")
         : for_data_ ? Tr("A Skylanders folder goes in it with everything: saves, figures, profiles.", "Darin kommt ein Ordner Skylanders mit allem: Spielst\xC3\xA4nde, Figuren, Profile.")
         : Tr("Games in this folder and its subfolders are found, with their disc; new ones go here.", "Spiele in diesem Ordner und seinen Unterordnern werden gefunden, mit ihrer Disc; neue kommen hierher."));
  } else {
    hx = Hint(dl, bold_, 22 * u, {hx, hy}, "A", Rgba(70, 170, 70), Tr("Open / add", "\xC3\x96" "ffnen / einlesen"));
    if (!for_backup_) hx = Hint(dl, bold_, 22 * u, {hx, hy}, "Y", Rgba(220, 180, 40), Tr("Find my discs", "Discs suchen"));
    hx = Hint(dl, bold_, 22 * u, {hx, hy}, "B", Rgba(200, 60, 60), Tr("Back", "Zur\xC3\xBC" "ck"));
    hx = Hint(dl, bold_, 22 * u, {hx, hy}, "LB/RB", Rgba(80, 90, 140), Tr("Page", "Seite"));
    Text(dl, regular_, 18 * u, {hx, hy + 2 * u}, kDim,
         for_backup_ ? Tr("The .zip from \"Export my data\" or \"Share one game's saves\".", "Die .zip aus \xE2\x80\x9EMeine Daten exportieren\xE2\x80\x9C oder \xE2\x80\x9E"
                                  "Spielst\xC3\xA4nde eines Spiels teilen\xE2\x80\x9C.")
         : for_sc_language_ ? Tr("Its .iso or unpacked folder, another build too; the disc itself stays as it is.", "Ihre .iso oder ihr entpackter Ordner, auch ein anderer Build; sie selbst bleibt, wie sie ist.")
         : for_language_ ? Tr("A decrypted .iso or its unpacked folder; the disc itself stays as it is.", "Eine entschl\xC3\xBCsselte .iso oder ihr entpackter Ordner; sie selbst bleibt, wie sie ist.")
         : Tr("An ISO is unpacked into the game's rom folder, a folder copied there.", "Die ISO wird in den rom-Ordner entpackt, ein Ordner dorthin kopiert."));
  }
  ImGui::End();
}

}  // namespace coreoflight
