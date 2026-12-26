# Ultra

Ultra is built from the retail ISO and the packages their makers published, with nothing taken from the Plus ISO.
Besides our code it has the Retro Pack: the 64 retro tracks and 24 battle stages of MKDD Plus v3.3 with their music in
stereo, and a fifth page of our own.

## The docs

| Doc | What |
|---|---|
| `docs/build.md` | commands, tests, the build and the code layout, and how to add a skin or a rule |
| `docs/features.md` | how to write a new feature |
| `docs/words.md` | the one name each thing has, on screen and in the code |
| `docs/menu.md` | the Ultra menu with its game modes, rules and settings, and the save |
| `docs/race.md` | slipstream, hop and tricks, hold items, 200cc, kart stats |
| `docs/battle.md` | Versus and Battle for one player, bots in battles |
| `docs/screens.md` | the title screen, course pages and course list, skins, credits, LAN play and the crash screen |
| `docs/custom-courses.md` | course ZIPs a player adds from an SD card or the disc's pak, and the CUSTOM tab |
| `docs/memory.md` | the heaps and how much is left in them |
| `docs/game.md` | how parts of the game work that the decompilation doesn't cover, with their addresses |
| `docs/ideas.md` | features not built yet that are worth building, and notes on crash reports |

## Features without a doc

| Feature | Code |
|---|---|
| everything unlocked, 200cc in place of Mirror, laps past nine, mono music in the middle | `ultra/src/fixes.c` |
| Grand Prix with 3 or 4 players (after AdolescentSeagull's code) | `ultra/src/grand_prix.c` |
| race results that stay until P1 presses A | `ultra/src/race/results.c` |
| look back, the horn | `ultra/src/race/look_back.c`, `horn.c` |
| Ultra's controls on the pause screen, QUIT that always asks | `ultra/src/race/pause.c` |
| 480p without the question | `ultra/src/video.c` |
| LAN play on a Wii over its own network, as Deluxe does it | `ultra/src/wii_lan.c` |
| 16:9 with Ralf and Kester's widescreen code | `ultra/src/widescreen.c` |
