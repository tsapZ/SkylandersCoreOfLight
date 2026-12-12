#pragma once

// The game language a new game setup gets from the launcher (#239). The launcher used to hand its
// own language to every game ("german" or "english"), so on a French, Spanish or Italian system
// every game started in English, although a game's own setup preselects the system's language and
// the games' "auto" follows it (where the disc has that language). Now "auto", unless the player
// picked a launcher language other than the system's: then that one, as the player's own choice.
// The setups take "auto" as it is (written to the settings file); an older setup that doesn't know
// it keeps its page's default, the system's language.

namespace coreoflight {

inline const char* SetupLanguage(bool launcher_german, bool system_german) {
  if (launcher_german == system_german) return "auto";
  return launcher_german ? "german" : "english";
}

}  // namespace coreoflight
