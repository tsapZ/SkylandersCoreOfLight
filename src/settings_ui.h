#pragma once

// A game's settings in the launcher (settings_ui.cpp): the pages of the game's own F4 menu
// (game_settings.h), changed with the controller, keyboard or mouse and saved into the game's
// settings file.

#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "launcher_style.h"
#include "game_settings.h"

namespace coreoflight {

class SettingsScreen {
 public:
  void Init(ImFont* regular, ImFont* bold, bool german);
  // Opens the screen for a game; its pages come from `loader` (maybe still loading).
  // `background`: the game's dashboard background (nxe_art.h), or empty. `page`: the page it opens
  // on (the launcher's "Controller" page when a pad at the top is clicked).
  void Open(const std::string& title, SettingsLoader* loader, std::filesystem::path background = {},
            int page = 0, bool full_title = false);
  bool is_open() const { return open_; }
  // Draws the screen into the whole window; closes itself on B / Escape.
  void Draw(float width, float height);
  // Settings saved since the last call (cvar -> value), for the card's summary.
  std::map<std::string, std::string> TakeSaved();
  // Whether the last save couldn't write the screen's own file (since the last call). The screen says so itself, unless
  // the launcher has more to tell about that save (ShowMessage).
  bool TakeSaveFailed();
  // The button row (type "action") A was pressed on since the last call: its cvar, or empty.
  std::string TakeAction();
  // A line next to the hints for a few seconds (what an action did).
  void ShowMessage(const std::string& text, NoticeKind kind = NoticeKind::kInfo);
  // A setting's value as it is on the screen now, unsaved changes included (the music volume is
  // heard while it changes); empty when the screen doesn't have it.
  std::string EditedValue(const std::string& cvar) const;
  // What a button row shows as its value (the games folder after choosing one).
  // False while the page isn't loaded yet (its first frame makes the copy that is shown).
  bool SetActionLabel(const std::string& cvar, const std::string& en, const std::string& de);
  // A note at the bottom of the explanation panel on every page: the launcher settings' "what's
  // new" (#44). A title and short lines, (English, German) each.
  void SetNote(std::pair<std::string, std::string> title, std::vector<std::pair<std::string, std::string>> lines);
  // A value the launcher wrote into the game's settings file itself (SuperChargers' language after an import): the
  // screen shows it as saved, and TakeSaved hands it on so the launcher reads the file again next time.
  // `hand_on` false: the launcher knows it already (a row for all games that some of them didn't take).
  void Adopt(const std::string& cvar, const std::string& value, bool hand_on = true);

 private:
  void Step(int step);
  // A row's new value: into the changes, on every row that shows the setting, a preset with all it stands for.
  void Choose(GameSetting& s, const std::string& next);
  // A slider's value set (clamped), as Step does for the other rows.
  void SetSlider(GameSetting& s, int value);
  // A setting's new value goes into the changes, or out of them when it is the original again.
  void NoteChange(const std::string& cvar, const std::string& category, const std::string& type,
                  const std::string& value);
  // False when its file couldn't be written; those changes stay unsaved ones.
  bool Save();
  // A key row waiting for its key (#156, as the games' F4 > Keyboard): the first key pressed becomes
  // its value, Esc (or a controller's B) keeps the old one, Delete puts the default back.
  void ListenForKey();
  std::string listen_cvar_;
  std::string ValueLabel(const GameSetting& s) const;
  // Whether a row can be changed: its enabled_by setting is on (as edited so far), or it has none.
  // `needs`: that setting, for the explanation.
  bool Enabled(const GameSetting& s, const GameSetting** needs = nullptr) const;
  // Takes the rows out whose shown_by setting is off, and pages left empty by that.
  void LeaveOutHidden();
  // The shown rows made again from all_ after a setting that shows or hides others changed (Show cheats), the edited
  // values kept and the chosen row too where it is still there. Runs at the start of a frame, never while a row of
  // edit_ is held (it replaces them all).
  void ShowAgain();

  ImFont* regular_ = nullptr;
  ImFont* bold_ = nullptr;
  HintBar hint_bar_;  // the hints at the bottom
  bool german_ = false;
  bool open_ = false;
  std::string title_;
  bool full_title_ = false;  // the title says "settings" itself (the launcher's own)
  std::filesystem::path background_;  // the game's dashboard background, or empty
  SettingsLoader* loader_ = nullptr;
  std::shared_ptr<GameSettings> edit_;  // a copy that the changes go into
  // Every row, the hidden ones too (a cheat left out while Show cheats is off still greys the rows that need it), with
  // the values as edited; edit_ is made from it again when ShowAgain runs.
  std::shared_ptr<GameSettings> all_;
  bool show_again_ = false;  // a shown_by setting changed: ShowAgain at the next frame
  int page_ = 0, row_ = 0;
  // The first row shown: it follows the chosen row only when that leaves the view (a list centred
  // on it jumped under a resting mouse). The wheel's turns not yet a whole row (a touchpad's).
  int scroll_ = 0;
  int dragging_ = -1;  // the slider row the mouse drags (#24), until the button is up
  float wheel_ = 0.0f;
  // Changed settings: cvar -> (category, type, value).
  struct Pending {
    std::string category, type, value;
  };
  std::map<std::string, Pending> changes_;
  // Each setting's value when the page was loaded or last saved: a change back to it is no change
  // (German -> English -> German asked to save before, the owner 2026-11-06).
  std::map<std::string, std::string> original_;
  std::map<std::string, std::string> saved_;
  bool save_failed_ = false;
  std::string action_;
  bool confirm_discard_ = false;
  std::string message_;
  NoticeKind message_kind_ = NoticeKind::kInfo;
  double message_until_ = 0;
  std::pair<std::string, std::string> note_title_;
  std::vector<std::pair<std::string, std::string>> note_lines_;
};

}  // namespace coreoflight
