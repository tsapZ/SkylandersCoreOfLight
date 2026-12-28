#include "file_browser.h"
#include "game_font.h"
#include "launcher_style.h"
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
#include "launcher_texts.h"
#include "nxe_art.h"
#include "platform.h"
#include "portal/data_folder.h"
#include "title_update_import.h"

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
  return FontFor(font, text)->CalcTextSizeA(size, FLT_MAX, 0.0f, text.c_str()).x;
}

void Text(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, ImU32 col, const std::string& text) {
  dl->AddText(FontFor(font, text), size, pos, col, text.c_str());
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

// Whether a file is worth a look for a packed update: one has several MB.
bool MaybeUpdate(const fs::directory_entry& file) {
  std::error_code ec;
  return file.is_regular_file(ec) && file.file_size(ec) >= (1u << 20) && !ec;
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
  if (scan_) scan_->stop = true;
  scan_.reset();
}

void FileBrowser::ListUpdates() {
  if (!scan_) return;
  std::lock_guard lock(scan_->mutex);
  for (; listed_updates_ < scan_->found.size(); ++listed_updates_) {
    const auto& [path, title] = scan_->found[listed_updates_];
    const int game = GameForTitleId(title);
    const std::string name = Utf8(path.filename());
    const std::string label =
        game < 0 ? name
                 : std::string(german_ ? AllGames()[size_t(game)].name_de : AllGames()[size_t(game)].name_en) +
                       (german_ ? ": gepacktes Update (" : T(": packed update (")) + name + ")";
    // By its name among the discs, which come before the folders.
    size_t at = 0;
    while (at < entries_.size() && entries_[at].kind != Entry::Kind::kFolder &&
           !(entries_[at].kind == Entry::Kind::kIso && LessNoCase(label, entries_[at].label))) {
      ++at;
    }
    entries_.insert(entries_.begin() + std::ptrdiff_t(at), {Entry::Kind::kIso, label, path});
    // Chosen when nothing but the way up is, as List does with a disc; else the choice stays on its row.
    if (untouched_ && selected_ == 0) selected_ = int(at);
    else if (selected_ >= int(at)) ++selected_;
  }
}

std::string FileBrowser::OnlineUpdate() const {
  if (!scan_) return {};
  std::lock_guard lock(scan_->mutex);
  for (const fs::path& file : scan_->online) {
    const std::string name = Utf8(file.filename());
    if (for_update_ || LowerAscii(name).starts_with("tu0")) return name;  // a console's own name for one
  }
  return {};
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
    const std::string name = std::string(german_ ? g.name_de : g.name_en) +
                             (d.languages ? (german_ ? " (PS3-Disc, f\xC3\xBCr die Sprache)" : T(" (PS3 disc, for its languages)")) : "");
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
  if (scan_) scan_->stop = true;
  scan_.reset();
  listed_updates_ = 0;
  untouched_ = true;
  if (folder.empty()) {
    // The disc search first, then the usual places, then every drive.
    if (!folders_only_ && !for_backup_ && !for_update_) {
      entries_.push_back({Entry::Kind::kSearch,
                          german_ ? "Discs suchen (Downloads, Desktop, Dokumente und die Laufwerke)"
                                  : T("Find my discs (Downloads, Desktop, Documents and the drives)"),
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
        entries_.push_back({Entry::Kind::kPlace, german_ ? "Linux: Pers\xC3\xB6nlicher Ordner  " + Utf8(fs::path(path))
                                                         : T("Linux: home folder  ") + Utf8(fs::path(path)),
                            fs::path(path)});
      }
    }
    const std::pair<fs::path, const char*> places[] = {
        {UserDownloadsDir(), german_ ? "Downloads" : T("Downloads")},
        {DesktopDir(), german_ ? "Desktop" : T("Desktop")},
        {skylanders::DocumentsFolder(), german_ ? "Dokumente" : T("Documents")},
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
      add_place(german_ ? "Pers\xC3\xB6nlicher Ordner  " + home : T("Home  ") + home, PathFromUtf8(home));
    }
    add_place("Downloads", UserDownloadsDir());
    add_place("Desktop", DesktopDir());
    add_place(german_ ? "Dokumente" : T("Documents"), skylanders::DocumentsFolder());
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
  entries_.push_back({Entry::Kind::kUp, german_ ? ".. (eine Ebene h\xC3\xB6her)" : T(".. (one level up)"), {}});
  // Choosing the games folder: this one, as the second entry in every folder.
  if (folders_only_) {
    entries_.push_back({Entry::Kind::kThisFolder,
                        for_wiiu_      ? (german_ ? "Dieses Wii-U-Spiel umwandeln" : T("Convert this Wii U game"))
                        : for_3ds_ ? (german_ ? "Diesen Ordner f\xC3\xBCr die 3DS-Spiele nehmen"
                                            : T("Use this folder for the 3DS games"))
                        : for_figures_ ? (german_ ? "Diesen Ordner pr\xC3\xBC" "fen und importieren"
                                                : T("Check and import this folder"))
                        : for_data_  ? (german_ ? "Spielst\xC3\xA4nde und Figuren hier ablegen (Ordner Skylanders)"
                                                : T("Put the Skylanders data folder here"))
                                     : (german_ ? "Diesen Ordner f\xC3\xBCr die Spiele nehmen" : T("Use this folder for the games")),
                        folder});
  }
  // A folder with an unpacked disc can be taken as it is.
  if (!folders_only_ && !for_backup_ && !for_update_ && IsFile(folder / "default.xex")) {
    // A PC drive with the disc in it has a default.xex too (xiso.h IsVideoPart): said here already; taking it says why.
    entries_.push_back({Entry::Kind::kThisFolder,
                        IsVideoPart(folder) ? (german_ ? "Hier ist kein Spiel, nur der Videoteil der Disc"
                                                       : T("No game here, only the disc's video part"))
                        : german_           ? "Diesen Ordner einlesen (entpackte Disc)"
                                            : T("Use this folder (an unpacked disc)"),
                        folder});
  }
  std::vector<std::pair<std::string, fs::path>> folders, isos;
  std::vector<fs::path> maybe_updates;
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
      // A packed update, also among the discs: chosen there it goes where it belongs (LauncherUi::TakeUpdatePackage).
      // Which ones are updates is found out beside this (ListUpdates).
      if (!folders_only_ && !for_backup_ && !for_language_ && (for_update_ || ext.empty()) && MaybeUpdate(*it)) {
        maybe_updates.push_back(p);
      }
      if (for_update_) {
        continue;  // only updates and folders
      } else if (for_wiiu_ ? ext == ".wua" : ext == (for_backup_ ? ".zip" : ".iso") && !folders_only_) {
        isos.emplace_back(name, p);
      } else if (ext.empty() && !for_wiiu_ && !for_backup_ && !folders_only_ && IsPackedGame(p)) {
        // A game installed on an Xbox 360: its package is named by 40 digits, so the title in it stands for it.
        const std::string title = PackedGameTitle(p);
        isos.emplace_back((title.empty() ? name : title) +
                              (german_ ? " (installiertes Xbox-360-Spiel)" : T(" (installed Xbox 360 game)")),
                          p);
      }
    }
  }
  auto by_name = [](const auto& a, const auto& b) { return LessNoCase(a.first, b.first); };
  std::sort(folders.begin(), folders.end(), by_name);
  std::sort(isos.begin(), isos.end(), by_name);
  // The discs first: what the owner is looking for.
  for (const auto& [name, p] : isos) entries_.push_back({Entry::Kind::kIso, name, p});
  for (const auto& [name, p] : folders) entries_.push_back({Entry::Kind::kFolder, name, p});
  if (!maybe_updates.empty()) scan_ = StartTitleUpdateScan(std::move(maybe_updates));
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
    DrawPageTitle(dl, bold_, regular_, u,
         for_wiiu_      ? (german_ ? "Wo liegt deine Wii-U-Version des Spiels?" : T("Where is your Wii U copy of the game?"))
         : for_3ds_ ? (german_ ? "Wo liegen deine 3DS-Dumps?" : T("Where are your 3DS dumps?"))
         : for_figures_ ? (german_ ? "Welcher Ordner hat die Figurendateien?" : T("Which folder has the figure files?"))
         : for_data_  ? (german_ ? "Wohin mit Spielst\xC3\xA4nden und Figuren?" : T("Where should saves and figures go?"))
                      : (german_ ? "Wo liegen deine Spiele?" : T("Where are your games?")));
  } else {
    DrawPageTitle(dl, bold_, regular_, u,
         for_backup_     ? (german_ ? "W\xC3\xA4hle die Datei deines Exports" : T("Choose the file you exported"))
         : for_update_ == 1 ? (german_ ? "W\xC3\xA4hle das gepackte Update von SuperChargers" : T("Choose the packed update of SuperChargers"))
         : for_update_ ? (german_ ? "W\xC3\xA4hle das gepackte Update von Imaginators" : T("Choose the packed update of Imaginators"))
         : for_sc_language_ ? (german_ ? "W\xC3\xA4hle eine Xbox-360-Disc von SuperChargers mit der Sprache"
                                       : T("Choose an Xbox 360 disc of SuperChargers that has the language"))
         : for_language_ ? (german_ ? "W\xC3\xA4hle deine PS3-Disc von Imaginators" : T("Choose your PS3 disc of Imaginators"))
                         : (german_ ? "W\xC3\xA4hle deine Disc (ISO oder entpackter Ordner)"
                                    : T("Choose your disc (ISO or unpacked folder)")));
  }
  const float left = 48 * u, top = 72 * u, note_y = PageBottom(height, u) - 18 * u;
  std::string where = folder_.empty() ? (german_ ? "Dieser PC" : T("This PC")) : Utf8(folder_);
  if (searching_view_ && search_) {
    ListSearch();
    const int folders = search_->folders.load(), isos = search_->isos.load(),
              unpacked = search_->unpacked.load();
    const int discs = int(entries_.size());
    char status[260];
    // "1 Ordner", "2 ISO-Dateien": the right word for the number, no "Disc(s)".
    auto count = [](int n, const char* one, const char* many) {
      return n == 1 ? std::string("1 ") + one : std::to_string(n) + " " + many;
    };
    if (!search_->done) {
      std::snprintf(status, sizeof(status),
                    german_ ? "Suche nach Discs ... %d Ordner, %s und %s durchsucht"
                            : T("Looking for discs ... %d folders, %s and %s searched"),
                    folders,
                    (german_ ? count(isos, "ISO-Datei", "ISO-Dateien") : count(isos, T("ISO file"), T("ISO files"))).c_str(),
                    (german_ ? count(unpacked, "entpackte Disc", "entpackte Discs")
                             : count(unpacked, T("unpacked disc"), T("unpacked discs")))
                        .c_str());
    } else {
      const std::string found = german_ ? (discs ? count(discs, "Skylanders-Disc", "Skylanders-Discs") : "keine Skylanders-Disc")
                                        : (discs ? count(discs, T("Skylanders disc"), T("Skylanders discs")) : T("no Skylanders disc"));
      const std::string seen = german_ ? count(isos, "ISO-Datei", "ISO-Dateien") + " und " +
                                            count(unpacked, "entpackte Disc", "entpackte Discs") + " in " +
                                            count(folders, "Ordner", "Ordnern")
                                      : texts::Fill(T("%s and %s in %s"), {count(isos, T("ISO file"), T("ISO files")),
                                                                         count(unpacked, T("unpacked disc"), T("unpacked discs")),
                                                                         count(folders, T("folder"), T("folders"))});
      std::snprintf(status, sizeof(status), german_ ? "Fertig: %s gefunden, %s durchsucht" : T("Done: found %s, searched %s"),
                    found.c_str(), seen.c_str());
    }
    where = status;
  }
  Text(dl, regular_, 20 * u, {left, top}, kDim, FitStart(regular_, 20 * u, where, width - 2 * left));

  ListUpdates();
  const int chosen_before = selected_;
  auto pressed = [](ImGuiKey k) { return ImGui::IsKeyPressed(k, true); };
  auto once = [](ImGuiKey k) { return ImGui::IsKeyPressed(k, false); };
  const int n = int(entries_.size());
  const float list_top = top + 38 * u, row_h = 44 * u, bottom = PageBottom(height, u) - 26 * u;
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
    DrawRow(dl, a, b, chosen);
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
             ? (german_ ? "Keine Skylanders-Disc gefunden. B: selbst einen Ordner w\xC3\xA4hlen."
                        : T("No Skylanders disc found. B: choose a folder yourself."))
             : (german_ ? "Einen Moment ..." : T("One moment ...")));
  } else if (n <= (folders_only_ ? 2 : 1) && !folder_.empty()) {
    Text(dl, regular_, 19 * u, {left, list_top + row_h * (folders_only_ ? 2.2f : 1.2f)}, kDim,
         folders_only_ ? (german_ ? "Hier sind keine Ordner." : T("No folders here."))
         : scan_ && !scan_->done ? (german_ ? "Einen Moment ..." : T("One moment ..."))
         : for_update_ ? (german_ ? "Hier sind kein Update und keine Ordner." : T("No update and no folders here."))
                       : (german_ ? "Hier sind keine ISO-Dateien und keine Ordner." : T("No ISO files and no folders here.")));
  }
  if (selected_ != chosen_before) untouched_ = false;
  if (n && (clicked >= 0 || once(ImGuiKey_Enter) || once(ImGuiKey_GamepadFaceDown))) {
    Choose(entries_[clicked >= 0 ? clicked : selected_]);
  } else if (!folders_only_ && !for_backup_ && !for_update_ && (once(ImGuiKey_GamepadFaceUp) || once(ImGuiKey_Y))) {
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
  const ImVec2 foot = hint_bar_.Begin(dl, width, height, u);
  float hx = foot.x;
  const float hy = foot.y, hs = hint_bar_.Size();
  if (folders_only_) {
    hx = Hint(dl, bold_, hs, {hx, hy}, "A", Rgba(70, 170, 70), german_ ? "\xC3\x96" "ffnen / nehmen" : T("Open / use"));
    hx = Hint(dl, bold_, hs, {hx, hy}, "B", Rgba(200, 60, 60), german_ ? "Zur\xC3\xBC" "ck" : T("Back"));
    hx = Hint(dl, bold_, hs, {hx, hy}, "LB/RB", Rgba(80, 90, 140), german_ ? "Seite" : T("Page"));
    Text(dl, regular_, 17 * u, {left, note_y}, kDim,
         // Core of Light #173: a player took this for the Xbox 360 game's folder; say which copy it wants.
         for_wiiu_ ? (german_ ? "Die Wii-U-Version, nicht die von der Xbox 360: Cemus .wua oder der Ordner mit content\\archives."
                              : T("The Wii U version, not the Xbox 360 one: Cemu's .wua or the folder with content\\archives."))
         : for_3ds_ ? (german_ ? "Dumps deiner Module (.cci, .3ds) hier und zwei Ordner tiefer werden gefunden."
                             : T("Dumps of your cartridges (.cci, .3ds) here and two folders down are found."))
         : for_figures_ ? (german_ ? "Unterordner z\xC3\xA4hlen mit. Imaginators pr\xC3\xBC" "ft jede Datei selbst; nur echte kommen dazu."
                                 : T("Subfolders count too. Imaginators checks every file itself; only real ones come in."))
         : for_data_ ? (german_ ? "Hier entsteht ein Ordner Skylanders mit allem: Spielst\xC3\xA4nde, Figuren, Profile."
                              : T("A Skylanders folder with everything goes in here: saves, figures, profiles."))
         : german_ ? "Spiele in diesem Ordner und seinen Unterordnern werden gefunden, mit ihrer Disc; neue kommen hierher."
                   : T("Games in this folder and its subfolders are found, with their disc; new ones go here."));
  } else {
    hx = Hint(dl, bold_, hs, {hx, hy}, "A", Rgba(70, 170, 70), german_ ? "\xC3\x96" "ffnen / einlesen" : T("Open / add"));
    if (!for_backup_ && !for_update_) hx = Hint(dl, bold_, hs, {hx, hy}, "Y", Rgba(220, 180, 40), german_ ? "Discs suchen" : T("Find my discs"));
    hx = Hint(dl, bold_, hs, {hx, hy}, "B", Rgba(200, 60, 60), german_ ? "Zur\xC3\xBC" "ck" : T("Back"));
    hx = Hint(dl, bold_, hs, {hx, hy}, "LB/RB", Rgba(80, 90, 140), german_ ? "Seite" : T("Page"));
    const std::string online = OnlineUpdate();
    Text(dl, regular_, 17 * u, {left, note_y}, online.empty() ? kDim : kGold,
         !online.empty() ? FitStart(regular_, 17 * u,
                                    online + (german_ ? " liegt nur online. Lade die Datei erst herunter und \xC3\xB6" "ffne diesen Ordner dann neu."
                                                      : T(" is only online. Download it first, then open this folder again.")),
                                    width - 2 * left)
         : for_backup_ ? (german_ ? "Die .zip aus \xE2\x80\x9EMeine Daten exportieren\xE2\x80\x9C oder \xE2\x80\x9E"
                                  "Spielst\xC3\xA4nde eines Spiels teilen\xE2\x80\x9C."
                                : T("The .zip from \"Export my data\" or \"Share one game's saves\"."))
         : for_update_ ? (german_ ? "Eine gro\xC3\x9F" "e Datei ohne Endung von deiner eigenen Konsole, etwa tu00000006_00000000."
                                  : T("One big file without an ending from your own console, such as tu00000006_00000000."))
         : for_sc_language_ ? (german_ ? "Ihre .iso oder ihr entpackter Ordner, auch eine andere Fassung; sie bleibt, wie sie ist."
                                      : T("Its .iso or unpacked folder, another edition is fine too; the disc stays as it is."))
         : for_language_ ? (german_ ? "Eine entschl\xC3\xBCsselte .iso oder ihr entpackter Ordner; sie selbst bleibt, wie sie ist."
                                  : T("A decrypted .iso or its unpacked folder; the disc itself stays as it is."))
         : german_ ? "ISO, entpackte Disc oder von der Xbox 360 installiertes Spiel (mit seinem .data-Ordner)."
                   : T("An ISO, an unpacked disc or a game installed by an Xbox 360 (with its .data folder)."));
  }
  hint_bar_.End(hx);
  ImGui::End();
}

}  // namespace coreoflight
