#pragma once

// The figure library (figures_ui.cpp, #8): the owner's Skylanders from the shared figure folder,
// with their level, gold and play time, by game, and every Skylander of a game with the ones the
// owner has marked, without a game running. The figure files are read with skylanders-portal.

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "figure_edit_ui.h"
#include "games.h"
#include "hints.h"
#include "launcher_style.h"
#include "portal/figure_info.h"
#include "portal/figure_stats.h"
#include "portal/portal_device.h"
#include "portal/trap_villain.h"
#include "profiles.h"

namespace coreoflight {

class FiguresScreen {
 public:
  void Init(ImFont* regular, ImFont* bold, bool german);
  // The launcher's settings (hub_settings.h): open on the owner's figures or on all, whether Y
  // marks a figure without a file as owned, whether the tabs count the figures owned, and whether
  // figures can be edited. Before Open.
  void Configure(bool only_mine, bool marks, bool progress, bool edit);
  // Reads the figure folder again and opens the screen. games: where each game's exe is (AllGames' order), for
  // the Soul Gems its saves hold (soul_gems.h).
  void Open(const std::filesystem::path& figures_dir, const std::vector<Found>* games = nullptr);
  bool is_open() const { return open_; }
  // Reads every figure file under figures_dir once on a worker, so that the first Open finds them in file_cache_:
  // reading ~500 files on the UI thread stood it still 0.7-1.8 s (Windows looks at each file the first time).
  // Called at every Refresh (start, a game's end, a profile switch): a run reads only what changed, and a call while
  // one still runs does nothing. Open reads whatever the worker hasn't reached yet itself.
  void Prewarm(const std::filesystem::path& figures_dir);
  ~FiguresScreen();
  // A game runs (the launcher's, each frame before Draw): no reset or delete meanwhile, it could
  // still write the figure.
  void set_game_running(bool running) { game_running_ = running; }
  void Draw(float width, float height);

 private:
  struct Figure {
    std::string name, game, category, badge;
    // The character a favourite of it is kept under (skylanders-portal FavouriteName): all its
    // versions are favourites together, as in the games' portal menu; empty for magic items and
    // figures the catalog doesn't know.
    std::string character;
    skylanders::portal::Element element = skylanders::portal::Element::kNone;
    uint16_t id = 0, variant = 0;
    bool owned = false;   // a figure file of it is in the folder, or the owner marked it
    bool marked = false;  // owned only by the owner's mark (no file of it in the folder)
    // A chase figure (skylanders-portal ChaseTwins / FileNameTwins, Core of Light #195): its data is its base's, so
    // it is owned only by a file of its name, and takes no "I own it" mark (marks go by id and variant, the base's).
    const skylanders::portal::SkylanderInfo* twin = nullptr;
    std::optional<skylanders::portal::FigureStats> stats;
    std::optional<skylanders::portal::TrapContents> trap;  // a Trap Team trap: the villain inside
    std::filesystem::path file;
    uint32_t uid = 0;  // the toy's serial number, the data's first four bytes
    // One more creation crystal of a kind that has a card already (each holds an Imaginator of its own): a card of its
    // own, but not part of the collection's count.
    bool another = false;
    int chests = 1;    // a card for this many mystery chests of one kind (Core of Light #290); `file` is one of them
    // Ever played: its data has play time, XP, gold or a last played date (#15: a figure that
    // never was is shown slightly greyed, real or made with the emulated portal alike).
    bool played() const {
      return stats && (stats->play_seconds || stats->xp || stats->gold || stats->last_played);
    }
  };
  // The tab's figures: one per Skylander for its versions (`cards`), or every one of them; with a Skylander's versions
  // open (versions_of_) only those.
  std::vector<const Figure*> Shown(bool cards = true) const;
  // How many versions the tab has of this card's Skylander.
  int VersionsOf(const Figure& f, const std::vector<const Figure*>& all) const;
  // Chooses the first shown figure `is` says yes to; with its card's versions closed, the card it is on.
  template <typename Is>
  void Select(Is is);
  // From a Skylander's versions back to the cards, its own chosen.
  void CloseVersions();
  // A character's Soul Gem in one game, over all of the profile's saves there: found in one of them, only "one of
  // two" known (soul_gem_view.h), or not found yet. By FavouriteName, so every version of the character has it.
  enum class GemState { kMissing, kMaybe, kFound };
  struct Gem {
    std::string game;
    GemState state = GemState::kMissing;
  };
  std::map<std::string, std::vector<Gem>> gems_;
  void LoadGems();
  const std::vector<Found>* games_ = nullptr;  // from Open, kept for the library's own reopening
  bool GemFound(const Figure& f) const;
  // The figure's picture from the games' picture folders (the newest game that has one), or none.
  const std::filesystem::path* Picture(const Figure& f);

