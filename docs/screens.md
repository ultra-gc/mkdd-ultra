# Screens

The screens outside a race. The Ultra menu has its own doc, `docs/menu.md`.

## The title screen

`title_plate` in `ultra/menus.py` cuts Nintendo's artwork (`ultra/art/title_wallpaper.webp`) into one CMPR plate, which
`draw_title_plate` in `src/menus/title.c` draws rotated. CMPR goes through our own encoder in
`geckokit/geckokit/graphics/gx.py`, which blends 5/8 and 3/8 like the GameCube instead of DXT1's 2/3 and 1/3.

Dolphin keeps these screens at 4:3 until 3D shows, so `dolphin/GM4EJ8.ini` sets
`WidescreenHeuristicTransitionThreshold = 1`.

## Course pages

The game has 16 race courses and 6 battle stages. They form the first page of the cup select and of the stage select,
ORIGINAL. After it come the CUSTOM pages with the custom courses' cups and the custom stages, six to a page
(`docs/custom-courses.md`). The retro courses are such a pack, the Retro Pack, on the pages RETRO 1 to 5. A test's
slot A01 to E22 is a course on one of those five pages: 16 courses and then 6 stages each.

R and L, or the stick past the end of a row, turn the page. R and L held together are the game's random pick, so a
page only turns once one of them is held alone for 4 frames.

`custom_page` in `src/menus/pages.c` is the page a select screen shows, and `set_page` turns to one. A course on a
CUSTOM page plays as the course it replaces, with its own minimap and music, and the game's own come back afterwards.
`pages.h`, which `dol_patch.py` generates from the DOL and `build/ultra/stats.json`, has the game's minimaps. The
game's previews are in `courseselect.arc` and `mapselect.arc`. A custom course's preview is read over the picture of
its place, and the game's own is read back from the archive on the disc.

## Course names in the menus

The game has its course names only as IA4 pictures in the archives. `print_label` in `src/menus/labels.c` prints over
those, so the panes and animations stay the game's. `COURSE_NAMES` in the generated `names.h` (from `pages.py`) has the
name, maker and console of every course. The letters are Super [Mario] Script 3. `ultra/font.py` draws the characters
the names use into `mkddu/font.bin`, measured to match the game's labels (`GLYPH_ADVANCE` in the generated `font.h`).
The course and stage selects read it into their heap when they are created, so the letters take no room in the DOL. A
name wider than 232 pixels is squeezed.

## The course list

X on the cup select switches to a list per console and a list of all courses from A to Z; the stage select opens the
same list with X or Y. The list is the game's track-picking state without the cups. The course under the cursor is
always the current page, cup and course (`list_aim` in `src/menus/list.c`), so A, B and the race work as they do from
the cups.

`ultra/course_stats.py` measures length and difficulty during the build. Difficulty is a weighted sum of ranks over all
courses: 35% for how often the road ends in a drop without a wall or off-road first, 20% for how much of it bends
sharper than a radius of 4000, and 15% each for how narrow it is, how steep its steepest tenth is and how many hazards
are within 4000 of the route. The weights are set by hand, since fitted weights did worse on courses outside the fit.

## Skins

`MRAM.arc` stays whole in `ResMgr`'s keep heap, so a skin can't load beside the original. `ultra/skins.py` writes an
index and then the skins' files to `mkddu/skins.bin`, and `src/menus/skins.c` reads the picked skin over that kart's
or character's files in `MRAM.arc`. Every kart that uses those files shows the skin. Each file a skin changes gets a
slot the size of its biggest version: `src/mram.c` reads the index into the keep heap and grows `MRAM.arc` when the
game mounts it (`mram_mount`). `dol_patch.py` reserves at least `SKINS_ROOM` (`skins.py`) of the keep heap for the index
and the growth, plus the rest of its last 64 KB. Original files are read back from `MRAM.arc` on the disc. A file
with the original's size that is mostly the same, like a recolor, is stored as a list of changes (`file_entry` in
`skins.py`). Only a build can make the skins, so they are part of the build, in the ISO or in `boot.dol`. LAN play
uses the original karts and characters.

