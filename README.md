<div align="center">

<img src=".github/images/banner.png" alt="Skylanders: Core of Light" width="100%">

<p>
For Spyro's Adventure, Giants, Swap Force, Trap Team, SuperChargers and Imaginators, and the five 3DS games.<br>
Native Windows ports, no emulator, made for a controller.
</p>

<p>
<a href="https://github.com/tsapZ/SkylandersCoreOfLight/releases"><img src=".github/images/download.png" alt="Download for Windows" width="300" height="56"></a>
</p>

<p>
<a href="https://github.com/tsapZ/SkylandersCoreOfLight/releases"><img src="https://img.shields.io/github/downloads/tsapZ/SkylandersCoreOfLight/total?label=downloads&labelColor=22315e&color=f2c14e" alt="Downloads"></a>
<a href="https://github.com/tsapZ/SkylandersCoreOfLight/releases"><img src="https://img.shields.io/github/v/release/tsapZ/SkylandersCoreOfLight?include_prereleases&label=version&labelColor=22315e&color=f2c14e" alt="Latest version"></a>
<a href="https://github.com/tsapZ/SkylandersCoreOfLight/issues"><img src="https://img.shields.io/github/issues-raw/tsapZ/SkylandersCoreOfLight?label=open%20issues&labelColor=22315e&color=f2c14e" alt="Open issues"></a>
<a href="https://github.com/tsapZ/SkylandersCoreOfLight/issues?q=is%3Aissue%20state%3Aclosed"><img src="https://img.shields.io/github/issues-closed-raw/tsapZ/SkylandersCoreOfLight?label=closed%20issues&labelColor=22315e&color=f2c14e" alt="Closed issues"></a>
<a href="https://github.com/tsapZ/SkylandersCoreOfLight/commits/main"><img src="https://img.shields.io/github/commit-activity/m/tsapZ/SkylandersCoreOfLight?label=commits&labelColor=22315e&color=f2c14e" alt="Commits per month"></a>
<a href="https://discord.gg/H86sdTmWG7"><img src="https://img.shields.io/discord/1582087739640254546?label=discord&labelColor=22315e&color=f2c14e" alt="Discord"></a>
</p>

<p>
<sub><a href="#the-six-games">The games</a> · <a href="#how-fast-it-runs">Speed</a> · <a href="#screenshots">Screenshots</a> · <a href="#getting-started">Getting started</a> · <a href="#controls">Controls</a> · <a href="#help">Help</a> · <a href="https://github.com/tsapZ/SkylandersCoreOfLight/issues/new/choose">Report a problem</a> · <a href="https://discord.gg/H86sdTmWG7">Discord</a></sub>
</p>

</div>

<br>