  ImFont* regular_ = nullptr;
  ImFont* bold_ = nullptr;
  bool german_ = false;
  bool open_ = false;
  std::vector<Figure> owned_;    // one per figure file
  std::vector<Figure> catalog_;  // every released Skylander, marked if owned
  std::vector<std::string> unreadable_;  // names of the figure files that aren't one (another size, or locked)
  // The tab: one of the kinds below, or a game's index in kGames. Tabs() lists the ones there are,
  // in their order: every game, the favourites (once there is one), each game.
  static constexpr int kTabEvery = -1, kTabFavourites = -2;
  int tab_ = kTabEvery;
  std::vector<int> Tabs() const;
  bool marks_enabled_ = true;    // "I own it" marks (hub_settings.h)
  bool progress_ = false;        // each tab shows how many of its figures are owned (#43)
  HintBar hint_bar_;             // the hints at the bottom
  bool all_ = false;             // every Skylander of the game, not only the owner's
  int selected_ = 0;
  // The Skylander whose versions are open (its FavouriteName; empty: none).
  std::string versions_of_;
  // Which of the tab's figures the columns show (one column per element, as in the games' portal menu): 0 the
  // Skylanders, or one of the kinds below, which stay on their own.
  int kind_ = 0;
  static constexpr int kKindCrystals = -1, kKindVehicles = -2, kKindTraps = -3, kKindItems = -4;
  // A figure's kind: one of the kinds above, or 0 for a character.
  static int KindOf(const Figure& f);
  // Imaginators' battle class: a creation crystal's as its Imaginator was made, a Sensei's by the toy; else nullptr.
  static const skylanders::portal::BattleClass* ClassOf(const Figure& f);
  // The kinds the current tab has; none for the favourites, which are shown together. The magic items (and adventure packs) stand in rows with their names.
  std::vector<int> Kinds() const;
  // A figure's round portrait: the games' picture of it on its element's colour, `grey` the picture's brightness.
  void DrawFace(ImDrawList* dl, ImVec2 c, float r, const Figure& f, int grey, int alpha);
  // Documents\Skylanders\Pictures, one folder per game: the profile's (next to its figure folder),
  // then the main profile's (the discs' pictures are the same for every profile).
  std::vector<std::filesystem::path> pictures_dirs_;
  // The file names in a picture folder, listed once per Open: one listing instead of an fs::exists for every
  // hat, element and figure picture (a reopen spent 34-55 ms on the hats alone).
  bool Listed(const std::filesystem::path& dir, const std::filesystem::path& name);
  std::map<std::filesystem::path, std::set<std::filesystem::path>> listings_;

  // A figure file's bytes as last read (none: not a figure file), kept while its size and write time stay as
  // they were; a game saving to it changes the time. The worker (Prewarm) and Open share it.
  struct CachedFile {
    std::filesystem::file_time_type written{};
    std::filesystem::file_time_type read{};  // when it was read: a file written just before may change again
    uintmax_t size = 0;                      // within its timestamp's tick (2 s on FAT), so it is read again
    std::optional<skylanders::portal::FigureData> data;
  };
  std::optional<skylanders::portal::FigureData> LoadCached(const std::filesystem::directory_entry& entry);
  std::mutex cache_mutex_;
  std::map<std::filesystem::path, CachedFile> file_cache_;
  std::thread prewarm_;
  std::atomic<bool> stop_prewarm_{false};
  std::atomic<bool> prewarm_running_{false};
  std::map<std::pair<uint16_t, uint16_t>, std::filesystem::path> pictures_;  // empty path: none
  std::map<uint32_t, std::filesystem::path> imaginator_pictures_;  // by the crystal's number; empty path: the crystal's
  // The hats the games left (Pictures\<game>\hats.txt and hat-<n>.png), the newest game's.
  struct Hat {
    std::string name, bonuses;
    std::filesystem::path picture;
  };
  std::map<uint16_t, Hat> hats_;
  // The element symbols the games left (Pictures\<game>\element-<name>.png), per element the
  // newest game's; without one the element shows as its colour.
  std::map<int, std::filesystem::path> element_pictures_;
  // The special toys' symbols by their name ("swapper", "sensei"; skylanders-portal ToyKindKey), as a game left them.
  std::map<std::string, std::filesystem::path> kind_pictures_;
  // Imaginators' battle classes' symbols by the class's number (skylanders-portal BattleClass), as the game left them.
  std::map<uint8_t, std::filesystem::path> class_pictures_;

