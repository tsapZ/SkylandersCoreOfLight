#include "disc_import.h"

#ifdef _WIN32
#include <windows.h>
#include <shobjidl.h>
#else
#include <SDL3/SDL.h>
#include <atomic>
#include <mutex>
#endif

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <string_view>
#include <thread>
#include <vector>

#include "error_text.h"
#include "game_files.h"
#include "hub_log.h"
#include "language_import.h"
#include "launcher_texts.h"
#include "platform.h"
#include "sha256.h"
#include "xiso.h"

namespace coreoflight {
namespace {

namespace fs = std::filesystem;

// The disc's system update folder: the console's, not the game's (the installers leave it out
// too, extract-xiso -s); about 100 MB.
const std::string kSystemUpdate = "$SystemUpdate";
// Whether `dir` has the path `parts[i..]`, a "*" part matching any one folder.
bool HasDiscPath(const fs::path& dir, const std::vector<std::string>& parts, size_t i) {
  std::error_code ec;
  if (i == parts.size()) return fs::exists(dir, ec);
  if (parts[i] != "*") {
    const std::u8string u8(reinterpret_cast<const char8_t*>(parts[i].data()), parts[i].size());
    const fs::path exact = dir / fs::path(u8);
    if (fs::exists(exact, ec)) return HasDiscPath(exact, parts, i + 1);
#ifdef _WIN32
    return false;
#else
    auto eq_ci = [](std::string_view a, std::string_view b) {
      if (a.size() != b.size()) return false;
      for (size_t k = 0; k < a.size(); ++k) {
        if (std::tolower(static_cast<unsigned char>(a[k])) != std::tolower(static_cast<unsigned char>(b[k]))) {
          return false;
        }
      }
      return true;
    };
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
      const std::u8string fname = it->path().filename().u8string();
      const std::string_view sv(reinterpret_cast<const char*>(fname.data()), fname.size());
      if (eq_ci(sv, parts[i]) && HasDiscPath(it->path(), parts, i + 1)) return true;
    }
    return false;
#endif
  }
  for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
    if (it->is_directory(ec) && HasDiscPath(it->path(), parts, i + 1)) return true;
  }
  return false;
}

// The first of `required` (Game::rom_required) that `folder` has no match for, as the game would
// name it (backslashes); empty when all are there. The games' check is skylanders-portal's
// MissingRomFile: the same rule.
std::string MissingDiscFile(const fs::path& folder, std::string_view required) {
  while (!required.empty()) {
    const size_t comma = required.find(',');
    const std::string entry(required.substr(0, comma));
    required = comma == std::string_view::npos ? std::string_view{} : required.substr(comma + 1);
    std::vector<std::string> parts;
    for (size_t start = 0; start <= entry.size();) {
      const size_t slash = std::min(entry.find('/', start), entry.size());
      if (slash > start) parts.push_back(entry.substr(start, slash - start));
      start = slash + 1;
    }
    if (parts.empty() || HasDiscPath(folder, parts, 0)) continue;
    std::string shown = entry;
    std::replace(shown.begin(), shown.end(), '/', '\\');
    return shown;
  }
  return {};
}

// Room left on the drive after the disc, so the PC isn't left with a full disk.
constexpr uint64_t kSpareBytes = 256ull << 20;

// Bytes free for this user on the drive `path` is on (its nearest existing folder), or nullopt.
std::optional<uint64_t> FreeBytes(fs::path path) { return FreeDiskBytes(std::move(path)); }

// Never "no error": its callers have just seen one.
std::error_code LastErrorCode() {
#ifdef _WIN32
  const std::error_code code{int(GetLastError()), std::system_category()};
#else
  const std::error_code code{errno, std::generic_category()};
#endif
  return code ? code : std::make_error_code(std::errc::io_error);
}

