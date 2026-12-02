# Roadmap

What's being worked on right now, item by item: the [roadmap
board](https://github.com/users/tsapZ/projects/1). This page is the overview. A step only counts as
done when it was seen working in a real build, not inferred.

## Where things stand (2026-12-02)

| Part | State |
|---|---|
| The six games | all six released as betas (0.8.0-beta.5), for Windows and Linux |
| Launcher | released (0.6.0-beta.2): sets the games up from your discs, keeps them updated, each game's settings |
| Figure library | released: every figure by game, with level, gold, hat and upgrade tree; favourites |
| Profiles | released: own saves, figures and achievements per profile |
| The 3DS games | the five 3DS Skylanders recompiled for Windows, early beta ([tsapZ/3dsrecomp](https://github.com/tsapZ/3dsrecomp/releases)) |
| Online co-op | being built, nothing to try yet |
| Native renderer | a contributor's experimental Vulkan renderer is in review ([rexglue-sdk PR #4](https://github.com/tsapZ/rexglue-sdk/pull/4)) |

## How far the games are

Every game starts, plays and saves like on the console, with the portal menu or a real portal.
After every bigger change a script loads each story level from a copy of a real save and plays it
for a while (random moves, pictures, frame rate, memory). The last full round, on 2026-12-01 with
the code of 0.8.0-beta.3:

| Game | Story run, levels ok | Played by hand so far |
|---|---|---|
| Spyro's Adventure | 28 of 28 (with the Ruins) | Chapter 1 a lot; a player reports from the Heroic Challenges with every chapter done |
| Giants | 24 of 24 (with the ship's stages) | the intro and Chapter 1 |
| Swap Force | 18 of 18 | the tutorial and Woodburrow |
| Trap Team | 23 of 23 | Chapter 1 and the Academy, with traps and villains |
| SuperChargers | 14 of 14 | the first level and the ship |
| Imaginators | 13 of 13 | the first level |

Older full rounds (every level including challenges and arenas, every figure as a new toy, the end
credits) are on the [test status page](../TESTING.md); that page is from 2026-10-30 and gets a new
round on the current builds.

What the scripts can't tell: whether quests, bosses and puzzles work all the way to the end. If you
play further than the table says and something breaks, please [tell
me](https://github.com/tsapZ/SkylandersCoreOfLight/issues/new/choose). The one open case of that kind
right now: Spyro's Adventure's Heroic Challenge 6 on some saves
([#178](https://github.com/tsapZ/SkylandersCoreOfLight/issues/178)).

**Played far, or to the end?** Your save helps: the test runs start from real saves, and a late one lets
me test the later chapters by script and by hand. [How to share it](https://github.com/tsapZ/SkylandersCoreOfLight/discussions/179).

## Next

- **Bugs players report** come first, then speed, then new things.
- **Soul Gem run** ([#71](https://github.com/tsapZ/SkylandersCoreOfLight/issues/71)): in all six
  games since 0.8.0-beta.1; more ideas from players on the issue.
- **Speed:** the slow spots (a few levels with a lot of effects) and the native renderer above.
- **Four players in Spyro's Adventure:** looking into it, no promise yet.
- **Online co-op:** play with a friend over the internet through the launcher, without an extra
  program.

## Decided

- **Decompilation: dropped (2026-10-28).** The goal is to make the ports run better and fix their
  bugs, not to rewrite the games. Instead each game has test tools that load any level and put the
  player anywhere, so problems are found before players hit them and reproduced in seconds. The
  research stays in [decompilation.md](decompilation.md) for reference.
- **No game depends on the launcher:** each game runs on its own with its own settings file; the
  launcher just makes it easier.
- **Your own discs only:** the games and the launcher take their files from your discs and never
  ship any of the games' data.
