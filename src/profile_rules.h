#pragma once

// Small rules about profiles (profiles.h) that need no files and no window (tests/profile_rules_test.cpp).

#include <cstddef>
#include <cstdlib>
#include <optional>
#include <string>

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

}  // namespace coreoflight