// `from` over `to`, as fs::copy_file does it, with the bytes into `sha` on the way: empty, or what went wrong. `size`: how
// long it has to be, as a stream takes a read error for the file's end.
std::error_code CopyHashed(const fs::path& from, const fs::path& to, uint64_t size, std::vector<char>& buffer,
                           Sha256& sha) {
  std::ifstream in(from, std::ios::binary);
  if (!in) return LastErrorCode();
  std::ofstream out(to, std::ios::binary | std::ios::trunc);
  if (!out) return LastErrorCode();
  uint64_t copied = 0;
  while (in) {
    in.read(buffer.data(), std::streamsize(buffer.size()));
    const std::streamsize n = in.gcount();
    if (n <= 0) break;
    sha.Add(buffer.data(), size_t(n));
    copied += uint64_t(n);
    if (!out.write(buffer.data(), n)) return std::make_error_code(std::errc::no_space_on_device);
  }
  if (copied != size) return std::make_error_code(std::errc::io_error);
  out.close();
  return out ? std::error_code() : std::make_error_code(std::errc::no_space_on_device);
}

// The bytes of the files under `folder` (an older disc there is overwritten in place).
uint64_t FolderBytes(const fs::path& folder) {
  uint64_t total = 0;
  std::error_code ec;
  for (fs::recursive_directory_iterator it(folder, ec), end; it != end; it.increment(ec)) {
    if (ec) break;
    if (it->is_regular_file(ec)) total += it->file_size(ec);
  }
  return total;
}

#ifndef _WIN32
struct DialogResult {
  std::mutex mutex;
  std::atomic<bool> done{false};
  fs::path path;
};

void SDLCALL OnDialogFinished(void* userdata, const char* const* filelist, int /*filter*/) {
  auto* result = static_cast<DialogResult*>(userdata);
  if (filelist && filelist[0] && filelist[0][0]) {
    std::lock_guard lock(result->mutex);
    result->path = PathFromUtf8(filelist[0]);
  }
  result->done.store(true);
}

bool WaitDialogResult(DialogResult& state, fs::path& out) {
  while (!state.done.load()) {
    SDL_PumpEvents();
    SDL_Delay(16);
  }
  std::lock_guard lock(state.mutex);
  if (state.path.empty()) return false;
  out = state.path;
  return true;
}
#endif

}  // namespace

bool DiscImport::PickIso(fs::path& iso, bool german) {
#ifdef _WIN32
  const std::wstring kind = PathFromUtf8(T("Xbox 360 disc (ISO)")).wstring(), all = PathFromUtf8(T("All files")).wstring();
  const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
  bool picked = false;
  IFileOpenDialog* dialog = nullptr;
  if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
    const COMDLG_FILTERSPEC filters[] = {{german ? L"Xbox-360-Disc (ISO)" : kind.c_str(), L"*.iso"},
                                         {german ? L"Alle Dateien" : all.c_str(), L"*.*"}};
    dialog->SetFileTypes(2, filters);
    dialog->SetTitle(german ? L"Eigene Skylanders-Disc (Xbox 360, ISO) wählen"
                            : PathFromUtf8(T("Choose your own Skylanders disc (Xbox 360, ISO)")).wstring().c_str());
    // Windows' dialog runs other programs' shell extensions inside the launcher: a crash in there
    // then follows this line.
    HubLog("disc import: choosing a disc (Windows file dialog)");
    IShellItem* item = nullptr;
    if (SUCCEEDED(dialog->Show(GetActiveWindow())) && SUCCEEDED(dialog->GetResult(&item))) {
      PWSTR path = nullptr;
      if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
        iso = path;
        picked = true;
        CoTaskMemFree(path);
      }
      item->Release();
    }
    dialog->Release();
  }
  if (SUCCEEDED(init)) CoUninitialize();
  return picked;
#else
  const SDL_DialogFileFilter filters[] = {
      {german ? "Xbox-360-Disc (ISO)" : T("Xbox 360 disc (ISO)"), "iso"},
      {german ? "Alle Dateien" : T("All files"), "*"},
  };
  DialogResult state;
  HubLog("disc import: choosing a disc (SDL file dialog)");
  SDL_ShowOpenFileDialog(OnDialogFinished, &state, SDL_GetKeyboardFocus(), filters, 2, nullptr, false);
  return WaitDialogResult(state, iso);
#endif
}

