# Memory

`ultra.sh mem`, `mem4` and `skins` print what's free. The same race differs by about 8 KB between runs.

## Race heap

The race heap is 0x650000 instead of 6 MB (`race_app_ex` in `src/fixes.c`, as SuperSamus did on PAL). It and the menu
heap take turns using the App heap. The tightest race is a four-player Grand Prix on N64 Toad's Turnpike, with about
440 KB free. An item object costs 1.7 to 4.6 KB with four screens. DS Delfino Square only has its Piantas with one
screen (`ONE_SCREEN` in `retro_pack.py`).

The award ceremony leaves less room, so there `race_app_ex` makes the heap only as big as fits. `ultra.sh cup` plays
through the ceremony, once with a Broadband Adapter.

## Menu heap

The menu heap is 0x660000 (`MENU_HEAP` in `dol_patch.py`) instead of 6.5 MB. Its size is fixed and it has to fit in the
App heap, of which a Broadband Adapter first takes 102,400 bytes. Everything that makes the DOL bigger comes out of the
room left beside the menu heap and beside the race heap. Measured with `ultra.sh mem` on 2026-11-18, that is 554,160
bytes beside the menu heap (451,760 with an adapter) and 155,632 bytes beside the race heap (53,232 with an adapter).
The race is tighter, so that is roughly what new code can use. The Dolphin tests run without an adapter and fail when
less than 102,400 bytes are left.

## LAN play's heap

NetGateApp's heap is 0x400000 and has 2,087,948 bytes free during the picks with an adapter (measured 2026-11-25).
LAN play's course select takes all but 64 KB of it as a heap of its own (`scene_load` in `src/lan_scene.c`):
`courseselect.arc` is 792 KB and `mapselect.arc` 172 KB, plus the scene and our pages.

## Keep heap

`ResMgr`'s keep heap holds `MRAM.arc` (with `race2d.arc`) and our overlay `mkddu/ultra.arc` for the whole game.
`dol_patch.py` sets its size in steps of 64 KB: at least `SKINS_ROOM` for the skins (see "Skins" in
`docs/screens.md`) plus the overlay's size, and the skins also get the rest of the last step. The course heap is
separate (see "How a course loads" in `docs/game.md`).

The `/item` folder in `MRAM.arc` (`ITEMS_ROOM`, 464,032 bytes: the item and Lakitu models) is kept out of the keep
heap, which is that much smaller. Only races use those files, so `src/mram.c` moves them to ARAM when the
archive is mounted. When a `RaceApp` starts (`race_app_ex`, which also covers the award ceremony, the staff roll and
the title's demo races) they are loaded into the App heap beside the race heap, and freed when it ends. Outside a race
their entries point at 0x7F000000, so any use crashes. This gives the menus about 456 KB more room without taking any
from races. Deluxe swaps out `/item` and `/objects` in its menus the same way, and during a race also the karts that
aren't racing. More skins would need that kart swap.

## ARAM

The audio uses 0xA20000 of the 16 MB. The rest is the ARAM heap, which holds `ARAM.arc` (5.6 MB) and `/item`, with
85,152 bytes free after both, in one block (`--mem` prints it).

## The save

Ultra is `GM4EJ8`, so it has its own save. A retail save moves to Ultra by changing the first 6 bytes of its `.gci`.
"The save" in `docs/menu.md` describes how the settings are stored.
