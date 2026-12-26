# The Ultra menu

The Ultra menu has the game modes, the rules and the settings.

## The menu

Z opens it on the title screen, the cup select and the battle stage select (`src/menus/menu.c`). The credits behind Y
and the courses screen behind X on SETTINGS are in `src/menus/credits.c`. The pages are RACE, CPU, ITEMS, KARTS,
BATTLE and SETTINGS (`PAGES_OF_MENU`). LAN play has its own pages, driven by console 1, starting with a LAN page that
has SELECT MODE's choices (`LAN_PAGES` in `menu.c`).

Everything is drawn from textures in `race2d.arc`, which stays loaded for the whole game, and in our overlay
`mkddu/ultra.arc` (`menus.py`). Starting a race closes the menu (`close_menu`), since Z still opens it while the cup
select fades out.

### Where a rule applies

Every row has `where`, a set of `RaceInfo::mRaceMode` values built from `IN`, `RACES` and `BATTLES` in `src/ultra.h`.
A row without one stops the build. `race_start_ex` locks in every choice through `applied`. No rule applies in Time
Trials or in the title screen's demo race. On the select screens a row that doesn't apply there is grayed out but can
still be changed. Rules last until the console restarts; settings are saved.

## Game modes

The modes are in `src/modes/`. `modes.c` has the list with each mode's help text (`GAME_MODES`) and the small modes;
knockout, countdown and bob-omb tag have their own files. A retry or replay resets the race without rebuilding it
(`RaceMgr::resetRaceCommon`), so the modes reset in `race_reset_ex`. Countdown is modelled on CTGP-R's.

Bob-omb tag keeps the bob-omb out of the kart's hand during a rescue, cannon or pipe. Lakitu takes the held item every
frame there, and each bob-omb he takes goes off, which crashes the game once it runs out of effects.

### Karts that are out

A kart out of knockout, balloon race or countdown vanishes once it is not in a rescue, cannon or pipe (`vanish` in
`src/modes/modes.c`). `kart_gone` skips what the game would still do for it.

## Rules

| Page | Rules |
|---|---|
| RACE | Game mode, Teams, Laps, Balloons, Mirror Mode |
| CPU | CPU level, CPU characters, VS CPUs |
| ITEMS | Item boxes, Box refill, Blue shells, Double items, Triple shells, Specials for all |
| KARTS | Bumper karts, Fragile karts, Easy mini-turbos, Road grip, Gravity, Underdog, Random karts |
| BATTLE | Teams, Class, Balloons, Bomb karts, CPUs, CPU level (the bots, `docs/battle.md`) |

The kart rules are in `src/race/rules.c`, the item rules in `src/race/items.c`, the CPU page and Random karts in
`src/battle/cpus.c`, the battle rules in `src/battle/battle.c` (Bomb karts in `bomb_karts.c`) and Teams in
`src/battle/teams.c`.

- Teams has a hook in `teams.c` for each way to hit a kart (the items' `IsHitKart`, the red shell's target, the spiny,
  lightning, bumps, theft), so teammates can't hit each other.
- CPU level is Ralf's AI codes (gc-forever.com topic 2436), written by `set_cpu_level` at the start of a race.
- The item box randoms start from `RaceInfo::mRandomSeed` (`reset_item_random`), so every LAN console and the replay
  draw the same items. The game makes a fixed number of each item per race (`ItemObjMgr::createAllObj`); making fewer
  crashes the game.
- A battle never has spinies, since they fly along the course path and a battle stage has none.
- Bomb karts work as in Mario Kart 64. The bob-omb waits while a roulette for that rider's hand still turns
  (`roulette_busy`), or the game crashes in `ItemObjSuc::initBuildEquip`.

## Settings

The settings are Widescreen, Kart stats, Duplicate characters, Slide attack, Look back, Slipstream, Hop, Tricks, Hold
items and Race results. `docs/race.md` covers Kart stats, Slipstream, Hop, Tricks and Hold items. The defaults are in
`src/ultra.h`.

- Widescreen is Ralf and Kester's code from Dolphin's `GM4E01.ini`, in `src/widescreen.c`. The menus have parts outside
  the 4:3 picture, so `cover_sides` draws the menu background over the sides.
- Slide attack is on the D-pad, which the 2-byte pad doesn't carry, so a press is sent as a stick Y of -4, a value
  `KartGamePad::compress` never produces. Replays and LAN play see it the same way.

### The save

The save code is in `src/menus/save.c`. Each copy of the system file has 6620 random bytes that nothing reads
(`mScrambleData`). A hook before the CRC and encryption (`SystemFile::setCheckDataSub`) writes `ULTR`, the count and a
byte per setting there, and a hook at the end of `SystemFile::store` reads them back. They are stored in the order of
`SAVED`. A new setting goes at the end, and an older save gives it its default. Without an `ULTR` block every setting
starts at its default.

The Time Trial records of retro and custom courses are in the same bytes from 0x40 (`src/menus/records.c`): `UREC`,
a count and 200 records, each a course's key, best time and best lap.
