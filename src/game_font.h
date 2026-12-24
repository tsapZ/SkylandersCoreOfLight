#pragma once

// The games' own lettering for the launcher (an idea of tne5's, 2026-12): the bitmap fonts of the installed games, read
// from the player's files, for everything drawn bold (tabs, buttons, names) and the names of rows. What belongs to one game
// has that game's font (its card, its settings, its tab). The start screen and the pages of all games have one, whichever card
// is chosen: the last played game's, or the one picked in the launcher settings, "Font" (the owner, 2026-12-24). The large headings stay the launcher's own letters (heading.h), text that explains and the names of keys and
// buttons stay in the usual font (a small Q reads as an O in the games' letters). Nothing of the games' fonts is in this
// repository, and without a game there the launcher keeps its usual font.
//
// A text with a character the game's font lacks is drawn in the usual font as a whole, never letter by letter.

#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "imgui.h"
#include "portal_rex/game_font.h"

namespace coreoflight {

// Which file a font came from: a game's font takes that one's measures.
void RememberFontFile(ImFont* font, const std::filesystem::path& file);

// A game as the fonts see it: games.h Game::key and its disc folder, empty where the game isn't installed.
struct FontDisc {
  std::string key;
  std::filesystem::path rom;
};
using FontReader = std::function<skylanders::GameFonts(std::string_view key, const std::filesystem::path& rom)>;
using FontLog = std::function<void(const std::string&)>;

// The games there are, in AllGames' order, and the two usual fonts. Reads nothing yet: a game's font is read in the
// background when a page first wants it, and the usual font is drawn until it is there. Again whenever the games are looked
// for again; what is read already stays. `read` is for the test.
void SetGameFonts(std::vector<FontDisc> discs, ImFont* regular, ImFont* bold, FontLog log, FontReader read = {});

// The setting "Font" (hub_settings.h): one of these, or the key of the game for the pages of all games.
constexpr char kAutomaticFont[] = "auto", kPlainFont[] = "plain";

// Whose font a page has (a place in `discs`), -1 for the usual one: `page` the game it belongs to, or -1 for a page of all
// games. That one takes the game the setting names, else (automatic, or that game is gone) the last played (`last`, -1 for
// none), else the first installed.
int FontGame(int page, std::string_view setting, int last, const std::vector<FontDisc>& discs);

// Once a frame, before anything is drawn. Takes in what the background has read.
void ChooseGameFont(std::string_view setting, int last);
// Whether a font is still wanted or being read.
bool GameFontsLoading();

// What is drawn while it lives belongs to `game`, a place in AllGames.
constexpr int kEveryGame = -1, kSamePage = -2;
class GameFontScope {
 public:
  explicit GameFontScope(int game);
  ~GameFontScope();
  GameFontScope(const GameFontScope&) = delete;
  GameFontScope& operator=(const GameFontScope&) = delete;

 private:
  int before_;
};

// The font to measure and draw `text` with: for the usual bold font the page's game's one, when that has every character of
// it; any other font as it is.
ImFont* FontFor(ImFont* font, std::string_view text);
// The same for the name of a row (a setting, a figure's value), instead of the usual regular font.
ImFont* RowFont(ImFont* regular, std::string_view text);

}  // namespace coreoflight
