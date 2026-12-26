# Driving

`docs/menu.md` lists the settings.

## Slipstream

A kart right behind another one charges, and after a second and a half it gets a boost to mushroom speed, as in Mario
Kart Wii. Every kart has it except in Time Trials. `src/race/slipstream.c` ports `KartMove::updateSlipstream`, and its
header has the rules. The zone is behind the direction the kart ahead is driving, which in a drift is well off where
its nose points. Wii uses that driving direction too (`mDir` in `KartMove`, the body's front without the drift angle).
The values are checked against the PAL game at 0x80586FA8: 1000 back (926 here, scaled by the difference in kart
speed between the games), a cosine of 0.982 behind a kart (0.99 behind a bike), both karts at half their top speed or
more, and 90 frames to charge.

Each kart checks every 12 race frames. Race frames stand still during a pause and are the same in a replay. The boost
raises the speed limit after `KartStrat::DoSpeedCrl` (`DoComSpeedCrl` for CPUs). Going through
`KartStrat::DashSpeedCtrl` like a mushroom would add the whole velocity again and double the speed.

## Hop and tricks

As in Mario Kart Wii, R or L hops and the drift starts on landing. R or L as the kart leaves a ramp, a big bump or a
ledge does a trick, with a boost on landing. Only players have it, and not in Time Trials, since the ghosts replay the
pads. The code is in `src/race/tricks.c`.

- `drift_hop_ex` on `KartGame::DoWarmUpRoll` hops the kart and leaves the drift to the game on landing.
- On a bump or ledge, the press that hopped only counts for a trick with the stick near the middle (`HOP_STEERS`).
  Otherwise a hop into a drift over a crest would trick unasked. A press in the air always counts.
- A bump tricks once the game sees a jump (`REAL_JUMP`) and the kart is `TRICK_BUMP` above the ground. That is more
  than the jump's own 150, since a hop at any small hill or stair would trick otherwise. A ledge tricks when the
  ground is `TRICK_DROP` below the falling kart, a fall of about 20 frames, so the stunt is finishing as it lands.
- The trick only turns the drawn kart. `trick_disp_ex` turns its matrix and `kart_disp_ex` puts it back after
  `KartDisp::MakeKartDisp`, because `KartBody::CheckVertexReflection` places the next frame's collision points with it.

## Hold items

As in Mario Kart 64 and Wii, holding X or Y keeps a banana, shell or egg behind the kart, where it blocks a hit, and
letting go uses it. Three shells circle the kart. The code is in `src/race/hold_items.c`, with an overview in its
header.

- `hold_buttons` (called from `pad_expand_ex`, so replays and LAN play have it) hides X and Y while held and gives the
  press on release. A hold doesn't change during a pause, or a release there would throw at a different moment in the
  replay.
- To the game the item stays in the hand. `item_univ_ex` moves it behind the kart right after its `doUniv`, and it
  collides as a thrown item. The game breaks any two shells that touch, so `item_hit_ex` skips a kart's own held and
  circling shells.

## 200cc

200cc is Robichu's code from MKDD Plus and replaces Mirror, which becomes a rule for every class. Only in a 200cc race
does `race_start_ex` set the speed multiplier, the cap and the item speeds (`set_speeds` in `src/fixes.c`). The values
match Ralf's table on gc-forever. The faster traffic isn't ported. 200cc runs at Mirror's level, so
`unlock_everything` writes cristian64's Everything Unlocked (Fixed) value every frame.

## Kart stats

`draw_kart_stats` in `src/menus/character_select.c` adds offroad, mini-turbo and handling to the game's three stats on
the character select, read from the kart's `.set` in `MRAM.arc` and shown as one to five stars.
