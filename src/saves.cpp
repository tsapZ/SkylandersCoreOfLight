#include "saves.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string_view>

#include "error_text.h"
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

ErrorText g_error;  // why the last copy failed (LastSaveError)

bool Failed(const std::error_code& ec, const fs::path& path) {
  const std::u8string u8 = path.filename().u8string();
  const std::string name(u8.begin(), u8.end());
  g_error = FileError(ec.message() + " (" + name + ")", name, ec);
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
#ifndef _WIN32
      // Windows keeps a copied file's time, Linux gives it the time of copying: the lists show when a copy was saved,
      // and RestorePhotos tells by it which picture belongs to the save.
      std::error_code time_ec;
      const auto time = fs::last_write_time(it->path(), time_ec);
      if (!ec && !time_ec) fs::last_write_time(target, time, time_ec);
#endif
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
  s.options = IsOptionsFolder(s.name);
  s.number = SaveFolderNumber(s.name);
  return s;
}

constexpr char kPhoto[] = "_ALBM_";    // between a slot's name and its photo's number
constexpr char kPhotos[] = "photos";  // a copy's photos: <copy>\photos\<number>

// A photo's number as its folder's name ends with it: one to three digits.
bool PhotoNumber(const std::string& s) {
  return !s.empty() && s.size() <= 3 && std::all_of(s.begin(), s.end(), [](char c) { return c >= '0' && c <= '9'; });
}

// The slot a photo folder belongs to and the photo's number; false for any other save folder.
bool SplitPhoto(const std::string& name, std::string& slot, std::string& number) {
  const size_t at = name.rfind(kPhoto);
  if (at == std::string::npos || at == 0) return false;
  number = name.substr(at + sizeof(kPhoto) - 1);
  slot = name.substr(0, at);
  return PhotoNumber(number);
}

// The slot's photo of that number, there or not.
SaveSlot PhotoSlot(const SaveSlot& slot, const std::string& number) {
  return SlotOf(slot.folder.parent_path() / Utf8Path(slot.name + kPhoto + number));
}

// The folders of a copy's photos, each named by its number.
std::vector<fs::path> PhotosInCopy(const fs::path& copy) {
  std::vector<fs::path> out;
  std::error_code ec;
  for (fs::directory_iterator it(copy / kPhotos, ec), end; !ec && it != end; it.increment(ec)) {
    std::error_code ec2;
    if (PhotoNumber(PathUtf8(it->path().filename())) && fs::is_directory(it->path() / "package", ec2)) {
      out.push_back(it->path());
    }
  }
  return out;
}