> [!IMPORTANT]
> **Made for myself, with AI.** This is a personal project: I wanted to play my own Skylanders on PC, and I share it
> in case someone else wants that too. **Almost all of the code was written by Claude, an AI**; I decided what to
> build, tested it and played. More in [How it was made](#how-it-was-made).

**One launcher for the six recompiled Xbox 360 Skylanders games, plus the five 3DS ones. It sets them up from
your own discs, keeps them up to date and holds your figures, saves and achievements in one place.**

It's made for a controller, like a console's dashboard: pick a game, press **A**, and when the game
asks for a Skylander, the portal menu opens by itself.

**What it does:**

- **Your real portal and figures work**, as on the console: plug in a Portal of Power and the games read your figures and save their progress on them. No figures? The portal menu holds every one, and both work together too.
- **Sharper and smoother than the console:** up to 3x the console's 720p, 60 FPS and more, a settings menu in every game. On a Ryzen 5 5600 with a Radeon RX 6800 XT (32 GB RAM, Windows 11) all six hold 60 FPS at 2x (1440p); [more numbers](#how-fast-it-runs).
- **Native Windows ports, not an emulator:** the games' code is recompiled for the PC. No game data comes with it; the launcher takes it from your own Xbox 360 discs.
- **Online co-op (beta):** the game runs on one PC, friends join over the internet with their own controller (or keyboard) and their
  own Skylanders. Hosting needs Windows, joining also works on Linux (new). [How it works](docs/play-together.md)
- **Everything in one place:** your figures, saves and achievements, with older versions to go back to.

> Unofficial fan project. Not affiliated with or endorsed by Activision, Toys for Bob or Vicarious
> Visions. It ships no game data and no artwork: the pictures, texts and music it shows come from
> your own discs.

<br>

## The six games

<p align="center">
<a href="https://github.com/tsapZ/SSARecomp"><img src=".github/images/cards/ssa.svg" width="32%" alt="Spyro's Adventure (2011): 28 of 28 story levels run, played by hand: finished (story and Heroic Challenges). Online co-op: 2 to 4 players"></a>
<a href="https://github.com/tsapZ/GiantsRecomp"><img src=".github/images/cards/giants.svg" width="32%" alt="Giants (2012): 24 of 24 story levels run, played by hand: final level (up to the final level, with the arenas). Online co-op: 2 players"></a>
<a href="https://github.com/tsapZ/SwapForceRecomp"><img src=".github/images/cards/sf.svg" width="32%" alt="Swap Force (2013): 18 of 18 story levels run, played by hand: final level (up to the final level, with swappers). Online co-op: 2 players"></a>
<a href="https://github.com/tsapZ/TrapTeamRecomp"><img src=".github/images/cards/tt.svg" width="32%" alt="Trap Team (2014): 23 of 23 story levels run, played by hand: most of it (17 of 18 chapters, traps and villains). Online co-op: 2 players"></a>
<a href="https://github.com/tsapZ/SuperChargersRecomp"><img src=".github/images/cards/sc.svg" width="32%" alt="SuperChargers (2015): 14 of 14 story levels run, played by hand: first levels (the first levels and the Academy). Online co-op: 2 players"></a>
<a href="https://github.com/tsapZ/ImaginatorsRecomp"><img src=".github/images/cards/im.svg" width="32%" alt="Imaginators (2016): 13 of 13 story levels run, played by hand: finished (the whole story). Online co-op: 2 players"></a>
</p>

Click a card for the game's own page. *Played by hand* is how far I or players who told me about it got.

<details>
<summary>The same as a table, and how the levels are tested</summary>
<br>

| Game | Page | Story run (2026-12-15) | Played so far (me and players' reports) |
|---|---|---|---|
| **Spyro's Adventure** (2011) | [SSARecomp](https://github.com/tsapZ/SSARecomp) | 28 of 28 levels ok | finished by players, story and Heroic Challenges; two players up to the Lair of Kaos |
| **Giants** (2012) | [GiantsRecomp](https://github.com/tsapZ/GiantsRecomp) | 24 of 24 | by players up to the final level, with the arenas; real 5.1 sound |
| **Swap Force** (2013) | [SwapForceRecomp](https://github.com/tsapZ/SwapForceRecomp) | 18 of 18 | by a player up to the final level; swappers, real USB portals |
| **Trap Team** (2014) | [TrapTeamRecomp](https://github.com/tsapZ/TrapTeamRecomp) | 23 of 23 | by players up to Chapter 17 of 18, with traps and villains; Chapter 1 on a real Traptanium portal |
| **SuperChargers** (2015) | [SuperChargersRecomp](https://github.com/tsapZ/SuperChargersRecomp) | 14 of 14 | the first levels and the Academy; four European discs and the USA one |
| **Imaginators** (2016) | [ImaginatorsRecomp](https://github.com/tsapZ/ImaginatorsRecomp) | 13 of 13 | finished by a player; English, German or French from your PS3 disc |

The story run is a script: after every bigger change it loads each story level from a copy of a real
save and plays it for a while. It can't tell whether every quest and boss works to the end, so if
you get further than the last column and something breaks, please tell me. If you've played far, [your save helps](https://github.com/tsapZ/SkylandersCoreOfLight/discussions/179): the test runs start from real saves. Each game runs on its
own as well; the launcher just makes it easier. The [roadmap](docs/roadmap.md) says what's next; the
[test status](TESTING.md) has the older full rounds (every level, every figure, the end credits).

</details>

All six share one portal and one settings menu. What every setting does, and which ones fit your PC:
[Spyro's Adventure](https://github.com/tsapZ/SSARecomp/blob/main/docs/settings.md),
[Giants](https://github.com/tsapZ/GiantsRecomp/blob/main/docs/settings.md),
[Swap Force](https://github.com/tsapZ/SwapForceRecomp/blob/main/docs/settings.md),
[Trap Team](https://github.com/tsapZ/TrapTeamRecomp/blob/main/docs/settings.md),
[SuperChargers](https://github.com/tsapZ/SuperChargersRecomp/blob/main/docs/settings.md),
[Imaginators](https://github.com/tsapZ/ImaginatorsRecomp/blob/main/docs/settings.md).

- **60 FPS and more**, and **2x or 3x the console's resolution** with sharpening
- **ultrawide**
- **no portal needed:** a menu with every figure opens when the game asks; or a **real USB portal**
- **figure backups:** a figure file is backed up before a game first saves over it, and the portal
  menu puts an older version back
- **quick swap** back to the Skylander you played before, with one button
- **game modes:** a Soul Gem run, Nuzlocke, or a Challenge with your own rules, for all six games
- **Extras:** no health loss and full gold, off by default, and *Show cheats* hides them all
- **Discord status:** the game and the Skylander you play, on by default, F4 > Game turns it off

<br>

## How fast it runs

All six hold 60 FPS at 2x (1440p) on my PC. With the frame limit off, this is how fast their hubs run:

<p align="center"><img src=".github/images/cards/fps_pc.svg" width="80%" alt="FPS on my PC without the frame limit: Spyro's Adventure 173, Giants 137, Swap Force 135, Trap Team 133, SuperChargers 190, Imaginators 140"></p>

And this is what players' PCs do, from the logs in their problem reports:

<p align="center"><img src=".github/images/cards/fps_players.svg" width="80%" alt="Typical FPS on players' PCs. At 3x (4K): GeForce RTX 4070 Ti SUPER 124. At 2x (1440p): GeForce RTX 3060 Ti 118 to 120, GeForce GTX 1660 SUPER 91 to 140, GeForce GTX 1650 SUPER 55, Radeon RX 570 34 to 46. At 1x (720p): GeForce GTX 1650 55 to 60, Intel Arc (laptop) 51 to 54, Intel Iris Xe (laptop) 47, Steam Deck 35 to 60, Intel HD 520 (laptop) 20."></p>

Take the second picture as a rough guide: most rows are one or two PCs, loading screens and menus count too, and people
send reports when something is wrong. From the GTX 1650 SUPER down everybody had the frame limit at 60, so those bars
can't show more. If yours is slow, try 1x first.

<details>
<summary>The numbers per game</summary>
<br>

My PC: Ryzen 5 5600, Radeon RX 6800 XT, 32 GB RAM, Windows 11, measured in November 2026. Players' PCs: reports since
December 2026. A game can't be faster than its frame limit.

| Graphics | Resolution | Typical FPS | Frame limit |
|---|---|---|---|
| GeForce RTX 4070 Ti SUPER | 3x (4K) | Trap Team 124 | 165 |
| GeForce RTX 3060 Ti | 2x (1440p) | Giants 120, Imaginators 119, SuperChargers 118, Swap Force 118 | 120 |
| GeForce GTX 1660 SUPER | 2x (1440p) | SuperChargers 94 to 140, Imaginators 102, Giants 91 | 144 |
| GeForce GTX 1650 SUPER | 2x (1440p) | Spyro's Adventure 55 | 60 |
| Radeon RX 570 | 2x (1440p) | Spyro's Adventure 46, Trap Team 34 | 60 |
| GeForce GTX 1650 | 1x (720p) | Spyro's Adventure 55 to 60 | 60 |
| Intel Arc (Core Ultra 7 155H) | 1x (720p) | Spyro's Adventure 51 to 54 | 60 |
| Intel Iris Xe (Core i5-1135G7) | 1x (720p) | Swap Force 47 | 60 |
| Steam Deck | 1x (720p) | SuperChargers 53 to 60, Spyro's Adventure 35 | 60 |
| Intel HD 520 (Core i3-6006U) | 1x (720p) | Spyro's Adventure 20 | 60 |

</details>

<br>

## Screenshots

<img src=".github/images/screens/main.png" alt="The six games, one card each">

<table>
<tr>
<td width="33%"><img src=".github/images/screens/figures.png" alt="The figure library"></td>
<td width="33%"><img src=".github/images/screens/achievements.png" alt="Achievements"></td>
<td width="33%"><img src=".github/images/screens/profiles.png" alt="Profiles"></td>
</tr>
<tr>
<td align="center"><sub>Every figure, by game and element</sub></td>
<td align="center"><sub>The achievements of all six</sub></td>
<td align="center"><sub>Profiles</sub></td>
</tr>
<tr>
<td width="33%"><img src=".github/images/screens/game_settings.png" alt="A game's settings"></td>
<td width="33%"><img src=".github/images/screens/saves.png" alt="Saves and backups"></td>
<td width="33%"><img src=".github/images/screens/game_settings_extras.png" alt="A game's Extras page"></td>
</tr>
<tr>
<td align="center"><sub>A game's settings, before you start it</sub></td>
<td align="center"><sub>Saves and their older versions</sub></td>
<td align="center"><sub>Extras: a few cheats, hidden with one switch</sub></td>
</tr>
</table>

<sub>The games' own artwork is left out of these pictures (the launcher's `--no_game_art`), so the
cards, figures and achievements show plain placeholders. With your discs set up, each card has the
game's logo and background, and every figure, hat and achievement its picture.</sub>

<br>

## Getting started

**Before you start:** the games have to get from your discs onto the PC. A PC drive can't read them, an Xbox 360 can:
[how it works](#help). An ISO is one file with everything on the disc in it.

1. Download `CoreOfLightSetup-<version>.exe` from the [Releases](https://github.com/tsapZ/SkylandersCoreOfLight/releases)
   page and run it. It's about 7 MB and needs no admin rights.
2. Start Core of Light. On the first start it asks for your language, a name for your profile and your discs, as ISO
   files or unpacked folders (one per game; it finds the others in the same folder by itself). It
   says how much room each game needs, then downloads and installs them one after the other.
3. Pick a game and press **A**.

What you need:

- Windows 10 or 11 (64-bit) and a graphics card with DirectX 12
- your own Xbox 360 discs of the games, as ISOs, extracted folders or installed games (see
  [Help](#help)); each game's page says which disc it runs
- about 8 GB of free space for each game (10 GB for SuperChargers). A game runs from its own copy, you don't need the ISO
  for playing afterwards
- a controller (Xbox or compatible); keyboard and mouse work too. A real Portal of Power is optional.
  The new Steam Controller only acts as keyboard and mouse outside Steam: add Core of Light to Steam as a
  non-Steam game and start it from there.

The setup isn't signed, so Windows may say "Windows protected your PC": click **More info**, then
**Run anyway**.

No **Run anyway** there? Then it is Windows 11's Smart App Control. It blocks every program without a paid
signature, this one too. The launcher and the games only run with it turned off (Windows Security > App & browser control), and Windows
may only let you turn it on again after a reset, so that is your call.

**No setup wanted?** Each release also has `CoreOfLightPortable-<version>.zip`: unzip it anywhere
and run `coreoflight.exe`. It updates itself from the next release's ZIP (keep `portable.txt` next
to the exe), so launcher managers like Quiver can handle it too.

Uninstalling goes through Windows' Apps list; it asks whether the games, your saves and your
figures should go too.

<br>

## The 3DS games

The launcher also runs the five **3DS** Skylanders, recompiled for Windows: Spyro's Adventure, Giants, Swap Force,
Trap Team and SuperChargers Racing ([tsapZ/3dsrecomp](https://github.com/tsapZ/3dsrecomp/releases)).

- **How:** press **3** (keyboard) or **R3** (controller) on the start screen. The 3DS screen installs a game and
  sets it up from your own dump of the cartridge; nothing of the game comes with it.
- **Folders:** the screen shows where it looks for dumps (your Downloads folder, or the portable folder in a
  portable setup; **X** picks another) and where the games get installed (a `3DS` folder in the games folder).
- **Which cartridges:** the European ones for now.
- **The portal:** the 3DS games' infrared Portal of Power is emulated. The in-game menu's Portal page puts
  figures on it, from the same figure folder the six games use.
- **State:** early beta. They play with music and sound at full speed; less tested than the six Xbox 360 games.

## What the launcher does

### Your discs in, six games out

Show it your discs once and it does the rest: checks each disc, unpacks it (or copies the unpacked
folder) and installs the game, on any drive you like. **Y** in its file browser finds your discs
(ISOs, unpacked folders and installed games) on your PC by itself. When a game has a new version, its card says so;
*Update all* does every game in one go, and the launcher updates itself too. Saves, figures and
settings stay.

### One shelf for every figure

Your figures live in one folder, shared by all six games like real figures next to the portal. The
**figure library** shows every one you have, by game, with its level, gold, hat, upgrade tree and
nickname. Mark the ones on your real shelf with "I own it", one by one or whole groups at once;
there's a leaderboard too. Start on a
figure resets it to a new toy (the old file stays as a backup) or deletes it. R3 (F on the
keyboard) makes a figure a favourite, the same favourites as in the games' portal menu, with a
Favourites tab of their own. A small Soul Gem on a card means you have found that Skylander's Soul Gem.
With *Edit figures* turned on in the settings (it's off by default) you can also change a figure file's level, gold,
upgrades, hat and nickname; a backup is made first. Trap Team shows nicknames only after you turn them on there:
*Skylander Stats*, *Nickname*.

### Like a console's dashboard

**Profiles** work like Xbox accounts: each has its own saves, figures and achievements, and the
games show its name. **Achievements** of every game sit in one list, with a platinum one when a
game is done. While you play, the launcher hides and takes no input, so the controller only drives
the game.

### Play together, over the internet (beta)

Online co-op for all six games: the game runs on one Windows PC, and your friends see it, hear it and play
along with their own controller or keyboard and their own Skylanders, whose progress goes back into their files. You swap two
codes and the PCs connect directly, no account and no server of mine. How it works and what to do when it doesn't:
[docs/play-together.md](docs/play-together.md).

### Everything else

- **Saves with backups:** each save's earlier versions, and putting one back.
- **Moving to a new PC:** *Export my data* puts all your saves, figures and settings into one ZIP,
  *Import my data* takes it back. When a Skylander in the ZIP differs from yours, it asks whether to replace
  yours or keep it; replaced ones go into the backups first. Saves that are already there stay.
- **Sharing a save:** *Share one game's saves* puts one game's saves (and your figures, if you like) into a ZIP
  for a friend or your other PC. Importing it replaces that game's saves there, after asking; the ones it
  replaces go into the backups first.
- **Portable:** with the portable ZIP, all your data can live next to the launcher instead of in
  Documents.
- **Checked downloads:** every setup and launcher update is checked against the SHA-256 GitHub
  keeps for it before it runs.
- **Weaker graphics cards** (integrated graphics, the GTX cards and older Radeons) get their games
  set up at 1x resolution instead of 2x; the game's settings still offer every resolution.
- **Each game's settings** before you start it, the same pages as the game's own menu.
- **The title music** of the chosen game, straight from its disc.
- **Imaginators in English, German or French** from your PS3 disc (the European 360 discs have
  Spanish and Italian, or French and Dutch; the USA one has English and French).
- **SuperChargers in English, German, French, Spanish, Italian or Dutch** from another Xbox 360 disc of the
  game that has it.
- **Wii U figures:** the Nintendo figures of the Wii U SuperChargers and Imaginators, from your own
  Wii U game (extracted, or Cemu's compressed .wua as it is), with SkyP4tcher's converters (Y on
  the game's card > *Language and figures*). Your game's own files are kept, and the same button puts them back.
- **The Xbox 360 updates of SuperChargers and Imaginators** (USA discs only) from the packed file of your own console,
  on the same page: checked, unpacked and put beside the game.
- **The 3DS games:** the five 3DS Skylanders on their own screen, 3 or R3 on the start screen (see
  [The 3DS games](#the-3ds-games)).
- **Controller, keyboard or mouse:** the button hints at the bottom follow what you use, and can be
  clicked.

How it works inside, for developers: [docs/launcher.md](docs/launcher.md).

<br>

## Controls

| | Controller | Keyboard |
|---|---|---|
| Play the chosen game | A | Enter |
| Play together (beta) | L3 | C |
| The game's settings | Y | Tab |
| Add a disc | X | D |
| Saves and backups | RT | S |
| Achievements | RB | E |
| Figure library | Start | F |
| Profiles | Back | P |
| The launcher's settings | LB | Q |

## Your data

Everything that's yours is in `Documents\Skylanders` (or wherever you move it in the settings):
the figures in `Figures`, shared by all six games, and one folder per game with its saves and
achievements.

<br>

## Help

**A disc isn't accepted.** Each game is made for the code of one disc; its page says which. Another
pressing with the same code (a European disc with other languages, for example) works too. If yours
still isn't taken, make a problem report (below) and open an issue: the report says which disc it
is. A disc that is another build of one of the six (its code differs from the port's) is named with
its game and version instead of "unknown" — the Russian disc of Spyro's Adventure, 0.0.0.4, for
example; it can't be set up, because the port is made for another build.

**Something crashed or looks wrong.** The launcher's settings (LB) > *Updates and help* > *Report a
problem* writes one text file to your desktop with the latest logs and settings of every game, your Windows user name
and the names of your folders taken out. Open an [issue](https://github.com/tsapZ/SkylandersCoreOfLight/issues/new/choose) and
drag that file in. After a crash the launcher offers it by itself. Does the game still run? Then its own report is better, it has
pictures of the last 20 seconds in it: F4 > Game > *Report a problem*, one ZIP on your desktop.

**Can I use my real portal and figures?** Yes. Plug it in: the games find it by themselves (Portal is *Automatic* in each game's settings and F4 menu), read your figures and save their progress on them, and the portal menu still has the figures you don't own. Every figure you put on gets a backup file. *Real portal only* leaves the menu out. The PS3, Wii and PC portals work as they are, the wireless Spyro's Adventure portal too (plug in its USB receiver; a player tested it in all six); an Xbox 360 portal needs another driver first: open [Zadig](https://zadig.akeo.ie), *Options* > *List All Devices*, pick *Spyro Portal* (check the name, another device would stop working), choose WinUSB and press *Install Driver*. Xbox One portals don't work yet.

**How do I get my disc onto the PC?** Not with the PC's own drive: that only reads the small video part of an Xbox 360 disc, so an ISO made with it has no game in it. An Xbox 360 can do it, even an unmodified one: install the game from the disc to a USB drive there, then copy it from the USB drive to the PC with a tool that reads Xbox 360 drives. You get a file with a long name and a folder of the same name ending in `.data`; keep them side by side and choose the file. A full ISO or a folder with the disc's files (`default.xex` in it) works too.

**Can I use figure files from an emulator?** Yes: RPCS3's, Dolphin's and Cemu's figure files (.sky) and 1 KB .bin dumps go into the Figures folder as they are, and the library and the games' portal menus show them under their game.

**Does my Wii or PS3 copy work?** No: these are the Xbox 360 games, set up from your own Xbox 360 discs (each game's page says which disc).

**Does it run on Linux?** Yes. For x86-64 (a Steam Deck, for example) each release has a tarball and an
AppImage of the launcher, and it downloads the games' own Linux versions. ARM64 (a Steam Frame, for
example) works too, but you have to build it from source, and it is less tested. The games need a graphics driver with Vulkan and, on x86-64, a processor with SSE4.1
(most from 2011 on); without them they stop at the start.
The tarball updates itself from the launcher; the AppImage doesn't, the launcher shows the release page
when there is a new one. If you'd rather have that done for you: Quiver Launcher and the AppImage manager
AM (`am -i skylanderscoreoflight`) have Core of Light in their lists. Other people keep those up, so a
new version can take a while to show there.

**Why do the screenshots look so plain?** The games' artwork belongs to Activision, so the
pictures here leave it out. The banner at the top is our own drawing.

### Antivirus warnings

Windows took a file away? New programs without a signature get such false alarms now and then. Windows Security >
*Protection history* > the entry > *Actions* > *Restore*.

Check for the detection and any steps to resolve it in [Known issues](https://github.com/tsapZ/SkylandersCoreOfLight/issues/81).

For a new detection, include the release tag, file name, antivirus name and exact detection label.
Add the SHA-256 or VirusTotal report link if you have it. [Open an issue](https://github.com/tsapZ/SkylandersCoreOfLight/issues/new/choose).

<br>

## How you can help

- **Another disc:** if your Xbox 360 disc is another pressing (other languages or another region), open an issue with
  a list of its folders and files with their sizes and the SHA-256 of its `default.xex` (no game files themselves).
  That tells me whether it works or what is missing. Wanted most: Imaginators with German, and the
  title updates a console downloaded (SuperChargers 1.06, Imaginators 1.1.0).
- **A Traptanium portal:** how its speaker and trap light behave in Trap Team (I don't have one to test with).
- **Problems:** a report from *Report a problem* in an issue, as above. Ideas are welcome there too. A report has
  the game's last four sessions (the end of each log), not everything since you installed it. So on a long
  playthrough, press F12 right where something looks or sounds wrong (it saves the spot and your settings), and make
  the report on the day it happened.

<br>

## Planned

| Part | Issues |
|---|---|
| Online co-op out of its beta: more players in more games, more kinds of connections, hosting on Linux | [docs/play-together.md](docs/play-together.md) |

The order and what is next: [docs/roadmap.md](docs/roadmap.md).

<br>

## Why this exists

I wanted to play the Xbox 360 Skylanders games on my PC with just a controller, no emulator, and
with a nicer picture. That's really all it is: a private fan project. It's public in case someone
else wants the same.

## How it was made

To be upfront about it: almost all of the code here was written by [Claude](https://claude.ai) in
Claude Code, the recompile setup, the fixes, the portal menu, the launcher and the installers, and
most of the docs too. I decided what to build, said what was broken and played the games a lot. If
AI-made projects aren't your thing, that's fair.

## Principles

- **Every game stays playable without the launcher.** It starts a game's own exe and writes its
  ordinary settings file; no game depends on it.
- **No game data and no original artwork.** You point it at your own discs; pictures and texts come
  from those files at run time.
- **Shared code lives in the shared libraries:** the portal, the menus and the figure decoding in
  [`tsapZ/skylanders-portal`](https://github.com/tsapZ/skylanders-portal) (branch
  `feature/portal-menu`), the recompilation runtime in
  [`tsapZ/rexglue-sdk`](https://github.com/tsapZ/rexglue-sdk) (branch `skylanders`).

<br>

## For developers

Windows, Visual Studio 2022 (C++), CMake and Ninja, from the **x64 Native Tools Command Prompt**:

```
git clone --recursive https://github.com/tsapZ/SkylandersCoreOfLight.git
cd SkylandersCoreOfLight
cmake --preset release
cmake --build --preset release
```

The pictures at the top of this page are drawn by `tools/make_banner.ps1`, the icon by
`tools/make_icon.ps1`.

## Credits

- **[skylanders-portal](https://github.com/TheBiemGamer/skylanders-portal)** by TheBiemGamer: the
  portal library the launcher shares with the games (figure catalog and figure files), here in a
  fork with the shared menus on top. Submodule; keeps its own license.
- **[morpheus284](https://github.com/morpheus284)**: the start screen's look (the sky, the framed
  cards with their badges, the title plate and the bar at the bottom) follows his concept
  ([#78](https://github.com/tsapZ/SkylandersCoreOfLight/issues/78)); the card frames, the bottom
  bar, the start screen's background and the launcher's icon are his artwork, under
  [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) (`assets/ui/morpheus284`); the banner at the top
  is made from them, and the game cards show the icon with some of its petals switched off.
- **[Dear ImGui](https://github.com/ocornut/imgui)** by Omar Cornut draws the launcher. Submodule
  (MIT).
- **[stb_image](https://github.com/nothings/stb)** by Sean Barrett: its zlib decoder unpacks
  Imaginators' archives for the language import, in `thirdparty/stb` (public domain / MIT).
- **[ZArchive](https://github.com/Exzap/ZArchive)** by Exzap reads Cemu's .wua files for the Wii U
  figures (MIT-0), on **[zstd](https://github.com/facebook/zstd)** by Meta (BSD). Submodules.
- **[Noto Sans](https://github.com/notofonts/latin-greek-cyrillic)** by the Noto Project Authors, the
  font where Windows' Segoe UI isn't there (Wine / Proton) and on the pictures at the top, in
  `fonts/` (SIL Open Font License, `fonts/OFL.txt`).
- **[SkyP4tcher](https://github.com/SkyP4tcher)**: superpatcher and imagipatcher, the converters behind
  the Wii U figures, downloaded as a package ([CoreOfLight-WiiU-Tools](https://github.com/tsapZ/CoreOfLight-WiiU-Tools),
  LGPL-2.1-or-later).
- **[mitch030504](https://github.com/mitch030504)**: the Linux port of the launcher and the games, and the
  search for unpacked discs.
- **[CassetteMan897](https://github.com/CassetteMan897)**: help with the title updates.
- Figure save-data decoding builds on public reverse-engineering of the Skylanders NFC format,
  among others **[SkyReader](https://github.com/reedstrm/SkyReader)**.
- Reading the Xbox discs follows the XDVDFS format as [extract-xiso](https://github.com/XboxDev/extract-xiso)
  and [Xenia](https://xenia.jp) read it.

## Code signing policy

The Windows files are not signed yet, an application is on its way. Once it is accepted: free code signing provided by
[SignPath.io](https://about.signpath.io), certificate by [SignPath Foundation](https://signpath.org). It covers the launcher, its setup and
its portable ZIP, not the games. Who approves it, and what the launcher sends over the internet:
[code signing and privacy](docs/code-signing.md).

## License

MIT, see [LICENSE](LICENSE). Skylanders is a trademark of Activision; this project is not
affiliated with or endorsed by Activision, and it ships no game data.
