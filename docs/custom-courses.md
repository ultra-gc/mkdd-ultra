# Custom courses

A player can add course packages, the ZIPs mkdd.org has, without a new build. They show in the CUSTOM tab of the
course and stage lists (`menus/list.c`) in Versus, Time Trials and battles. Race courses also show as cups on CUSTOM
pages of the cup select in Versus, Grand Prix and Time Trials, and stages on CUSTOM pages of the stage select. LAN play
has the CUSTOM pages too. The tab's last row says where the ZIPs go and whether a card was read. The code is in
`ultra/src/custom/`, and the card reading in `ultra/src/storage/`.

## Where the ZIPs come from

| Source | Code | For |
|---|---|---|
| `mkddu/courses/*.zip` on an SD card, or the folders they unpack to | `sd_adapter.c`, `fat.c` | a GameCube with an SD Gecko or SD2SP2 |
| the same, on a card Swiss reads during the game | `swiss.c`, `fat.c` | Swiss on an SD Gecko, SD2SP2 or GC Loader |
| the same, on boot.dol's card in a GC Loader | `gc_loader.c`, `fat.c` | boot.dol started by Swiss on a GC Loader |
| `mkddu/courses.pak` on the disc | `pak.c` | everyone: Dolphin, Nintendont, a drive emulator, a console |
| `mkddu/courses/*.pak` on the card, the first seven it lists | `pak.c` | packs of cups someone else made |

The game reads the paks and the card's folder at boot and lists the courses of all of them. Under the list's preview a
course or stage shows its page's label in small (`draw_page_chip`), and a course also its length and difficulty when a
pack's ini has them. The courses screen behind X in the Ultra menu (`credits.c`) lists the packs per source, the first
skipped ZIPs and why they were skipped (`custom_package` returns a `SKIP_*`), the number of ZIPs, the scan time, the
card speed and the pages code that LAN play compares.

A source is the card's folder (0) or a pak (`s_paks`: the disc's first, then the card's by file name). A course shows
once, from the first source that has it: the disc's pak, then the card's paks, then the folder. A later pack's ini can
still put it in a cup or on a stage page (`custom_double`), and it then loads from the first source. Two ZIPs hold the
same course when their `track.arc` has the same checksum and size in the ZIP's directory (`crc` and `size` of a
`CustomCourse`). Folders and files in `files.c` know which source they belong to, and the code above them only reads
files. All reads run on the game's lo task, which the game's memory card code also uses.

- `sd_adapter.c` is an SPI driver on the EXI ports. A port with a memory card or a network adapter is left alone.
- One card is read (`s_disk` in `fat.c`): boot.dol's card when boot.dol started the game from one, otherwise the first
  of the Wii's slot, an SD card of its own and the card Swiss boots the game from that has `mkddu` (`files_mount`).
  Each kind of card has an opener that fills in `s_disk`, so supporting another kind is one more opener in
  `DISK_OPENERS`. The card is mounted for the scan, or earlier when the game needs one of our files that the disc
  doesn't have (`src/storage/content.c`). Other threads queue those reads on the lo task and wait.
- `disc_window.c` maps card reads to disc reads in a window past the end of the disc, so they queue with the game's
  own.
- `swiss.c` doesn't touch the card. It adds the window to a copy of Swiss's list of disc fragments, and Swiss's own
  driver serves the reads. Swiss gets its own list back after every read and before a reset. The window takes the
  device of a fragment that Swiss reads by sector itself: the disc on a card over EXI, or a patch file (device 1),
  which on a GC Loader is on its card. That needs Swiss's patches on the GC Loader's card. `swiss_reads` checks two
  sectors through the window against the disc before the card is used.
- `gc_loader.c` serves the window on a GC Loader: a hook in the SDK's `Read` sends the GC Loader's sector read for it,
  and the sector writes past it, which the virtual memory card (`memory_card.c`) uses when the firmware writes.
- A pak is a header with the format's version and the pak's size, an index, and the ZIPs unchanged
  (`ultra/course_pak.py`). A pak of another version, or a truncated one, is skipped. The disc's pak is the disc's last
  file (`disc_order.txt`), so the site's patcher puts courses in an ISO by writing a new pak in its place. A normal
  build has the Retro Pack in it, `ULTRA_NO_PACK=1` an empty one, and `ULTRA_CUSTOM_COURSES=<folder> ./ultra.sh build`
  that folder's ZIPs.
