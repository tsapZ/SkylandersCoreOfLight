#pragma once

// English messages that come from outside the launcher (the games' library, the Wii U converter, the Linux setup
// script), as a player reads them: what happened, then what to do, in both languages. Each function knows the other
// side's fixed words; what it doesn't know comes back as it is, so nothing gets lost. The log keeps the original.
// No window and no files (tests/plain_errors_test.cpp).

#include <string>

namespace coreoflight {

// Why a mod can't be used: `problem` as skylanders-portal's portal/mod_list.cpp says it, without the full stop.
// The words are the library's (portal/mod_words.h), the games' own Mods page shows the same.
std::string ModProblemText(const std::string& problem, bool german);

// The help of a row on a game's Mods page (portal_rex/mods.cpp ModsPage), which the launcher shows from the game's
// settings schema: the reason behind "Can't be used: " / "Geht nicht: " at its end put into plain words.
std::string ModHelpText(const std::string& help, bool german);

// Why moving the data folder stopped (data_move.cpp, and CopyFolderVerified of skylanders-portal's
// portal/data_folder.cpp). A failed copy leaves the old folder as it was, so the text says that too.
std::string DataMoveText(const std::string& error, bool german);

// Why a game's Linux package wasn't installed: a "ROM: ..." line of game_install.h's script (games.h GameInstallError).
std::string GameInstallText(const std::string& why, bool german);

// The last line of the Wii U converter (superpatcher.py, imagipatcher.py) when it stopped.
std::string WiiuToolText(const std::string& line, bool german);

}  // namespace coreoflight
