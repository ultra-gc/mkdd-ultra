# Ultra credits

The source for the credits. `src/menus/credits.c` (the credits in the Ultra menu) and the Credits section of the
site's `mkdd/index.html` follow it by hand. Courses come in packs, so the Ultra menu doesn't list their makers: a
course's maker shows over its race intro, from its package or its pack's ini. The makers of the Retro Pack's courses
are listed here and on the site.

## Who is credited

- Makers of the courses, stages and skins in the game, with their co-makers, as their package names them
  (`trackinfo.ini`, `modinfo.ini`, or the author field on mkdd.org).
- Authors of code in the game, copied or ported.
- Thanks for research and tools that a part of Ultra depends on, such as the Extender (our course pages follow its
  approach) and gc-c-kit (our build follows its approach). A single lookup doesn't count.

Not credited:
- ideas for game modes (countdown from CTGP-R, knockout, bob-omb tag);
- MKW-SP and Pulsar, used for an address table and a few field names while reading Mario Kart Wii;
- sources inside a package, which its maker credits: JoshhMarshh (DS Delfino Square music), DatHax and Frit (parts of
  3DS Mario Circuit and N64 Bowser's Castle), David Morse Music (SNES Donut Plains 3), Giratina31290 (the Plus v3.3
  mixes; of his 18, only the N64 Toad's Turnpike one is in the packages we use);
- tools that leave nothing in the game: Pillow, devkitPPC, LagoLunatic's `bti.py`, and RenolY2's track
  patcher and editor (mkdd-tracks only);
- the fonts: Exo 2 (OFL, rendered into images) and the font of the course names. Spleen is in the table below because
  its licence has to ship with the game;
- Nintendo's artwork.

Music comes with the courses and has no heading of its own.

## The list

**Ultra** by AsmGecko

**Thanks**
Double Dash Deluxe for the ideas behind the SD card version, the pause, 480p and LAN over a Wii's network. That1loser4
for MKDD Plus (in the Ultra menu, which has no list of course makers), cristian64 for MKDD Extender, AdolescentSeagull
for the course select in LAN play, RenolY2 for gc-c-kit and XAYRGA for jatast. The decompilations of Double Dash
(doldecomp), Mario Kart 64 and Mario Kart Wii, and vabold's Kinoko, for mapping out these games.

**Courses and battle stages**
That1loser4, who made most of them and the lineup of MKDD Plus on the first four pages, and Atlas, Bruh de la Boi,
Casini Loogi, Cherry, cristian64, Crow8028, Dan The Police, ExxitZero, Geras, GoombaNL, King Boo Gaming, Lucas101,
Majas de pic, Newgame+ LD, Pao yeez, Retrostyle12, Rex, riidefi, Sir LoLz, tarsa129, The Potato Guy, ThijsFire, Vodquik,
Yosh Fr and YoshiDude4, with the music that comes with them.

**Skins**
Crow8028, tarsa129, ThijsFire, M64, LuvrosIV, Insidious_NX, NGT, EZKSupernova, Some-Crappy-Edits, Whipinsnapper,
New Super Bowser World DX and Rain Weatherly, with Annn_Dhalia_Snfl, ordartz, RenolY2 and travixman. From mkdd.org and
GameBanana.

**Codes**
- Widescreen: Ralf and Kester
- CPU level: Ralf's AI codes
- 3 and 4 player Grand Prix: after AdolescentSeagull's 3 and 4 Karts in Grand Prix
- Demo Results Animation: AdolescentSeagull
- Everything unlocked: cristian64
- 200cc: Robichu
- LAN play: cristian64, stebler and AdolescentSeagull, as Pickpickles put them together in Tournament Edition
- P1 to P8 in LAN: Pickpickles

Thank you for playing!

## Sources

| Who | What | Where |
|---|---|---|
| track makers | the 110 courses | `pages.py`, `mods/tracks/*/trackinfo.ini` |
| GoombaNL | co-maker of Hyrule Castle | its `trackinfo.ini` |
| YoshiDude4 | the SNES Donut Plains 3 model ("Original Author" on mkdd.org) | its `trackinfo.ini` |
| Crow8028, King Boo Gaming | co-makers of N64 Bowser's Castle (King Bob-omb Gaming in its `trackinfo.ini`) | its `trackinfo.ini` |
| skin makers | the 37 skin mods | `skins.py`, `mods/skins/*/modinfo.ini` |
| Annn_Dhalia_Snfl | co-maker of Kirby | its `modinfo.ini` |
| ordartz, RenolY2 | co-makers of Maid Toadette (RenolY2 as Yoshi2) | its `modinfo.ini` |
| travixman | co-maker of the Sleigh Barrel Train | its `modinfo.ini` |
| Ralf and Kester | the 16:9 code | `src/widescreen.c` |
| Ralf | the AI codes behind CPU level | `src/battle/cpus.c` |
| AdolescentSeagull | the design of 3 and 4 Karts in Grand Prix, which ours follows, Demo Results Animation, four LAN codes, and the game's course and stage select in LAN play in MKDD Extender, whose approach ours follows | `src/grand_prix.c`, `src/race/results.c`, `src/lan.c` |
| cristian64 | Everything Unlocked (Fixed), three LAN codes | `src/fixes.c`, `src/lan.c` |
| stebler | fewer ARP probes in LAN | `src/lan.c` |
| Robichu | the 200cc values | `src/fixes.c` |
| Pickpickles | Tournament Edition, the source of the LAN codes, and its P1 to P8 code | `src/lan.c` |
| cristian64 | MKDD Extender: course pages, package layout on the disc and the game addresses behind it; early Ultra discs were built with it | `src/menus/pages.c`, `iso.py` |
| XAYRGA | jatast: the layout of our ADPCM music streams (each block's history, the loop frame), which `stream.write_adpcm` follows; early Ultra music was encoded with it | `geckokit/geckokit/audio/stream.py`, `music.py` |
| RenolY2 | gc-c-kit: early Ultra code was built with it, and `geckokit.code` follows its approach | `geckokit/geckokit/code/` |
| Frederic Cambus | Spleen 8x16, the crash screen font (BSD 2-clause; the site ships the notice as `spleen-license.txt`) | `geckokit/geckokit/graphics/fonts/`, `src/crash.c` |
| unknown (2010) | Super [Mario] Script 3, a fan-made font | `ultra/art/fonts/` |
| AsmGecko | the cats on the crash screen: AsmGecko's own, drawn from photos with image generation and traced to pixels | `ultra/art/kitties.png` |
| doldecomp | every symbol we hook | `src/game.h`, `src/game.ld` |
| Mario Kart 64 decompilation | hold items, bomb karts | `src/race/hold_items.c`, `src/battle/battle.c` |
| Mario Kart Wii decompilation, Kinoko | slipstream, hop and tricks | `src/race/slipstream.c`, `src/race/tricks.c` |
| SuperSamus | the 0x650000 race heap (Extender issue #31) | `dol_patch.py` |
| Double Dash Deluxe | the ideas behind the pause and 480p, behind course ZIPs from an SD card and behind LAN over a Wii's network, written from the game's own code (Deluxe is AGPL) | `src/race/pause.c`, `src/video.c`, `src/custom/`, `src/storage/`, `src/wii_lan.c` |
| ChaN | FatFs R0.16, which reads the SD card's FAT and exFAT (its own BSD-style license; fetched by `third-party.json`, not in git) | `src/storage/fat.c` |
| Swiss | the layout of its fragment list in memory, which the read through Swiss follows (Swiss is GPL; none of its code is here) | `src/storage/swiss.c` |
