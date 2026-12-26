# MKDD Ultra

A Double Dash mod made for fun! It has 96 race courses, 36 battle stages and new game modes, rules and tuning, all set
in an in-game menu. Created for real GameCube hardware!

The build makes the disc from your own retail ISO and the packages that course and skin makers published. Neither
their packages nor the game's files are in this repo.

Ultra ships in two versions. The SD card version is `boot.dol` plus the Retro Pack: it starts the player's own disc,
or a disc image anywhere on the card, from Swiss on a GameCube or from the Homebrew Channel on a Wii (also from a USB
drive there). The ISO version is patched on the site from the player's own disc with the course packs they pick, for
Dolphin, Nintendont and loaders. Both have everything else, skins included, and both read course packs and ZIPs from an
SD card.

## Building

You need a Redump dump of the USA disc, `Mario Kart - Double Dash!! (USA).iso` (MD5
`97f9ebc39ab4244e419848793988561a`), Python 3.12 or newer, git, curl and 7-Zip. On macOS run
`brew install python@3.12 p7zip`, on Windows in Git Bash `winget install Python.Python.3.12 7zip.7zip`.

```bash
git clone --recursive https://github.com/ultra-gc/mkdd-ultra.git
cd mkdd-ultra
mkdir -p iso && cp "<your dump>" "iso/Mario Kart - Double Dash!! (USA).iso"
./ultra.sh setup     # tools in tools/, packages in mods/ (about 2 GB); run again after a pull
./ultra.sh build     # build/Mario Kart Double Dash Ultra [GM4EJ8].iso
./ultra.sh run       # play it in Dolphin
```

The first build takes about 3 minutes, mostly for the music. After that only what changed is rebuilt, so a C change
takes seconds. If the folder above the repo has a `tools/`, the repo uses that folder's `tools/`, `iso/` and
`reference/` instead of its own, so several checkouts can share them. `GAMECUBE_HOME` points at such a folder
explicitly.

## How it works

The retail ISO is never extracted. Each build step writes the files it changes to `build/ultra/disc/`, and the new ISO
is written from the retail disc with that folder laid over it. `build_ultra` in `ultra.sh` runs these steps:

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

`docs/ultra.md` lists the docs; `docs/build.md` covers the build, the tests and the code layout.

## Where to start

| To | Start at |
|---|---|
| change a rule, mode or setting | `ultra/src/menus/menu.c` for the rows, and the code they switch in `ultra/src/race/`, `battle/` and `modes/` |
| add a feature | `docs/features.md` |
| add a rule or setting | "Adding a rule" in `docs/build.md` |
| add or move a course | `RETRO` in `ultra/pages.py` and its package in `third-party.json`; "Course pages" in `docs/screens.md` |
| add a skin | "Adding a skin" in `docs/build.md` |
| find a game function or struct | `./ultra.sh reference` (fetches the decompilation), `ultra/src/game.h`, `ultra/src/game.ld` |
| read from another kind of card | a file in `ultra/src/storage/` with an opener in `DISK_OPENERS` (`fat.c`), and a `Provider` in geckokit's `loader/` |
| change the shared tooling | `geckokit/`, see its README |

`CONTRIBUTING.md` has the code style and what to test before a pull request.

## Testing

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

## Layout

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
| `docs/` | a doc per area, research notes, and `ultra.md`, which lists the features and where each is described |
| `research/` | function names for Ghidra and a viewer for the battle bots' map |
| `third-party.json` | every third-party file with its source and SHA-256, fetched into `mods/` and `ultra/art/` |
| `geckokit/` | [Geckokit](https://github.com/ultra-gc/geckokit), the shared build and test tooling (submodule) |
| `dolphin/GM4EJ8.ini` | Dolphin settings for the disc (16:9 from the first frame) |

To put your own course ZIPs on the disc in place of the Retro Pack, build with `ULTRA_CUSTOM_COURSES=<folder>`. They
can also go on an SD card afterwards (`docs/custom-courses.md`).

## Credits and licence

`ultra/CREDITS.md` lists who made the courses, skins and codes. Our code is GPLv3 (`LICENSE`); third-party files keep
their makers' licences.
