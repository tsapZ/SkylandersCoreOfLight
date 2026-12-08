#pragma once

// A profile's Soul Gems per save slot, without the game (Core of Light #214). Each game leaves the
// gems its slot saves hold in its user data, soul_gems\<title id>.txt, when it reads a save
// (skylanders-portal CacheSoulGems; the format is portal/soul_gem_cache.h), beside the SDK's
// achievements\.

#include <cstdint>
#include <string>
#include <vector>

namespace coreoflight {

struct Game;
struct Profile;

struct SoulGemSkylander {
  std::string name;
  uint16_t toy = 0;      // its figure's toy id, for the picture (Whirlwind's is 0)
  uint16_t variant = 0;  // and variant: SuperChargers' and Imaginators' figures have none 0 (Spitfire 3412-16640)
  bool has_toy = false;  // the catalog knows the name
};

struct SoulGemSlot {
  std::string label;       // "Slot 4" (the save folder's name without the game's prefix)
  bool shared = false;     // the game's options file, which keeps the Soul Gems for every slot (SuperChargers)
  int number = 0;          // the number after the folder name's last '_' ("SWAPFORCE_2"), 0 if none: "Save 2" as on
                           // the saves screen (saves.cpp ListSaves)
  std::vector<int> found;  // per Skylander of the list: 0 not found, 1 found, 2 one of two (below)
  int count = 0;           // Soul Gems found; a level's "one of two" counts once
};

struct SoulGemList {
  bool known = false;  // the game left its list
  std::vector<SoulGemSkylander> all;
  std::vector<SoulGemSlot> slots;
};

// "One of two": Spyro's Adventure has three levels with two Soul Gems, and its save only counts
// them; with one found the list can't say which, so both show as maybe.
SoulGemList LoadSoulGems(const Game& game, const Profile& profile);

}  // namespace coreoflight
