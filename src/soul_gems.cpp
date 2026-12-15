#include "soul_gems.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include "games.h"
#include "portal/soul_gem_cache.h"
#include "profiles.h"

namespace coreoflight {

SoulGemList LoadSoulGems(const Game& game, const Profile& profile, const std::filesystem::path& exe) {
  namespace fs = std::filesystem;
  char title[16];
  std::snprintf(title, sizeof(title), "%08X", game.title_id);
  const fs::path data = GameDataFolder(profile, exe.empty() ? fs::path(game.exe) : exe);
  const fs::path file = data / "soul_gems" / (std::string(title) + ".txt");
  std::ifstream in(file, std::ios::binary);
  if (!in) return {};
  const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  return skylanders::portal::BuildSoulGemView(skylanders::portal::ParseSoulGemCache(text));
}

}  // namespace coreoflight
