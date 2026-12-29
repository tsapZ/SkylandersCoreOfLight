#pragma once

// The recompiled games the launcher knows, where it finds them and whether their disc is there
// (games.cpp).

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "version_order.h"

namespace coreoflight {

struct Game {
  const char* key;        // "ssa", the key in coreoflight.ini
  const char* name_en;    // "Spyro's Adventure"
  const char* name_de;
  int year;               // 2011
  uint32_t title_id;      // 415608AB: its default.xex's title, for naming another build of it
  const char* exe;        // "ssarecompiled.exe"
  const char* repo;       // "SSARecomp", the folder of its repository
  const char* app_name;   // "Spyro's Adventure Recompiled", its installer's folder
  // The discs' default.xex, as its repository pins them: SHA-256s and code pins, comma separated
  // (docs/game/default.xex.sha256 and default.xex.code; skylanders-portal's xex/xex_header.h).
  const char* xex_sha256;
  uint16_t hero_id, hero_variant;  // the game's hero, whose picture is on its card
  const char* app_id;              // its installer's AppId: the uninstall entry "<AppId>_is1"
  // Files every copy of its disc has, checked when a disc folder is set up: comma separated, '/'
  // between the parts, a "*" part is any one folder (the game checks the same list at start,
  // skylanders-portal xex_verify.h MissingRomFile). Empty for the games without nested folders.
  const char* rom_required = "";
};

// The six games, in release order.
const std::vector<Game>& AllGames();

// A default.xex as the disc check sees it.
struct XexId {
  std::string sha256;    // lower-case hex
  std::string code_pin;  // "<code address>:<SHA-256>", empty without an XEX2 header
  std::string header;    // "title 41560911, version 0.0.0.20, Europe and Australia (00FF0000), ..."
  // The same facts, for a message about a build the ports don't know; 0/false without an XEX2
  // header (a file that is no XEX at all, or cut short).
  uint32_t title_id = 0;
  uint32_t version = 0;  // major 4 bits, minor 4, build 16, qfe 8
  uint32_t region = 0;   // 0xFF North America, 0xFF00 Japan and Asia, 0xFF0000 Europe and Australia
  bool has_header = false;
};
XexId IdentifyXex(const void* data, size_t size);
// How a default.xex is one of `list`'s (a Game's xex_sha256, comma separated): its SHA-256
// (kExact), else its code pin (kSameCode, another pressing with the same code); kNone otherwise.
enum class XexMatch {
  kNone,
  kExact,
  kSameCode,
};
XexMatch MatchXex(std::string_view list, const XexId& xex);
// Whether the xex is one of `list`'s (kExact or kSameCode).
bool XexInList(std::string_view list, const XexId& xex);
// Whether the xex is one of the game's discs.
bool IsGameDisc(const Game& game, const XexId& xex);
// The game that takes this default.xex: its exact pressing first (the first game whose list holds
// the SHA-256), else a pressing with the same code (the first such game); -1 for none. One rule for
// the report, the import and the search, so they never name different games for the same disc.
int GameForDisc(const XexId& xex);
// The game whose title the xex names (another build of it), or -1; only when it has an XEX2 header.
int GameForTitleId(uint32_t title_id);
// The two above over a given list (the tests' synthetic games; games.cpp passes AllGames()).
int GameForDiscIn(const std::vector<Game>& games, const XexId& xex);
int GameForTitleIdIn(const std::vector<Game>& games, uint32_t title_id);

enum class DiscState {
  kUnknown,    // not checked yet
  kChecking,
  kMatches,    // default.xex is the version the game was made for
  kOther,      // a default.xex, but another version or region
  kMissing,    // no default.xex where the game looks for it
};

// The disc check's result, shared with the thread that hashes the disc: that thread may still run
// after the launcher looked for the games anew and replaced the Found it was started for.
class DiscResult {
 public:
  DiscState load() const { return state_->load(); }
  DiscResult& operator=(DiscState state) {
    state_->store(state);
    return *this;
  }
  std::shared_ptr<std::atomic<DiscState>> shared() const { return state_; }