- A pak's last file may be `scan`: copies of the bytes the scan reads of each ZIP (its end, its list of files, and the
  start of `trackinfo.ini`, `minimap.json` and `track.arc`). With it the scan reads a pak front to back
  (`pak_scan_file` in `pak.c`): 110 ZIPs on the disc take 2 seconds in Dolphin instead of 14, and the title screen
  waits for the scan. A read that no piece covers goes to the ZIP, and a race only loads the archive the scan saw
  (`custom_mount`). The scan reads one ZIP per turn of the lo task, so the game's own loads go on between them.
- The file before it may be `previews`: a slot of 23584 bytes for each file of the pak up to its last ZIP. A slot holds
  the ZIP's preview as CMPR in the size the cup select shows it (or the stage select, for a stage), or zeros when there
  is none. A select screen reads a slot in one go (`pak_preview`), which takes 1 to 5 frames in Dolphin against 10 to
  19 for the ZIP's own picture. A slot that doesn't hold such a picture leaves it to the ZIP. A pak with an ini has its
  ZIPs in the order the ini lists them, so the six stages of a stage page are consecutive files and the stage select
  reads their slots in one go and shows them together (`row_stage_pictures`). Stages that aren't consecutive load one
  at a time.
- Cup icons go after the ZIPs, so they need no slot.
- `course_pak.py` writes the scan and previews files, and the site's patcher writes the same (`scanPart`,
  `previewSlot` in its `course-pak.js`). The build uses a ZIP's preview as the slot when it already is that picture, as
  the Retro Pack's are. The site makes it from any preview the game reads (`pictureFit`, the game's `picture_fit`).

The Swiss window works on a console with a GC Loader: courses load from its card and their music plays without
stutter, deflated or stored. The SD driver and the window on a card over EXI are untested on hardware. A debug build
shows on the title screen what each port and Swiss answered (`disk_report`). Upstream Dolphin has no SD card for a
GameCube game; `tests/dolphin_test.py --custom-card` uses our Mac build of Dolphin, which has one.

## A package

`package.c` reads a ZIP at boot (`custom_scan` in `courses.c`, at most 200): `trackinfo.ini` for the name and author,
`minimap.json`, `replaces` for the course it replaces, and the start of `track.arc` for the course its files are named
for (`luigi_course.bol`). A package plays in the replaced course's slot, so everything the game ties to a course
(tilting, music, the minimap's code) fits without extra work. The track patcher also uses `replaces` and renames the
files. Ultra keeps their names, and `course_files_name` in `load.c` makes the game ask for them by those names
(`files_slot` of a `CustomCourse`). `replaces` may leave out up to four letters of the course's name, since packages
write BOWSER CASTLE and DINO JUNGLE (`named_slot`). Without a course of that name, or with a stage's name on a race course, the
files' course is the slot. A package with `code_patches`, or with an archive bigger than the course heap, is skipped.

At a race `load.c` mounts `track.arc` from memory (`track_mp.arc` in split screen), takes the name picture
(`track_big_logo.bti`) from `course_images/`, and sets the minimap. The select screens show the package's
`track_image.bti`. Packages have it as CMPR, RGB565, RGB5A3 or paletted, and `picture.c` scales it to the game's size
and packs it as CMPR: 256 by 184 on the cup select and 192 by 136 on a stage page. The file is read into 96 KB of the
select scene's heap (`s_picture_work`), since the system heap has no room for it after a race with a custom song.
`songs.c` plays `lap_music_normal.ast` and `lap_music_fast.ast` straight from the ZIP: the course's two streams get
made-up entries, and the game's stream reads come here. A package with only one of the two plays it on both laps. A
deflated song unpacks through a window (`zip_read_at`), so it costs about 74 KB of the system heap per song, a stored
one about 38 KB.

A package that can't be read at the race, doesn't fit or is damaged leaves the race to the course it replaces.

## Unpacked packages

On a card a package may also be the folder its ZIP unpacks to: a folder with `trackinfo.ini`, in `mkddu/courses` or
in a cup's folder there. `folder_next` returns it as one name (`unpacked` in `CustomFolder`), and a `Package` in
`package.c` is a ZIP or such a folder, so the scan, the race, the songs and the pictures read both the same way
(`package_entry`). A file in a folder is plain stored data, so it needs no unpacking and a song streams straight from
its `.ast`. A ZIP unpacked with a folder around its files, as Windows' "Extract all" does, becomes a cup with that
folder's name and one course. Hidden folders (those starting with a dot) and `__MACOSX` are skipped.

A file in a folder has no CRC, and reading all of `track.arc` during the scan takes a second or two over SPI. So an
unpacked course's key (`crc` of its `CustomCourse`) is `track.arc`'s date combined with the CRC of its first 8 KB,
which hold the archive's file names and sizes (`package_key`). As a result the same course as a ZIP and as a folder
counts as two courses with their own records, and the LAN code (`custom_pages_code`) can miss an edit that keeps the
archive's size and date.

## Cups

A folder in `mkddu/courses` is a cup with the folder's name: `folder_next` in `files.c` returns its ZIPs as
`<folder>/<file>`. In a pak a ZIP is `<cup>/<file>` or `<page>/<cup>/<file>`, matching how `ULTRA_CUSTOM_COURSES`
has it in folders. `custom_cups_fill` in `cups.c` makes the cups (`CustomCup`) in this order: the packs' inis first,
then each pak's courses that no ini has, in the pak's order, then the card's folder (its folders' cups by name, then
the loose ZIPs four to a cup by name). More than four courses with one cup name make more cups of that name. The
game's cup name is printed over with the folder's.