bool DiscImport::PickFolder(fs::path& folder, bool german) {
#ifdef _WIN32
  const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
  bool picked = false;
  IFileOpenDialog* dialog = nullptr;
  if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
    FILEOPENDIALOGOPTIONS options = 0;
    dialog->GetOptions(&options);
    dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
    dialog->SetTitle(german ? L"Ordner mit der entpackten Disc (mit default.xex) w\u00e4hlen"
                            : PathFromUtf8(T("Choose the folder with the unpacked disc (with default.xex)")).wstring().c_str());
    HubLog("disc import: choosing a folder (Windows file dialog)");
    IShellItem* item = nullptr;
    if (SUCCEEDED(dialog->Show(GetActiveWindow())) && SUCCEEDED(dialog->GetResult(&item))) {
      PWSTR path = nullptr;
      if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
        folder = path;
        picked = true;
        CoTaskMemFree(path);
      }
      item->Release();
    }
    dialog->Release();
  }
  if (SUCCEEDED(init)) CoUninitialize();
  return picked;
#else
  (void)german;
  DialogResult state;
  HubLog("disc import: choosing a folder (SDL folder dialog)");
  SDL_ShowOpenFolderDialog(OnDialogFinished, &state, SDL_GetKeyboardFocus(), nullptr, false);
  return WaitDialogResult(state, folder);
#endif
}

bool DiscImport::running() const {
  const Phase p = phase();
  return p == Phase::kReading || p == Phase::kUnpacking;
}

float DiscImport::progress() const {
  if (!shared_ || !shared_->total.load()) return 0;
  return float(double(shared_->done.load()) / double(shared_->total.load()));
}

std::string DiscImport::message() const {
  if (!shared_) return {};
  std::lock_guard lock(shared_->mutex);
  return shared_->message;
}

