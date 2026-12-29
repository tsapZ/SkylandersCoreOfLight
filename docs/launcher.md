# The launcher (phase 1, first version 2026-10-22)

`coreoflight.exe`: one screen with a card per game, in release order. It starts each game's own
exe and gets out of the way while the game runs; no game needs it.

## What it does

- **Finds the games** (#6), for each in this order:
  1. a path in `coreoflight.ini` next to the launcher (`ssa = D:\Games\Spyro\ssarecompiled.exe`,
     keys `ssa`, `giants`, `swapforce`, `trapteam`, `superchargers`, `imaginators`; a folder works
     too);
  2. where its installer put it: `InstallLocation` of its uninstall entry (`<AppId>_is1`, each game
     its own AppId), which also finds a game installed into another folder or a library folder;
  3. the games folder (the setup's or the launcher's settings' "Spiele-Ordner", `--install_dir`,
     `library` in `coreoflight.ini`): `<folder>\<Game> Recompiled`, `<folder>\<Repo>`, the folder
     itself, then any folder up to two levels down holding the game's exe (a colleague's wish,
     2026-10-23: games copied from another PC, on another drive, a network drive or a Linux folder
     under Proton on SteamOS, found with their `rom\` as they are, nothing unpacked again). Such a
     game has no uninstall entry and so no known version: it is "kopiert", its newest setup is
     offered once and goes into its own folder (`/DIR=` the exe's folder), after which its entry
     knows the version;
  4. the installer's default folder, `%LOCALAPPDATA%\Programs\<Game> Recompiled\`;
  5. next to the launcher (the exe itself, or a folder named like the repository or the app);
  6. a developer's layout above the launcher: `<Repo>\<Repo>\out\build\win-amd64-release\<exe>`.
- **The games folder** is chosen in the launcher's own folder browser (folders only, "Diesen
  Ordner für die Spiele nehmen" in each; under Wine / Proton the Linux home folder from
  `WINEHOMEDIR` among the places): A on "Spiele-Ordner" in the launcher's settings (any time) or in
  the first-run setup (left / right there step through `<drive>:\Skylanders Recompiled` on every
  fixed drive the launcher may write to; Wine's `Z:`, the Linux root, is left out). The games are
  looked for there at once ("2 Spiel(e) in diesem Ordner gefunden"); new installs go there too.
- **First-run setup** (`src/setup_ui.cpp`; the owner's wish, 2026-10-23, for friends trying the
  games): on a start with no game installed and `setup_done` not set in `coreoflight.toml`.
  - *Willkommen*: what the launcher is, that the discs are the player's own, the language (left /
    right), A on to the name or the discs, B skips the setup.
  - *Dein Name* (the owner, 2026-12-23): the main profile's name, typed with the profiles page's on-screen
    keyboard (`src/name_entry.cpp`). Only on a new installation (no file in the data folder yet,
    `src/profile_rules.h`); somebody who updates keeps "Hauptprofil" and isn't asked. It can't be skipped: B on
    *Willkommen* leads here too and ends the setup after it, an empty name isn't taken, and a launcher closed before
    asks again (`ask_name` in `coreoflight.toml`). With games there already only this page comes. Started with
    `--offline` nothing is required: B on *Willkommen* leaves as before, "Weiter" still shows the page. The name goes
    into the profile only, not into the launcher's log; the problem report takes it out of the games' logs.
  - *Deine Discs*: the six games, nothing looked for unasked (the owner's wish). A on a game
    opens the launcher's file browser (pad and keyboard) for its disc (an ISO or an unpacked
    folder), or a disc is dropped on the window; it is known by its default.xex and goes to its
    game's row ("Das ist die Disc von ..." when it is another game's). Then its folder and the one
    above (one level down) are looked through on a thread (`src/disc_search.cpp`, the reads are
    the ISOs' directories and the folders' default.xex only) and the other games' discs found there
    are filled in as "automatisch erkannt"; a wrong one is changed with A on its game. X ticks a
    game off and on, Y searches the whole PC (the file browser's search: Downloads, Desktop and
    Documents four folders deep, the drives two). Each row shows the disc's size and path, or
    "Schon eingerichtet" / "Keine Disc gefunden". Below: "Braucht 23,6 GB · frei auf G: 640,8 GB"
    (each chosen disc without its system update, 150 MB per game, 256 MB to spare), in red with
    "Einrichten" off when the drive the games go to is too full.
  - *Einrichten*: each chosen game installed from its setup (when it isn't), then its disc set
    up, one after the other, with the import's progress bar; B stops after the step running
    (a disc being unpacked at once). *Fertig*: how many are ready; A to the cards.
  The launcher does the work (its install and its import); the setup only says what is next.
- **Installs a game** (the owner's wish, 2026-10-23): a card that says "Nicht installiert" shows
  "Installieren" when the launcher has the game's setup (`<Repo>Setup-<version>.exe` in a `games\`
  folder next to it, or for a developer in `<Repo>\<Repo>\installer\Output`). A runs that setup
  hidden and silent with `/NOROM=1` (the game without its disc), the menus' language, the screen's
  size and 2x scale for its settings file (1x on a handheld and on a weak graphics card, gpu_tier.h:
  integrated graphics, GTX / GT / MX, the RTX 3050, Radeons before the RX 5700, Arc A310 / A380,
  under 6 GB; the card and the verdict are in the launcher's log); after a few seconds the card asks for the disc, which the
  launcher's own import then sets up. With a library folder (`library = <folder>` in
  `coreoflight.ini`, or `--install_dir=<folder>`) the game goes to `<folder>\<Game> Recompiled`,
  else to the setup's default. If the setup stops, its reason comes from its log
  (`%TEMP%\CoreOfLight\<key>-setup.log`). The game stays an ordinary install: its own uninstall
  entry, Start menu entry and uninstaller, and it runs without the launcher.
  **Updates:** for a game its setup installed (its
  uninstall entry's InstallLocation holds the exe the launcher found), the entry's DisplayVersion
  is compared with the setup's version from its name (`<Repo>Setup-<version>.exe`; the setup
  with the highest version is the one taken, 0.1.0-alpha.2 < 0.1.0-beta.1 < 0.1.0). A newer one
  shows "Bereit · Update verfügbar" on the card, and A asks first: "Aktualisieren" runs the
  setup silently over the game where it is (no `/DIR`; the disc page is skipped and the settings
  file kept, as for an install), "Erst spielen" starts the game and doesn't ask again this launch.
  Checked 2026-10-23 in scratch: Swap Force installed without its disc, its entry's version set back
  to 0.1.0-alpha.2, the card offered the update, A brought the entry to 0.1.0-beta.1; then
  uninstalled, no entry left.
  **"Alle aktualisieren (N)"** (a colleague's wish, 2026-10-23: six cards one by one) sits between
  the title and the profile while any installed game has an update: a click, LT or U runs them one
  after the other (download, silent setup), the button then says "Aktualisiere 2 von 3: Giants" and
  the cards "Wird aktualisiert ..." / "Update wartet ..."; a queued game can't be started meanwhile,
  a running one waits until it has ended, and at the end "Alle Spiele sind aktualisiert" or which
  weren't. A newer launcher comes last (it restarts). **"Spiele automatisch aktualisieren"** (#27,
  a launcher setting, on by default) puts the games' updates into that queue without asking, after
  the daily check and at a start when the last check found some ("Spiele werden aktualisiert:
  Giants, Trap Team" at the bottom right); off, they wait on the cards. Developer builds are never
  updated (no version). **"Nach Updates suchen"** in the launcher's
  settings shows "Suche nach Updates ..." at the bottom right of every screen, then "Kein neues
  Update" or "Updates gefunden" with each game's versions and "Herunterladen" (the same queue; its
  progress at the bottom right while another screen is open). Checked in scratch with stand-in
  setups (they only wait and end): three copied games, also in a folder of their own name and two
  levels down, each got `/DIR=` its own folder.
- **Checks the disc:** the game looks for `rom\` in the folder it runs in (an installed game next
  to its exe, a developer's build three folders up), so the launcher looks there for
  `rom\default.xex` and compares its SHA-256 with the hash the game's repository pins
  (`docs/game/default.xex.sha256`): "Bereit", "Andere Disc-Version" or "Disc fehlt".
- **The card** shows the active profile's play time ("Noch nicht gespielt" before), its
  achievements and when it last saved the game (the owner's choice, 2026-10-22: not the game's
  settings, which are on Y). The chosen card lifts and glows.
  In `src/launcher_ui.cpp`, `LauncherUi::DrawScreens` works up from the bottom bar and shortcuts.
  `PlaceLibraryRow` in `src/library_row.h` returns a C++ struct grouping the positions and sizes.
  It keeps `card_h = card_w * 1.5f` and subtracts that height from the bottom of the row to find
  its top. `CardX` centres the row and `Contains` uses the same coordinates for mouse input.
  `tests/library_row_test.cpp` checks the layout and hit areas at different window sizes.
- **Sets up a disc** (#6): X (D) opens the launcher's own file browser (`src/file_browser.cpp`),
  which the pad drives as well as the keyboard and mouse: folders and .iso files from Downloads on,
  a folder with an unpacked disc ("Diesen Ordner einlesen"), the drives and the usual folders above
  a drive. With no game ready yet (the first start) the start screen says "Noch keine Disc
  eingelesen" with a button for it. Dropping an ISO on the window
  or on coreoflight.exe does the same. The launcher reads the image's file system itself (XDVDFS,
  src/xiso.cpp: a full Xbox 360 dump with the game partition 0xFD90000 into it, or a trimmed image),
  knows the game by its default.xex's SHA-256, or by its code pin (another pressing with the same
  code), and unpacks the disc into the rom\ folder that game reads, with a progress bar; default.xex
  comes last, so a folder left half done never counts as a disc. B doesn't quit meanwhile: it asks,
  and a second B within a few seconds stops the unpacking (an older disc's default.xex in the folder
  goes then, so the mix never counts as a disc). The disc's `$SystemUpdate` folder (the console's,
  about 100 MB) is left out, as the installers do, and a drive without room for the disc (plus
  256 MB) gets a message before anything is written. A disc that is set up already, a game that isn't
  installed and an unknown disc each get their own message. A disc that is another build of one of
  the six is named with its game and version (the Russian disc of Spyro's Adventure, 0.0.0.4, for
  example) and not set up: its code is not the one the port is made for. A folder with an
  unpacked disc (default.xex in it) works the same way: O picks one with the Windows dialog, or
  drop it on the window; its files are copied into the rom folder. The disc itself stays where it
  is. **"Discs suchen"** (Y in the browser, or its first entry above the drives) looks for the
  discs by itself on a thread of its own: every .iso of 100 MB or more and every folder with a
  default.xex in it (an unpacked disc) in Downloads, Desktop and Documents (four folder levels
  down) and on the fixed and removable drives (two levels; Windows', the programs' and hidden
  folders left out), each read like a disc being set up and listed by game when its default.xex is
  one of the six ("Trap Team · D:\ISOs\..."); A sets it up. A disc folder isn't looked into (its
  files are the disc's contents).
  Checked 2026-10-23 on the owner's PC: all eight discs among 9 ISO files in 644 folders, in about
  3 s.
- **The title music** (`src/music.cpp`): while a game's card is chosen its title music plays,
  faded in and looped, through Windows' MCI. It comes straight from the game's disc: the track its
  title screen streams, decoded by the game itself (skylanders-portal `title_music.h`). Each game
  leaves it on its first start; for a game that hasn't run yet, choosing its card (or setting up
  its disc) starts the game hidden with `--export_title_music=<file>`, which writes it in about a
  second and quits before a window opens (the owner found the earlier minute-long recording of the
  title screen too much, 2026-10-22). The file is `Documents\Skylanders\Pictures\<game>\title_music.wav`.
- **The pictures at once** (#12; the owner: "first impressions count"): a game installed with its
  disc but without its pictures yet (no `achievements.txt` in its picture folder) is started once,
  hidden and muted, with `--export_pictures=<folder>` (skylanders-portal): it writes its figure,
  hat and achievement pictures and quits, in about half a minute; one game at a time, after its
  title music, each tried once a launch. Its card says "Bilder werden vorbereitet ..." meanwhile,
  and a note at the bottom right says that the game reads its pictures in the background and ends
  by itself. So the figure library, the cards' heroes and the achievements are complete right after
  a disc is set up, before the game was ever played. Both exports run without a window: a game
  built with rexglue-sdk 1ac58ab gets `--window_hidden=true` (it never shows its window); for older
  builds the launcher hides the export's windows as soon as they show (SW_HIDE alone didn't hold:
  on a colleague's PC the picture export came up as a tiny window, which he closed as a pop-up).
- **Hints for the input in use** (`src/hints.cpp`): the button hints at the bottom of every screen
  show the controller's buttons after a pad button or stick and the keyboard's keys (key caps:
  Enter, Esc, Tab, D, F, ...) after a key, a mouse move or a click, cross-fading in a quarter
  second. A screen whose key differs from the usual one names it. **The controller's own buttons**
  (#29): after a press on a Sony pad (DirectInput, vendor 054C) the hints show PlayStation's
  symbols (cross, circle, square, triangle) and L1 / R1 / L2 / R2, Options, Share; on a Nintendo pad
  (057E) its letters in their places (B where the Xbox has A) and L / R / ZL / ZR, + and -. An
  XInput pad (Xbox, Steam Input, a Steam Deck) keeps the Xbox look. `--hint_pad=playstation` or
  `nintendo` shows one of them from the start (to see them without such a pad). The games' menus do
  the same (skylanders-portal menu_draw `Hint`). **A click on a hint** presses its
  button for a frame (a colleague's wish, 2026-10-23: "Speichern", "Zurück", "Seite" with the
  mouse): every `Hint()` leaves its area, and the click's press goes in as the controller's button
  (also without a controller connected), so each screen's own handling runs; "LB/RB" takes the
  half clicked. The dialogs' buttons take their own clicks.
- **Lists under the mouse** (settings, file browser, figure library) scroll only when the chosen
  row leaves the view (centred on it, a long page like "Grafik" jumped under a resting mouse, so
  some rows couldn't be clicked); the wheel moves the choice a row per notch, a touchpad's small
  steps add up.
- **Greyed settings:** a setting the game's schema marks `enabled_by` (another bool setting it needs
  on) is greyed and can't be changed while that one is off, with "Nur mit „...“ an." in its
  explanation: "Tastatur spielt als" needs "Tastatur und Maus" (for games built before the schema
  named it the launcher knows this pair itself).
- **The launcher's own settings** (LB / Q, `src/hub_settings.cpp`), in the same screen as a game's,
  saved in `Documents\Skylanders\coreoflight.toml`: the menus' language (Automatisch / Deutsch /
  English), whether the figure library opens on the owner's figures or on all, the "Hab ich" marks,
  the title music and its volume (a slider 0-100 %, 60 at first: dragged with the mouse, left /
  right faster the longer held, heard while it changes before it is saved), the animations, the font
  (*Schrift*, `src/game_font.cpp`): names, buttons, tabs and row names in the games' own lettering, read
  from their discs in the background. A game's card and pages have its own; the start screen and the
  pages of all games keep one whichever card is chosen, the last played game's (Automatic) or the one
  picked here; Plain turns it off everywhere. A text with a character a font lacks is drawn in the
  usual font as a whole. Also
  fullscreen (also at the start, from the first frame; `--fullscreen` on the command line, e.g.
  Steam's launch options on Bazzite or SteamOS, starts it in fullscreen whatever the setting says),
  the games folder, the data folder; the page "Controller" (#35) has the vibration strength
  of player 1's and 2's controller (0-100 % in 10 % steps, the games' `pad_rumble_p1` / `_p2`):
  each change buzzes that pad (XInput slot 1 / 2) for a quarter second, and saving writes the value
  into every game's settings file too (`["Input"]`, as the game's F4 > Controller would). In every settings screen the mouse wheel scrolls the list
  and leaves the chosen row where it is (the pad and the arrow keys move the choice); after a save
  a game's settings are read again, so they show what was saved. The launcher's version is at the
  bottom right of the start screen.
- **Graphics, all games** (*Grafik, alle Spiele*, a page of the launcher's own settings,
  `src/shared_graphics.cpp`; the owner, 2026-12-23): the graphics rows every game has under the same name
  and with the same values: resolution, sharpening and its strength, distance sharpness (texture filtering),
  fullscreen, window size, frame rate limit, VSync. A row shows the value all set-up games have (a
  setting missing in a game's file counts as what the game starts with), or "Different per game" ("Je
  nach Spiel"). Saving writes only the rows that were changed, into every set-up game's settings file;
  a row that says "Different per game" stays as it is until a value is chosen, and can be put back to it
  before saving. A game that doesn't offer a value keeps its own (Giants' frame rate limit ends at 165),
  and the message says how many games took it. A game whose update is running isn't written (the update
  puts its settings file back), and the message names it. Each game's value from before goes into the
  launcher's log. As with the vibration and the keyboard, a running game is not asked: it reads its file
  at its next start. Left out: what differs per game (the preset, the Native 3D picture, glow, motion
  blur, HD textures, the HUD on ultrawide, the monitor), the extra edge smoothing and what is for trouble
  with one graphics card.
- **Imaginators-Figuren importieren** (a row of Imaginators' own settings, Y > *Language and figures*, `OneGameRows`; `src/figure_import.cpp`, #34):
  Imaginators' own toys are signed by their maker, so nothing can make them; the launcher imports
  files of real ones instead (no download, no links). A folder is picked in the folder browser
  (subfolders count); each file needs 1024 bytes, the header's checksum and a toy the catalog knows
  as an Imaginators one (an earlier game's figure is skipped: the portal menu makes those), then the
  Imaginators exe checks them with the game's own signature check (`--check_figures`, hidden, about
  5 s; an older build that can't is asked to update). What passes goes into the figure folder's
  `Imaginators` under its own file name (the catalog's name when the file's has fewer than three
  letters), never over a file there; one whose bytes are there already counts as "schon da". A toast
  says what came in and why the rest didn't; the launcher log lists every file.
- **Imaginators-Sprache** (the same page, `src/language_import.cpp`; the owner's
  wish, 2026-10-25): the European 360 disc has only Spanish and Italian, the European PS3 disc ten
  languages in the same archives (same paths, same IGA format). The row says which one the game
  speaks; A asks English / Deutsch / Français (or the disc's own back, when another one is in), then
  the PS3 disc in the disc browser ("Wähle deine PS3-Disc von Imaginators"). A PS3 disc picked in
  the disc browser from the start screen or the first-run setup asks the language right away
  instead of being unpacked; the disc search (Y) lists it as "Imaginators (PS3-Disc, für die
  Sprache)", and the first-run setup leaves it out of its list of discs to set up. A C++ port of ImaginatorsRecomp's `tools/add_language.py`
  (`german_text.py` before), nothing to install: the text (every `*_es.lng` pointed at the PS3 twin, appended stored, IGZ platform word
  6 -> 5), the licence (the 360 disc's own), the 360's platform strings (rebuilt by key from
  `ps3/pcPlatformStrings`, the Xbox Live ones from a table per language), the voices (the PS3's MP3
  banks) and the movies' spoken Bink track (only where this disc's packets are the PS3's). It reads
  the .iso directly (its Joliet directory: the primary one cuts names after 31 characters) or the
  unpacked folder; a dump that is still encrypted is refused with a note (its directory reads, its
  files don't). About 45 s from the .iso, with a progress note at the bottom right; Imaginators
  can't be started meanwhile. Everything is undone from `rom\archives\german_text_backup\` (the
  Python tool's files, so either undoes the other's run; `language.txt` there names the language);
  another language undoes the first one before it goes in. Setting up a different 360 disc deletes
  that folder (its files replace the changed ones).
- **SuperChargers-Sprache** (SuperChargers' own settings, Y > *Language and figures*, the same `src/language_import.cpp`,
  `StartSuperChargers`; #77, the owner: as many languages as possible): each European 360 disc of
  SuperChargers speaks two of its six (es / it, en / de, fr / nl). The row says which ones ("Wie die
  Disc (Español, Italiano)", or "Français (als Español)"); A asks the language (the six but the
  install's own two, and the disc's own back once another is in), then an Xbox 360 disc of the game
  with it in the browser ("Wähle eine Xbox-360-Disc von SuperChargers mit der Sprache"; its .iso,
  read through `xiso.h`, or the unpacked folder; another build too, which can't run itself). Its
  text, the licence and the voices go in place of one of the install's two languages: Spanish if
  it has it, else its other one (`ImportedPlace`, the second line of `language.txt`), as
  SuperChargersRecomp's `tools/add_language.py --xbox360 --slot` does, byte for byte (checked
  2026-11-11); no movies. When it is done the game's `language` is set to the place's name, so F4 >
  Spiel > Sprache shows it at once. Undone the same way as Imaginators'. A SuperChargers disc the
  setup doesn't know (another build) says its languages can come in here instead of only being
  refused. `--sc_language="<code>|<source>|<rom>"` (or `"restore|<rom>"`) runs it without the window,
  the summary into the launcher's log (tests on copies).
- **Problem melden** (the first row of the launcher's settings' *Updates and help* page, `src/problem_report.cpp`): A writes
  one text file onto the desktop, `Skylanders-problem-report-<date>.txt` (the same name in German), and shows it in Explorer.
  Plain text, so it opens in any browser or editor and goes onto a GitHub issue as it is, with
  nothing to unpack (the owner: no archives from strangers). Its parts, each under a
  `===== <part> =====` line: `info` (Windows version, processor, memory, graphics cards with
  driver, every game's exe, version, disc state and its `default.xex` SHA-256, so a pressing the
  port doesn't know yet can be added by it), each game's settings file and its newest log plus its
  three newest of real sessions (the launcher's own short runs leave logs of a few hundred bytes;
  each log's last 512 KB), the setups' logs (`%TEMP%\CoreOfLight`) and the launcher's settings.
  The profile folder, the Windows user name and the computer's name are replaced
  (`%USERPROFILE%`, `%USERNAME%`, `%COMPUTERNAME%`). Checked: 204 KB, 31 parts, no user name.
- **Spielstände** (RT / S on a card, `src/saves_ui.cpp`, `src/saves.cpp`): the chosen game's saves of
  the active profile on the left (Spielstand 1, 2, ..., the options last, each with when it was
  saved), the copies of the chosen one on the right: the game's own previous version (the SDK keeps
  the version before each save, `<user data>\save-backup\previous`), the launcher's backups, the
  automatic ones and the ones made before a restore. X backs the save up, A on a copy puts it back
  after asking (the save as it is now is backed up first), Y opens the backups' folder,
  `Documents\Skylanders\Backups\<game key>\<profile id, main>\<save>\<date time>` (package\, header,
  manifest.txt: the SDK's layout). **Automatic copies** (hub setting "Spielstände sichern", on): when
  a game starts from here, when it ends and every 60 minutes while it runs, each save that changed
  since its last automatic copy (a save is about 100 KB; the newest 10 automatic copies of each
  stay). Checked on a copy of the documents: back up, restore the game's previous version, the
  automatic copies of all three saves at a game's start. A path over 260 characters fails with the
  reason shown (it happened with a deep test folder).
- **After a crash** (a game started from here ends with an error code): "<Spiel> wurde unerwartet
  beendet", the code, and A: Problem melden (the same report), B: Schließen. Checked by ending a
  running game from outside (code 0xFFFFFFFF).
- **Animations:** every screen slides in from the left and fades in (0.32 s), the start screen
  rises when it comes back; off with the setting.
- **The profile's name in the games:** started from here, a game gets `--user_name=<profile name>`
  (the SDK's XAM answers it as the gamertag, e.g. Swap Force's corner at the top left).
- **Each game's own settings** (#7): Y (Tab, a right click) on a card opens the game's settings
  with exactly the pages of its F4 menu (Grafik, Bildrate, Spiel, Portal, Steuerung), their texts,
  options and explanations. The launcher doesn't know them itself: it starts the game's exe with
  `--settings_schema=<file>` (skylanders-portal `settings_schema.h`), and the game writes its pages
  with the values it would start with and quits after about 2.5 s, before it opens a window or
  checks its disc. The chosen card's settings are read ahead. Left / right (A, a click) changes a
  setting, LB / RB (Q / E) switches the page, Y saves the changes into the game's settings file
  line by line as the game's menu does (comments and the rest stay), B goes back (with unsaved
  changes it asks: A saves, X throws them away, B goes on editing). A preset (Leistung / Qualität / Beste) sets its
  settings together. A game built before the flag existed isn't asked (the launcher looks for the
  flag's name in the exe first, so it never starts a whole game by mistake). Since these are set
  here before starting, a game started from the launcher gets `--started_by_launcher=true`: its F4
  menu then leaves out the Grafik page and every setting that only applies at start-up (#10, the
  owner's wish: changing them in the middle of a game does nothing). A game started on its own
  keeps its full menu; an older build just ignores the flag.
- **Starts on the game the active profile saved last** (else the newest installed one); after a
  game ends or a disc is set up the chosen card stays.
- **Starts the game** (#5) in that folder with A / Enter / a click on the chosen card, hides
  itself while it runs and comes back when the game ends, or once the game's window has been gone
  for 5 s while its process stays (under Wine a game can hang on its way out; on a colleague's
  SteamOS the launcher then waited for it and took no input). Checked with a stand-in game that
  closes its window and keeps running: back after 5 s, in front, with the focus.
- **Its own log**, `%LOCALAPPDATA%\CoreOfLight\coreoflight.log` (`src/hub_log.cpp`): the start
  (version, Windows or Wine), each game's start and end, the window's focus, the pads coming and
  going and the first press after a game; "Problem melden" takes it along.
- **Under Wine / Proton** (a colleague's Bazzite, 2026-10-24): the font is Noto Sans from the
  launcher's `fonts` folder where Windows' Segoe UI isn't there (Dear ImGui's pixel font made the
  cards' lines run into each other; `--own_font` shows it on Windows too). A games folder below
  `Z:\home\` is taken as its real place `Z:\var\home\...` when both are the same folder
  (Fedora Atomic links /home to /var/home), and the disc is unpacked with folders made one by one
  (an existing one taken as it is): through the link no disc could be set up, the C: drive
  worked. Each step of a disc import and its error with the Windows error go into the log.
- **`--offline`**: no releases, no check, nothing downloaded or installed (scripted tests; one
  without it once installed two real games into a scratch folder). Games installed from the
  launcher get no desktop shortcut each (`/MERGETASKS=!desktopicon`).
- Counts the figure files in the shared folder `Documents\Skylanders\Figures` (for the library;
  the start screen no longer prints the count).
- **DirectInput pads** (the Logitech Dual Action and the like, which XInput doesn't see) drive the
  launcher as well: read through Windows' joystick API with SDL's layout for the Dual Action
  (1-4 = X A B Y, 5 / 6 shoulders, 7 / 8 triggers, 9 Back, 10 Start, the hat as the d-pad);
  XInput pads, which show up there too, are left out by their HID path ("IG_"), `src/pad_state.h`.
  Under Wine / Proton that path test doesn't hold (Steam Input's virtual Xbox pad came through
  both ways and B also pressed A, #18): there no winmm pad is read while an XInput one is
  connected, nor Microsoft pads; Valve's pads never; each winmm pad that is read is logged.
- **The connected controllers** are shown left of the profile at the top right, as on the Xbox:
  each pad's number (its XInput slot, 1-4) and, for a pad on batteries, three bars
  (`XInputGetBatteryInformation`, asked every ten seconds; red at one bar). A click on a pad opens the
  launcher's settings on their "Controller" page (#35). Up from the cards goes to this bar (the
  owner, 2026-10-25: only the mouse reached it), left to the controllers, right to the profile, A
  opens, B or down goes back to the cards. The pads are looked for on a thread of their own
  (`pad_state.h` `StartPadWatch`): asking XInput's empty slots, winmm and the battery on the UI
  thread made the sparks round the chosen card hitch every second or two.
- **The figure library** (#8, Start / F): every figure in that folder with its level, XP to the
  next level, gold, play time, upgrades, nickname and the day it was last played, by game (LB /
  RB), read with skylanders-portal's figure code (its `skylanders_portal_figures` target, built
  without the games' SDK, AES and MD5 from Windows). It looks like the games' portal menu (2026-12-22):
  **a column per element** with its symbol on top and round pictures below, left / right changes the
  column, and the chosen figure stands in a stone portal at the right with its details below. Under
  the game tabs a second row (LT / RT, PageUp / PageDown or a click) has the kinds the tab has:
  "Skylander", "Kristalle" (Imaginators' creation crystals), "Fahrzeuge" (SuperChargers' and
  Imaginators' vehicles), "Fallen" (Trap Team's traps, by the element they are made for) and
  "Magische Objekte" (the magic items and adventure packs, in rows with their names); it is
  left out with only one. Imaginators' mystery chests of one kind share a card with their number. A Skylander
  has **one card for all its versions** ("x3" on it, 2026-12-22, tne5 on Discord, as in the games' portal menu): it
  shows the owner's version played most, A opens the versions, B goes back to the card. A kind goes by the toy's number: the never released ones are under one
  category of their own. The details put their rows closer and leave the hat's picture out when they
  wouldn't fit (with a hat they ran over the hints); traps and magic items have no level or gold
  there. X
  switches to every Skylander of a game, the
  owner's marked ("11 von 54 dabei"), each with the progress of the owner's figure. Y on a
  Skylander without a file marks it **"Hab ich"** (I own it: on the shelf, not as a file); it then
  counts as owned and shows in "Meine Skylander" as "hab ich (ohne Datei)", and Y takes the mark
  back. The marks are the profile's, `Skylanders\owned.txt` next to its figure folder (one
  `<id>\t<variant>` a line); the games never read it. L3 (G) marks whole groups in one go (#297): the
  series, LightCores, Giants and so on of the open tab (`src/mark_groups.h`), each with how many are owned; X marks
  what is missing in the chosen groups, Y takes their marks back. Chase variants are not chosen from the start, and
  those that share their base's data take no mark. R3 (F) makes the chosen figure's character a
  **favourite** (#93) or takes it back: the games' portal menu file, player 1's
  (`Figures\portal_menu_favourites_p1.txt`, one character name a line, skylanders-portal
  `FavouriteName`: all versions of a character together, a swapper's halves under the swapper), so a
  mark made in a game shows here and the other way round; the file is read again before each change,
  as the portal menu does. A gold star marks them on the cards, as on the portal menu's; once there
  is one, a **"Favoriten"** tab after "Alle Spiele" shows them from every game (X: every version).
  Magic items have none. A small **Soul Gem** on a card marks a character whose Soul Gem one of the
  profile's saves has (`soul_gems.h`, what each game leaves when it reads its saves); the details say in
  which game, or that it isn't found yet. An Imaginators creation crystal shows its
  Imaginator's name and battle class (kept on the figure, skylanders-portal
  `FigureStats::creation_class`); a Trap Team trap the villain caught in it ("Gefangen: Chompy
  Mage", skylanders-portal `ReadTrapVillain`); a figure with hero points has them ("64 / 100"),
  and every played figure the consoles it has been on ("War auf: Xbox 360"). In the upgrade tree
  the d-pad moves to the next upgrade in its direction as the tree is drawn: along a path, to the
  path beside it, between the rows. The pictures
  are the games' own: each game, while it runs, leaves the figure pictures it reads from its disc
  in `Documents\Skylanders\Pictures\<game>` as `<id>-<variant>.png` (skylanders-portal
  `StartFigurePictureCache`), and the library takes each figure's picture from its own game (a Series 1 Spyro from Spyro's Adventure, a Series 2 one from Giants; the owner's wish, 2026-10-22), else the newest game's; a
  figure no played game has a picture of gets its element's colour and first letter. A figure that
  was never played (its data has no play time, XP, gold or date yet, real or emulated alike) is
  slightly greyed, "noch nie gespielt" (#15); the count says how many are played.
  Back (R) opens the **Rangliste** (#13): the profile's Skylanders ranked by play time, gold,
  level (XP), upgrades, hero points, last played, and the best of each element, LB / RB to
  switch, medals for the first three, a line with the profile's total time and gold and the
  element played most. All from the figure files (the games keep each figure's play time on it). The figure's
  hat shows by its game name, with its picture and bonuses: the games leave `hats.txt` and
  `hat-<n>.png` there too. A (Enter) on one of the owner's figures opens its **upgrade tree** as
  the games' details view has it: the attacks, basic upgrades, soul gem and Wow Pow, the two paths
  side by side, the bought ones bright, the chosen one's picture, price and text in the panel; the
  games leave the trees of the owner's figures (`upgrades-<id>-<variant>.txt` and their pictures).
  Copies the
  games keep in a `real` folder before they write to a real figure are left out.
  **Start (Del)** on one of the owner's figures asks **Behalten / Zurücksetzen / Löschen** (#75,
  "Behalten" chosen first, left / right and A, or a click): Zurücksetzen backs the file up into
  `Backups\Figures` (skylanders-portal `BackUpFigureFile`; the games' portal menu lists it under
  Sicherungen) and writes the figure as it comes out of the box over it (`StartedOver`: a blank
  figure of the same toy, variant and serial, what the portal menu makes for a new one, so the games
  set it up as a new toy; an Imaginators toy, signed by its maker, keeps the signed blocks and the
  sector trailers with the rest emptied, as a new profile's copies do). It is offered only for a
  played figure. Löschen puts the file into the recycle bin (`MoveToRecycleBin`, shared
  with the profiles' delete). Both are refused while a game runs: it could still write the figure.
  `figures = <folder>` in coreoflight.ini uses another figure folder (as the games'
  `portal_figures_dir`); the pictures are then in the `Pictures` folder next to it.
- **Profiles** (#4, Back / P / a click on the profile at the top right), like an Xbox account:
  a name, a Skylander's picture (Y: the profile's own figures and each game's hero, those a game
  has left a picture of), their own saves, achievements and figures. The main profile is the data
  as the games keep it without the launcher (the data folder: `Skylanders\<game>`,
  `Skylanders\Figures`), so nothing changes for it. Every other profile is a folder
  `Skylanders\Profiles\<id>` (its `profile.ini` has the name and picture) that stands in for the
  data folder: the launcher starts a game with `--user_data_root=<folder>\<game>`, the game then
  keeps the profile's figures in `<folder>\Figures` and its pictures in `<folder>\Pictures` by
  itself (for a game folder the games put both next to it), and
  `--cache_root=Skylanders\<game>\cache` keeps the main profile's shader cache, so a new profile
  doesn't build it again. A new profile can start with the current
  profile's figures made new (the same Skylanders back at the start, new serial numbers), with
  copies of them as they are, or with none (Y); B there gives the new profile up again. In the
  figure library, Y (C) copies the chosen figure's
  file, as it is, into another profile's figure folder (the same sub-folder, "Name (2).dump" if the
  name is taken). X renames it with an on-screen keyboard (the pad moves over the keys, A types,
  X deletes, Y a space, LB capitals, Start done; a keyboard types straight in), Back deletes it into the
  recycle bin after asking, with "Behalten" chosen first (left / right to "Löschen", then A). `Profiles\profiles.ini` remembers the active profile and the main profile's name
  and picture. A profile without a picture shows a game's hero from the pictures the games left (the main
  profile the first game's, the next profile the next one's), and the portal's emblem on a colour while there is
  none; that is only drawn, never saved (`DefaultProfilePicture`, 2026-12-23).
- **Achievements** (RB / E, for the chosen game; LB / RB switch the game): the game's own list
  with its pictures, the active profile's unlocked ones bright with their date, how many and the
  gamerscore; each card shows "Erfolge 2 / 46". Up / down move a row, left / right between the
  two columns. The list comes from the game: while it runs it
  leaves `achievements.txt` and the title's pictures (`ach-<n>.png`, the PNGs of its XDBF) in its
  picture folder (skylanders-portal `StartAchievementCache`); what is unlocked is the profile's
  `<game>\achievements\<title id>.toml`, which the SDK keeps.
- **Achievement info** (#14): A (or a click) on an achievement shows it large: its picture, the
  name, the whole description and the locked one when the game has another, the gamerscore,
  "Freigeschaltet am 20.10.2026 um 09:08" or "Noch nicht freigeschaltet", and how many of the
  game's are unlocked; A or B closes it.
- **Platinum trophy** (the owner's wish, 2026-10-23): once every achievement of a game is
  unlocked, its screen shows a platinum cup with the date of the last one in place of the bar, the
  card a small cup behind "Erfolge 38 / 38" and the profile card one per such game. When a game
  ends with its last achievement, a "PLATIN-TROPHÄE!" banner shows at the top for 12 s.
- Each card also says when the active profile last saved the game (the newest file in its save
  folder, `<game>\B13EBABEBABEBABE`).
- **Play time** per game and profile, on the card ("Gespielt 3 Std. 12 Min."): the time from
  start to end of each game the launcher started, for the profile it was started with, kept in
  `playtime.txt` next to the profile's figure folder (`<game key>\t<seconds>`). A game
  started on its own isn't counted.
- **One data folder for every game** (the owner's call, 2026-10-24; `src/data_move.cpp`,
  skylanders-portal `data_folder.h`): `Documents\Skylanders` with `Figures`, `Pictures`,
  `Textures`, `Profiles`, the launcher's settings and one folder per game (`Spyro's Adventure`,
  `Giants`, `Swap Force`, `Trap Team`, `SuperChargers`, `Imaginators`: saves, achievements, shader
  cache). Before, each game had `Documents\<game>recomp`. At its start the launcher copies what is
  still in the old places (each game's folder, and in each profile its game folders and
  `Skylanders\Figures` / `Pictures`); a game copies its own folder too, the first time it runs.
  Each copy goes into `<target>.partial` first and is renamed once every file is there with its
  size, and the old folder gets a `MOVED_TO.txt`. Then "Spieldaten umgezogen" asks whether the old
  folders may go (only those whose every file is in the new place, checked again before each is
  deleted); B keeps them and isn't asked again. "Spieldaten-Ordner" in the settings (and a row on
  the first-run setup's welcome page) moves the whole folder elsewhere: `<picked>\Skylanders`,
  copied in the background with the files counted, then written down for the games in
  `%APPDATA%\Skylanders\data-folder.txt` (UTF-8 with a byte order mark, the uninstaller reads it);
  an old folder that held only the launcher's settings (a fresh setup) goes at once, otherwise the
  same question. The uninstaller deletes the game folders in the data folder and the old ones.
