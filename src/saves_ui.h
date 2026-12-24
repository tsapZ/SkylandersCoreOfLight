#pragma once

// The saves screen (saves_ui.cpp, RT / S on a card): the chosen game's saves of the active profile on
// the left ("Deine Spielstände", when each was last saved and how many older versions it has; the
// game's options file apart below), the older versions of the one chosen on the right, each saying
// where it comes from (the game's own previous version, the launcher's automatic copies, the
// player's, the one kept before a restore). X backs the save up, A on a version brings it back
// (after asking; the save as it is now is kept first), Y opens the backups' folder. Reworded and
// laid out again for Core of Light #33 (the owner found the first version confusing).

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

#include "launcher_style.h"
#include "saves.h"

namespace coreoflight {

class SavesScreen {
 public:
  void Init(ImFont* regular, ImFont* bold, bool german);
  void Open(size_t game, const std::filesystem::path& exe, std::filesystem::path background);
  bool is_open() const { return open_; }
  size_t game() const { return game_; }
  // The game the launcher has running, by its place in AllGames(); -1 for none. Its saves aren't replaced meanwhile: it
  // would write over the version brought back, or be in the middle of saving.
  void set_running_game(int game) { running_game_ = game; }
  void Draw(float width, float height);

 private:
  void Load();
  void Message(const std::string& text, NoticeKind kind = NoticeKind::kGood);

  ImFont* regular_ = nullptr;
  ImFont* bold_ = nullptr;
  HintBar hint_bar_;  // the hints at the bottom
  bool german_ = false;
  bool open_ = false;
  size_t game_ = 0;
  int running_game_ = -1;
  std::filesystem::path exe_;
  bool update_ = false;  // the game plays with its title update: these are that one's saves (GameDataFolder)
  std::filesystem::path background_;
  std::vector<SaveSlot> slots_;
  std::vector<SaveCopy> copies_;  // of the chosen save
  std::vector<size_t> copy_counts_;  // how many older versions each save has
  int slot_ = 0, copy_ = 0;
  int column_ = 0;        // 0 the saves, 1 the copies
  bool confirm_ = false;  // "replace the save with this copy?"
  std::string message_;
  NoticeKind message_kind_ = NoticeKind::kGood;
  double message_until_ = 0;
};

}  // namespace coreoflight
