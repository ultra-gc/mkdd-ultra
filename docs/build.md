# The build

How `ultra.sh` makes the ISO and boot.dol, how the tests run, how the C in `ultra/src/` is laid out, and how to add a
skin or a rule.

## Commands

The header of `ultra.sh` describes every command. `GECKOKIT_DEBUG=1 ./ultra.sh build` makes a debug build with the
`ULTRA_ASSERT` checks.

| Variable | Effect on the build |
|---|---|
| `ULTRA_CUSTOM_COURSES=<folder>` | the disc's pak holds that folder's course ZIPs in place of the Retro Pack |
| `ULTRA_NO_PACK=1` | the disc's pak is empty, as in a release, where the site's patcher fills it |
| `GECKOKIT_DEBUG=1` | debug build with `ULTRA_ASSERT` |
| `PUBLISH`, `TEST_BUILDS` | folders that `publish` and `rvz` copy a build to |

`./ultra.sh pack` writes the Retro Pack as a file of its own in `build/`, for `mkddu/courses` on a card and for a
release. `./ultra.sh sd` makes the two SD card ZIPs.

## Tests

| Command | What it does |
|---|---|
| `./ultra.sh test` | drives a race in Dolphin into the final lap and checks for a crash and the final lap's music |
| `./ultra.sh mem`, `mem4` | the same race with 1 or 4 players, and reports free memory |
| `./ultra.sh rules` | turns every rule and setting one step and checks that the race picks each up |
| `./ultra.sh skins` | picks the next skin for every player and reports free memory |
| `./ultra.sh courses [--wii] [slot ...]` | drives every Retro Pack course and stage with four players |
| `./ultra.sh cup [--wii]` | plays a one lap Grand Prix with 1 to 4 players, through the award ceremony |
| `./ultra.sh dol` | plays boot.dol in GameCube and Wii mode, from the disc and from disc images on SD cards |
| `./ultra.sh lantest [--wii] <spec>` | two Dolphins play LAN by `tests/lan/<spec>.json` and check their races stay in sync |
| `./ultra.sh stress [run ...]` | plays every course with random rules and game modes, to find crashes |
| `./ultra.sh packages` | checks that the site's course ZIP check and pak writer agree with the game's |
| `./ultra.sh unit` | runs the C unit tests on the host (also part of every build when a C compiler is found) |
| `./ultra.sh same` | checks that a cleanup still builds the same DOL as `HEAD` |
| `./ultra.sh same --disc` | checks that the ISO is byte for byte the one saved with `same --disc --keep`, and lists the files that differ |

