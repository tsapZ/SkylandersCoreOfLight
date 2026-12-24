#pragma once

// The achievements screen (achievements_ui.cpp): a game's achievements with its own pictures, the
// active profile's unlocked ones bright with their date, how many and the gamerscore; LB / RB
// switch the game, Y shows the game's Soul Gems per save slot instead.

#include <cstddef>
#include <vector>

#include "launcher_style.h"
#include "achievements.h"
#include "games.h"
#include "soul_gems.h"

struct ImDrawList;

namespace coreoflight {

// The platinum trophy, a cup `size` high centred on (x, y): bright once every achievement of a game
// is unlocked (GameAchievements::platinum), dim before.
void DrawPlatinumTrophy(ImDrawList* dl, float x, float y, float size, bool earned);

class AchievementsScreen {
 public:
  void Init(ImFont* regular, ImFont* bold, bool german);
  // Opens on a game (its index in AllGames), read again from the files. `found`: where the games are, kept.
  void Open(size_t game, const std::vector<Found>* found);
  bool is_open() const { return open_; }
  size_t game() const { return game_; }
  void Draw(float width, float height);

 private:
  void Load();

  ImFont* regular_ = nullptr;
  ImFont* bold_ = nullptr;
  HintBar hint_bar_;  // the hints at the bottom
  bool german_ = false;
  bool open_ = false;
  size_t game_ = 0;
  const std::vector<Found>* found_ = nullptr;
  GameAchievements list_;
  int selected_ = 0, scroll_ = 0;
  bool info_ = false;  // the chosen achievement shown large (A; B closes it)
  void DrawInfo(float width, float height, float u);
  // Y: the game's Soul Gems instead, per save slot (X picks the slot; Core of Light #214).
  bool gems_ = false;
  SoulGemList gem_list_;
  size_t gem_slot_ = 0;
  void DrawGems(float width, float top, float bottom, float u);
};

}  // namespace coreoflight
