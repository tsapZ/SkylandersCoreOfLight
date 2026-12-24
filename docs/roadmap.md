# Roadmap

What's being worked on right now, item by item: the [roadmap
board](https://github.com/users/tsapZ/projects/1). This page is the overview. A step only counts as
done when it was seen working in a real build, not inferred.

## Where things stand (2026-12-24)

| Part | State |
|---|---|
| The six games | all six released as betas, for Windows and Linux, usually one update a day at most |
| Launcher | released (beta): sets the games up from your discs, keeps them updated, each game's settings |
| Figure library | released: every figure by game, with level, gold, hat and upgrade tree; favourites |
| Profiles | released: own saves, figures and achievements per profile |
| The 3DS games | the five 3DS Skylanders recompiled for Windows, early beta ([tsapZ/3dsrecomp](https://github.com/tsapZ/3dsrecomp/releases)) |
| Online co-op | released (beta) on Windows: the game runs on one PC, friends join over the internet from the launcher |
| Native renderer | in the games as an experimental choice (press F4, open the page *Graphics*, *Graphics interface*); being worked on |

## How far the games are

Every game starts, plays and saves like on the console, with the portal menu or a real portal.
After every bigger change a script loads each story level from a copy of a real save and plays it
for a while (random moves, pictures, frame rate, memory):

| Game | Story run, levels ok | Played by hand so far |
|---|---|---|
| Spyro's Adventure | 28 of 28 (with the Ruins) | finished, story and Heroic Challenges |
| Giants | 24 of 24 (with the ship's stages) | up to the final level, with the arenas |
| Swap Force | 18 of 18 | up to the final level, with swappers |
| Trap Team | 23 of 23 | 17 of 18 chapters, traps and villains |
| SuperChargers | 14 of 14 | the first levels and the Academy |
| Imaginators | 13 of 13 | finished, the whole story |

Older full rounds (every level including challenges and arenas, every figure as a new toy, the end
credits) are on the [test status page](../TESTING.md); that page is from 2026-10-30 and gets a new
round on the current builds.

What the scripts can't tell: whether quests, bosses and puzzles work all the way to the end. If you
play further than the table says and something breaks, please [tell
me](https://github.com/tsapZ/SkylandersCoreOfLight/issues/new/choose).

**Played far, or to the end?** Your save helps: the test runs start from real saves, and a late one lets
me test the later chapters by script and by hand. [How to share it](https://github.com/tsapZ/SkylandersCoreOfLight/discussions/179).

## Next

- **Bugs players report** come first, then speed, then new things.
- **Speed:** the native renderer above, and the slow spots (a few levels with a lot of effects).
- **Game modes:** the Soul Gem run ([#71](https://github.com/tsapZ/SkylandersCoreOfLight/issues/71)) and Nuzlocke are in all
  six games; more ideas from players are on the board.
- **Four players in Spyro's Adventure:** players 3 and 4 can join; the rides, the cannons and the scenes are being
  finished.
- **Online co-op:** connecting has to work for more people, also with strict routers.

## Decided

- **Decompilation: dropped (2026-10-28).** The goal is to make the ports run better and fix their
  bugs, not to rewrite the games. Instead each game has test tools that load any level and put the
  player anywhere, so problems are found before players hit them and reproduced in seconds. The
  research stays in [decompilation.md](decompilation.md) for reference.
- **No game depends on the launcher:** each game runs on its own with its own settings file; the
  launcher just makes it easier.
- **Your own discs only:** the games and the launcher take their files from your discs and never
  ship any of the games' data.
