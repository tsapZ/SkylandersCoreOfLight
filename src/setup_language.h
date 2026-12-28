#pragma once

#include <string_view>

// The game language a new game setup gets from the launcher (#239). The launcher used to hand the
// language it showed (English or German) to every game, so on a French, Spanish or Italian system
// every game started in English, although a game's own setup preselects the system's language and
// the games' "auto" follows it (where the disc has that language). Now the launcher's own setting
// goes over as it is: "auto" (its default) stays "auto", so the game picks the system's language
// itself, the same way as its F4 > Game > Language > Auto; a language the player set in the launcher
// ("english", "german", "french") is that player's choice and goes to the game too. Comparing the setting
// with the system's language here instead (code review 2026-12-13) turned an explicit English on a
// French system into "auto", and on Linux the launcher's and the games' readings of the locale
// differ. The setups take "auto" as it is (written to the settings file); an older setup that
// doesn't know it keeps its page's default, the system's language.

namespace coreoflight {

inline const char* SetupLanguage(std::string_view launcher_setting) {
  // The names the games' own setups have for `language` (each keeps its page's default for one its disc lacks). Polish has a
  // launcher language some day, but no game: "auto" then.
  constexpr const char* kGames[] = {"english", "german", "french", "italian", "spanish", "spanish_latam", "dutch", "portuguese",
                                    "swedish", "norwegian", "danish", "finnish"};
  for (const char* name : kGames) {
    if (launcher_setting == name) return name;
  }
  return "auto";
}

}  // namespace coreoflight
