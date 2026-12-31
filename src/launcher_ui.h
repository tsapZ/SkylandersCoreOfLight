#pragma once

// The launcher's one screen: a card per game, controller, keyboard and mouse (launcher_ui.cpp).

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "launcher_style.h"
#include "achievements_ui.h"
#include "card_lift.h"
#include "data_move.h"
#include "data_transfer.h"
#include "saves_ui.h"
#include "coop_ui.h"
#include "disc_contents.h"
#include "disc_import.h"
#include "ds3_ui.h"
#include "file_browser.h"
#include "figure_import.h"
#include "figures_ui.h"
#include "first_skylander_ui.h"
#include "game_modes_ui.h"
#include "game_settings.h"
#include "games.h"
#include "hub_settings.h"
#include "language_import.h"
#include "title_update_import.h"
#include "wiiu_figures.h"
#include "music.h"
#include "portable.h"
#include "profiles_ui.h"
#include "settings_ui.h"
#include "setup_ui.h"
#include "updates.h"

struct ImFont;

namespace coreoflight {

// --start_backdrop=game: the start screen shows the chosen game's dashboard picture from its disc
// instead of morpheus284's background (#78; to compare the two).
void SetStartBackdropFromGame(bool on);

class LauncherUi {
 public:
  // Ends the hidden helpers still running (a game writing its pictures or title music): closing the
  // launcher left them going for up to 200 s.
  ~LauncherUi();
  void Init(const std::filesystem::path& launcher_dir, ImFont* regular, ImFont* bold);
  // Draws a frame into the whole window. Returns false when the launcher should close.
  bool Draw(float width, float height);
  // A game was started: its process handle, which main.cpp waits for (the launcher hides
  // meanwhile); nullptr if none.
  void* TakeStartedProcess();
  // After a game ended: look for the games again (one may have been installed meanwhile).
  void Refresh();
  // The game started last has ended: its time goes to the profile it was started with.
  void GameEnded();
  // A disc dropped on the window or given on the command line (an ISO or an unpacked folder): set
  // up like one picked with X.
  void AddDisc(const std::filesystem::path& disc);
  // The started game's window is up (main.cpp hides the launcher then): the launch screen ends.
  void GameWindowShown() { starting_ = false; }
  // While the game runs (main.cpp, about four times a second): its saves' automatic copy every
  // 60 minutes (saves.h AutoBackup, hub setting auto_backup).
  void GameRunning();
  // A co-op friend dropped while the hosted game runs (#65): main.cpp shows the launcher over the game meanwhile.
  bool CoopWantsFront() const { return coop_screen_.wants_front(); }
  // A co-op game is hosted: main.cpp listens for the lobby's key meanwhile and opens the lobby over the game.
  bool CoopHosting() const { return coop_screen_.hosting(); }
  void OpenCoopOverGame() { coop_screen_.OpenOverGame(); }
  // How the game ended: a message when it wasn't the usual way (exit code 0). still_running: its window
  // went away while its process stayed (main.cpp's 5 s fallback), so `code` is no exit code.
  void GameExitCode(unsigned long code, bool still_running = false);
  // Fullscreen (hub setting, F11 / Alt+Enter): what main.cpp should show, and a switch that
  // saves the setting.
  bool fullscreen() const { return hub_.fullscreen || fullscreen_forced_; }
  void ToggleFullscreen();
  // --fullscreen: fullscreen for this start, the setting left as it is (F11 then saves as usual).
  void StartFullscreen() { fullscreen_forced_ = true; }