void DiscImport::Start(const fs::path& iso, const std::vector<Found>& found, bool german, bool repair) {
  if (running()) return;
  auto shared = std::make_shared<Shared>();
  shared->phase = Phase::kReading;
  shared_ = shared;
  // What the thread needs of the games, copied: the launcher may look for them again meanwhile.
  struct Target {
    bool installed;
    fs::path rom;
  };
  std::vector<Target> targets;
  for (const Found& f : found) targets.push_back({!f.exe.empty(), f.rom});
  std::thread([shared, iso, targets, german, repair] {
    auto say = [&](const std::string& text, Phase phase) {
      {
        std::lock_guard lock(shared->mutex);
        shared->message = text;
      }
      shared->phase = phase;
      // Every step in the launcher's log, so a report says why a disc wasn't set up (a colleague's
      // under Wine: "many errors", none of the texts in the report).
      if (phase == Phase::kFailed) HubWarn("disc import: " + text);
      else HubLog("disc import: " + text);
    };
    HubLog("disc import: " + std::string(reinterpret_cast<const char*>(iso.u8string().c_str())));
    // A folder with an unpacked disc, or an ISO.
    std::error_code ec;
    const bool folder = fs::is_directory(iso, ec);
    std::unique_ptr<XisoImage> image;
    std::vector<uint8_t> xex;
    if (folder && IsVideoPart(iso)) {
      say(NotADiscText(NotADisc::kVideoPart, german), Phase::kFailed);
      return;
    }
    if (folder) {
      std::ifstream in(iso / "default.xex", std::ios::binary);
      xex.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
      if (xex.empty()) {
        say(german ? "In dem Ordner ist kein default.xex (die entpackte Disc fehlt)."
                   : T("That folder has no default.xex (the unpacked disc is missing)."),
            Phase::kFailed);
        return;
      }
    } else {
      image = XisoImage::Open(iso);
      if (!image) {
        say(NotADiscText(WhyNotADisc(iso), german), Phase::kFailed);
        return;
      }
      const XisoImage::Entry* entry = image->Find("default.xex");
      if (!entry || !image->Read(*entry, xex)) {
        say(german ? "Auf der Disc ist kein default.xex." : T("The disc has no default.xex."), Phase::kFailed);
        return;
      }
    }
    const XexId id = IdentifyXex(xex.data(), xex.size());
    const std::string& hash = id.sha256;
    const auto& games = AllGames();
    // The same rule as the report and the search (games.h GameForDisc): exact pressing first.
    const int game = GameForDisc(id);
    // What the disc is, for a report: a pressing the ports don't know yet can be added by its code.
    HubLog("disc import: default.xex " + (id.header.empty() ? std::string("without an XEX2 header") : id.header) +
           ", SHA-256 " + hash + (id.code_pin.empty() ? "" : ", code " + id.code_pin));
    if (game < 0) {
      // Another build of SuperChargers (e.g. non-European): it can't run, but its languages
      // can come into a SuperChargers set up from a matching disc.
      if (IsSuperChargersDisc(iso)) {
        say(german ? "Diese SuperChargers-Disc ist eine andere Fassung und l\xC3\xA4uft so nicht. Ihre Sprachen gehen aber: "
                     "Karte von SuperChargers: Y > Sprache und Figuren (SuperChargers zuerst von einer "
                     "passenden Disc einrichten)."
                   : T("This SuperChargers disc is another edition and can't run as it is, but you can use its languages: "
                     "SuperChargers' card: Y > Language and figures (set SuperChargers up from a matching disc first)."),
            Phase::kFailed);
        return;
      }
      // A build of one of the six whose code isn't the port's (Spyro's Adventure's Russian disc,
      // version 0.0.0.4, for example): name it, so the message isn't "unknown disc".
      const int other = GameForTitleId(id.title_id);
      if (other >= 0) {
        const std::string other_name = german ? games[other].name_de : games[other].name_en;
        char version[24], region[16];
        std::snprintf(version, sizeof(version), "%u.%u.%u.%u", id.version >> 28, (id.version >> 24) & 0xF,
                      (id.version >> 8) & 0xFFFF, id.version & 0xFF);
        std::snprintf(region, sizeof(region), "%08X", id.region);
        say(other_name +
                (german ? ": Das ist eine andere Fassung (Version " + std::string(version) + ", Region " + region +
                              ") als die, f\xC3\xBCr die der Port gemacht ist. Das Spiel l\xC3\xA4uft damit nicht, deshalb "
                              "wird die Disc nicht eingerichtet. "
                              "Nimm die Disc, die auf der Seite des Spiels steht."
                        : texts::Fill(T(": this is a different edition (version %s, region %s) than the one the port is made for. The game can't "
                                        "run it, so the disc isn't set up. Use the disc named on the game's page."),
                                      {version, region})),
            Phase::kFailed);
        return;
      }
      say(german ? "Diese Disc kennt Core of Light nicht: ein anderes Spiel oder eine andere Fassung (jedes Spiel ist "
                   "f\xC3\xBCr eine bestimmte Disc gemacht, meist die europ\xC3\xA4ische; siehe die "
                   "Seite des Spiels). \xE2\x80\x9EProblem melden\xE2\x80\x9C sagt, welche Disc es ist."
                 : T("Core of Light doesn't know this disc: another game or another edition (each game is made for one "
                   "certain disc, usually the European one; see the game's page). \"Report a problem\" "
                   "says which disc it is."),
          Phase::kFailed);
      return;
    }
    shared->game = game;
    const std::string name = german ? games[game].name_de : games[game].name_en;
    if (!targets[game].installed) {
      say(name + (german ? ": Das Spiel ist noch nicht installiert (erst das Spiel, dann die Disc)."
                         : T(": the game isn't installed yet (the game first, then its disc).")),
          Phase::kFailed);
      return;
    }
    const fs::path rom = targets[game].rom;
    // An unpacked folder without the files every copy of the disc has: some extract tools leave out
    // the folders inside the disc's folders (CoL #64: Spyro's Adventure froze on its title screen).
    if (folder) {
      if (const std::string missing = MissingDiscFile(iso, games[game].rom_required); !missing.empty()) {
        say(name + (german ? ": Der Ordner ist keine vollst\xC3\xA4ndige Kopie der Disc, es fehlt " + missing +
                               " (* ist ein Sprachordner wie eng). Manche Entpack-Programme lassen Unterordner weg; "
                               "nimm stattdessen die ISO."
                           : texts::Fill(T(": the folder isn't a complete copy of the disc, %s is missing (* is a language folder such as eng). Some "
                                         "extraction tools leave out subfolders; pick the ISO instead."),
                                       {missing})),
            Phase::kFailed);
        return;
      }
    }
    // Already there: the same default.xex in its rom folder, with the files every copy has (an
    // incomplete copy of the right disc is set up again).
    {
      std::ifstream in(rom / "default.xex", std::ios::binary);
      const std::vector<char> have((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
      if (!repair && !have.empty() && Sha256Hex(have.data(), have.size()) == hash &&
          MissingDiscFile(rom, games[game].rom_required).empty()) {
        say(name + (german ? ": Die Disc ist schon eingerichtet." : T(": the disc is already set up.")), Phase::kDone);
        return;
      }
    }
    // What will be written (the system update left out), and whether the drive has room for it.
    std::vector<std::pair<fs::path, uintmax_t>> files;
    uint64_t total = 0;
    if (folder) {
      for (fs::recursive_directory_iterator it(iso, ec), end; it != end; it.increment(ec)) {
        if (ec) break;
        if (!it->is_regular_file(ec)) continue;
        const fs::path relative = fs::relative(it->path(), iso, ec);
        const std::u8string u8 = relative.generic_u8string();
        if (XisoImage::InFolder(std::string(u8.begin(), u8.end()), kSystemUpdate)) continue;
        const uintmax_t size = it->file_size(ec);
        files.emplace_back(relative, size);
        total += size;
      }
      // default.xex last (as when unpacking an ISO).
      std::stable_partition(files.begin(), files.end(), [](const auto& f) { return f.first != "default.xex"; });
    } else {
      total = image->total_size(kSystemUpdate);
    }
    const uint64_t existing = FolderBytes(rom);
    const uint64_t needed = (total > existing ? total - existing : 0) + kSpareBytes;
    if (const auto free = FreeBytes(rom); free && *free < needed) {
      // Which drive: the one the game is installed on, not the games folder's, which is for new installs (#191: the games
      // folder was D: and the full C: wasn't named).
      const std::string drive = rom.root_name().string();
      std::string text = name + (german ? ": nicht genug Platz auf " + (drive.empty() ? "dem Laufwerk" : drive) + " (" +
                                              Gigabytes(*free, true) + " frei, " + Gigabytes(needed, true) + " n\xC3\xB6tig)."
                                        : texts::Fill(T(": not enough room on %s (%s free, %s needed)."),
                                                      {drive.empty() ? T("the drive") : drive, Gigabytes(*free, false), Gigabytes(needed, false)}));
      if (!drive.empty() && GamesFolderChosen() && GamesFolder().root_name() != rom.root_name()) {
        const std::string other = GamesFolder().root_name().string();
        text += german ? " Das Spiel ist dort installiert. F\xC3\xBCr " + other + ": in den Windows-Einstellungen unter Apps " +
                             "deinstallieren (deine Spielst\xC3\xA4nde bleiben), dann hier neu einrichten."
                       : texts::Fill(T(" The game is installed there. To have it on %s: uninstall it in the Windows settings under Apps (your saves "
                                       "stay), then set it up here again."),
                                     {other});
      }
      say(text, Phase::kFailed);
      return;
    }
    // Another disc's files replace these: the language import's way back (language_import.h) would
    // point them at the old disc's entries.
    fs::remove_all(rom / "archives" / "german_text_backup", ec);
    fs::remove(rom / kDiscCheckFile, ec);  // about the files before
    // Each file's hash as it is written: a damaged copy is told right away (SuperChargers #28), and a later check knows
    // what was here.
    std::map<std::string, std::string> hashes;
    const auto began = std::chrono::steady_clock::now();
    shared->total = total;
    ErrorText error;
    bool ok = false;
    uint64_t written = 0;
    if (folder) {
      say(name + (german ? ": Die Disc wird in den rom-Ordner des Spiels kopiert ..."
                         : T(": copying the disc into the game's rom folder ...")),
          Phase::kUnpacking);
      ok = true;
      std::vector<char> buffer(size_t(4) << 20);
      for (const auto& [relative, size] : files) {
        if (shared->cancel) {
          error.log = "stopped";
          ok = false;
          break;
        }
        MakeDirs((rom / relative).parent_path());
        Sha256 sha;
        if (ec = CopyHashed(iso / relative, rom / relative, size, buffer, sha); ec) {
          error = FileError("cannot copy " + PathUtf8(relative) + " (" + ec.message() + ")", PathUtf8(relative), ec);
          ok = false;
          break;
        }
        const std::u8string u8 = relative.generic_u8string();
        hashes[std::string(u8.begin(), u8.end())] = sha.Hex().substr(0, kHashDigits);
        written += size;
        shared->done = written;
      }
    } else {
      say(name + (german ? ": Die Disc wird in den rom-Ordner des Spiels entpackt ..."
                         : T(": unpacking the disc into the game's rom folder ...")),
          Phase::kUnpacking);
      ok = image->Extract(rom, [&](uint64_t done, uint64_t) {
        shared->done = written = done;
        return !shared->cancel.load();
      }, error, kSystemUpdate, [&, sha = std::shared_ptr<Sha256>(), at = uint64_t(0)](
                                   const XisoImage::Entry& e, const char* data, size_t size) mutable {
        if (!sha) sha = std::make_shared<Sha256>();
        sha->Add(data, size);
        if ((at += size) < e.size) return;
        hashes[e.path] = sha->Hex().substr(0, kHashDigits);
        sha.reset();
        at = 0;
      });
    }
    if (!ok) {
      // Files of this disc are in the folder now, so an older disc's default.xex there would make
      // the mix look like a complete disc: without it the game and the launcher see none.
      if (written) fs::remove(rom / "default.xex", ec);
      if (shared->cancel) {
        say(name + (german ? ": Einlesen abgebrochen, die Disc ist nicht eingerichtet."
                           : T(": stopped, the disc isn't set up.")),
            Phase::kFailed);
      } else {
        HubWarn("disc import: " + error.log);  // the exact words; the player's come next
        say(name + (german ? ": Die Disc lie\xC3\x9F sich nicht einrichten. " : T(": the disc couldn't be set up. ")) +
                error.In(german),
            Phase::kFailed);
      }
      return;
    }
    // The list of what was written, for "Check game files" (game_files.h).
    std::vector<DiscFile> list;
    if (folder) {
      for (const auto& [relative, size] : files) {
        const std::u8string u8 = relative.generic_u8string();
        const std::string path(u8.begin(), u8.end());
        list.push_back({path, size, hashes[path]});
      }
    } else {
      for (const XisoImage::Entry& e : image->entries()) {
        if (!e.directory && !XisoImage::InFolder(e.path, kSystemUpdate)) list.push_back({e.path, e.size, hashes[e.path]});
      }
    }
    WriteDiscFileList(rom, list);
    const DiscList& known = DiscListFor(games[game].key);
    if (const int disc = known.DiscOf(hash); disc >= 0) {
      const ContentsResult result = CompareWritten(
          list, known, disc, std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count());
      NoteContents(rom, result, "when the disc was set up");
      if (!result.damaged.empty()) {
        shared->damaged = true;
        say(name + ": " + ContentsText(result, german) +
                (german ? " Bis dahin kann das Spiel abst\xC3\xBCrzen." : T(" Until then the game may crash.")),
            Phase::kDone);
        return;
      }
    }
    // Players kept the ISO or asked where to put it (#322): the game runs from its own folder.
    std::string done = german ? ": Disc eingerichtet, bereit zum Spielen." : T(": disc set up, ready to play.");
    if (!folder) {
      done += german ? " Die ISO-Datei braucht das Spiel jetzt nicht mehr." : T(" The game doesn't need the ISO file any more.");
    }
    say(name + done, Phase::kDone);
  }).detach();
}

}  // namespace coreoflight
