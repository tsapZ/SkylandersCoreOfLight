#pragma once

// The 3DS screen (ds3_ui.cpp; R3 or 3 on the start screen): the five Nintendo 3DS Skylanders
// games from the player's own cartridge dumps (ds3_games.h), in the start screen's look: the same sky,
// the same cards (launcher_style.h). A on a card does what it needs: installs the game's package, makes
// its game files from the dump, then starts it; without a dump, and with X, the launcher's folder browser
// for the folder they are in (Downloads until one is picked). Y / Tab the game's settings (ds3_settings.h),
// with its update; LB the update itself while there is one.

#include <atomic>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "launcher_style.h"
#include "ds3_games.h"
#include "file_browser.h"
#include "settings_ui.h"

namespace coreoflight {

class Ds3Screen {
 public:
  void Init(ImFont* regular, ImFont* bold, bool german);
  // Looks for the dumps again (in the background, in the folder of the hub setting ds3_folder).
  void Open();
  bool is_open() const { return open_; }
  // While a game started from here is starting or running (launcher_ui.h): no second start, no update.
  void set_busy(bool busy) { busy_ = busy; }
  void Draw(float width, float height);
  // A game started from here: its process (launcher_ui.h waits for it as for a game); nullptr if none.
  void* TakeStartedProcess();
  // That game's name in the play times ("3ds:AG6").
  std::string StartedKey() const { return started_key_; }
  // It ended: its save and its play time are looked at again.
  void GameEnded() { RefreshInstalled(); }

 private:
  // A card: one of the five games, with its dump (an index in dumps_) or -1.
  struct Card {
    size_t game = 0;
    int dump = -1;
  };
  struct Scan {
    std::atomic<bool> done{false};
    std::filesystem::path folder;
    std::vector<Ds3Dump> dumps;
  };
  // What a card's game needs before it runs.
  enum class Need { kNothing, kPackage, kSetup, kOtherRegion };
  void StartScan();
  void Say(const std::string& text, bool bad);
  Need NeedOf(const Ds3Dump& dump) const;
  void StartSelected();  // A
  void UpdateSelected();
  void OpenSettings();  // Y
  void MakeCards();
  const Ds3Dump* DumpOf(int card) const;
  void DrawCard(ImDrawList* dl, const Card& card, ImVec2 a, ImVec2 b, bool on);
  void TakeFolder(const std::filesystem::path& folder);
  void RefreshInstalled();

  ImFont* regular_ = nullptr;
  ImFont* bold_ = nullptr;
  HintBar hint_bar_;  // the hints at the bottom
  bool german_ = false;
  bool open_ = false;
  bool busy_ = false;
  std::filesystem::path folder_;
  std::filesystem::path install_folder_;  // <games folder>\3DS, where the packages go (shown on the screen, #213)
  std::vector<Ds3Dump> dumps_;
  std::shared_ptr<Scan> scan_;  // the search running in the background, null when none
  bool report_count_ = false;   // say how many were found when the search ends (after a new folder)
  std::vector<Card> cards_;
  std::vector<float> lift_;  // how far each card is up, 0 .. 1: the chosen one, as on the start screen
  int selected_ = 0;         // in cards_
  // Per game (Ds3Games() order): the package version there ("" if none) and whether it is set up.
  std::vector<std::string> installed_;
  std::vector<bool> set_up_;
  std::vector<uint64_t> play_seconds_, last_saved_;  // the active profile's time, the save's newest file (FILETIME)
  std::vector<std::filesystem::path> heroes_;  // each game's hero, as on the start screen; empty until a game left its picture
  bool animations_ = true;
  Ds3Install install_;
  Ds3Dump install_dump_;      // the dump the running install is for (its game)
  bool start_after_ = false;  // the install came from A: start the game once it worked
  FileBrowser browser_;       // X: the folder, with the pad
  SettingsScreen settings_;   // Y: the chosen game's
  SettingsLoader settings_loader_;
  std::filesystem::path settings_file_;  // the settings.ini of the game whose settings are open
  void* started_ = nullptr;
  std::string started_key_;
  std::string message_;
  bool message_bad_ = false;
  double message_until_ = 0.0;
};

}  // namespace coreoflight
