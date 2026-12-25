#pragma once

// A Nuzlocke run's first Skylander (Core of Light #263; the owner, 2026-12-22: chosen before the game starts): three
// portals, an element's sign over each. The chosen sign turns, drops into its portal, and the Skylander comes out of the
// light. Shown when a game is started with the Nuzlocke mode on and nobody in the profile's run yet; the games' own
// portal menu has the same choice for whoever starts one without the launcher (portal/run_logic.h DealPacks, OpenPack).

#include <cstddef>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "games.h"
#include "launcher_style.h"
#include "portal/figure_info.h"
#include "portal/run_logic.h"

struct ImFont;

namespace coreoflight {

class FirstSkylanderScreen {
 public:
  void Init(ImFont* regular, ImFont* bold, bool german);
  // Opens for `game` (its index in AllGames) when the active profile's run still needs its first Skylander; false: the
  // game can start. `animations`: the launcher's setting; without them the Skylander is there at once.
  bool Open(const std::vector<Found>& found, size_t game, bool animations);
  bool is_open() const { return open_; }
  size_t game() const { return game_; }
  void Draw(float width, float height);
  // The player chose a Skylander and wants to play: true once, the game to start in `game`.
  bool TakePlay(size_t& game);

 private:
  struct Choice {
    std::string name;  // the character
    skylanders::portal::Element element = skylanders::portal::Element::kNone;
    std::filesystem::path face, sign;  // the games' pictures, empty when none has left one yet
  };
  bool Save();
  void ReadChoices();
  void Choose(int index);
  void DrawChoice(ImDrawList* dl, int index, float width, float height, float u, float t);

  ImFont* regular_ = nullptr;
  ImFont* bold_ = nullptr;
  HintBar hint_bar_;
  bool german_ = false;
  bool open_ = false;
  bool play_ = false;
  bool animations_ = true;
  size_t game_ = 0;
  std::filesystem::path run_file_;
  skylanders::portal::run::RunState run_;
  bool gems_ = false;     // this run's other Skylanders come by Soul Gems (run_nuzlocke_gems)
  unsigned redraws_ = 0;  // how often the three may be drawn again in a run
  std::vector<Choice> choices_;
  int row_ = 1;
  int chosen_ = -1;
  double chosen_at_ = 0;
  std::string error_;
};

}  // namespace coreoflight
