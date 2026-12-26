# Ideas

Features not built yet that are worth building, most worthwhile first. Game facts and addresses are in `game.md`.

## Game modes

A mode has to make the same decisions on every console, from the race frame and the random of `reset_item_random`. The
hooks to build on are `item_watch_ex`, `rigid_reflection_ex`, `max_speed_ex`, `check_rank_ex`, `force_goal`,
`race_end_ex`, the balloon hooks, `calc_slot_ex`, `draw_race_ex` and the teams of `battle/teams.c`.

1. Versus points over a series: a standings table after every Versus race with Grand Prix points
   (`SequenceInfo::RANKPOINT`), kept in `STATE` until SELECT MODE, with a final table and team sums. It needs no new
   hooks. A knockout variant drops the last player after every race, like CTGP-R's Knockout Mode and Mario Kart World's
   Knockout Tour. LAN has no Grand Prix, so this gives LAN races something to play for.
2. Balloon Battle on the clock. Every balloon taken is a point, nobody is out and the most points win. The end is a
   `CALL_HOOK` on the `bl` in `RaceDirector::checkRaceEnd` at 0x801A0720, as `balloon_battle_end_ex` has.
3. Item Rain (CTGP-R, Retro Rewind), with items falling near the leaders through `ItemObjMgr::occurItem`.
4. Renegade Roundup (Mario Kart 8 Deluxe), below.
5. Players who are out in knockout, countdown or balloon race drive on as bomb karts, as in Balloon Battle
   (`battle/battle.c`). `vanish` and `force_goal` in `modes/modes.c` take the kart out, and the game drives a kart that
   has reached the goal, so the kart has to stay in the race while leaving the ranking.
6. Smaller ones are Shine Runners (`GeoRabbitMark` is one object, so several Shines is new work) and Double Frenzy.

Not worth it: capture the flag, Battle Race with lives, Coin Runners (no coin model), anything single player, and extra
character slots. The roster is fixed in `KartInfo::SCharDB`, and a skin can replace a character.

### Renegade Roundup

Cops catch robbers by a bump (in `rigid_reflection_ex`) and send them to a jail. A free robber frees everyone there by
driving up to it. It would be built on Balloon Battle with the teams of `teams.c`. The jail can start at a start point,
the only spot every stage has on the ground with a direction. A kart gets there like Pipe Plaza's pipe (`game.md`), with
the cameras snapped by `KartCam::DoResetInit` (0x8029EFDC). Lakitu's rescue can start a second rescue.

## Rules and settings

- Random characters and karts every race, from AdolescentSeagull's Character and Kart Randomiser
  (scrapbox.io/mkddp/gecko_code). `add_cpu` and `taken_characters` in `battle/cpus.c` already pick free ones. For
  LAN, roll from `mRandomSeed` at the start of the race.
- Rules from Ralf's codes (scrapbox.io/mkddp/AR_Code, NTSC-U, check every address against our disc). Item boxes that
  come back right away or never (`GeoItemBox::sInactiveTime`, one byte, 60). Course hazards off, or wild with faster
  Thwomps, traffic and tornadoes. A top-down or far camera, hooked where `look_back.c` hooks `KartCam::DoCameraMode`;
  cameras are local, so LAN is fine.
- A custom item set with every item on or off, like Mario Kart 8 Deluxe's custom items.
  `ITEM_KINDS` and the `FRANTIC` path in `race/items.c` already draw from a list, so the work is a page of toggles.
- Auto accelerate per player, for kids and new players. Holding A goes in `pad_expand_ex` before the pad is packed, so
  LAN sends it like a real press. Where the toggle goes is open, maybe a button on the character select.

## Items and driving

A new item kind isn't possible, so `calc_slot_ex` gives an existing kind and our code does what happens on use. Thunder
Cloud, POW Block, Blooper, Mega Mushroom and the banana bunch can all be made that way from the building blocks in
`game.md`. Mini-turbo levels would hook `lhz r0,0x5A0(r30)` at 0x802ABD1C (`mMTBoostMax`).

## Bots

The bots don't let go of A before a sharp corner, step aside for karts that aren't the target, dodge items, or drop
bananas in a turn or by an item box. SuperTuxKart's `arena_ai.cpp` and Ring Racers' `k_bot.cpp` do these, but both are
GPL, so we can only take ideas from them. N64 Big Donut's rim and Wii Block Plaza's central block can't be reached on
the map.

digdat0's MKDD_SP_BattleMode (MIT, `ultra.sh reference` puts it in `reference/sp-battle-mode`) plays a battle of one
player and seven CPUs. It lets the game's own CPUs drive route networks drawn per stage (`routes/`, made from the
collision by `tools/battle_routes.py`), so it has no bots on a stage without routes, where ours find their way on any
stage. It fixes the balloon color and `BombStart2D` with one screen as Ultra does. Eight karts and the missing starts
come from it (`docs/battle.md`). Still worth taking:

1. Bob-omb Blast to more than four hits (4 to 20), with the score shown as SCORE x/y in the stars' place.

## LAN play

1. Online play through Dolphin. `geckokit/geckokit/dolphin/lan.py` takes host:port, so a hub on a server would do for a
   ping up to about 20 ms. It is untested over the internet. XLink Kai tunnels the Broadband Adapter of a real
   GameCube and of Dolphin (teamxlink.co.uk), which needs no code from us.
2. One frame more of input delay as a setting, by changing words in `adjustFrame`, `progressReadData` and
   `appendPadData`.
3. Skins in LAN play. `lan_start_ex` calls `original_skins()`, since every console has to load the same skins. A skin
   could be a fourth pick on the LAN picks screen (`s_picks` in `lan.c`), with one skin per character.
4. More than two teams for 6 to 8 players, like Retro Rewind's Extended Teams. `teammates()` already compares a team
   id, but `set_teams`, the colors and the team faces assume red and blue.
5. A hash of the kart positions per frame in each Dolphin's log in `ultra.sh lantest`, to find a desync.

## The screens and the build

- A `.blo` over the Ultra menu, as Double Dash Deluxe does it. `ultra/scrn.py` can't write PIC2 with MAT1 or any
  animation file. The addresses are in `game.md`.
- Swapping `MRAM.arc` to ARAM (DDD's `ArchiveSwapper.cc`) would free 384 to 448 KB of main RAM, if a heap gets
  tight.

## Crash reports on the SD card

Writing crash reports to `mkddu/crash.bin` on the card is an idea on hold. Courses are read from the card through
Swiss's own driver (`docs/custom-courses.md`); the notes below are about writing to the card under Swiss directly.

Under Swiss the only way to the card is the real DI registers, which Swiss drives from its DI interrupt at the same time
(`patches/gcloader/gcloader.c`). With interrupts off, we can only use an idle DI (DI[7] bit 0 clear, no TCINT in DI[0]),
for one short polled read, and then put the masks back. Prove this on hardware first. On an SD Gecko or SD2SP2 that
Swiss runs from, the card can't be touched at all.

DVDLowRead+4 (0x800AAC60) tells the loaders apart. It is `0x3CE0CC00` in retail, `0x3CE00C00` under Swiss and
`0x3CE0D302` under Nintendont.

A course would come from a virtual tail of the disc above 0x60000000, as in DDD, served from the card in the DVD
functions of "How a course loads" in `game.md`, on a thread of ours.
