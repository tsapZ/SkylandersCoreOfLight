#pragma once

// A profile's Soul Gems per save slot, without the game (Core of Light #214). Each game leaves the
// gems its slot saves hold in its user data, soul_gems\<title id>.txt, when it reads a save
// (skylanders-portal CacheSoulGems; the format is portal/soul_gem_cache.h), beside the SDK's
// achievements\. Made ready to show by the lib (portal/soul_gem_view.h), as the games' own Soul Gem
// page shows them.

#include <filesystem>

#include "portal/soul_gem_view.h"

namespace coreoflight {

struct Game;
struct Profile;

using SoulGemSkylander = skylanders::portal::SoulGemSkylander;
using SoulGemSlot = skylanders::portal::SoulGemViewSlot;
using SoulGemList = skylanders::portal::SoulGemView;

// Empty (not `known`) when the game hasn't left its list in this profile yet.
// `exe`: the game's, where it was found (GameDataFolder); empty when it isn't installed.
SoulGemList LoadSoulGems(const Game& game, const Profile& profile, const std::filesystem::path& exe);

}  // namespace coreoflight
