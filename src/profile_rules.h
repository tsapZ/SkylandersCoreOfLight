#pragma once

// Small rules about profiles (profiles.h) that need no window (tests/profile_rules_test.cpp).

#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <string>
#include <system_error>

namespace coreoflight {

// A profile's place in the order they were made in: 0 for the main one (no id), 1 for "p2", 2 for "p3", ... It stays the
// same when another profile is deleted.
inline size_t ProfileNumber(const std::string& id) {
  if (id.size() < 2 || id[0] != 'p') return 0;
  const unsigned long n = std::strtoul(id.c_str() + 1, nullptr, 10);
  return n > 1 ? size_t(n - 1) : 0;
}

// The game whose hero a profile shows while it has no picture of its own: the main profile the first game's, the next
// profile the next one's, so they differ; past a game that has left no picture yet (`has(game)`). None at all: nullopt.
template <typename Has>
std::optional<size_t> DefaultPictureGame(const std::string& id, size_t games, Has has) {
  for (size_t i = 0; i < games; ++i) {
    const size_t game = (ProfileNumber(id) + i) % games;
    if (has(game)) return game;
  }
  return std::nullopt;
}

// A typed name without spaces around it. Empty: nothing was typed, or only spaces, which is no name.
inline std::string TrimmedName(const std::string& name) {
  const size_t first = name.find_first_not_of(" \t"), last = name.find_last_not_of(" \t");
  return first == std::string::npos ? std::string() : name.substr(first, last - first + 1);
}

// Whether a letter can stand in a name: the profile's file cuts a line at ; and # and drops quotes (games.h ReadIni), so
// a name of only those would come back as none.
inline bool FitsInAName(const std::string& letter) { return letter.find_first_of(";#\"") == std::string::npos; }

// Whether somebody has used the launcher or a game here before: any file in the data folder (saves, figures, settings).
// Empty folders are nothing. A folder that can't be looked at (its drive isn't plugged in) counts as used: its player
// must not be greeted as a new one.
inline bool HasPlayerData(const std::filesystem::path& data_folder) {
  std::error_code ec;
  if (!std::filesystem::exists(data_folder, ec)) {
    std::error_code root_ec;
    const std::filesystem::path root = data_folder.root_path();
    return ec || (!root.empty() && !std::filesystem::exists(root, root_ec));
  }
  std::filesystem::recursive_directory_iterator it(data_folder, ec);
  for (; !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec)) {
    std::error_code file_ec;
    if (!it->is_directory(file_ec)) return true;
  }
  return bool(ec);
}

// Whether the first start asks for the main profile's name (the owner, 2026-12-23: a new player gives one, it can't be
// skipped). Only a new installation: somebody who updates keeps "Main profile" and isn't stopped. `asked_before`: a first
// start that was closed before the name was there (coreoflight.toml ask_name).
inline bool AsksForName(bool has_player_data, bool asked_before, bool has_name) {
  return (!has_player_data || asked_before) && !has_name;
}

}  // namespace coreoflight
