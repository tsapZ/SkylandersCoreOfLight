#include "title_update_import.h"

#ifdef _WIN32
#include <windows.h>
#endif

#include <algorithm>
#include <cctype>
#include <chrono>
#include <fstream>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>

#include "hub_log.h"
#include "launcher_texts.h"
#include "platform.h"
#include "stfs.h"
#include "xiso.h"  // Sha256Hex, MakeDirs

namespace coreoflight {
namespace {

namespace fs = std::filesystem;

constexpr char kPatch[] = "default.xexp";
constexpr uint32_t kMostPatchBytes = 64u << 20;  // read whole for its SHA-256; the real ones have a few MB
// Room left on the drive afterwards, as after a disc (disc_import.cpp).
constexpr uint64_t kSpareBytes = 256ull << 20;

bool IsFile(const fs::path& p) {
  std::error_code ec;
  return fs::is_regular_file(p, ec);
}

bool IsSha256(std::string_view s) {
  return s.size() == 64 && std::all_of(s.begin(), s.end(), [](char c) {
           return std::isdigit(static_cast<unsigned char>(c)) || (c >= 'a' && c <= 'f');
         });
}

// "<exe>@<64 hex>@<64 hex>" at the start of `text`.
std::optional<KnownTitleUpdate> ParseEntry(std::string_view text, const fs::path& folder) {
  const size_t at = text.find('@');
  if (at == 0 || at == std::string_view::npos || text.size() < at + 130 || text[at + 65] != '@') return std::nullopt;
  const std::string_view exe = text.substr(0, at), disc = text.substr(at + 1, 64), update = text.substr(at + 66, 64);
  if (exe.front() == '.' || !IsSha256(disc) || !IsSha256(update)) return std::nullopt;
  for (const char c : exe) {
    if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_' && c != '-' && c != '.') return std::nullopt;
  }
  return KnownTitleUpdate{folder / PathFromUtf8(exe), std::string(disc), std::string(update)};
}

// A file whose contents are not on this PC.
bool OnlineOnly(const fs::path& p) {
#ifdef _WIN32
  const DWORD attributes = GetFileAttributesW(p.c_str());
  return attributes != INVALID_FILE_ATTRIBUTES &&
         (attributes & (FILE_ATTRIBUTE_OFFLINE | FILE_ATTRIBUTE_RECALL_ON_OPEN | FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS)) != 0;
#else
  (void)p;
  return false;
#endif
}

// Where an update is unpacked to before it is whole. A name of the launcher's own (it clears what is left of it): other
// tools use update.part.
fs::path PartFolder(const fs::path& rom) { return TitleUpdateFolder(rom) += ".unpacking"; }

// The names of the files in the update's folder are the package's own, checked by stfs.cpp.
fs::path Below(const fs::path& folder, const std::vector<std::string>& parts) {
  fs::path path = folder;
  for (const std::string& part : parts) path /= PathFromUtf8(part);
  return path;
}

bool IsPatch(const StfsFile& file) {
  if (file.parts.size() != 1) return false;
  std::string name = file.parts[0];
  for (char& c : name) c = char(std::tolower(static_cast<unsigned char>(c)));
  return name == kPatch;
}

}  // namespace

uint32_t PackedUpdateTitle(const fs::path& file) {
  const auto header = ReadStfsHeader(file);
  return header && header->content_type == kTitleUpdateContent ? header->title_id : 0;
}

std::shared_ptr<TitleUpdateScan> StartTitleUpdateScan(std::vector<fs::path> files) {
  auto scan = std::make_shared<TitleUpdateScan>();
  std::thread([scan, files = std::move(files)] {
    for (const fs::path& file : files) {
      if (scan->stop) break;
      if (OnlineOnly(file)) {
        std::lock_guard lock(scan->mutex);
        if (!file.has_extension()) scan->online.push_back(file);
        continue;
      }
      const uint32_t title = PackedUpdateTitle(file);
      if (!title) continue;
      std::lock_guard lock(scan->mutex);
      scan->found.emplace_back(file, title);
    }
    scan->done = true;
  }).detach();
  return scan;
}

std::string TitleUpdateText(TitleUpdateResult result, const std::string& game, bool german) {
  switch (result) {
    case TitleUpdateResult::kDone:
      return german ? "Das Update ist in " + game + ". Starte das Spiel wie immer."
                    : texts::Fill(T("The update is in %s. Start the game as usual."), {game});
    case TitleUpdateResult::kNotAPackage:
      return german ? "Das ist kein gepacktes Xbox-360-Update." : T("That isn't a packed Xbox 360 update.");
    case TitleUpdateResult::kOtherGame:
      return german ? "Dieses Update geh\xC3\xB6rt zu einem anderen Spiel, nicht zu " + game + "."
                    : T("This update is for another game, not for ") + game + ".";
    case TitleUpdateResult::kOtherLayout:
      return german ? "Dieses Update ist anders gepackt als die, die eine Xbox 360 herunterl\xC3\xA4" "dt."
                    : T("This update is packed in another way than the ones an Xbox 360 downloads.");
    case TitleUpdateResult::kNoProgram:
      return german ? "Dein " + game + " kann noch kein Update nehmen. Bring erst das Spiel auf den neuesten Stand."
                    : texts::Fill(T("Your %s can't take an update yet. Get the newest version of the game first."), {game});
    case TitleUpdateResult::kOtherDisc:
      return german ? "Das Update l\xC3\xA4uft nur mit der USA-Disc, und deine ist eine andere."
                    : T("The update only works with the USA disc, and yours is another one.");
    case TitleUpdateResult::kOtherUpdate:
      return german ? "Das ist eine andere Version des Updates als die, mit der " + game + " hier l\xC3\xA4uft."
                    : texts::Fill(T("This is another version of the update than the one %s runs with here."), {game});
    case TitleUpdateResult::kAlreadyThere:
      return german ? "Dieses Update ist schon in " + game + "." : texts::Fill(T("This update is in %s already."), {game});
    case TitleUpdateResult::kFolderThere:
      return german ? "Neben dem Spiel liegt schon ein Ordner update mit etwas anderem darin. Benenne ihn erst um."
                    : T("There is a folder named update beside the game already, with something else in it. Rename it first.");
    case TitleUpdateResult::kDamaged:
      return german ? "Die Update-Datei ist besch\xC3\xA4" "digt oder nicht vollst\xC3\xA4ndig. Kopiere sie noch einmal von der Konsole."
                    : T("The update file is damaged or not complete. Copy it from the console again.");
    case TitleUpdateResult::kBadName:
      return german ? "In der Update-Datei steht ein Dateiname, der nicht in den Update-Ordner geh\xC3\xB6rt. Es wurde nichts entpackt."
                    : T("The update file has a file name in it that doesn't belong in the update folder. Nothing was unpacked.");
    case TitleUpdateResult::kNoRoom:
      return german ? "Auf dem Laufwerk von " + game + " ist nicht genug Platz f\xC3\xBCr das Update."
                    : T("There isn't enough room for the update on the drive with ") + game + ".";
    case TitleUpdateResult::kCannotWrite:
      return german ? "Der Update-Ordner neben " + game + " l\xC3\xA4sst sich nicht schreiben."
                    : texts::Fill(T("The update folder beside %s can't be written."), {game});
    case TitleUpdateResult::kStopped:
      return german ? "Abgebrochen: Das Update ist nicht drin." : T("Stopped: the update wasn't added.");
  }
  return {};
}

std::vector<KnownTitleUpdate> KnownTitleUpdates(const fs::path& exe) {
  // The longest entry with room to spare; an entry across two reads is found in the second one.
  constexpr std::string_view kKey = "update=";
  constexpr size_t kLongest = 300;
  std::vector<KnownTitleUpdate> out;
  std::ifstream in(exe, std::ios::binary);
  std::string text;
  std::string part(size_t(1) << 20, '\0');
  while (in) {
    in.read(part.data(), std::streamsize(part.size()));
    text.append(part.data(), size_t(in.gcount()));
    for (size_t at = text.find(kKey); at != std::string::npos; at = text.find(kKey, at + 1)) {
      if (in && text.size() - at < kLongest) break;
      if (at && text[at - 1] == '_') continue;  // "own_update=", the update's own exe
      const auto entry = ParseEntry(std::string_view(text).substr(at + kKey.size(), kLongest), exe.parent_path());
      if (entry && IsFile(entry->exe)) out.push_back(*entry);
    }
    if (text.size() > kLongest) text.erase(0, text.size() - kLongest);
  }
  return out;
}

TitleUpdateResult CheckTitleUpdateGame(const TitleUpdateGame& game) {
  const std::vector<KnownTitleUpdate> known = KnownTitleUpdates(game.exe);
  if (known.empty()) return TitleUpdateResult::kNoProgram;
  const std::string disc = Sha256FileHex(game.rom / "default.xex");
  for (const KnownTitleUpdate& k : known) {
    if (k.disc_sha256 == disc) return TitleUpdateResult::kDone;
  }
  return TitleUpdateResult::kOtherDisc;
}

fs::path TitleUpdateFolder(const fs::path& rom) { return rom.parent_path() / "update"; }

bool TitleUpdateIn(const fs::path& rom) { return !rom.empty() && IsFile(TitleUpdateFolder(rom) / kPatch); }

std::string TakeTitleUpdateOut(const fs::path& rom) {
  const fs::path folder = TitleUpdateFolder(rom);
  std::error_code ec;
  for (int i = 1; i < 100; ++i) {
    const std::string name = i == 1 ? "update-removed" : "update-removed-" + std::to_string(i);
    const fs::path to = folder.parent_path() / name;
    if (fs::exists(fs::symlink_status(to, ec))) continue;
    fs::rename(folder, to, ec);
    if (!ec) return name;
    HubWarn("title update: couldn't take it out: " + ec.message());
    return {};
  }
  return {};
}

void ClearTitleUpdateRest(const fs::path& rom) {
  std::error_code ec;
  if (!rom.empty() && fs::exists(fs::symlink_status(PartFolder(rom), ec))) fs::remove_all(PartFolder(rom), ec);
}

TitleUpdateResult UnpackTitleUpdate(const fs::path& package, const TitleUpdateGame& game, const TitleUpdateHooks& hooks) {
  using R = TitleUpdateResult;
  const auto header = ReadStfsHeader(package);
  if (!header || header->content_type != kTitleUpdateContent) return R::kNotAPackage;
  if (header->title_id != game.title_id) return R::kOtherGame;
  if (header->tables != 1) return R::kOtherLayout;

  const std::vector<KnownTitleUpdate> known = KnownTitleUpdates(game.exe);
  if (known.empty()) return R::kNoProgram;
  const std::string disc = Sha256FileHex(game.rom / "default.xex");
  if (std::none_of(known.begin(), known.end(), [&](const auto& k) { return k.disc_sha256 == disc; })) return R::kOtherDisc;
  const auto fits = [&](const std::string& update) {
    return std::any_of(known.begin(), known.end(),
                       [&](const auto& k) { return k.disc_sha256 == disc && k.update_sha256 == update; });
  };

  // An empty folder is in nobody's way; anything else stays as it is.
  const fs::path folder = TitleUpdateFolder(game.rom), work = PartFolder(game.rom);
  std::error_code ec;
  const bool empty_folder = fs::is_directory(fs::symlink_status(folder, ec)) && fs::is_empty(folder, ec);
  if (!empty_folder && fs::exists(fs::symlink_status(folder, ec))) {
    return IsFile(folder / kPatch) && fits(Sha256FileHex(folder / kPatch)) ? R::kAlreadyThere : R::kFolderThere;
  }

  StfsReader reader(package, *header);
  std::vector<StfsFile> files;
  switch (reader.List(files)) {
    case StfsReader::Files::kDamaged:
      return R::kDamaged;
    case StfsReader::Files::kBadName:
      return R::kBadName;
    case StfsReader::Files::kOk:
      break;
  }
  const auto patch = std::find_if(files.begin(), files.end(), IsPatch);
  if (patch == files.end() || patch->size > kMostPatchBytes) return R::kOtherUpdate;
  // The game looks for this name, also where the case of a name counts.
  patch->parts[0] = kPatch;
  {
    std::vector<uint8_t> data;
    data.reserve(patch->size);
    if (!reader.Read(patch->first, patch->size, [&](const uint8_t* p, size_t n) {
          data.insert(data.end(), p, p + n);
          return true;
        })) {
      return R::kDamaged;
    }
    if (!fits(Sha256Hex(data.data(), data.size()))) return R::kOtherUpdate;
  }

  uint64_t total = 0, done = 0;
  for (const StfsFile& file : files) total += file.size;
  const auto free = hooks.free_bytes ? hooks.free_bytes(folder) : FreeDiskBytes(folder);
  if (free && *free < total + kSpareBytes) return R::kNoRoom;

  // What a launcher that ended in the middle left behind; then nothing of this run stays unless it is whole.
  fs::remove_all(work, ec);
  struct Cleaner {
    const fs::path& work;
    bool keep = false;
    ~Cleaner() {
      std::error_code ec;
      if (!keep) fs::remove_all(work, ec);
    }
  } cleaner{work};
  if (!MakeDirs(work)) return R::kCannotWrite;
  for (const StfsFile& file : files) {
    const fs::path path = Below(work, file.parts);
    if (!MakeDirs(path.parent_path())) return R::kCannotWrite;
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) return R::kCannotWrite;
    bool stopped = false;
    const bool read = reader.Read(file.first, file.size, [&](const uint8_t* p, size_t n) {
      out.write(reinterpret_cast<const char*>(p), std::streamsize(n));
      done += n;
      stopped = hooks.progress && !hooks.progress(done, total);
      return out && !stopped;
    });
    out.close();
    if (stopped) return R::kStopped;
    if (!out) return R::kCannotWrite;
    if (!read) return R::kDamaged;
  }
  // The one the game will read, as it lies there now.
  if (!fits(Sha256FileHex(work / kPatch))) return R::kCannotWrite;
  if (empty_folder) fs::remove(folder, ec);
  // A virus scanner may still look at the new files for a moment (Windows).
  for (int attempt = 0; attempt < 10; ++attempt) {
    fs::rename(work, folder, ec);
    if (!ec) {
      cleaner.keep = true;
      return R::kDone;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
  }
  HubWarn("title update: couldn't give the folder its name: " + ec.message());
  return R::kCannotWrite;
}

void TitleUpdateImport::StartCheck(const TitleUpdateGame& game, bool german) {
  if (running()) return;
  shared_ = std::make_shared<Shared>();
  shared_->step = german ? "Sehe nach deiner Disc ..." : T("Looking at your disc ...");
  std::thread([s = shared_, game, german] {
    const TitleUpdateResult result = CheckTitleUpdateGame(game);
    {
      std::lock_guard lock(s->mutex);
      s->checked = result == TitleUpdateResult::kDone;
      if (!s->checked) s->summary = TitleUpdateText(result, game.name, german);
    }
    s->done = true;
  }).detach();
}

void TitleUpdateImport::Start(const fs::path& package, const TitleUpdateGame& game, bool german) {
  if (running()) return;
  shared_ = std::make_shared<Shared>();
  shared_->step = german ? "Entpacke das Update ..." : T("Unpacking the update ...");
  std::thread([s = shared_, package, game, german] {
    TitleUpdateHooks hooks;
    hooks.progress = [&](uint64_t done, uint64_t total) {
      s->progress = total ? float(double(done) / double(total)) : 1.0f;
      return !s->stop.load();
    };
    const TitleUpdateResult result = UnpackTitleUpdate(package, game, hooks);
    const std::string text = TitleUpdateText(result, game.name, german);
    // Every refusal in the log too, so a report says why (disc_import.cpp).
    if (result == TitleUpdateResult::kDone) HubLog("title update: " + text);
    else HubWarn("title update: " + PathUtf8(package.filename()) + ": " + text);
    {
      std::lock_guard lock(s->mutex);
      s->summary = text;
    }
    s->done = true;
  }).detach();
}

void TitleUpdateImport::Stop() {
  if (!running()) return;
  shared_->stop = true;
  for (int i = 0; i < 60 && running(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(50));
}

std::string TitleUpdateImport::step() const {
  if (!shared_) return {};
  std::lock_guard lock(shared_->mutex);
  return shared_->step;
}

std::string TitleUpdateImport::TakeSummary() {
  if (!shared_ || !shared_->done) return {};
  std::lock_guard lock(shared_->mutex);
  return std::exchange(shared_->summary, {});
}

bool TitleUpdateImport::TakeChecked() {
  if (!shared_ || !shared_->done) return false;
  std::lock_guard lock(shared_->mutex);
  return std::exchange(shared_->checked, false);
}

}  // namespace coreoflight
