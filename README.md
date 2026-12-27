# Double Dash Ultra

A Mario Kart: Double Dash mod made for fun, for real GameCube hardware, the Wii and Dolphin.

![The Ultra menu](https://ultra-gc.github.io/mkdd/img/ultra-menu.jpg)

- 80 retro courses and 30 battle stages, and you can add your own from an SD card
- seven new game modes and more than 30 rules and settings in an in-game menu
- hold items, slipstream, hop and tricks, 200cc
- CPUs in battle mode, LAN play for up to eight players, Grand Prix for four
- 70 skins

**[Download it and see everything it does on the site](https://ultra-gc.github.io/mkdd/)**. The rest of this page is
for people who want to build or change it. Password: mkdduisfun

## Not an official Nintendo product

This is an unofficial, free fan project. It isn't made, approved or supported by Nintendo, and we have no ties
with them. Mario Kart: Double Dash and its characters are trademarks of Nintendo.

We don't support piracy. You need your own copy of the game, and this repo doesn't have the game or a link to it. Don't
ask for one or share one here: those issues get deleted.

## Building

You need:

- your own USA disc of Double Dash as an ISO, for example dumped with CleanRip on a Wii
- macOS, or Windows with Git Bash
- Python 3.12 or newer, git, curl and 7-Zip (macOS: `brew install python@3.12 p7zip`, Windows:
  `winget install Python.Python.3.12 7zip.7zip`)

```bash
git clone --recursive https://github.com/ultra-gc/mkdd-ultra.git
cd mkdd-ultra
mkdir -p iso && cp "<your ISO>" "iso/Mario Kart - Double Dash!! (USA).iso"
./ultra.sh setup     # installs the tools and downloads the courses and skins, about 2 GB
./ultra.sh build     # makes the ISO in build/
./ultra.sh run       # starts it in Dolphin
```

`setup` also builds the Dolphin that the tests use. For that it needs `brew install cmake ninja pkg-config qt libusb` on
macOS, or Visual Studio with "Desktop development with C++" on Windows. Without them it tells you what's missing, and
you can still build and play. On macOS, `run` uses the Dolphin in your Applications folder, and Apple Silicon needs
Rosetta for the compiler.

The build only works with an untouched USA disc (MD5 `97f9ebc39ab4244e419848793988561a`). The first build takes about
3 minutes. After that a change in the code takes seconds.

## Changing something

Ultra is C code that gets added to the game. Each piece hooks into a function of the original game, and
[docs/features.md](docs/features.md) shows how to write one. Change a file, run `./ultra.sh run` and you're playing it.

| I want to | Look at |
|---|---|
| change a rule or setting | `ultra/src/menus/menu.c` has the menu, `ultra/src/race/`, `battle/` and `modes/` the code behind it |
| add a rule or setting | "Adding a rule" in [docs/build.md](docs/build.md) |
| make a new feature | [docs/features.md](docs/features.md) |
| add a skin | "Adding a skin" in [docs/build.md](docs/build.md) |
| add a course to the Retro Pack | `RETRO` in `ultra/pages.py` and its download in `third-party.json` |
| play my own courses | nothing to build, see [the site](https://ultra-gc.github.io/mkdd/start.html) |
| find something in the game itself | `./ultra.sh reference` downloads the decompilation; our own notes are in [docs/game.md](docs/game.md) |

The other docs are listed in [docs/ultra.md](docs/ultra.md). The tools that aren't about Double Dash are in
[geckokit](https://github.com/ultra-gc/geckokit), which [Strikers Ultra](https://github.com/ultra-gc/strikers-ultra)
uses too.

## Contributing

Bug reports, ideas and pull requests are welcome. [CONTRIBUTING.md](CONTRIBUTING.md) explains how.

## Credits and license

Ultra builds on the work of a lot of people, see [CREDITS.md](CREDITS.md). Our code is GPLv3 ([LICENSE](LICENSE)).
Courses, skins and other files made by others belong to their makers.