`skins.py` fixes what the mod tools get wrong (`original_scaling`, `root_sphere`). Only the files in a mod's kart or
character folder and its icons are used, so a mod that needs its own animations can't be included.

A character mod's `audio_waves` replace that character's voices (`ultra/voices.py`). The game keeps one of its three
voice banks in ARAM (SelectVoice before a race, Voice during it and CommendationVoice after it) and loads the next from
disc on every scene change. So `skin_voices.c` writes the skin's waves from `skins.bin` over the character's part of a
bank right after each load, before the game can play from it (`wave_arc_load_ex`), and X and Y write the loaded
SelectVoice bank again. In Voice and CommendationVoice the clips are packed whole and the load sets their places in the
bank's wave table. In SelectVoice, which X and Y rewrite while it is loaded, they keep the original's place and length.

## Credits

`CREDITS` in `src/menus/credits.c` is kept in line with `ultra/CREDITS.md` by hand.

The courses screen behind X on SETTINGS uses the same line drawing. It lists each source (DISC, then the card's port
from `SD_PORTS`) with its packs and the number of courses in their cups and stage pages, then the courses that aren't
in any ini, the skipped ZIPs and a few numbers from the scan (`docs/custom-courses.md`).

## LAN play

Every console has to race by the same rules and load the same course for a course ID, or the races drift apart. The
skins also have to match, since a held item sits by the kart's box. "LAN play" in `docs/game.md` describes
the netcode.

`lan_start_ex` starts every console with rules off, page 0, the original skins and LAN's own copies of the settings
that change the race. Only consoles on the same Ultra version link (`SERVER_NAME` in `dol_patch.py`). Anything a race
reads from a pad has to fit in the 2-byte network pad. The Tournament Edition fixes are in `src/lan.c`.

The LAN Ultra menu reads console 1's first pad, the same on every console, so all of them change on the same frame. It
takes the place of SELECT MODE: that screen opens the menu on its LAN page, whose first rows are SELECT MODE's game
mode, class, co-op and screens (`lan_mode` to `lan_screens`). Closing the menu hands them to the game through
`LANPlayInfo::saveInfo`, as SELECT MODE's OK does (`lan_select_mode_calc_ex`). The laps come from the menu's Laps row
and the course from the course select. On the other LAN screens Z opens the menu.

After LAN Entry every kart picks its driver, partner and kart on our own screen (`pick_calc`). Then every console shows
the game's course select, or its stage select for a battle, which console 1 drives ("LAN play" in
`docs/custom-courses.md`). B there goes back to the karts. B on a kart's first pick takes every console back to LAN
Entry (`LANEntry::start`) with the kart counts they entered (`lantest pick_back`). A console enters at most as many
karts as it has screens.

In a race, console 1 holding START lights up a hint's letters for a second and then ends the race for every console,
the same way a finished LAN race ends (`lan_race_calc`, `lantest quit`). Pause can't work in LAN play, since it reads
the console's own pad. A LAN race draws nothing until every console has built it, so the course demo's music and the
fade-in, which the game starts while building, wait for its first frame (`demo_music_ex`, `demo_fade_in`).

`ultra.sh lan` runs two Dolphins on the Broadband Adapter with `geckokit/geckokit/dolphin/lan.py` as the hub, for
playing by hand. `ultra.sh lantest` is the scripted test ("Testing LAN play" in `docs/build.md`). `lantest --wii <spec>`
runs both consoles through boot.dol in Wii mode, still on the Broadband Adapter. The Wii's own network (`src/wii_lan.c`)
isn't tested this way, since two Dolphins on one computer would share its address.

## The crash screen

Retail only shows its crash dump after A B X Y L R Z. `src/crash.c` shows a page at once, then the dump in Spleen 8x16
on A, with the version, the course and every Ultra menu row. A failed `ULTRA_ASSERT` ends up here. Dolphin doesn't
show it, since it is written straight into the XFB, and without MMU emulation a bad read or write passes. To check it,
read the XFB from Dolphin's memory.
