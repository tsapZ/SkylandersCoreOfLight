#pragma once

// A game's saves and copies of them (saves.cpp; the owner's wish, 2026-10-23: manage the saves in
// the launcher). A game keeps each save as a folder in the profile's user data,
// <user data>\B13EBABEBABEBABE\<title id>\00000001\<save> (one .xsg file in it), with its content
// header in ...\<title id>\Headers\00000001\<save>.header. On every save the SDK first keeps the
// version before it, <user data>\save-backup\previous\<profile>_<title>_00000001_<save>, as
// package\ (the save folder's files), header and manifest.txt (the two paths, relative to the user
// data). The launcher's own copies have the same layout, in
// Documents\Skylanders\Backups\<game key>\<profile id, "main" for the main profile>\<save>\<date>.
// Imaginators keeps each photo of a slot's album as a save folder of its own beside the slot's,
// IMAGINATORS_<slot>_ALBM_<number> (its code's "%s_%d_ALBM_%02d", at most 20 a slot, 300 KB each); the slot's own
// file only lists them. They are no saves here: a copy of the slot has them in photos\<number>\ (package\, header and
// manifest.txt again), and a copy without photos\ was made of a slot without any, by the SDK, or by an older
// launcher, which kept each photo's copies like a save's own, in ...\<photo>\<date>.
// While a save is being written its old version is in <user data>\save-backup\pending\... instead, in the same layout;
// a game that stopped then puts it back at its next start.
// SuperChargers with its title update keeps what a slot won from the Boom 5000 in a small file of ours beside the saves,
// <user data>\boom5000\slot_<n>.txt for SUPERCHARGERS_<n>, the version before it as .bak (SuperChargersRecomp's
// src/game/boom_packs.h). The save doesn't know them, so they go with it here: a copy has them in boom5000\. The game says what a
// damaged one is worth; here they are only bytes.

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace coreoflight {

struct Game;
struct Profile;

struct SaveSlot {
  std::string name;              // the save folder's name, "SWAPFORCE_2"
  std::filesystem::path folder;  // the save folder
  std::filesystem::path header;  // its content header
  uint64_t written = 0;          // its newest file, as a Windows file time
  bool options = false;          // the game's options (IsOptionsFolder), not a game
  int number = 0;                // the slot as the game's screen counts it (SaveFolderNumber), 0 if none
};

struct SaveCopy {
  std::filesystem::path folder;  // with package\, header and manifest.txt
  uint64_t written = 0;          // its save's newest file
  bool previous = false;         // the SDK's version before the last save (or before one that was never finished)
  bool before_restore = false;   // made by a restore, of the save it replaced
  bool automatic = false;        // made by AutoBackup
};

// A save folder's slot as the game's own slot screen counts it, from 1: the number after the last '_' (at most
// three digits), plus one for SuperChargers and Imaginators, whose folders count from 0. 0 when the name has none
// ("..._OPTIONS"). Seen in a player's folders: SuperChargers' only save SUPERCHARGERS_0, Imaginators _0 and _1,
// Swap Force SWAPFORCE_1 and _2, Trap Team Save_Slot_1; SuperChargers' code formats the name with '%d' from the
// save object's index unchanged (0x8299B0xx). `name` may carry more in front ("..._IMAGINATORS_0"). 0 for a photo.
int SaveFolderNumber(const std::string& name);
// Whether a save folder holds the game's options, no game: "..._OPTIONS", in Spyro's Adventure "Skylanders - Global Data"
// (its GLOBAL.DAT is four volumes and a few switches, compared in several players' folders 2026-12-24).
bool IsOptionsFolder(const std::string& name);
// Whether a save folder is a photo of an Imaginators slot's album ("IMAGINATORS_0_ALBM_13"), no save.
bool IsPhotoFolder(const std::string& name);
// The photos of the slot that are there now, by name.
std::vector<SaveSlot> PhotosOf(const SaveSlot& slot);
// The photos there whose slot is gone: an import moves them out of the way of the new saves.
std::vector<SaveSlot> PhotosWithoutSlot(const Profile& p, const std::filesystem::path& exe);

// Where a save's Boom 5000 parts are, from the user data on: "boom5000/slot_0.txt" and "boom5000/slot_0.txt.bak" for
// "SUPERCHARGERS_0", nothing for any other save.
std::vector<std::string> BoomFileNames(const std::string& save);
// Puts what is there of them aside, as <file>.old (.old.2 and so on when there is one): the parts of a game that is gone, before
// another one comes into its slot. `move` does the moving (false when it failed), so that an import can undo it.
bool SetBoomFilesAside(const std::filesystem::path& user_data, const std::string& save,
                       const std::function<bool(const std::filesystem::path& from, const std::filesystem::path& to)>& move);

// The profile's saves of the game (exe: which game), games first by number, then the options; photos are left out.
std::vector<SaveSlot> ListSaves(const Profile& p, const std::filesystem::path& exe);
// The same, with the saves that are gone but have a copy to bring back (`written` is 0): for the Saves screen.
std::vector<SaveSlot> ListSavesWithCopies(const Profile& p, const Game& game, const std::filesystem::path& exe);
// The copies of a save: the SDK's versions first, then the launcher's, newest first.
std::vector<SaveCopy> ListCopies(const Profile& p, const Game& game, const std::filesystem::path& exe,
                                 const SaveSlot& slot);
// Copies the save, its photos and its Boom 5000 parts with it, into the launcher's backups; `mark` names a marker file in the copy
// ("before-restore", "auto") that says how it was made.
bool BackupSave(const Profile& p, const Game& game, const SaveSlot& slot, const char* mark = nullptr);
// Puts the last whole version of every save the game crashed writing back in its place, as the game's next start does:
// before saves are replaced (a restore does it for its own), else that start puts them over the new ones. Not while
// the game runs. False when one couldn't be moved (LastSaveError).
bool PutBackUnfinishedSaves(const Profile& p, const std::filesystem::path& exe);
// Puts the copy back as the save; the save as it is now is backed up first (before_restore). Not while the game runs.
// Its photos come back with it, over those of the same number; every other photo that is there stays. A photo the
// save lists that is neither there nor in the copy is looked for in the other copies. The Boom 5000 parts become the copy's;
// a copy without any (the SDK's, an older launcher's, or of a slot without parts) leaves those that are there.
bool RestoreSave(const Profile& p, const Game& game, const SaveSlot& slot, const SaveCopy& copy);
// The automatic copies (the owner's wish, 2026-10-23: in case a save breaks): each save that changed
// since its last automatic copy is copied (marked "auto"), and only the newest `keep` automatic
// copies of a save stay. A save is about 100 KB, a photo 300 KB. Half a save (the game crashed writing it) is left out. How many
// were copied.
int AutoBackup(const Profile& p, const Game& game, const std::filesystem::path& exe, size_t keep = 10);
// Why the last copy or restore failed: for the log, and for the player.
std::string LastSaveError();
std::string LastSaveErrorText(bool german);
// Where the launcher's copies of the profile's saves of the game are. `update`: the copies of the saves it plays with
// its title update, in a folder of their own ("imaginators update"): a save the update changed doesn't load without
// it, and the saves of both have the same names.
std::filesystem::path BackupsDir(const Profile& p, const Game& game, bool update);

}  // namespace coreoflight