The cup select shows up to four cups with the same pack and page name on a page (`custom_page_cup`), on CUSTOM pages
after the game's own (`custom_page` in `menus/pages.c`), each page in the next of five colors. A page without a name
is CUSTOM plus a number. Versus has every cup, a Grand Prix only the cups with four courses (`whole`), and the All-Cup
Tour shows on a page with four of those. LAN play has every cup, even though its races are Grand Prix races to the
game (`whole_cups`).

A pack's cup with an `icon` shows it in place of the game's mushroom, flower, star or crown. The icon's file name in
the ini is resolved to the file's place in its source at boot (`pack_file` in `cups.c`). A page's icons are read after
its preview, in one go on the lo task (`custom_icons_task` in `load.c`), into `s_picture_work`. They show along with
the page's names when the page turns (`show_cup_icons` in `menus/cup_select.c`), which waits on its edge for them as
it does for a preview. Entering the screen on such a page, a cup with an icon shows none until it is read, a few
frames into the cups' entry animation. The other pages and cups get the game's textures back.

To the game, a CUSTOM page's cups are its own: it asks for `mCourseData[cup * 4 + course]` in six places, and
`cup_course_ex` in `menus/cup_select.c` loads the custom course in that place instead, as the course it replaces. So
points, standings and the award ceremony are the game's. A cup's result is saved as the result of the game's cup in
that place.

## Time Trials

The game keeps a course's five times, its best lap and its ghost by the course's slot, which a custom course shares
with the course it replaces. `menus/records.c` keeps a best time and a best lap for each custom course in the Ultra
save (`docs/menu.md`), up to 200 of them, keyed by the `track.arc` checksum. When the list is full, the course driven
longest ago is dropped. The game's record calls come here (`record_key`), so the cup select, the list and the result
screen show these records. Ranks 2 to 5 stay empty.

The ghost in memory only races on the course it was driven on (`ghost_key`). A memory card's ghost file can't say which
course of a slot it belongs to, so the menu after the race has no SAVE GHOST for a retro or custom course, and a ghost
loaded from a card belongs to the game's own course. A package's `staffghost.ght` is its staff ghost, read at the race;
a package without one has none. The game's flag for a beaten staff ghost is still per slot.

## A pack's ini

An ini next to the ZIPs, in a pak or in `mkddu/courses`, is a pack: it lists its cups and stages in order, on pages
with the pack's name, and what to show for each course. A source's inis are read in file name order. `pack_line` in
`ini.c` reads the lines and `pack_read` in `cups.c` uses them.

