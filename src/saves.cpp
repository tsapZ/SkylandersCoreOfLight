#include "saves.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>

#include "games.h"
#include "platform.h"
#include "profiles.h"

namespace coreoflight {
namespace fs = std::filesystem;
namespace {

constexpr char kProfileFolder[] = "B13EBABEBABEBABE";  // the profile the games save as

fs::path Utf8Path(const std::string& s) { return PathFromUtf8(s); }

uint64_t FileTime(const fs::path& path) { return PathFileTimeTicks(path); }

// The newest file in a folder and below (copies keep their files' times).
uint64_t NewestFile(const fs::path& dir) {
  std::error_code ec;
  uint64_t newest = 0;
  for (fs::recursive_directory_iterator it(dir, ec), end; it != end; it.increment(ec)) {
    if (ec) break;
    if (it->is_regular_file(ec)) newest = std::max(newest, FileTime(it->path()));
  }
  return newest;
}

fs::path UserData(const Profile& p, const fs::path& exe) { return GameDataFolder(p, exe); }

// The save folder and its header as the SDK's manifest names them, relative to the user data.
std::string RelativeSave(const SaveSlot& slot) {
  const fs::path title = slot.folder.parent_path().parent_path();
  return std::string(kProfileFolder) + "\\" + PathUtf8(title.filename()) + "\\00000001\\" +
         PathUtf8(slot.folder.filename());
}

std::string g_error;  // why the last copy failed (LastSaveError)

bool Failed(const std::error_code& ec, const fs::path& path) {
  const std::u8string u8 = path.filename().u8string();
  g_error = ec.message() + " (" + std::string(u8.begin(), u8.end()) + ")";
  return false;
}

// Every file and folder below `from` into `to` (made if missing), files overwritten.
bool CopyTree(const fs::path& from, const fs::path& to) {
  std::error_code ec;
  fs::create_directories(to, ec);
  if (ec) return Failed(ec, to);
  for (fs::recursive_directory_iterator it(from, ec), end; it != end; it.increment(ec)) {
    if (ec) return Failed(ec, from);
    const fs::path target = to / fs::relative(it->path(), from, ec);
    if (ec) return Failed(ec, it->path());
    if (it->is_directory(ec)) {
      fs::create_directories(target, ec);
    } else {
      fs::copy_file(it->path(), target, fs::copy_options::overwrite_existing, ec);
    }
    if (ec) return Failed(ec, it->path());
  }
  if (ec) return Failed(ec, from);
  return true;
}

// <user data>\<profile>\<title id>\00000001\<save>: the SDK's folder for that save in save-backup\<kind>.
fs::path SdkCopy(const SaveSlot& slot, const char* kind) {
  const fs::path title = slot.folder.parent_path().parent_path();
  return title.parent_path().parent_path() / "save-backup" / kind /
         PathFromUtf8(std::string(kProfileFolder) + "_" + PathUtf8(title.filename()) + "_00000001_" +
                      PathUtf8(slot.folder.filename()));
}

// The game stopped while it wrote this save: what is in the save's folder is half of it, and the last whole one is
// in save-backup\pending, which the game's next start puts in its place (the SDK's RecoverInterruptedReplacements).
// Also true for the moment a running game saves.
bool Unfinished(const SaveSlot& slot) {
  std::error_code ec;
  return fs::is_directory(SdkCopy(slot, "pending") / "package", ec);
}

// Puts the last whole version of such a save in its place, as the game's next start does. What stands there is half a
// save. The package moves last: when a step fails, save-backup\pending is still complete, for another try here or for
// the game's next start, and the half save is where it was.
bool PutBackUnfinished(const SaveSlot& slot) {
  const fs::path pending = SdkCopy(slot, "pending"), half = pending / "half";
  std::error_code ec;
  if (fs::exists(pending / "header", ec)) {
    fs::create_directories(slot.header.parent_path(), ec);
    fs::copy_file(pending / "header", slot.header, fs::copy_options::overwrite_existing, ec);
    if (ec) return Failed(ec, slot.header);
  }
  fs::remove_all(half, ec);  // left by a try that was cut off
  const bool there = fs::exists(slot.folder, ec);
  if (there) {
    fs::rename(slot.folder, half, ec);
    if (ec) return Failed(ec, slot.folder);
  } else {
    fs::create_directories(slot.folder.parent_path(), ec);
  }
  fs::rename(pending / "package", slot.folder, ec);
  if (ec) {
    const std::error_code why = ec;
    if (there) fs::rename(half, slot.folder, ec);
    return Failed(why, slot.folder);
  }
  fs::remove_all(pending, ec);  // without its package the game's next start ignores and deletes it
  return true;
}

// The save in `folder`, with its content header's place and its number; `written` is left to the caller.
SaveSlot SlotOf(const fs::path& folder) {
  SaveSlot s;
  s.folder = folder;
  s.name = PathUtf8(folder.filename());
  s.header = folder.parent_path().parent_path() / "Headers" / "00000001" / WithPathSuffix(folder.filename(), ".header");
  s.options = s.name.size() >= 7 && s.name.compare(s.name.size() - 7, 7, "OPTIONS") == 0;
  s.number = SaveFolderNumber(s.name);
  return s;
}

void SortSlots(std::vector<SaveSlot>& slots) {
  std::sort(slots.begin(), slots.end(), [](const SaveSlot& a, const SaveSlot& b) {
    if (a.options != b.options) return b.options;
    if (a.number != b.number) return a.number < b.number;
    return a.name < b.name;
  });
}

// The title id and the save folder a copy's manifest.txt names in its first line, the save's path from the user data
// on (RelativeSave; the SDK on Linux writes '/'); false when it isn't such a path.
bool ManifestSave(const fs::path& manifest, std::string& title, std::string& save) {
  std::ifstream in(manifest, std::ios::binary);
  std::string line;
  if (!std::getline(in, line)) return false;
  if (!line.empty() && line.back() == '\r') line.pop_back();
  std::vector<std::string> parts(1);
  for (const char c : line) {
    if (c == '/' || c == '\\') {
      parts.emplace_back();
    } else {
      parts.back() += c;
    }
  }
  if (parts.size() != 4 || parts[0] != kProfileFolder || parts[2] != "00000001") return false;
  if (parts[1].size() != 8 || parts[1].find_first_not_of("0123456789abcdefABCDEF") != std::string::npos) return false;
  if (parts[3].empty() || parts[3] == "." || parts[3] == ".." || parts[3].find(':') != std::string::npos) return false;
  title = parts[1];
  save = parts[3];
  return true;
}

std::string NowName() {
  const LocalDateTime t = NowLocalDateTime();
  char text[32];
  std::snprintf(text, sizeof(text), "%04d-%02d-%02d %02d-%02d-%02d", t.year, t.month, t.day, t.hour, t.minute,
                t.second);
  return text;
}

}  // namespace

std::string LastSaveError() { return g_error; }

fs::path BackupsDir(const Profile& p, const Game& game, bool update) {
  return SkylandersDir() / "Backups" / (std::string(game.key) + (update ? " update" : "")) /
         (p.id.empty() ? fs::path("main") : Utf8Path(p.id));
}

int SaveFolderNumber(const std::string& name) {
  const size_t at = name.rfind('_');
  if (at == std::string::npos || at + 1 >= name.size() || name.size() - at > 4) return 0;
  if (!std::all_of(name.begin() + at + 1, name.end(), [](char c) { return c >= '0' && c <= '9'; })) return 0;
  const int number = std::atoi(name.c_str() + at + 1);
  auto game_is = [&](const char* game) {
    const size_t length = std::strlen(game);
    if (at < length) return false;
    for (size_t i = 0; i < length; ++i) {
      const char c = name[at - length + i];
      if ((c >= 'a' && c <= 'z' ? char(c - 'a' + 'A') : c) != game[i]) return false;
    }
    return true;
  };
  return game_is("SUPERCHARGERS") || game_is("IMAGINATORS") ? number + 1 : number;
}

std::vector<SaveSlot> ListSaves(const Profile& p, const fs::path& exe) {
  std::vector<SaveSlot> slots;
  std::error_code ec;
  for (fs::directory_iterator title(UserData(p, exe) / kProfileFolder, ec), end; title != end; title.increment(ec)) {
    if (ec) break;
    if (!title->is_directory(ec)) continue;
    std::error_code ec2;
    for (fs::directory_iterator save(title->path() / "00000001", ec2), end2; save != end2; save.increment(ec2)) {
      if (ec2) break;
      if (!save->is_directory(ec2)) continue;
      SaveSlot s = SlotOf(save->path());
      s.written = NewestFile(s.folder);
      if (s.written) slots.push_back(std::move(s));
    }
  }
  SortSlots(slots);
  return slots;
}

bool PutBackUnfinishedSaves(const Profile& p, const fs::path& exe) {
  const fs::path data = UserData(p, exe);
  std::vector<SaveSlot> slots;
  std::error_code ec;
  for (fs::directory_iterator it(data / "save-backup" / "pending", ec), end; !ec && it != end; it.increment(ec)) {
    std::string title, save;
    if (!ManifestSave(it->path() / "manifest.txt", title, save)) continue;
    slots.push_back(SlotOf(data / kProfileFolder / Utf8Path(title) / "00000001" / Utf8Path(save)));
  }
  for (const SaveSlot& slot : slots) {
    if (Unfinished(slot) && !PutBackUnfinished(slot)) return false;
  }
  return true;
}

std::vector<SaveSlot> ListSavesWithCopies(const Profile& p, const Game& game, const fs::path& exe) {
  std::vector<SaveSlot> slots = ListSaves(p, exe);
  const fs::path data = UserData(p, exe);
  auto add = [&](const fs::path& copy) {
    std::error_code ec;
    std::string title, save;
    if (!fs::is_directory(copy / "package", ec) || !ManifestSave(copy / "manifest.txt", title, save)) return;
    const fs::path folder = data / kProfileFolder / Utf8Path(title) / "00000001" / Utf8Path(save);
    for (const SaveSlot& s : slots) {
      if (s.folder == folder) return;
    }
    slots.push_back(SlotOf(folder));
  };
  std::error_code ec;
  for (const char* kind : {"pending", "previous"}) {
    for (fs::directory_iterator it(data / "save-backup" / kind, ec), end; !ec && it != end; it.increment(ec)) {
      add(it->path());
    }
  }
  for (fs::directory_iterator save(BackupsDir(p, game, InUpdateFolder(p, data)), ec), end; !ec && save != end;
       save.increment(ec)) {
    std::error_code ec2;
    for (fs::directory_iterator it(save->path(), ec2), end2; !ec2 && it != end2; it.increment(ec2)) add(it->path());
  }
  SortSlots(slots);
  return slots;
}

std::vector<SaveCopy> ListCopies(const Profile& p, const Game& game, const fs::path& exe, const SaveSlot& slot) {
  std::vector<SaveCopy> copies;
  std::error_code ec;
  (void)exe;
  // "pending" first: there only after a crash in the middle of saving, and then the newest whole one.
  for (const char* kind : {"pending", "previous"}) {
    const fs::path copy = SdkCopy(slot, kind);
    if (fs::is_directory(copy / "package", ec)) {
      copies.push_back({copy, NewestFile(copy / "package"), true, false, false});
    }
  }
  std::vector<SaveCopy> own;
  // The launcher's copies are kept by the save's name alone, and two title ids can have a save of that name: only this
  // one's. A copy whose manifest can't be read is offered as before.
  auto same_title = [&](const fs::path& copy) {
    std::string title, save;
    if (!ManifestSave(copy / "manifest.txt", title, save)) return true;
    const std::string mine = PathUtf8(slot.folder.parent_path().parent_path().filename());
    return std::equal(title.begin(), title.end(), mine.begin(), mine.end(), [](unsigned char a, unsigned char b) {
      return std::tolower(a) == std::tolower(b);
    });
  };
  const fs::path backups = BackupsDir(p, game, InUpdateFolder(p, slot.folder));
  for (fs::directory_iterator it(backups / slot.folder.filename(), ec), end; it != end; it.increment(ec)) {
    if (ec) break;
    if (!fs::is_directory(it->path() / "package", ec) || !same_title(it->path())) continue;
    own.push_back({it->path(), NewestFile(it->path() / "package"), false,
                   fs::exists(it->path() / "before-restore", ec), fs::exists(it->path() / "auto", ec)});
  }
  // Newest first: by the copy's name, its date and time.
  std::sort(own.begin(), own.end(), [](const SaveCopy& a, const SaveCopy& b) { return a.folder > b.folder; });
  copies.insert(copies.end(), own.begin(), own.end());
  return copies;
}

bool BackupSave(const Profile& p, const Game& game, const SaveSlot& slot, const char* mark) {
  std::error_code ec;
  // Two copies of saves with the same name in the same second (the same save name under two title ids,
  // backed up one after the other by an import) get their own folders (code review t18, 2026-11-26).
  const fs::path backups = BackupsDir(p, game, InUpdateFolder(p, slot.folder));
  fs::path to = backups / slot.folder.filename() / Utf8Path(NowName());
  for (int n = 2; fs::exists(to, ec) && n < 100; ++n) {
    to = backups / slot.folder.filename() / Utf8Path(NowName() + " (" + std::to_string(n) + ")");
  }
  // A copy that fails half way is deleted again: ListCopies would offer its empty package as a copy to put back.
  auto failed = [&](const std::error_code& why, const fs::path& path) {
    Failed(why, path);
    std::error_code ignore;
    fs::remove_all(to, ignore);
    return false;
  };
  if (!CopyTree(slot.folder, to / "package")) {
    const std::string why = g_error;
    std::error_code ignore;
    fs::remove_all(to, ignore);
    g_error = why;
    return false;
  }
  // A header that is there but can't be copied fails the copy: an import deletes the save after it
  // (code review t18: the copy said yes without its header, and the header was gone).
  if (fs::exists(slot.header, ec)) {
    fs::copy_file(slot.header, to / "header", fs::copy_options::overwrite_existing, ec);
    if (ec) return failed(ec, slot.header);
  } else if (ec) {
    return failed(ec, slot.header);
  }
  // The SDK's manifest: the save folder and its header, relative to the user data.
  const std::string save = RelativeSave(slot);
  const fs::path title = slot.folder.parent_path().parent_path();
  const std::string header = std::string(kProfileFolder) + "\\" + PathUtf8(title.filename()) +
                             "\\Headers\\00000001\\" + PathUtf8(slot.folder.filename()) + ".header";
  std::ofstream manifest(to / "manifest.txt", std::ios::binary);
  manifest << save << "\n" << header << "\n";
  if (mark) std::ofstream(to / mark, std::ios::binary) << "1\n";
  return manifest.good();
}

bool RestoreSave(const Profile& p, const Game& game, const SaveSlot& slot, const SaveCopy& copy) {
  std::error_code ec;
  if (!fs::is_directory(copy.folder / "package", ec)) return false;
  // After a crash in the middle of saving: the last whole save back first. Left for later, the game's next start would
  // put it over the version brought back here (Core of Light #255).
  if (Unfinished(slot)) {
    const bool this_one = copy.folder == SdkCopy(slot, "pending");
    if (!PutBackUnfinished(slot)) return false;
    if (this_one) return true;
  }
  if (fs::exists(slot.folder, ec) && !BackupSave(p, game, slot, "before-restore")) return false;
  fs::remove_all(slot.folder, ec);
  if (!CopyTree(copy.folder / "package", slot.folder)) return false;
  if (fs::exists(copy.folder / "header", ec)) {
    fs::create_directories(slot.header.parent_path(), ec);
    fs::copy_file(copy.folder / "header", slot.header, fs::copy_options::overwrite_existing, ec);
  }
  return !ec;
}

int AutoBackup(const Profile& p, const Game& game, const fs::path& exe, size_t keep) {
  int made = 0;
  for (const SaveSlot& slot : ListSaves(p, exe)) {
    // Half a save: the copy would be the newest one offered and wouldn't load. The game's next start puts the whole
    // one back, and the copy after that session has it.
    if (Unfinished(slot)) continue;
    auto automatic = [&] {
      std::vector<SaveCopy> autos;
      for (const SaveCopy& c : ListCopies(p, game, exe, slot)) {
        if (c.automatic) autos.push_back(c);  // newest first
      }
      return autos;
    };
    std::vector<SaveCopy> autos = automatic();
    if (!autos.empty() && autos.front().written >= slot.written) continue;  // unchanged since
    if (!BackupSave(p, game, slot, "auto")) continue;
    ++made;
    autos = automatic();
    std::error_code ec;
    for (size_t i = keep; i < autos.size(); ++i) fs::remove_all(autos[i].folder, ec);
  }
  return made;
}

}  // namespace coreoflight
