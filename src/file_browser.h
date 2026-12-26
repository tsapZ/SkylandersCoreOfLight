#pragma once

// Choosing a disc inside the launcher, with the controller as well as the keyboard and mouse
// (file_browser.cpp; the owner's wish, 2026-10-22, instead of the Windows file dialog, which a pad
// can't drive): folders and .iso files, a folder holding an unpacked disc (default.xex in it), and
// the drives and the usual folders (Downloads, Desktop, Documents) one level above a drive.
// "Discs suchen" (Y, or the first entry above the drives) looks for the owner's discs by itself:
// the ISOs in the usual folders and on the drives and the folders with a default.xex (unpacked
// discs), each read and known by its default.xex's SHA-256 as when setting one up, listed by game
// (disc_search.h).

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "launcher_style.h"
#include "disc_search.h"

namespace coreoflight {

struct TitleUpdateScan;  // title_update_import.h

// The other use: choosing the games folder (a colleague's wish, 2026-10-23, playing on SteamOS with
// the games on another drive): folders only, "Diesen Ordner nehmen" in each, and under Proton the
// Linux home folder among the places (Wine's Z: drive is the Linux root).
class FileBrowser {
 public:
  void Init(ImFont* regular, ImFont* bold, bool german, bool folders_only = false);
  // Opens in `folder` (the last one used if empty, else Downloads, or Documents for folders).
  void Open(const std::filesystem::path& folder = {});
  // In folders-only mode: the data folder is being chosen (data_move.h), not the games folder; the
  // title and the "this folder" row say so. Set before Open.
  void SetForData(bool data) {
    for_data_ = data;
    for_figures_ = false;
    for_wiiu_ = 0;
    for_3ds_ = false;
  }
  // In folders-only mode: the folder with the 3DS cartridge dumps (ds3_ui.h). Set before Open.
  void SetFor3ds(bool on) {
    for_3ds_ = on;
    for_data_ = false;
    for_figures_ = false;
    for_wiiu_ = 0;
  }
  // In folders-only mode: a folder of Imaginators figure files to import (figure_import.h, #34).
  // Set before Open; SetForData(false) or (true) ends it.
  void SetForFigures(bool figures) { for_figures_ = figures; }
  bool for_figures() const { return for_figures_; }
  // In folders-only mode: the player's extracted Wii U game for the Wii U figures (wiiu_figures.h, #56), or Cemu's
  // .wua of it (listed like a disc, #166): 1 SuperChargers, 2 Imaginators, 0 none. Set before Open; SetForData ends it.
  void SetForWiiu(int game) { for_wiiu_ = game; }
  int for_wiiu() const { return for_wiiu_; }
  // In disc mode: Imaginators' PS3 disc for its languages (language_import.h), not a disc to unpack;
  // the title and the note say so. Set before Open.
  void SetForLanguage(bool language, bool superchargers = false) {
    for_language_ = language;
    for_sc_language_ = language && superchargers;
  }
  // In disc mode: the .zip of "Meine Daten exportieren" to import (data_transfer.h, #40)
  // instead of a disc: .zip files listed, no disc search. Set before Open.
  void SetForBackup(bool backup) { for_backup_ = backup; }
  bool for_backup() const { return for_backup_; }
  // In disc mode: the packed Xbox 360 update of a game (title_update_import.h) instead of a disc: 1 SuperChargers,
  // 2 Imaginators, 0 a disc. Set before Open.
  void SetForUpdate(int game) { for_update_ = game; }
  int for_update() const { return for_update_; }
  bool is_open() const { return open_; }
  void Draw(float width, float height);
  // The disc (an ISO or an unpacked folder) chosen since the last call, or empty.
  std::filesystem::path TakeChosen();

 private:
  struct Entry {
    enum class Kind { kUp, kThisFolder, kFolder, kIso, kPlace, kSearch, kFound } kind;
    std::string label;
    std::filesystem::path path;
  };
  void List(const std::filesystem::path& folder);  // an empty folder: the drives and places
  void Choose(Entry e);  // a copy (List clears the entries)
  void StartSearch();
  void ListSearch();  // the search's results as the entries
  void ListUpdates();  // the packed updates found in this folder since the last call, among the discs
  std::string OnlineUpdate() const;  // a file here that may be an update but is only online
  void StopSearch();  // both looks

  ImFont* regular_ = nullptr;
  ImFont* bold_ = nullptr;
  HintBar hint_bar_;  // the hints at the bottom
  bool german_ = false;
  bool folders_only_ = false;  // choosing a folder (the games folder), not a disc
  bool for_data_ = false;      // the folder is the data folder's place (SetForData)
  bool for_figures_ = false;   // the folder has figure files to import (SetForFigures)
  int for_wiiu_ = 0;           // the folder is an extracted Wii U game (SetForWiiu)
  bool for_3ds_ = false;       // the folder has the 3DS dumps (SetFor3ds)
  bool for_language_ = false;  // the disc is Imaginators' PS3 disc (SetForLanguage)
  bool for_sc_language_ = false;  // ... or another Xbox 360 disc of SuperChargers with the language (#77)
  bool for_backup_ = false;    // the file is a data export to import (SetForBackup)
  int for_update_ = 0;         // the file is a packed title update (SetForUpdate)
  bool open_ = false;
  std::filesystem::path folder_, last_folder_, chosen_;
  std::vector<Entry> entries_;
  int selected_ = 0;
  int scroll_ = 0;  // the first entry shown; follows the chosen one only when it leaves the view
  std::string message_;
  std::shared_ptr<DiscSearch> search_;  // the running or last search; the list shows it while set
  bool searching_view_ = false;
  size_t listed_found_ = 0;  // how many of the search's discs the entries show
  std::shared_ptr<TitleUpdateScan> scan_;  // looks into the folder's files for packed updates
  size_t listed_updates_ = 0;              // how many of its finds the entries show
  bool untouched_ = false;                 // the player hasn't moved the choice in this folder yet
};

}  // namespace coreoflight