```ini
[pack]
name = My Pack
version = 1.1
format = 1

[cup Shell Cup]
icon = shell-cup.bti
donut-plains-2.zip
peach-circuit.zip

[battle]
block-fort.zip

[course donut-plains-2.zip]
name = Donut Plains 2
author = Someone
console = SNES
length = short
difficulty = easy
```

- The pack's `name` is its pages' name, with a number when the pack has more than four cups or six stages. A pack
  without one goes on CUSTOM pages. More than four courses in a cup make another cup of that name.
- The pack's `version` shows after its name in the course pack overview (X on the Settings page): up to four digits
  and dots, like `1.0` or `1.12`. A pack without one, or with anything else, shows as 1.0. The Retro Pack's version is
  `PACK_VERSION` in `ultra/retro_pack.py`, separate from Ultra's.
- In a `[cup]` or `[battle]` section, a line without `=` is a ZIP, named relative to the ini's folder, in any case. A
  race course in a `[battle]` or a stage in a `[cup]` is skipped, and so is a ZIP the game didn't accept.
- A `[cup]`'s `icon` is a file of the pack, named relative to the ini's folder, in any case. It replaces the game's
  icon on the cup select for every cup of that name in the pack. The first `icon` for a name counts. The file is a BTI
  that the game shows unchanged, 4640 bytes: 96 by 96 CMPR, with its pixels right after the 32 byte header and clear
  pixels in CMPR's three-color blocks. Anything else, or a missing file, leaves the game's icon. The All-Cup Tour keeps
  the game's. The site's Pack Maker makes these icons (`iconBytes` in its `course-pak.js`).
- A `[course]` section changes what shows for a ZIP: `name` (a console before it counts as the console), `author`,
  `console`, and `length` (`short`, `medium`, `long`) and `difficulty` (`easy`, `medium`, `hard`), which the cup select
  shows on the preview. The author shows over the race intro. `music` names a ZIP in the same source whose songs the
  course plays instead of its own, so courses that share songs only need them once. Other keys are skipped, such as
  `preview`: the site's Pack Maker puts a player's own preview for a course in the pak's previews, which the game reads
  before the ZIP's, and keeps it as that file in the pak so the pack can be opened again.
- A ZIP may be in several cups and packs, as long as there are no more cups and stage pages than courses. A ZIP that
  no ini lists goes in the cups and pages of its folder, after the packs.
- Lines starting with `#`, unknown keys and the lines of unknown sections are skipped. For a key given twice in a
  `[course]`, the last one counts.
- `custom = no` in `[pack]` keeps the pack's courses out of the list's CUSTOM tab, which is for a player's own courses;
  they stay in their consoles' tabs and in ALL. The Retro Pack has it, and so does every pack from the site's Pack
  Maker, along with `made = pack maker`, which the game skips and the Pack Maker uses to recognize its packs. A course
  that another pack also has stays in the tab.
- A `format` other than 1 ends the ini at that line, with the name applying to what follows, so `[pack]` goes first.
- An ini is at most 32 KB, and the game reads 16 of them in total. `course_pak.py` puts an ini in a pak unchanged and
  refuses a ZIP whose name it would have to shorten. The site's Pack Maker writes one (`packFiles` in its
  `course-pak.js`) for the pack built on its board, into a pak to save for a card or to hand to the site's patcher.
  The patcher only takes paks (`pakFiles`, `pakBeside`): their files go on the disc unchanged, an ini under another
  name when two have the same name, and a ZIP that an earlier pack has only once.
- The site's patcher stores a ZIP's songs as ADPCM at 32 kHz, as `ultra/music.py` does for the Retro Pack
  (`songAdpcm` in its `course-music.js`). PCM as the packages have it is five times the data and a fifth of the play
  time per stream block, which a card read over SPI on the lo task can't always keep up with. The music then pauses
  until the stream has blocks again.

## Stage pages

The stage select has the custom stages on CUSTOM pages after the disc's, in a battle on its own. A page is a
`CustomCup` with `stages` set and up to six of them (`custom_page_stage` in `cups.c`): either the `[battle]` stages
of a pack's ini, with the pack's name, or the stages of one source and folder, with the folder's name. A stage's
folder is its ZIP's innermost one. The order is the same as for cups: the packs, then each pak's other stages in the
pak's order, then the card's folders by name and its loose stages by name. The places fill as the game's six do, down
the columns.

