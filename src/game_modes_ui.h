#pragma once

// The game modes (game_modes_ui.cpp; "Game mode" on the start screen): the normal game, a Challenge (every figure, rules
// of the player's own; the owner, 2026-12-24), the Soul Gem run (#71) or a Nuzlocke run (#263), with the rules of the
// chosen one beside it. The mode belongs to the profile and counts for all six
// games (the owner, 2026-12-22): game_mode.txt next to the profile's figures, which the games' portal menu reads and
// writes too (portal/run_logic.h ParseModeFile). Another profile keeps its own mode.
// The rules of a run that goes are fixed (portal/run_logic.h RunGoes; the owner, 2026-12-27): they stand in the run's file and are
// only to be looked at here. A new run asks first, then shows its rules, as they are now or a friend's code's, and counts with Start.

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "games.h"
#include "launcher_style.h"
#include "portal/run_code.h"
#include "portal/run_logic.h"
#include "portal/run_way_text.h"

struct ImFont;

namespace coreoflight {

// Which one it is and what choosing one changes: ModeOf and ChangeMode there, the same rules as in the games' portal menu.
using RunKind = skylanders::portal::run::Mode;
// Whether the page offers Nuzlocke, as the games' portal menu does since their versions of 2026-12-24 (skylanders-portal,
// run_nuzlocke_offered).
inline constexpr bool kNuzlockeOffered = true;
// The row "No healing" (run_no_healing): off until all six games have it. A mode file that has it on shows it anyway, so
// nobody is stuck with something the page doesn't say.
inline constexpr bool kNoHealingOffered = false;
// Whether the page offers random Skylanders in the Soul Gems (run_gem_random, off by default): only once all six games
// can do it, as the mode counts for all of them. Who has it on already keeps seeing it.
inline constexpr bool kRandomGemsOffered = true;
// Whether the page offers the seller in the hub (run_seller): once the sellers are in all six games.
inline constexpr bool kSellerOffered = false;
// The rules with a level's stars (run_star_shards, run_stars_more): all six games tell them since 2026-12-27.
inline constexpr bool kStarsOffered = true;
// The active profile's mode, for the start screen's badge (`found`: as GameModesScreen::Open).
RunKind ActiveRunKind(const std::vector<Found>& found);
const char* RunKindName(RunKind kind, bool german);
// Its settings by name (portal/run_logic.h kModeSettings), and the mode's and runs' files: read whole, written through a
// temporary one (first_skylander_ui.cpp uses them too).
std::map<std::string, std::string> ProfileMode(const std::vector<Found>& found);
std::optional<std::string> ReadModeText(const std::filesystem::path& path);
bool ReplaceModeText(const std::filesystem::path& path, const std::string& text);
// A run's file: the copy next to it (<file>.bak) when a power cut left the file itself empty or cut off; writing keeps
// the whole one before as that copy (as portal_rex/run_rules.cpp does).
std::optional<std::string> ReadRunText(const std::filesystem::path& path);
bool ReplaceRunText(const std::filesystem::path& path, const std::string& text);

class GameModesScreen {
 public:
  void Init(ImFont* regular, ImFont* bold, bool german);
  // Reads the active profile's mode and runs. `found`: a profile without the file yet shows what the games' own
  // settings say. `game_running`: the runs' files are the game's then, so no new run is started from here.
  void Open(const std::vector<Found>& found, bool game_running);
  bool is_open() const { return open_; }
  void Draw(float width, float height);
  // The mode changed since the last call (the start screen reads it again).
  bool TakeChanged();

 private:
  struct Row {
    skylanders::run_way_text::PageRow id;  // names, places and texts: the same ones as in the games' portal menu
    std::string label;
    std::string value;
    std::string help;  // what it does, below the list while the row is chosen
    bool idle;         // does nothing with the other switches as they are
    bool fixed;        // a rule of the run that goes
  };
  // The first page, or the group that is open.
  std::vector<Row> Rows() const;
  skylanders::run_way_text::PageState State() const;
  // A on a row: opens a group, else changes the setting.
  void ChooseRow(const Row& row);
  // Out of the open group, to its row. False on the first page.
  bool LeaveGroup();
  // Stored at once, but in a new run that is being prepared.
  void Set(const std::string& name, const std::string& value);
  // The mode file with every setting as it is here; false when it can't be written. `what`: for the log.
  bool Store(const std::string& what);
  void ChooseKind(RunKind kind);
  void ChangeRow(const Row& row, int step);
  void ReadRun();
  // The rules of a new run, with `luck` as in NewRun; CancelSetup goes back to the run there is, StartRun begins the new one.
  void Setup(uint32_t luck);
  void CancelSetup();
  void StartRun();
  // `luck`: from a friend's code (portal/run_logic.h RunState::luck); 0: the run draws its own.
  void NewRun(uint32_t luck = 0);
  // The run's code (portal/run_code.h): X shows it; the clipboard's is told in words before it counts.
  void OpenCode();
  void PasteCode();
  void PlayCode();
  void DrawCode(ImDrawList* dl, float width, float height, float u, int step, bool accept, bool back);

  ImFont* regular_ = nullptr;
  ImFont* bold_ = nullptr;
  HintBar hint_bar_;
  bool german_ = false;
  bool open_ = false;
  bool changed_ = false;
  bool game_running_ = false;
  std::filesystem::path figures_;  // the active profile's figure folder
  std::string profile_;            // its name, "" for the main one
  std::map<std::string, std::string> values_;
  bool setup_ = false;  // the page shows a new run's rules, not stored yet
  uint32_t setup_luck_ = 0;
  std::map<std::string, std::string> values_before_;  // the mode's while it does
  RunKind kind_ = RunKind::kNormal;
  int kind_row_ = 0;
  std::optional<skylanders::run_way_text::PageRow> group_;  // the group of rules that is open
  skylanders::run_way_text::RunNumbers run_;                // how the chosen mode's run stands
  bool no_healing_row_ = false;  // kNoHealingOffered, or it was on when the page opened or the mode was chosen
  int option_ = -1;  // the row on the right, -1: the modes on the left
  std::string standing_;  // the same in words
  bool ask_new_ = false;
  bool ask_yes_ = false;
  enum class CodePanel { kNone, kShow, kAsk };
  CodePanel code_panel_ = CodePanel::kNone;
  int code_button_ = 0;    // the button that is chosen, from the left
  std::string code_;       // this mode's own
  uint32_t luck_ = 0;      // the chosen mode's run's, for the code
  std::string code_note_;  // under it: copied, or what is wrong with the one on the clipboard
  skylanders::portal::run::RunCode pasted_;
  std::string pasted_rules_;  // in words, a line each
  std::string error_;
};

}  // namespace coreoflight