  // A figure's upgrade tree as a game left it (Pictures\<game>\upgrades-<id>-<variant>.txt and its
  // pictures, skylanders-portal StartFigurePictureCache).
  struct Upgrade {
    std::string name, description;
    uint32_t cost = 0;
    int bit = -1, alternate_bit = -1;
    std::filesystem::path picture;
  };
  struct UpgradePath {
    int kind = 1;     // 0 start, 1 basic, 2 path, 3 soul gem, 4 wow pow (FigureUpgradePath::Kind)
    int number = -1;  // which of the two paths
    std::string name, description;
    std::vector<Upgrade> upgrades;
  };
  struct UpgradeTree {
    std::vector<UpgradePath> paths;
  };
  // nullptr if no game has left one for the figure.
  const UpgradeTree* TreeOf(const Figure& f);
  bool Owned(const Figure& f, const UpgradePath& path, const Upgrade& u) const;
  void DrawTree(float width, float height, float u);
  std::map<std::pair<uint16_t, uint16_t>, std::shared_ptr<UpgradeTree>> trees_;
  bool tree_ = false;  // the tree of tree_figure_ is open
  Figure tree_figure_;
  int tree_index_ = 0;  // the chosen upgrade, counted over all paths

  // X on the upgrade tree, or A on a figure that has none yet: its level, gold, upgrades and so on changed
  // (figure_edit_ui.h). Only with the setting on, never during a Soul Gem or Nuzlocke run or while a game runs.
  void OpenEdit(const Figure& f);
  void CloseEdit();
  bool CanEdit(const Figure& f) const;
  bool edit_enabled_ = false;
  bool editing_ = false;
  Figure edit_figure_;
  FigureEditPage edit_page_;
  void DrawMessage(float width, float u);

  // Y on one of the owner's figures: its file copied, as it is, into another profile's figure
  // folder (profiles.h), the same sub-folder, a new name if one is there already.
  void DrawCopy(float width, float height, float u);
  // The Rangliste (#13): the profile's figures ranked, one list at a time (Back / R).
  void DrawBoard(float width, float height, float u);
  bool board_ = false;
  int board_list_ = 0;
  int board_scroll_ = 0;
  int grid_scroll_ = 0;  // the grid's first row shown (follows the chosen tile only when it leaves the view)
  bool copying_ = false;
  std::vector<Profile> copy_targets_;
  int copy_target_ = 0;
  std::filesystem::path figures_dir_;  // the folder the library shows
  Figure copy_figure_;

  // Start / Del on one of the owner's figures (#75): Behalten / Zurücksetzen / Löschen, "Behalten"
  // chosen first (as the games' own questions: A on a reflex changes nothing). Zurücksetzen: the
  // file backed up into Backups\Figures (skylanders-portal BackUpFigureFile; the games' portal menu
  // lists it under Backups), then the figure as it comes out of the box written over it (StartedOver,
  // profiles.h: a blank figure of the same toy, variant and serial, what the portal menu makes for a
  // new one; an Imaginators toy keeps the blocks its maker signed). Only for a figure played at all.
  // Löschen: the file into the recycle bin.
  void DrawManage(float width, float height, float u);
  static bool CanReset(const Figure& f);
  bool managing_ = false;
  int manage_choice_ = 0;  // 0 Behalten, 1 Zurücksetzen, 2 Löschen
  Figure manage_figure_;
  bool game_running_ = false;
  // Also a game that wasn't started from here (GameRuns: who holds its data folder). Looks at files: not every frame.
  bool AnyGameRuns() const;

  // Y on a figure without a file: "I own it" (#8), for figures the owner has on the shelf but
  // not as a file. Kept per profile next to its figure folder, Skylanders\owned.txt, one
  // "<id>\t<variant>" a line; the games never read it.
  std::filesystem::path MarksFile() const;
  void ToggleMark(const Figure& f);
  // Writes the marks and reads the lists again (pointers into them are gone after it), the same tab open.
  bool SaveMarks();
  // L3 / G: whole groups marked in one go, or their marks taken back (Core of Light #297; mark_groups.h). Of the open
  // game's tab, or of every game. The chase figures that share their base's data take no mark, as above.
  void OpenGroups();
  void CountGroups();
  void DrawGroups(float width, float height, float u);
  struct MarkGroup {
    std::string name;  // as mark_groups.h has it
    bool chosen = false;
    int total = 0, missing = 0, marked = 0;
  };
  std::vector<MarkGroup> groups_;
  bool grouping_ = false;
  int group_at_ = 0;
  std::set<std::pair<uint16_t, uint16_t>> marked_;

  // R3 / F: the figure's character is a favourite, or no longer one (#93). The same file as the
  // games' portal menu (player 1's, in the figure folder), so a mark made in one shows in the other;
  // the Favourites tab shows them all, from every game.
  std::filesystem::path FavouritesFile() const;
  void ToggleFavourite(const Figure& f);
  bool IsFavourite(const Figure& f) const;
  std::vector<std::string> favourites_;
  std::string message_;
  NoticeKind message_kind_ = NoticeKind::kInfo;
  double message_until_ = 0;
};

}  // namespace coreoflight