 private:
  void Start(size_t index);
  // What can stand in the way of an installed game's start; false says why (DiscReady: or opens the disc browser).
  bool FilesFree(size_t index);  // no update or import is replacing its files
  bool DiscReady(size_t index);  // its disc is there and one the game supports
  void OpenSettings(size_t index);
  void DrawCard(size_t index, float x, float y, float w, float h, bool selected);
  // The start screen's background: the chosen card's dashboard picture from its disc, faded over.
  void DrawStartBackdrop(ImDrawList* dl, float width, float height);
  // The active profile at the top right; true when clicked. A click on a pad left of it sets
  // pad_clicked_ (its settings, #35).
  bool DrawProfileBadge(float width, float u);
  bool pad_clicked_ = false;
  // The start screen's top bar chosen with the pad (up from the cards): -1 the cards, 0 the
  // controllers (A: their settings page), 1 the profile (A: the profiles), 2 Play together.
  int top_focus_ = -1;
  // The places under the cards (the owner, 2026-12-22: round buttons, so the bar needn't name every key): the one chosen
  // with the pad or the mouse, -1: none, the focus is on the cards. Down from the cards reaches them, up goes back.
  enum class Place { kFigures, kModes, kTogether, kAchievements, kSaves, k3ds, kSettings };
  int place_ = -1;
  std::vector<Place> Places() const;
  void OpenPlace(Place place);
  // Draws them between `top` and `bottom`; the one clicked, or -1.
  int DrawPlaces(float width, float top, float bottom, float u);
  bool DrawFiguresPlace(ImDrawList* dl, ImVec2 c, float r);
  std::filesystem::path last_played_;  // DrawFiguresPlace: the Skylander's picture, looked up again every 10 s
  double last_played_checked_ = -1;
  GameModesScreen modes_screen_;
  FirstSkylanderScreen first_screen_;
  RunKind run_kind_ = RunKind::kNormal;  // the active profile's game mode, under its name at the top right
  // "Play together" left of the controllers (only with the co-op add-on); true when clicked.
  void OpenCoop();
  // The co-op host picks the game with the cards (Play together > Host): A hosts it, B goes back.
  bool coop_host_pick_ = false;
  void HostGame(size_t game);
  // The launcher's own settings, on `page` (hub_settings.h kHubControllerPage for the pads).
  void OpenHubSettings(int page);
  // The set-up games as the graphics page for all games takes them (shared_graphics.h); `which`: their places in found_.
  std::vector<SharedGame> SharedGames(std::vector<size_t>* which = nullptr) const;
  // One setting into a game's settings file (its F4 menu writes the same line); the game's settings page is read again
  // when it is opened next. False when it wasn't written, with the game in `not_saved` (its place in found_).
  bool WriteIntoGame(size_t game, const std::string& category, const std::string& cvar, const std::string& type,
                     const std::string& value, NotSaved& not_saved);
  // The changed rows of the graphics page into every game, and what became of the whole save as a message. `not_saved`:
  // what the save didn't reach so far (games by their place in found_).
  void SaveSharedGraphics(const std::map<std::string, std::string>& saved, NotSaved not_saved);
  // The vibration rows' values last seen on the controller page: a change buzzes that pad.
  std::string rumble_seen_[2];
  // Each game's achievements of the active profile, for its card.
  void CountAchievements();
  // The launcher's own settings (hub_settings.h) into every screen: the language, the library.
  void ApplyHubSettings();
  // Draw without the animation; Draw moves the frame's vertices of the screen drawn.
  bool DrawScreens(float width, float height);
  // The screen drawn last frame (its window name) and since when it is shown.
  std::string shown_window_;
  double shown_since_ = 0;
  // How far each card is lifted (0 resting, 1 chosen), eased towards its target each frame.
  std::vector<CardLift> lift_;