To the game, a CUSTOM page's stages are its own six: `stage_course_ex` in `menus/stage_select.c` loads the custom stage
in the place the game asks for. A stage's picture is black until it is read from its package, one stage at a time
(`custom_stage_pictures`); A and B wait for that, as they do for every read. The places past a page's last stage are
hidden and the cursor skips them: the stick to the right turns the page, and the random pick stays on the page's
stages. Closing the list on a custom stage goes to its page.

## The Retro Pack

The 80 retro courses and 30 stages (`RETRO` in `ultra/pages.py`) form a pack, the Retro Pack, so the disc has no pages
of its own besides the game's. The build writes it to `build/ultra/retro-pack` (`ultra/retro_pack.py`): a ZIP per
package with the build's ADPCM music, and `retro.ini` with the cups and stages and each course's name, author,
console, length and difficulty. A ZIP leaves out what the game doesn't need. Of the pictures it keeps the name logo
and the preview, as CMPR in the select screen's size, which the game shows without packing it (11 frames in Dolphin
instead of up to 19). It has no `track_mp.arc` when that is identical to `track.arc`, and songs that several courses
share are only in the first one's ZIP. The pack is about 430 MB.

`./ultra.sh build` puts the pack on the disc as its pak, on pages RETRO 1 to 5. `./ultra.sh pack` writes it as a file
of its own, `build/Mario Kart Double Dash Ultra Retro Pack v<version>.pak`, for `mkddu/courses` on a card and for a
release. A release is built with `ULTRA_NO_PACK=1`, which leaves the disc's pak empty: its patch has no courses, the
pak is uploaded next to it, and the site's patcher puts it on the disc unless the player leaves it out.

## LAN play

After the character select every console shows the game's course select, or its stage select for a battle, with its
pages, as MKDD Extender does (`scene_go_on` in `lan_scene.c`). SequenceApp, which creates these scenes, doesn't exist in
LAN play, so every console sleeps (`NetGameMgr::sleep`), creates a SceneFactory and the scene in a heap of its own inside
NetGateApp's, and wakes up. The scene's calc only runs until the scene closes, before it would continue through
SequenceApp, and reads console 1's first pad, the same on every console; so do L and R and the roulettes
(`roulette_random`). Previews and icons don't hold up A, B or the page's animation there, since every console reads
them at its own pace, and the heap is freed once no read is left. Where the game loads its course, the custom course in
that place loads as the course it replaces (`lan_course_ex`), and a place the page leaves empty is the game's own
course. The course list behind X only has the custom courses that are on CUSTOM pages (`listed_in_lan`), so it is the
same on consoles with the same paks.

The consoles only send each other their pads, so each loads the course its own paks have in that place. With different
paks the races differ and the game ends the session. While the consoles enter, LAN Entry shows a code for what is on the
CUSTOM pages (`custom_pages_code`): the same code on every console means the same courses. The `lantest` specs `course`,
`course_back`, `pak`, `pak_list`, `pak_battle`, `quit_custom` and `short_cup` cover this ("Testing LAN play" in
`docs/build.md`).

## Tests

`./ultra.sh packages` (`tests/package_rules.py`) checks the site's check of a ZIP, the pak it writes and the previews it
makes against the game's and the build's. `ultra/unit/pak_test.c` reads a pak through checks of what a console's drive
accepts. `zip_test.c` covers a whole package, damaged ZIPs, the texts, a picture's formats and a song read at a stream's
offsets.

`dolphin_test.py --custom <index>` races a custom course, with `--music` for its song. With `--custom-card` on an
`ULTRA_CUSTOM_COURSES` build both sources are present (`tests/card_image.py` also takes folders and paks). `--page F`
is the first CUSTOM page: a Grand Prix on its `--cup`, and with `--whole-cup` through the award ceremony.
`--time-trial` with `--follow <line>` drives a Time Trial to the finish, and `--keep-user` keeps the memory card for a
second run. `--trace <variable>` logs every change of a variable with its field, to time a read.