// The numbers of the photos the slot's file lists: its album has each photo's name as plain text.
std::vector<std::string> ListedPhotos(const SaveSlot& slot) {
  std::vector<std::string> numbers;
  const std::string key = slot.name + kPhoto;
  std::error_code ec;
  for (fs::directory_iterator it(slot.folder, ec), end; !ec && it != end; it.increment(ec)) {
    std::ifstream in(it->path(), std::ios::binary);
    const std::string bytes{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    for (size_t at = bytes.find(key); at != std::string::npos; at = bytes.find(key, at + 1)) {
      size_t stop = at + key.size();
      while (stop < bytes.size() && bytes[stop] >= '0' && bytes[stop] <= '9') ++stop;
      const std::string number = bytes.substr(at + key.size(), stop - at - key.size());
      if (PhotoNumber(number) && std::find(numbers.begin(), numbers.end(), number) == numbers.end()) {
        numbers.push_back(number);
      }
    }
  }
  return numbers;
}

// Whether the copy has every photo of the slot as it is now (half a photo: its last whole version, as BackupSave).
bool HasPhotosOf(const fs::path& copy, const SaveSlot& slot) {
  for (const SaveSlot& photo : PhotosOf(slot)) {
    std::string name, number;
    if (!SplitPhoto(photo.name, name, number)) continue;
    const uint64_t now = Unfinished(photo) ? NewestFile(SdkCopy(photo, "pending") / "package") : photo.written;
    if (NewestFile(copy / kPhotos / number / "package") < now) return false;
  }
  return true;
}

// The user data folder a save is in: <user data>\<profile>\<title id>\00000001\<save>.
fs::path UserDataOf(const SaveSlot& slot) {
  return slot.folder.parent_path().parent_path().parent_path().parent_path();
}

// The bytes of a small file; false when it isn't there or can't be read.
bool SmallFile(const fs::path& file, std::string& bytes) {
  std::ifstream in(file, std::ios::binary);
  if (!in) return false;
  bytes.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  return !in.bad();
}

// Those of a save's Boom 5000 files that are below `root` (the user data, or a copy), by their names from there on.
std::vector<std::string> BoomFilesIn(const fs::path& root, const std::string& save) {
  std::vector<std::string> names = BoomFileNames(save);
  std::erase_if(names, [&](const std::string& name) {
    std::error_code ec;
    return !fs::is_regular_file(root / Utf8Path(name), ec);
  });
  return names;
}

// Copies them from `from` to `to`. The game replaces the file with two renames, so one can be gone between the look and the copy
// of a save made while it runs: its other version is in the copy then.
bool CopyBoomFiles(const fs::path& from, const fs::path& to, const std::string& save) {
  for (const std::string& name : BoomFilesIn(from, save)) {
    std::error_code ec, gone;
    fs::create_directories((to / Utf8Path(name)).parent_path(), ec);
    if (!ec) fs::copy_file(from / Utf8Path(name), to / Utf8Path(name), fs::copy_options::overwrite_existing, ec);
    if (ec && fs::exists(from / Utf8Path(name), gone)) return Failed(ec, to / Utf8Path(name));
  }
  return true;
}

// Whether the copy has the slot's Boom 5000 parts as they are now: a pack can be bought without the save being written again.
bool HasBoomFilesOf(const fs::path& copy, const SaveSlot& slot) {
  for (const std::string& name : BoomFilesIn(UserDataOf(slot), slot.name)) {
    std::string now, then;
    if (!SmallFile(UserDataOf(slot) / Utf8Path(name), now)) continue;  // not to be read now: no reason for a copy every time
    if (!SmallFile(copy / Utf8Path(name), then) || now != then) return false;
  }
  return true;
}

// The copy's Boom 5000 parts in the slot's place, when it has any. Both of its files or none: the .bak that is there belongs to
// other parts.
bool RestoreBoomFiles(const fs::path& copy, const SaveSlot& slot) {
  const fs::path data = UserDataOf(slot);
  const std::vector<std::string> ours = BoomFilesIn(copy, slot.name);
  if (ours.empty()) return true;
  if (!CopyBoomFiles(copy, data, slot.name)) return false;
  for (const std::string& name : BoomFilesIn(data, slot.name)) {
    std::error_code ec;
    if (std::find(ours.begin(), ours.end(), name) == ours.end()) fs::remove(data / Utf8Path(name), ec);
    if (ec) return Failed(ec, data / Utf8Path(name));
  }
  return true;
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

// The save folder, its header and a manifest like the SDK's into `to`.
bool CopySave(const SaveSlot& slot, const fs::path& to) {
  if (!CopyTree(slot.folder, to / "package")) return false;
  std::error_code ec;
  // A header that is there but can't be copied fails the copy: an import deletes the save after it
  // (code review t18: the copy said yes without its header, and the header was gone).
  if (fs::exists(slot.header, ec)) {
    fs::copy_file(slot.header, to / "header", fs::copy_options::overwrite_existing, ec);
  }
  if (ec) return Failed(ec, slot.header);
  // The SDK's manifest: the save folder and its header, relative to the user data.
  const fs::path title = slot.folder.parent_path().parent_path();
  const std::string header = std::string(kProfileFolder) + "\\" + PathUtf8(title.filename()) +
                             "\\Headers\\00000001\\" + PathUtf8(slot.folder.filename()) + ".header";
  std::ofstream manifest(to / "manifest.txt", std::ios::binary);
  manifest << RelativeSave(slot) << "\n" << header << "\n";
  manifest.close();
  if (manifest.fail()) return Failed(std::make_error_code(std::errc::io_error), to / "manifest.txt");
  return true;
}

// A copy's package and header in the save's place; what is there goes.
bool PutInPlace(const fs::path& copy, const SaveSlot& slot) {
  std::error_code ec;
  fs::remove_all(slot.folder, ec);
  if (!CopyTree(copy / "package", slot.folder)) return false;
  if (fs::exists(copy / "header", ec)) {
    fs::create_directories(slot.header.parent_path(), ec);
    fs::copy_file(copy / "header", slot.header, fs::copy_options::overwrite_existing, ec);
    if (ec) return Failed(ec, slot.header);
  }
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

std::string LastSaveError() { return g_error.log; }

std::string LastSaveErrorText(bool german) { return g_error.In(german); }

fs::path BackupsDir(const Profile& p, const Game& game, bool update) {
  return SkylandersDir() / "Backups" / (std::string(game.key) + (update ? " update" : "")) /
         (p.id.empty() ? fs::path("main") : Utf8Path(p.id));
}

bool IsOptionsFolder(const std::string& name) { return name.ends_with("OPTIONS") || name.ends_with("Global Data"); }

bool IsPhotoFolder(const std::string& name) {
  std::string slot, number;
  return SplitPhoto(name, slot, number);
}

std::vector<std::string> BoomFileNames(const std::string& save) {
  constexpr std::string_view kGame = "SUPERCHARGERS_";  // its four slots; "SUPERCHARGERS_OPTIONS" is no game
  if (save.size() != kGame.size() + 1 || !save.starts_with(kGame) || save.back() < '0' || save.back() > '3') return {};
  const std::string file = std::string("boom5000/slot_") + save.back() + ".txt";
  return {file, file + ".bak"};
}

bool SetBoomFilesAside(const fs::path& user_data, const std::string& save,
                       const std::function<bool(const fs::path&, const fs::path&)>& move) {
  const std::vector<std::string> names = BoomFileNames(save);
  for (const std::string& name : BoomFilesIn(user_data, save)) {
    const fs::path file = user_data / Utf8Path(names.front());
    fs::path to = WithPathSuffix(file, ".old");
    std::error_code ec;
    for (int n = 2; fs::exists(to, ec) && n < 100; ++n) to = WithPathSuffix(file, ".old." + std::to_string(n));
    if (fs::exists(to, ec) || !move(user_data / Utf8Path(name), to)) return false;
  }
  return true;
}

std::vector<SaveSlot> PhotosOf(const SaveSlot& slot) {
  std::vector<SaveSlot> photos;
  std::error_code ec;
  for (fs::directory_iterator it(slot.folder.parent_path(), ec), end; !ec && it != end; it.increment(ec)) {
    std::string name, number;
    if (!SplitPhoto(PathUtf8(it->path().filename()), name, number) || name != slot.name) continue;
    std::error_code ec2;
    if (!it->is_directory(ec2)) continue;
    SaveSlot photo = SlotOf(it->path());
    photo.written = NewestFile(photo.folder);
    if (photo.written) photos.push_back(std::move(photo));
  }
  SortSlots(photos);
  return photos;
}

int SaveFolderNumber(const std::string& name) {
  if (IsPhotoFolder(name)) return 0;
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

namespace {
// Every save folder of the game with a file in it: the saves, or the photos.
std::vector<SaveSlot> SaveFolders(const Profile& p, const fs::path& exe, bool photos) {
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
      if (IsPhotoFolder(s.name) != photos) continue;
      s.written = NewestFile(s.folder);
      if (s.written) slots.push_back(std::move(s));
    }
  }
  SortSlots(slots);
  return slots;
}
}  // namespace

std::vector<SaveSlot> ListSaves(const Profile& p, const fs::path& exe) { return SaveFolders(p, exe, false); }

std::vector<SaveSlot> PhotosWithoutSlot(const Profile& p, const fs::path& exe) {
  const std::vector<SaveSlot> slots = ListSaves(p, exe);
  std::vector<SaveSlot> photos = SaveFolders(p, exe, true);
  std::erase_if(photos, [&](const SaveSlot& photo) {
    std::string name, number;
    SplitPhoto(photo.name, name, number);
    return std::any_of(slots.begin(), slots.end(), [&](const SaveSlot& s) {
      return s.name == name && s.folder.parent_path() == photo.folder.parent_path();
    });
  });
  return photos;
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
    if (IsPhotoFolder(save)) return;  // comes back with its slot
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
  bool ok = CopySave(slot, to);
  for (const SaveSlot& photo : ok ? PhotosOf(slot) : std::vector<SaveSlot>{}) {
    std::string name, number;
    if (!SplitPhoto(photo.name, name, number)) continue;
    // Half a photo (the game crashed writing it): its last whole version, which the game's next start puts back.
    const fs::path pending = SdkCopy(photo, "pending"), photo_to = to / kPhotos / number;
    ok = Unfinished(photo) ? CopyTree(pending, photo_to) : CopySave(photo, photo_to);
    if (!ok) break;
  }
  ok = ok && CopyBoomFiles(UserDataOf(slot), to, slot.name);
  if (!ok) {
    // A copy that fails half way is deleted again: ListCopies would offer its empty package as a copy to put back.
    fs::remove_all(to, ec);
    return false;
  }
  if (mark) std::ofstream(to / mark, std::ios::binary) << "1\n";
  return true;
}

namespace {
// The photos of a save just brought back. Its copy's own go in their place; then those its file lists that are still
// missing come from another copy: the newest that isn't newer than the save (a photo's number is used again once the
// photo is deleted, so a later one is another picture).
bool RestorePhotos(const Profile& p, const Game& game, const SaveSlot& slot, const SaveCopy& copy,
                   const std::vector<SaveCopy>& copies) {
  std::error_code ec;
  for (const fs::path& from : PhotosInCopy(copy.folder)) {
    const SaveSlot photo = PhotoSlot(slot, PathUtf8(from.filename()));
    if (Unfinished(photo) && !PutBackUnfinished(photo)) return false;
    if (!PutInPlace(from, photo)) return false;
  }
  constexpr uint64_t kMinute = 600'000'000;  // the album's photo is written a moment before or after the slot
  for (const std::string& number : ListedPhotos(slot)) {
    const SaveSlot photo = PhotoSlot(slot, number);
    if (fs::is_directory(photo.folder, ec) || Unfinished(photo)) continue;
    std::vector<std::pair<uint64_t, fs::path>> found;
    for (const SaveCopy& c : copies) {
      const fs::path from = c.folder / kPhotos / number;
      if (fs::is_directory(from / "package", ec)) found.emplace_back(NewestFile(from / "package"), from);
    }
    for (const SaveCopy& c : ListCopies(p, game, {}, photo)) found.emplace_back(c.written, c.folder);
    std::erase_if(found, [&](const auto& f) { return !f.first || f.first > copy.written + kMinute; });
    if (found.empty()) continue;  // the game says itself that the picture isn't there
    if (!PutInPlace(std::max_element(found.begin(), found.end())->second, photo)) return false;
  }
  return true;
}
}  // namespace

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
  const std::vector<SaveCopy> copies = ListCopies(p, game, {}, slot);
  if (fs::exists(slot.folder, ec)) {
    if (!BackupSave(p, game, slot, "before-restore")) return false;
  } else {
    // The slot is gone, its photos aren't: those the copy has another version of are kept as well.
    for (const fs::path& from : PhotosInCopy(copy.folder)) {
      const SaveSlot photo = PhotoSlot(slot, PathUtf8(from.filename()));
      if (fs::exists(photo.folder, ec) && !BackupSave(p, game, photo, "before-restore")) return false;
    }
    // So are the Boom 5000 parts that are left of it, when the copy brings its own.
    auto move = [](const fs::path& from, const fs::path& to) {
      std::error_code why;
      fs::rename(from, to, why);
      return !why || Failed(why, from);
    };
    if (!BoomFilesIn(copy.folder, slot.name).empty() && !HasBoomFilesOf(copy.folder, slot) &&
        !SetBoomFilesAside(UserDataOf(slot), slot.name, move)) {
      return false;
    }
  }
  // The parts first: when they can't be written, the save is still the one that was there.
  return RestoreBoomFiles(copy.folder, slot) && PutInPlace(copy.folder, slot) && RestorePhotos(p, game, slot, copy, copies);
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
    if (!autos.empty() && autos.front().written >= slot.written && HasPhotosOf(autos.front().folder, slot) &&
        HasBoomFilesOf(autos.front().folder, slot)) {
      continue;  // unchanged since
    }
    if (!BackupSave(p, game, slot, "auto")) continue;
    ++made;
    autos = automatic();
    std::error_code ec;
    for (size_t i = keep; i < autos.size(); ++i) fs::remove_all(autos[i].folder, ec);
  }
  return made;
}

}  // namespace coreoflight