  std::filesystem::path launcher_dir_;
  bool portable_ = false;  // the portable launcher (portable.h): updates from its ZIP, not the setup
  bool appimage_ = false;  // started from an AppImage (Linux): its mount is read-only, no in-place update
  std::vector<Found> found_;
  ImFont* regular_ = nullptr;
  ImFont* bold_ = nullptr;
  bool german_ = false;
  size_t selected_ = 0;
  // DrawStartBackdrop: the game whose picture is shown, the one it fades over from, since when.
  size_t backdrop_game_ = SIZE_MAX, backdrop_from_ = SIZE_MAX;
  double backdrop_since_ = 0;
  int figures_ = 0;
  std::string error_;
  double error_until_ = 0;
  NoticeKind error_kind_ = NoticeKind::kBad;
  void ShowNotice(NoticeKind kind, double seconds);  // error_ from now on for `seconds`
  // The start screen's messages stand at its top left, one under the other: where the next one goes.
  float notice_y_ = 0;
  float notice_most_ = 0;
  // A game whose last achievement came with the game that just ended: its platinum trophy shown
  // over the cards for a while (Refresh).
  int platinum_new_ = -1;
  double platinum_until_ = 0;
  void* started_ = nullptr;
  std::vector<std::string> coop_game_args_;  // only while Start runs for two own copies (CoopScreen::OwnCopyArgs)
  std::vector<std::string> once_args_;       // only while Start runs for one start that is different (the plain picture)
  bool coop_process_ = false;  // started_ is the co-op guest's add-on (CoopScreen::TakeStartedProcess): no crash report
  std::string ds3_key_;       // its name in the play times
  bool ds3_process_ = false;  // started_ is a 3DS game from the 3DS screen: its end isn't a 360 game's
  // The running game: its key, the profile it was started with and when (MonotonicMs).
  std::string running_key_;
  Profile running_profile_;
  uint64_t running_since_ = 0;
  std::string last_key_;  // the game that ran last
  // A game that ended with an error code: "Problem melden?" (DrawCrashReport) until answered.
  unsigned long crash_code_ = 0;
  // With 0xC0000135: the DLLs missing from the game's folder (pe_imports.h), comma-separated.
  std::string crash_missing_dlls_;
  // Its log says the graphics driver went away under it (exit_code_text.h LogSaysGraphicsLost).
  bool crash_graphics_lost_ = false;
  bool crash_no_dx12_ = false;  // its log says that no graphics card here has DirectX 12
  std::string crash_key_;
  bool DrawCrashReport(float width, float height);
  std::vector<uint64_t> play_seconds_;  // per game, the active profile's (PlaySeconds)
  // Each game's settings pages, read from the game when first needed (game_settings.h).
  std::vector<SettingsLoader> loaders_;
  SettingsScreen settings_;
  // The launcher's own settings (LB / Q), in the same screen as a game's.
  HubSettings hub_;
  SettingsLoader hub_loader_;
  SettingsScreen hub_screen_;
  FiguresScreen figures_screen_;
  ProfilesScreen profiles_screen_;
  AchievementsScreen achievements_screen_;
  Ds3Screen ds3_screen_;  // R3 / 3: the 3DS games (ds3_ui.h)
  SavesScreen saves_screen_;  // RT / S
  CoopScreen coop_screen_;    // L3 / C: play together online (coop_ui.h), only with the co-op add-on
  bool coop_available_ = false;  // the add-on is installed (looked for in Refresh)
  size_t running_game_ = 0;          // AllGames index of the running game
  uint64_t last_auto_backup_ = 0;    // MonotonicMs of the last automatic copy
  SetupScreen setup_;  // the first-run setup
  std::vector<GameAchievements> achievements_;
  std::vector<uint64_t> last_saved_;  // per game, the active profile's (Windows file time)
  bool selection_made_ = false;       // the first card chosen (Refresh)
  size_t settings_game_ = 0;
  // Each game's hero picture (FigurePicture), looked for again every ten seconds.
  std::vector<std::filesystem::path> hero_pictures_;
  double hero_checked_ = -100.0;
  // Each game's dashboard art from its disc (nxe_art.h): the logo tile on its card, the background
  // behind the cards while it is chosen. Empty paths: none (no disc, or not installed).
  std::vector<std::filesystem::path> tile_art_, background_art_;
  void FindArt();
  // Setting up a disc from an ISO (disc_import.h), and its phase at the last frame.
  DiscImport import_;
  // Choosing the disc inside the launcher, with the pad too (file_browser.h).
  FileBrowser browser_;
  // The chosen game's title music (music.h), and a game writing it from its disc (its process,
  // which one, since when; each game tried once per launch).
  MusicPlayer music_;
  void* export_process_ = nullptr;
  size_t export_game_ = 0;
  double export_since_ = 0;
  std::vector<bool> export_tried_;
  void UpdateTitleMusicExport();
  // A game without its pictures yet writing them (#12): its process, which one, since when; each
  // game tried once per launch, after its title music.
  void* pictures_process_ = nullptr;
  size_t pictures_game_ = 0;
  double pictures_since_ = 0;
  std::vector<bool> pictures_tried_;
  std::optional<size_t> pictures_again_;  // the game a Wii U import was started for: it has new figures afterwards
  void UpdatePictureExport();
  // B / Esc on the start screen asks first (a pad user would otherwise quit by mistake): false
  // once A / Enter says quit.
  bool confirm_quit_ = false;
  bool fullscreen_forced_ = false;  // --fullscreen (StartFullscreen), until F11 / Alt+Enter
  // Installing a game from its card (games.h StartGameInstall): each game's setup, found once per
  // Refresh, and the one running (its process, which game, since when).
  std::vector<std::filesystem::path> setups_;
  void* install_process_ = nullptr;
  size_t install_game_ = 0;
  double install_since_ = 0;
  bool install_is_update_ = false;
  void UpdateInstall();
  // Updates from GitHub Releases (updates.h, #17). The releases known (the last check's, then a
  // check in the background at most every six hours or when asked) go into setups_: a game whose release is
  // newer than its setup here gets the release's setup, downloaded when it is needed (the card
  // shows the progress). The launcher's own newer release is offered at the start, when it was
  // installed by its setup.
  struct UpdateWork;  // shared with the check and download threads
  std::shared_ptr<UpdateWork> work_;
  std::vector<Release> releases_;
  std::vector<std::string> setup_urls_;  // per game: where setups_[i] comes from while it isn't there
  std::vector<std::string> setup_sha256_;  // per game: that release asset's SHA-256, empty if unknown
  std::optional<Release> hub_update_;
  bool hub_update_put_off_ = false;
  bool manual_check_ = false;
  bool coop_check_ = false;  // the check "Play together" asked for
  void SayCoopUpdate();      // both players need the newest launcher
  bool coop_starting_ = false;  // Start runs for a session: a friend waits, no page of the launcher's may come between
  // `why` goes into the log ("asked for", "a disc was set up", ...).
  void StartUpdateCheck(bool manual, const std::string& why = {});
  // A check after something that may want a newer game (a disc set up, a game that stopped with an
  // error): not offline, not while one runs, at most every ten minutes.
  void RequestUpdateCheck(const std::string& why);
  double last_requested_check_ = -1.0e9;
  // The games' downloads aren't known, as after a start without internet: asked for again, at most every 20 s. True while GitHub is
  // being asked.
  bool LookForSetups();
  double last_setups_check_ = -1.0e9;
  std::string install_note_;  // why the last download or setup of a game came to nothing
  // X and the box on the start screen: a disc, or the setup's page for them while no game is installed.
  void ChooseDisc();
  bool NoGameInstalled() const;
  void UpdateReleases();
  void ApplyReleases();
  // Installs (or updates) a game from setups_: at once from a file that is there, else once it is
  // downloaded. False if it can't (no setup, or an install or download already running).
  bool BeginInstall(size_t game, bool update);
  void StartDownload(const std::string& url, const std::filesystem::path& file, size_t game, bool update, bool hub,
                     const std::string& sha256);
  void UpdateDownload();
  bool Downloading() const;
  // A game's setup running, downloading, or downloaded and not yet started (UpdateDownload).
  bool InstallPending() const;
  bool DownloadingFor(size_t game) const;
  float DownloadProgress() const;
  bool DrawHubUpdate(float width, float height);
  // A disc set up meanwhile: the games looked for again (its disc check), its card chosen.
  void UpdateImport();
  // Updates: each game's installed version (empty when it wasn't installed by its setup), the
  // games whose update the owner put off this launch ("Erst spielen"), and the card whose A asks
  // "Update ... jetzt installieren?" (-1: none).
  std::vector<std::string> installed_versions_;
  std::vector<bool> update_put_off_;
  int ask_update_ = -1;
  bool ask_update_to_host_ = false;  // asked by Play together's Host, which goes on after the answer
  bool UpdateAvailable(size_t index) const;
  bool DrawUpdateConfirm(float width, float height);
  // "Alle aktualisieren" (a colleague's wish, 2026-10-23: six cards one by one was too much):
  // every game with an update, one after the other (download, silent setup); a game that is
  // running waits until it has ended, and a queued game can't be started meanwhile. The games
  // still to go, how many there were, the ones that failed, and the button on the start screen
  // (between the title and the profile badge, whose left edge DrawProfileBadge leaves).
  std::vector<size_t> update_queue_;
  size_t update_total_ = 0;
  std::vector<std::string> update_failed_;
  float badge_left_ = 0;
  // "Nach Updates suchen" (a colleague: it seemed to search for ever, the result went to the start
  // screen behind the settings): a note at the bottom right on every screen while it looks and with
  // what it found, "Updates gefunden" asking to download them, and the downloads' progress there
  // while another screen is open.
  std::string toast_;
  double toast_until_ = 0;
  bool ask_updates_found_ = false;
  void ShowToast(const std::string& text, double seconds = 6.0);
  void DrawToast(float width, float height, bool start_screen);
  bool DrawUpdatesFound(float width, float height);
  bool UpdateQueued(size_t index) const;
  bool BeingUpdated(size_t index) const;  // queued, downloading or its setup running
  void StartUpdateAll();
  void AutoUpdateGames();  // the queue above without asking, when the hub setting is on (#27)
  void UpdateQueue();
  void DrawUpdateAll(float width, float u);
  // The games folder (games.h GamesFolder), chosen in a folder browser of its own: from the hub's
  // settings ("Spiele-Ordner") or the first-run setup's row. Set, saved, and the games looked for
  // there at once.
  FileBrowser folder_browser_;
  void ApplyGamesFolder(const std::filesystem::path& dir);
  // The data folder (data_move.h; the owner's call, 2026-10-24): picked in the same folder browser
  // (folder_for_data_), from the setup's welcome page or the settings' "Data folder", moved
  // in the background; then the old folders offered for deleting (DrawOldData).
  bool folder_for_data_ = false;
  // Imaginators figures from a folder (#34): picked in the same browser (FileBrowser::for_figures),
  // from the settings' "Imaginators-Figuren importieren"; what came in shows as a toast.
  FigureImport figure_import_;
  // Imaginators in another language from its PS3 disc (language_import.h): a PS3 disc picked in
  // the disc browser, or the settings' "Imaginators-Sprache", asks which language (DrawLanguage);
  // from the settings the disc is picked after the language (browse_for_language_).
  LanguageImport language_import_;
  bool ask_language_ = false;
  int language_row_ = 0;
  std::string language_now_;            // ImportedLanguage when the question opened
  std::filesystem::path language_source_;  // the PS3 disc, empty: pick it after the language
  std::string language_wanted_;
  bool browse_for_language_ = false;
  // SuperChargers (#77): the settings' "SuperChargers-Sprache" asks the same way, its languages from
  // another Xbox 360 disc of the game; the question and the browser are for it while this is set.
  bool language_for_sc_ = false;
  void SetImportedLanguage(bool sc);  // the game's Language set to the one whose place an import took
  std::string place_undone_;  // Imaginators' import being taken out: the language it sat in place of
  bool import_was_sc_ = false;  // the running / last import is SuperChargers': its end sets the game's language
  size_t ImaginatorsIndex() const;
  bool OnlySpyroSetUp() const;
  bool ImaginatorsReady() const;  // installed with its Xbox 360 disc
  size_t SuperChargersIndex() const;
  bool SuperChargersReady() const;
  void AskLanguage(const std::filesystem::path& source, bool superchargers = false);
  void TakeLanguageDisc(const std::filesystem::path& chosen);
  // The settings row's value; false while the settings page isn't loaded yet, then it is tried
  // again the next frame (language_label_pending_).
  bool LanguageLabel();
  bool language_label_pending_ = false;
  bool DrawLanguage(float width, float height);
  // The Wii U figures (wiiu_figures.h, #56): the settings' "SuperChargers / Imaginators: Wii U figures" pick the
  // extracted Wii U game in the folder browser, or, when they are in, ask whether to take them out (wiiu_remove_:
  // 1 SuperChargers, 2 Imaginators). The rows' values come with LanguageLabel.
  WiiuFigures wiiu_figures_;
  int wiiu_remove_ = 0;
  void AskWiiu(bool superchargers);
  bool WiiuBlocksLanguage(bool superchargers);
  bool WiiuLabel();
  // The packed Xbox 360 update of the two (title_update_import.h): the settings' "Title update" looks at the disc, then
  // opens the disc browser for the package (update_for_: 1 SuperChargers, 2 Imaginators), or, when one is in, asks
  // whether to take it out (update_remove_, the same numbers).
  TitleUpdateImport title_update_;
  int update_for_ = 0;
  int update_remove_ = 0;
  TitleUpdateGame UpdateGame(int which) const;
  void AskUpdate(int which);
  // Something else changes the files of this game, or the game itself runs, for any profile: true, and a note says so.
  bool FilesBusy(size_t index);
  bool StillRuns(size_t index);
  // The name of a game that runs on any profile's data, also one started from its own shortcut; empty when none does.
  std::string RunningGame();
  // The other way round, for what else changes a game's files.
  bool UnpackingUpdate();
  // 1 or 2 when the file is one of the two's packed update, else 0.
  static int UpdateFileFor(const std::filesystem::path& file);
  // `which`: the game it was chosen for, 0 when it turned up among the discs.
  void TakeUpdatePackage(const std::filesystem::path& chosen, int which);
  bool UpdateLabel();
  bool DrawTakeOut(float width, float height);  // the question of wiiu_remove_ and update_remove_
  DataFolderMove data_move_;
  std::vector<OldData> old_data_;
  bool ask_old_data_ = false;
  void ApplyDataFolder(const std::filesystem::path& picked);
  void TakeDataMove();
  // Portable data on or off (#47): the data folder moved next to the launcher or back to
  // Documents\Skylanders; portable-data.txt written or removed once the copy is done
  // (TakeDataMove). Not portable_ (the ZIP launcher, whose data stays in Documents).
  void TogglePortableData();
  int portable_move_ = 0;  // while TogglePortableData's move runs: +1 on, -1 off
  bool DrawDataMove(float width, float height);
  bool DrawOldData(float width, float height);
  // A game was just started: its launch screen, until its window is up (main.cpp).
  bool starting_ = false;
  size_t starting_game_ = 0;
  double starting_since_ = 0;
  bool DrawStarting(float width, float height);
  bool DrawQuitConfirm(float width, float height);
  // The import's question (data_transfer.h, #40): replace the games' settings that are there?
  bool DrawImportQuestion(float width, float height);
  // "Check game files" found something (#41): set the game's disc up again? Its text, or empty.
  bool DrawReimportQuestion(float width, float height);
  std::string ask_reimport_;
  std::string reimport_title_;
  // Its second part, the files' contents (game_files.h): a minute or more, beside everything else.
  void CheckFiles();
  void TakeContents(bool can_ask);
  ContentsCheck contents_;
  size_t contents_game_ = 0;
  std::string contents_found_;  // its question, until the settings or the start screen are there to ask it
  bool repair_disc_ = false;  // the next disc chosen is written again (DiscImport repair)
  DataTransfer data_transfer_;
  bool ask_import_settings_ = false;
  // Then, when figure files here differ from the file's (#279): replace those too? StartDataImport asks
  // (DrawImportFiguresQuestion) or starts the import at once.
  void StartDataImport(bool replace_settings);
  bool DrawImportFiguresQuestion(float width, float height);
  bool ask_import_figures_ = false;
  bool import_replace_settings_ = false;
  // "Share one game's saves" (#161): which game, and whether the figures come along
  // (DrawExportGame; each game's number of saves counted when it opens, -1: not set up); a one-game
  // file's import asks first, its saves replace that game's (DrawOneGameImportQuestion).
  bool DrawExportGame(float width, float height);
  bool DrawOneGameImportQuestion(float width, float height);
  bool ask_export_game_ = false;
  int export_game_row_ = 0;
  bool export_game_figures_ = false;
  std::vector<int> export_game_saves_;
  bool ask_one_game_import_ = false;
  DiscImport::Phase import_seen_ = DiscImport::Phase::kIdle;
  double import_shown_until_ = 0;
  double cancel_import_until_ = 0;  // B pressed once while a disc is set up: a second one until then stops it
};

}  // namespace coreoflight