- **Graphics cache** (a game's settings, "Grafik" page, last row): deletes the game's
  `cache\shaders` (in the data folder and an old one in Documents); the game builds it again on its
  next start. For a picture with errors after an update or a graphics change.
- **While a game runs** the launcher is minimized and hidden, draws nothing and takes no input, so
  one controller drives only the game (a colleague's Bazzite, 2026-10-24: the launcher took the
  pad's presses while he played). It comes back when the game ends, or when the game's SDL window
  (class `SDL_app`, shown or not) has been gone for 5 s while its process stays (a game hanging on
  its way out under Wine). Only a window that was there counts as gone: on that Bazzite only a
  visible window counted and the launcher came back while the game still ran. A crash or an
  exception nobody caught now leaves a line in the launcher's log.
- `--documents=<folder>` runs the launcher on a copy: that folder in place of Documents for the
  figures, pictures and profiles (`<folder>\Skylanders` is the data folder; a moved one stays this
  launch's own, the real `data-folder.txt` is left alone), and the games it starts get their user
  data there too.
- Controller (d-pad or stick, A, B), keyboard (arrows, Enter, Escape) and mouse; German or English
  by Windows' display language.
- **The games' own dashboard art** from the owner's discs (`src/nxe_art.cpp`): each disc's
  `rom\nxeart` is an STFS package with the Xbox 360 dashboard's pictures of the game. Its
  `nxeslot.jpg` (the logo tile, 420x320) is at the top of the game's card in place of the colour
  band and the name, and its `nxebg.jpg` (1920x1080) fills the window, darkened, while the game is
  chosen. They are read once and kept next to the games' pictures
  (`Documents\Skylanders\Pictures\<game>`). In `src/launcher_ui.cpp`, `DrawScreens` reads input before
  `DrawStartBackdrop` looks up the selected game by its index, `selected_`. The larger of the width
  and height scale factors fills the window while keeping the picture's proportions. The edges
  are cropped equally. Missing artwork falls back to the bundled sky. The optional
  `--start_backdrop=game` switch tries other available game pictures first.
- Its icon (#11), in Explorer, on shortcuts, the window and the taskbar, is our own drawing of the
  Core of Light (`src/coreoflight.ico`, drawn by `tools/make_icon.ps1`; no art from the discs). The
  games get their own logos from their discs (skylanders-portal `skylanders_game_icon`).

- **Import my data and figures that differ** (#279, `src/data_transfer.cpp`, `DrawImportFiguresQuestion` in
  `src/launcher_ui.cpp`): a figure file that is here already with other content isn't skipped silently any
  more. The launcher names the first ones and asks: *Replace* takes the ZIP's (yours go into
  `Backups\Figures` first; one that can't be backed up stays), *Keep mine* leaves them. Everything else
  comes in either way. Not while a game runs, it would write its Skylander back over the new file.

## What it doesn't do yet

- Settings that take a free value (no list of options) are shown but not changed here; the
  game's own menu (F11) has them.
- The profile's picture in the games (only the name is passed).

## Screenshots to show

`coreoflight.exe --no_game_art` leaves out every picture of the games (the disc tiles and
backgrounds, figure, hat and achievement pictures): the screens draw their own placeholders, an
element's colour with the initial and the plain backdrop, and the button hints stay the
controller's while a script presses keys. Only for screenshots that may be shown (the artwork is
Activision's); not a setting. With `--documents=<copy>` for made-up data. The README's
screenshots were taken that way: a scratch Documents with made-up profiles, the games' texts
exported in English (`--export_pictures=<scratch Pictures\<game>> --language=english`, run from
the game's repository folder), the screens driven by `maintainer\test\hub_keys.ps1`.

## Build

From a Visual Studio 2022 x64 developer prompt:

    git submodule update --init
    cmake --preset release
    cmake --build --preset release

The exe is `out\build\release\coreoflight.exe`. It is a plain Win32 / Direct3D 11 program with
Dear ImGui (thirdparty/imgui, 1.92.5, the version the games' SDK uses), so it builds in seconds
and needs neither the SDK nor the games' sources.

On Linux it is SDL3 + OpenGL 3.3 instead. Needs clang, SDL3 3.4.20 (Ubuntu 24.04 and Debian 12
don't package it; SteamOS doesn't package the 3.4 line), libusb, curl, OpenSSL, libarchive and
OpenGL headers. The presets are per architecture: `linux-amd64-release` on x86-64,
`linux-arm64-release` on ARM64 (CMake reads `CMAKE_SYSTEM_PROCESSOR` and the packaging scripts
`uname -m`, so both sides always agree):

    cmake --preset linux-amd64-release -DCMAKE_PREFIX_PATH=/path/to/sdl3   # or linux-arm64-release
    cmake --build --preset linux-amd64-release
    bash tools/package_linux.sh      # installer/Output/CoreOfLight-linux-<arch>.tar.gz
    bash tools/package_appimage.sh   # installer/Output/CoreOfLight-<version>-<x86_64|aarch64>.AppImage

The tarball holds `coreoflight`, its fonts and the `libSDL3.so.0` it links (found through the
binary's `$ORIGIN` rpath, so the target machine needs no SDL3). The AppImage has the same files in
one file; it doesn't update itself, its update question opens the release page. appimagetool 1.9.1 and
the Type 2 runtime 20251108 are cached in `$SKYLANDERS_WORK/tools` (default
`~/SkylandersDev/tools`) and checked against their pinned SHA-256 hashes (x86_64 and aarch64);
`APPIMAGETOOL` and `APPIMAGE_RUNTIME` point at copies of your own. Packaging needs `file`
and uses `curl` to fetch the two pinned assets. If FUSE is unavailable, start the AppImage with
`--appimage-extract-and-run`. Both packages use the system's OpenGL libraries. On a minimal
Ubuntu 24.04 install, add `libopengl0` if `libOpenGL.so.0` is missing.

The launcher's own update and every game's setup are looked for under the machine's architecture
(`-linux-amd64` or `-linux-arm64`), so an arm64 launcher never downloads an amd64 game or swaps
itself for an amd64 binary.

The installer (`installer/CoreOfLight.iss`, Inno Setup 6): `tools\package_installer.ps1 -Games`
after the release build. It stages the exe, the Visual C++ runtime DLLs from the local Visual
Studio and, with `-Games`, the newest setup of each game from the repositories next to this one
(`<Tools>\<Repo>\<Repo>\installer\Output`), then builds
`installer\Output\CoreOfLightSetup-<version>.exe` with the version from `CMakeLists.txt`
(`COREOFLIGHT_VERSION`, also in the problem report). It installs into
`%LOCALAPPDATA%\Programs\Core of Light` without admin rights, the setups into its `games`
folder (where the launcher looks first), and asks in English or German. Uninstalling leaves
`Documents\Skylanders` and the games alone. Checked 2026-10-23: silent install into a scratch
folder, the installed launcher starts into its first-run setup, silent uninstall removes it and
its Apps entry.

The same script packs the portable launcher (#46, `src/portable.h`),
`installer\Output\CoreOfLightPortable-<version>.zip`: the staged files without the games' setups,
plus `portable.txt` next to the exe, for launcher managers (Quiver Launcher) that can't run a setup.
That file makes the launcher update itself from the release's ZIP instead of its setup: it writes
the new files next to the old ones (`<name>.new`), renames the old ones to `<name>.old` (a running
exe and its DLLs can be renamed, not overwritten), puts the new ones in place, starts the new
launcher with the same arguments and quits; the next start deletes the `.old` files. A step that
fails puts everything back. `coreoflight.exe --portable_update=<zip>` does the same with a local
ZIP, for testing without a release (only where the launcher is the portable one, or on Linux outside
an AppImage and a developer's build: `portable.txt`, no `APPIMAGE`, no `CMakeCache.txt` next to it).
Checked 2026-10-27 on a scratch copy (`--offline`, a scratch
`--documents`): a newer ZIP with one more file swapped in, the new launcher started with the same
arguments, no `.old` left; a cut-off ZIP refused with nothing touched.

On Linux the release is the tarball. It is unpacked into a private folder of its own (a fresh
`mkdtemp` name, never a shared one), and every member has to stay below it: a `..` or absolute name,
a link that points out of it, a hard link or another special file refuses the whole update. Folders
and files are created private (`0700` / `0600`) and an existing link on the way is never followed;
an archive is taken up to `kArchiveMaxEntries` members, `kArchiveMaxMemberBytes` each and
`kArchiveMaxBytes` in all. The ZIP reader takes the same limits. Downloads and their redirects stay
on HTTPS (`CURLOPT_PROTOCOLS_STR` / `CURLOPT_REDIR_PROTOCOLS_STR`, libcurl 7.85 or newer).

## Checked (2026-10-22)

- Imaginators language (2026-10-26), on a copy of the owner's disc folder: undoing the Python
  tool's German import and doing it again here left all 6018 files byte for byte as
  `add_language.py --movies --voices` does (1304 texts, 17917 voices, 78 movies, 46 s); English
  the same but for the Xbox Live texts, which are English now instead of Spanish. French: the
  same counts. Through the launcher (a stand-in exe, `--offline`): the row showed "Französisch",
  English then the PS3 .iso in the browser put English in, "Español / Italiano" took it out, the
  PS3 .iso from the start screen's D asked the language and put German in, and the card said "Die
  Sprache von Imaginators wird gerade eingespielt" meanwhile; the 360 .iso picked for it said
  "Das ist keine PS3-Disc von Imaginators". The game on the English copy: "Press START",
  "STORY / Select / Options / Back", "PLEASE PLACE YOUR SKYLANDER".

- Achievements: Trap Team, run once on a copy, left 46 achievements with 46 pictures and their
  German names; with two of them unlocked in the copy's `trapteamrecomp\achievements\41560911.toml`
  the card said "Erfolge 2 / 46" and the screen "2 von 46 Erfolgen · 20 / 1000 G", the two bright
  with their dates.
- Platinum (2026-10-23), on a copy with 37 of Spyro's Adventure's 38 achievements unlocked: a dim
  cup before the bar; a game started from the launcher, the 38th written into the copy's unlock
  file while it ran, the game closed: the banner "PLATINUM TROPHY! Spyro's Adventure: every
  achievement unlocked" came up, the card showed "38 / 38" with the cup and the screen "PLATINUM
  TROPHY · 2026-10-20". (Messages set when a game ends, such as "the game ended unexpectedly",
  used to vanish at once: ImGui's clock jumps over the time the game ran. They count from the
  first frame after it now.)
- First-run setup (2026-10-23), the bundled launcher on empty documents with the install folder
  on G:: welcome, "Automatisch suchen" found 9 ISOs and all six games, "Braucht 44,9 GB · frei
  auf G: 653,2 GB"; with only Spyro's Adventure ticked (7,8 GB) it installed the game, set up its
  disc with the progress bar, said "1 Spiel(e) bereit", and the card was "Bereit";
  `setup_done = true` was written. Choosing by hand: with Spyro's Adventure's ISO dropped on the
  window (`isotest\Skylanders\Spyro\`), the look next to it filled in Giants and Swap Force from
  `Skylanders\Giants\` and `Skylanders\Swap Force\` as "automatisch erkannt" (23,6 GB).
- A colleague's first start (2026-10-23): the launcher alone in a folder with the six beta.2
  setups in `games\`, on empty documents. Spyro's Adventure installed from its card in 12 s, its
  ISO given as a dropped file was set up in 76 s, the game started from its card into its German
  title screen and the card said "Gespielt < 1 Min." afterwards. With an install folder of about
  150 characters the disc's longest paths passed MAX_PATH and unpacking stopped half way with
  "cannot write"; it now says "path too long" before writing anything.

- Play time, on a copy with `coreoflight.ini` pointing Giants at a stand-in exe that runs 61 s:
  after it ended, `playtime.txt` had the line "giants, a tab, 61" and the card "Gespielt 1 Min.".

- "Hab ich", on a copy without figure files: Y on Camo in "Alle Skylander" marked it ("1 von 597
  dabei", the tile "hab ich (ohne Datei)", the hint then "Hab ich nicht"), "Meine Skylander" showed
  it, and Y there took the mark back (`owned.txt` empty again).

- Profiles, on a copy (`--documents`): a new profile with its figures made new (29 figure files,
  only their headers left), renamed by keyboard, given a picture; the launcher shows it at the top
  right and counts its figures. Started from the launcher (a stand-in exe that writes its command
  line), the game got `--user_data_root=<copy>\Skylanders\Profiles\p2\giantsrecomp` and
  `--cache_root=<copy>\giantsrecomp\cache`; Giants itself, started that way, put its pictures in
  the profile's `Skylanders\Pictures\Giants` and its shader cache in the main one.

- Disc set-up: the Trap Team ISO on the developer layout said "die Disc ist schon eingerichtet" and
  chose Trap Team. In a test folder (coreoflight.ini pointing Spyro's Adventure at a stand-in exe)
  the Spyro's Adventure ISO unpacked in 38 s: the same 1,142 files with the same sizes as the
  owner's rom folder, default.xex and two large archives with the same SHA-256; the card turned
  "Bereit".
- Settings: Trap Team's five pages, a change, the page switch and the question about unsaved
  changes; every game writes its pages in 1.1 to 2.5 s.

- In the developer layout all six games were found, their discs "Bereit" (the hashes match), the
  cards show each game's settings; arrows move the choice.
- With `coreoflight.ini` pointing one game at a stand-in exe (a copy of a system program, so no
  game ran against real saves): A started it in its folder, the launcher hid while it ran and came
  back when it was closed; the other games showed "Nicht installiert".