 private:
  std::shared_ptr<std::atomic<DiscState>> state_ = std::make_shared<std::atomic<DiscState>>(DiscState::kUnknown);
};

struct Profile;  // profiles.h

struct Found {
  std::filesystem::path exe;      // empty: not found
  std::filesystem::path rom;      // the folder with default.xex the game uses
  std::filesystem::path workdir;  // where the game starts: it looks for rom\ there
  // The game's own settings file next to its exe (<stem>.toml), key -> value, for the card.
  std::unordered_map<std::string, std::string> settings;
  DiscResult disc;
  // Whether this copy can play its own online co-op with another copy (SuperChargers' option online_party_hold), found in the
  // exe itself on the disc check's thread: false until then, and always while kOwnCopiesOffered (games.cpp) is.
  std::shared_ptr<std::atomic<bool>> own_copies = std::make_shared<std::atomic<bool>>(false);
  // Found in the games folder without its setup's uninstall entry: copied there (another drive, a
  // network drive, a Linux folder under Proton). Its version isn't known, so the newest setup is
  // offered once; it goes into that folder, and its entry knows the version from then on.
  bool copied = false;
};

// Looks for every game: a path in coreoflight.ini next to the launcher, where its setup put it
// (its uninstall entry), the games folder (GamesFolder: <folder>\<app name>, the folder itself, or
// any folder up to two levels down that holds the game's exe), the installer's default folder
// (%LOCALAPPDATA%\Programs\<app name>), a folder next to the launcher, and the repositories'
// build folders (<repo>\<repo>\out\build\win-amd64-release) above it. Then checks each found
// game's default.xex on a background thread.
void FindGames(std::vector<Found>& found, const std::filesystem::path& launcher_dir);

// Starts a game's exe in its own folder; false (and `error`) if the OS refused.
// `more`: further options for this start (two own copies in their own online co-op, coop_ui.h).
bool StartGame(const Found& game, std::string& error, void** process, const std::vector<std::string>& more = {});

// Whether a copy of the game runs on the active profile's data; unlike TakeRunningGame it changes nothing.
bool GameRuns(const Found& game);
bool GameRuns(const Found& game, const Profile& profile);  // on this one's

// A copy of the game that runs already on the active profile's data (the games keep one copy per data folder,
// skylanders-portal one_copy.h): its process, as StartGame gives one, with its window brought to the front; nullptr
// when none runs, or when it can't be taken (Linux, or a copy with more rights). `running`: a copy runs at all.
void* TakeRunningGame(const Found& game, bool& running);


// Installing a game from the launcher (the owner's wish, 2026-10-23): its own setup
// (<Repo>Setup-<version>.exe), found in the launcher's games\ folder or, for a developer, in the
// repository's installer\Output, started hidden with /VERYSILENT /NOROM=1 and the language, the
// screen's size and 2x scale for its settings; the launcher then sets up the disc itself. With a
// library folder (--install_dir=<folder>, or "library = <folder>" in coreoflight.ini) the game
// goes to <library>\<app name>, else to the setup's own default. The log is
// %TEMP%\CoreOfLight\<key>-setup.log.
void SetInstallDir(const std::filesystem::path& dir);
// Under Wine a folder below Z:\home\ as its real place Z:\var\home\... when both are the same
// folder (Fedora Atomic systems such as Bazzite link /home to /var/home; through the link the
// discs couldn't be unpacked, 2026-10-24); else `dir` as it is.
std::filesystem::path RealFolder(const std::filesystem::path& dir);
// The folder new games go into (each into its own folder there): the one set, else in portable
// mode Games next to Core of Light, else %LOCALAPPDATA%\Programs, as its setups do by default.
std::filesystem::path GamesFolder();
// Whether one is set at all (--install_dir, coreoflight.ini's "library" or the hub's "games_dir").
bool GamesFolderChosen();
// Where an install of `game` goes: <GamesFolder>\<app name> (the setup's default
// %LOCALAPPDATA%\Programs\<app name> while none is chosen and the data isn't portable).
std::filesystem::path InstallFolder(const Game& game);
// The setup with the highest version of the folders above (by its name's version, then its time).
std::filesystem::path FindSetup(const Game& game, const std::filesystem::path& launcher_dir);
// `update`: the game is installed already; its setup goes over it where it is (`dir`, the folder of
// the game's exe, also for a copied game without an uninstall entry), and, as for an install,
// skips the disc page and keeps the settings file. `language_setting`: the launcher's own language
// setting ("auto", "english", "german"); a new game gets it as its language (setup_language.h).
bool StartGameInstall(size_t game, const std::filesystem::path& setup, std::string_view language_setting,
                      void** process, bool update = false, const std::filesystem::path& dir = {});
// Updates: the version the game's setup put at `exe` (DisplayVersion of its uninstall entry, when
// that entry's InstallLocation holds this exe), empty for a game not installed by its setup (a
// developer's build); a setup's version from its name (<Repo>Setup-<version>.exe).
std::string InstalledVersion(const Game& game, const std::filesystem::path& exe);
std::string SetupVersion(const Game& game, const std::filesystem::path& setup);
// Why the last install of `game` stopped, from its setup log ("ROM: ..." lines and the like);
// empty if the log says nothing.
std::string GameInstallError(size_t game);
// Where a game's title music is kept (Pictures\<game>\title_music.wav, next to the pictures the
// games leave; each game also leaves it there on its first start), and a run that writes it: the
// game with --export_title_music (skylanders-portal title_music.h) decodes it from its disc and
// quits before a window opens, in about a second, hidden, on user data of its own in the temp
// folder. False if the game's build can't do it.
std::filesystem::path TitleMusicFile(size_t game);
// The game's picture folder (Documents\Skylanders\Pictures\<game>, the main profile's), and a run
// that fills it at once (#12): the game with --export_pictures (skylanders-portal) writes its figure,
// hat and achievement pictures there and quits, hidden and muted, in about half a minute, on user
// data of its own in the temp folder. False if the game's build can't do it.
std::filesystem::path PicturesDir(size_t game);
// Whether an update of the game may bring pictures its folder doesn't have: one of its own items (a chest, a trophy, an
// adventure pack) has none there, and this build of it wasn't asked yet. PicturesAsked notes that it is being asked.
bool PicturesBehind(size_t game, const Found& found);
void PicturesAsked(size_t game, const Found& found);
bool StartPictureExport(size_t game, const Found& found, void** process);
bool StartTitleMusicExport(size_t game, const Found& found, void** process);
// The Imaginators toy files `list` names (one path per line), checked by the game's own code
// (--check_figures, ImaginatorsRecomp figure_check.cpp; #34): it writes <list>.result and quits,
// hidden, in about 5 s. False if the game's build can't do it (it would start the whole game).
bool StartFigureCheck(const Found& found, const std::filesystem::path& list, void** process);

// The active profile's figure folder (profiles.h): for the main profile the shared one every game
// uses (Documents\Skylanders\Figures, or "figures = <folder>" in coreoflight.ini, as a game's
// portal_figures_dir: MainFiguresDir). And how many figure files are in it. The games' pictures for
// the figure library are in the folder next to it (Pictures).
std::filesystem::path FiguresDir();
std::filesystem::path MainFiguresDir();
int CountFigures();

// A figure's picture as one of the games left it (Pictures\<game>\<id>-<variant>.png next to the
// figure folder; the active profile's, then the main profile's): the figure's own game's first (a
// Series 1 Spyro from Spyro's Adventure, a Series 2 one from Giants), then the newest game's;
// empty if no game has left one yet. `game` (a name_en): that game's picture before all of these.
std::filesystem::path FigurePicture(uint16_t id, uint16_t variant, const std::string& game = {});
// The picture of the Skylander player 1 used last in any of the games (the portal menu's list), empty without one.
std::filesystem::path LastPlayedPicture();
// The figure pictures by id and variant.
using FigurePictures = std::map<std::pair<uint16_t, uint16_t>, std::filesystem::path>;
// What each game has left, in AllGames' order.
std::vector<FigurePictures> FigurePicturesByGame();
// Of those one for each figure: the same file FigurePicture gives without a game.
FigurePictures AllFigurePictures(const std::vector<FigurePictures>& by_game);

// "key = value" lines of an ini file (";" and "#" start a comment, a byte order mark is skipped).
std::unordered_map<std::string, std::string> ReadIni(const std::filesystem::path& path);
// Whether one of these games (their exes, empty ones left out) has Shared progress on in its settings file now. They all
// share one figures folder.
bool AnySharesProgress(const std::vector<std::filesystem::path>& exes);
std::filesystem::path DocumentsDir();
void SetDocumentsDir(const std::filesystem::path& dir);  // --documents=<folder>, to try on a copy
bool DocumentsMoved();  // --documents was given
// The games' executable name as the SDK knows it: ssarecompiled.exe is ssarecomp (its settings
// file's name, and the name of its old data folder in Documents).
std::string UserDataName(const std::filesystem::path& exe);
// The one data folder of every game (skylanders-portal data_folder.h; the owner's call, 2026-10-24):
// Documents\Skylanders or the folder picked in the launcher, <--documents>\Skylanders on a copy.
// Figures, Pictures, Profiles, the launcher's settings and one folder per game are in it.
std::filesystem::path SkylandersDir();
// On a --documents copy a moved data folder stays this launch's own (the real pointer file that
// tells the games is left alone).
void SetSkylandersDirOverride(const std::filesystem::path& dir);
// A folder as the hub's settings keep it: relative to the portable folder when it is in there
// (portable mode, skylanders-portal data_folder.h, #47: the drive letter changes from PC to PC),
// else as it is; and back, a relative one from the portable folder.
std::string StoredFolder(const std::filesystem::path& dir);
std::filesystem::path FolderFromStored(const std::string& text);
// A game's folder in it, by its exe ("Spyro's Adventure" for ssarecompiled.exe).
std::filesystem::path GameFolderName(const std::filesystem::path& exe);
// Whether the game hands over to its title update's exe when it starts, as far as files tell: <exe>_update beside it
// and a default.xexp in update\ beside its rom folder (skylanders-portal xex/title_update.h; the game also checks
// both files' hashes). `exe` with its folder; a bare name is no.
bool HasTitleUpdate(const std::filesystem::path& exe);

}  // namespace coreoflight