The Dolphin tests need Felk's Dolphin with Python scripting, which `setup` builds from
[dolphin-scripting](https://github.com/ultra-gc/dolphin-scripting). That takes `brew install cmake ninja pkg-config
qt libusb` on macOS and Visual Studio's "Desktop development with C++" on Windows. `unit` needs a C compiler, on
Windows `winget install MartinStorsjo.LLVM-MinGW.UCRT`. The header of `ultra.sh` lists every command.

Every test command builds first. Since a build replaces the ISO the other tests read, build once before starting
several test commands side by side.

Each Dolphin run gets its own user folder inside its run folder (`build/ultra/test/` for `test`, `mem`, `rules` and
`skins`). The folder and the logs stay when a run fails and are deleted when it passes. A run is limited in game time,
to the drive plus a minute, and it stops early when its script writes no heartbeat for 30 seconds. `--record` saves a
screenshot before and after every press in `shots/` of the run folder.

The tests on A01 steer along `tests/lines/A01.json`, a lap of the game's own AI: kart 0's positions over one lap, from
a run with `--cpu-drives --pos-every 15`.

### One run of your own

`tests/dolphin_test.py --help` lists every flag. It runs in the venv that `geckokit/env.sh` sets up:

```bash
source geckokit/env.sh
py tests/dolphin_test.py "$dolphin_user/GC" "build/Mario Kart Double Dash Ultra [GM4EJ8].iso" build/scratch/run \
  --course B06 --players 1 --record
```

The first argument is your own Dolphin's memory card folder, which is copied. `--poke rule_game_mode=5` sets a menu
choice without going through the Ultra menu, and `--watch`, `--trace` and `--dump` read our variables by name from
`build/ultra/symbols.json` (`--symbols` for another build). Slots are A01 to E22: page A to E is RETRO 1 to 5, and on
each page 01 to 16 are the courses and 17 to 22 the stages. `@` is the game's own page.

For boot.dol, `--disc` puts the retail disc in the drive, `--empty-drive` leaves it empty, `--insert-disc <seconds>`
puts the disc in later (a change-disc patch in our Dolphin build), `--custom-card <image>` adds an SD card over SPI
(`tests/card_image.py` makes the image) and `--wii-sd <folder>` adds a Wii SD card. Dolphin starts a DOL that has Wii
code in Wii mode, so GameCube runs use a boot.dol built with `boot_dol.py ... --gamecube`. A DOL or a slow card reaches
the menus later than the ISO, so the routes press START until the title accepts it and wait for the title menu and the
cup or stage select (`holds` in `tests/dolphin_script.py`).

### Testing boot.dol

`./ultra.sh dol` (`tests/dol_test.py`) plays boot.dol from SD cards set up like a player's, with boot.dol, the Retro
Pack and a save. GameCube mode runs with the disc and with the disc image on a card over SPI. Wii mode runs with the
disc, with the image on the Wii's card, and with boot.dol and the image on two cards. Both modes also start with an
empty drive and get the disc five seconds later, as with Change Disc. Every Wii run gets its own SD folder, since
Dolphin replaces the folder when it quits. `courses --wii`, `cup --wii` and `lantest --wii` run the same tests through
boot.dol in Wii mode.

### Testing LAN play

`./ultra.sh lantest <spec>` (`tests/lan_test.py`) runs two scripted Dolphins on one Broadband Adapter hub
(`geckokit/geckokit/dolphin/lan.py`). A step of a spec can wait until a given screen shows (`probe` in
`tests/dolphin_script.py`). With `"dhcp": true` the hub hands out addresses like a router; without it the consoles
pick their own. About one run in five loses the link after
SELECT MODE, so run a failed spec again before looking into it.

| Spec | What it plays |
|---|---|
| `menu` | turns the pages of the LAN Ultra menu, no race |
| `countdown` | a race in the countdown game mode |
| `dhcp` | `countdown`, with the hub handing out addresses |
| `random_karts` | a race with Random karts on |
| `battle` | a balloon battle on another class, with D-pad presses in the battle |
| `teams` | `battle` with Teams on and item presses |
| `pick_back` | B on the first pick takes every console back to LAN Entry; three karts |
| `quit` | console 1 holds START to end the race |
| `course` | picks a course on the game's page of the course select |
| `course_back` | goes back to the karts from the course select and picks again |
| `pak` | a course from the first CUSTOM page |
| `pak_list` | a CUSTOM course from the course list |
| `pak_battle` | a custom stage |
| `quit_custom` | ends a race on a custom course with START and picks again |
| `short_cup` | a card's page after a cup of two courses; needs an `ULTRA_NO_PACK=1` build |

## How the build works

`geckokit/docs/disc.md` explains the disc side in general: the overlay folder, links, the order on the disc and the
caches. `build_ultra` in `ultra.sh` only remakes what changed, judged by file times (`stale` in `geckokit/env.sh`) and
by the kind of build (debug, custom courses, no pack) kept in `build/ultra/built`. Deleting `build/ultra/disc/`
rebuilds the disc's files. The retail ISO is never unpacked: `Disc` (`geckokit/geckokit/disc/`) reads it with
`build/ultra/disc/` as an overlay, and each step writes only the files it changes there.

- `ultra/retro_pack.py` writes the Retro Pack to `build/ultra/retro-pack/`: a ZIP per package of `RETRO` in
  `ultra/pages.py` and `retro.ini`, plus `build/ultra/stats.json` with the courses' stats for the code. It has its own
  stamp, so it only runs again when a package, the retail ISO or the code it reads changes (`pack_from` in
  `ultra.sh`). The build stops on a package without a preview until one is added to `ultra/art/previews/`, and on a
  package the game would skip: one with `code_patches`, or an archive too big for the course heap.
- The music is stored as ADPCM, since PCM is five times the size, and cached in `build/ultra/music/`.
- `retro_pack.py` converts the music, measures the course stats and writes the ZIPs in parallel processes. The course
  stats, the CMPR pictures and the voices are cached in `build/cache/` under a hash of their input and code
  (`geckokit/geckokit/cache.py`); deleting it is always safe.
- `ultra/menus.py` leaves the game's archives alone. Our pictures and edited copies of the game's go into three
  overlays that `src/overlays.c` searches first: `mkddu/ultra.arc` (mounted with `MRAM.arc` for the whole game),
  `mkddu/menu.arc` (with the menus' `titleline.arc`) and `mkddu/title.arc` (with the title screen). Small screen
  changes are made in `src/screens.c` after a screen reads its BLO. Larger ones are stored as a BLO delta in an overlay
  (`delta` in `ultra/scrn.py`, such as `pause2.bld` for `pause2.blo`), which `screens.c` applies when the game reads
  the BLO.
- The game reads the overlays, `mkddu/skins.bin` and `mkddu/font.bin` from `/mkddu` on the disc, or from the end of
  boot.dol (`src/storage/content.c`).
- `ultra/course_pak.py` makes the disc's `mkddu/courses.pak` from the pack.
- `ultra/iso.py` puts what a boot reads at the end of the disc, in the order it is read (`ultra/disc_order.txt`). The
  same input always gives the same bytes.

### The steps

`build_ultra` in `ultra.sh` runs these steps:

1. `ultra/retro_pack.py` makes the Retro Pack from the course packages in `mods/tracks/` that `ultra/pages.py` lists,
   with their music converted to ADPCM (`ultra/music.py`, in the stream layout of XAYRGA's jatast). It goes on the
   disc as a pack of custom courses (`docs/custom-courses.md`).
2. `ultra/menus.py` makes the menu images and the title screen, `ultra/skins.py` the skins and `ultra/banner.py` the
   banner. `ultra/course_pak.py` packs the Retro Pack into the disc's `mkddu/courses.pak`.
3. `ultra/dol_patch.py` compiles `ultra/src/` into `main.dol`. Each hook line above a function names the call or
   instruction in the game that it replaces, and the build checks every replaced word against retail, so a wrong
   address stops the build instead of crashing the game.
4. `ultra/boot_dol.py` builds `boot.dol` from the same code, and `ultra/dol_files.py` appends our files to it.
5. `ultra/iso.py` writes the ISO.

### boot.dol

`dol_patch.py` also writes our code as a payload, `build/ultra/ultra.bin` (`code.payload` in geckokit), and
`ultra/boot_dol.py` turns it into `build/ultra/boot.dol`, a DOL that starts the retail disc with our code. The program
is in `ultra/loader/` (its pages, menu, settings and look) and uses geckokit's loader helpers. `ultra/dol_files.py`
appends our files to it, and the game reads them from there (`src/storage/content.c`). With B, X, Y or Z held at start,
or with no disc or the wrong one, boot.dol shows a menu styled like the Ultra menu that waits for the disc, tries
again, or goes back to Swiss or the Homebrew Channel.

In Wii mode the game's ARAM is MEM2 (`src/wii.c`). Like Double Dash Deluxe, boot.dol can also play a disc image from an
SD card (in the Wii's slot or over SPI), from a USB drive (`src/storage/usb.c`), or from a GC Loader's card. The image
can be anywhere on the card; boot.dol looks next to itself first, and on its own card first. It passes the game the
image's runs and the card boot.dol is on (`boot_iso`, the payload's handoff). Disc reads then come from the runs
(`src/storage/disc_image.c`), and our files only from boot.dol's card.

The save also goes on that card, one `.gci` per file in `mkddu/card` like Deluxe (`src/storage/memory_card.c`), with our
maker code (`card_disk_id_ex` in `src/menus/save.c`). With memory card emulation off on boot.dol's Settings page it goes
on a real memory card in slot A instead. boot.dol keeps that setting in `mkddu/settings.ini` on its card and passes it
on (`boot_iso.emulation_off`).

`./ultra.sh sd` makes two ZIPs to unpack onto an SD card (`ultra/sd_card.py`): one with `boot.dol`, `meta.xml` and
`icon.png` in `apps/mkddu`, and one with the Retro Pack in `mkddu/courses`, which a player only downloads again when
the pack changes. A release's downloads are these ZIPs, encrypted. The icon is 128x48, the only
size the Homebrew Channel shows, made by `ultra/banner.py --icon`.

## Folders

| Path | Contents |
|---|---|
| `ultra.sh` | every command |
| `ultra/` | the build (Python) |
| `ultra/src/` | the C code that goes into the game |
| `ultra/src/storage/` | reading our files: SD adapters, the Wii's SD slot, USB, Swiss, a GC Loader, a disc image on a card, and the virtual memory card |
| `ultra/src/custom/` | custom courses: packs, ZIPs, the CUSTOM pages |
| `ultra/unit/` | C unit tests that run on the host |
| `ultra/loader/` | the boot.dol program (pages, menu, settings and look) on geckokit's loader helpers; `ultra/boot_dol.py` builds it |
| `tests/` | Dolphin tests and their plans |
| `docs/` | a doc per subject, listed in `ultra.md` |
| `research/` | function names for Ghidra and a viewer for the battle bots' map |
| `third-party.json` | every third-party file with its source and SHA-256, fetched into `mods/` and `ultra/art/` |
| `geckokit/` | [Geckokit](https://github.com/ultra-gc/geckokit), the shared build and test tooling (submodule) |
| `dolphin/GM4EJ8.ini` | Dolphin settings for the disc (16:9 from the first frame) |

To put your own course ZIPs on the disc in place of the Retro Pack, build with `ULTRA_CUSTOM_COURSES=<folder>`. They
can also go on an SD card afterwards (`docs/custom-courses.md`).

## The code

`ultra/src/ultra.c` includes every part into one translation unit, since `geckokit.code` handles only one object
file. Each part comes after the parts it uses. Warnings are errors (`-Werror`), including a name declared twice
(`-Wredundant-decls`), and the build also stops on a file that `ultra.c` doesn't include.

`race.c` comes last. A race hook that several parts need (the reset, every frame, the top speed, bumps, the pads, the
drawing) lives in `race.c` and calls the parts; `menus/scenes.c` does the same for the screens before a race.
`menus/` has the screens before a race, `race/` the rules and controls, `battle/` battles, teams and bots, and `modes/`
the game modes.

| Part | What's in it |
|---|---|
| `game.h` | the game's globals, structs and functions that more than one part uses |
| `game.ld` | the addresses of the game's functions and globals, under their decompilation names |
| `ultra.h` | the menu choices (`rule_`, `setting_`), their values locked in for a race (`race_`) and `ULTRA_ASSERT` |
| `race.c` | `race_start_ex`, the reset of the parts and the shared race hooks |
| `fixes.c` | the changes that are always on (200cc, mono music, laps past nine, everything unlocked) |
| `grand_prix.c` | Grand Prix for three and four players |
| `lan.c` | LAN play: the same start on every console and the LAN Ultra menu |
| `lan_pick.c`, `lan_scene.c` | LAN play's character select, and its course select through the game's scenes |
| `mram.c` | MRAM.arc grown for the skins, and the /item files swapped out to ARAM outside races |
| `text.c` | the name and text compares that the storage and custom course code share |
| `menus/scenes.c` | cup select, stage select and `SceneMenu` hooks that more than one part uses |
| `race/rules.c` | the kart rules that have no file of their own |
| `race/items.c` | the item rules |
| `battle/ways.c`, `bots.c` | the map of a battle stage and the battle bots |
| `battle/cpus.c` | the CPUs and the one-player races |
| `modes/modes.c` | the game mode tables, karts that are out, and the small modes |

- A game class is a struct of only the fields we use, each a `FIELD(offset, type, name)` with the decompilation's name
  in its comment. It lives in the part that needs it and moves to `game.h` once a second part needs it.
- `ULTRA_ASSERT(check)` only runs in a debug build and in the tests, and stops the game on its crash screen.
- `ultra/unit/` has host tests for `ways.c`, `bots.c`, geckokit's `inflate.h` and the custom courses' pak and ZIP
  reading, built with the address and undefined behavior sanitizers. A pointer is 8 bytes on the host, so `FIELD` and
  `game.h` put every game field and global at twice its offset there. clangd reads `game.h` the same way.
- `ultra.sh same` builds the working tree and `HEAD` (or the commit you give) and compares the DOLs, listing the
  functions that compile differently (`--diff <function>` shows one). `ultra.sh same --disc --keep` saves a manifest of
  the ISO in `build/ultra/baseline.txt`, and `ultra.sh same --disc` then checks that a later build gives the same ISO,
  file by file.

Game data in the heap moves with OSArenaLo, which our section moves up, so find it through the game's own pointers
(like `stream_entries` in `src/menus/pages.c`), never by a fixed address.

### Codes from MKDD Plus

Two codes from Plus are rewritten in C: Robichu's 200cc in `src/fixes.c` and AdolescentSeagull's 3 and 4 karts in
Grand Prix in `src/grand_prix.c`. `grand_prix.c` keeps the extra players' data in its own array instead of moving
fields of `SequenceInfo`.

## Adding a skin

A character or kart mod from mkdd.org goes in `third-party.json` (unpacked to `mods/skins/<author>-<name>/`) and in
`KART_SKINS` or `CHARACTER_SKINS` of `ultra/skins.py` with a short label, and its maker goes in `CREDITS.md`.
"Skins" in `docs/screens.md` says what a mod may contain. Check the memory with `ultra.sh skins`.

A character mod's `audio_waves/SelectVoice`, `Voice` and `CommendationVoice` replace that character's voices. Every
wav's number has to be one of that character's (`CHARACTER_VOICES` in `ultra/voices.py`, from MKDD Patcher's README),
or the build stops. A select screen voice longer than the original is cut. The others are packed whole into the
character's part of the bank and only cut when they don't fit. The build reports which were cut.

## Adding a rule

1. Add a `char rule_<name> STATE;` to `src/ultra.h` and a row on its page in `src/menus/menu.c` (name, short name,
   values, where it applies). `STATE` puts it in `.data`, since our section has no `.bss`. A saved setting is a
   `char setting_<name> STATE` with its default, a row in `SETTINGS` and a place at the end of `SAVED` in
   `src/menus/save.c`. A value table (like `GRIP_FACTORS`) gets a `SAME_COUNT` against its names.
2. Write the hook: a function or asm stub in `src/race/rules.c` (or the part it belongs with) with a hook line right
   above it. `docs/features.md` shows each kind. The build checks every replaced instruction, call target or vtable
   slot against retail.
3. If it should only apply in a race, lock it in `race_start_ex` through `applied` and let the hook read the `race_`
   value instead of the `rule_` one.
4. `ultra.sh rules` turns every rule one step. If the new rule's first step changes a `race_` value, add it to
   `EXPECTED` in `tests/dolphin_test.py`.
