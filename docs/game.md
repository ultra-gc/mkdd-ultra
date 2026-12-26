# How the game works

Facts about Double Dash that the decompilation doesn't cover. Addresses are retail USA; check one before a hook uses
it.

To convert the decompilation's PAL addresses to USA, add 0x30 for the item objects and 0x1C for `ItemObjSuc`. For the
kart add 0x24 (`KartBody`, `KartStrat`, `KartGame` up to `CheckBalloon`), and 0x3C from `KartGame::SetRank` through
`KartDisp`.

## Items

Kinds 0 to 15 are items, 16 is none, and 17 to 21 are the triple and stacked ones. About a dozen tables are sized by
that (`ItemObjMgr::mModel[16]`, `sMaxCreateItemNum`, `ItemHandOffsetParam.iop`, `Race2D::mItemName[31]` and more), so
a new kind isn't realistic. The pools cap how many items are out at once: `sMaxCreateItemNum` per kind, and
`sMaxMoveItemNum` moving.

| Building block | Where |
|---|---|
| Spin, half spin, lightning spin | `KartCrash::MakeSpin` 0x802C9710, `MakeHalfSpin` 0x802C9A34, `MakeThunderSpin` 0x802C9D20 |
| Tumbles, the bob-omb | `KartTumble::MakeKameTumble` 0x802C3D38, `MakeStarTumble` 0x802C4140, `KartCrash::MakeBombCrash` 0x802C8C40 |
| Freeze in an ice block, 90 frames | `KartCrash::MakeFreezeCrash` 0x802C9E70 |
| Drop held items | `KartItem::FallItem` 0x802BB3A4, `FallAllItem` 0x802BB710 |
| Shrink: 540 frames, to 0.5 in 30, a flag at +4; its loop does every kart but the user | `KartThunder::MakeThunder` 0x802C7EA8 |
| Flatten, 300 frames; without a Thwomp, state +0x15 has to be 2 | `KartDossin::MakeDossin` |
| Star, 450 frames, status bit 0x40000 | `KartStar::MakeStar` 0x802C79D0 |
| Boost of N frames | `KartGame::MakeMashDash` 0x802AD2F0, then N to `KartBody` +0x596 (80 for a mushroom) |
| Scale of the look only (body, wheels, shadow, riders; not the collision) | `KartBody` +0x568 |
| Hide a kart per screen; a held item hides with flag 0x80 at `ItemObj` +0x12C | `KartDrawer` +0x18, a bit per screen (`isHide(viewNo)`) |
| Put an item on the course | `ItemObjMgr::occurItem(kind, pos, vel)` 0x8020929C |
| Steal the item in another rider's hand (it flies over, state 5) | `ItemObjMgr::robRivalOfItem(thief, victim, rider)` 0x80208E90 |
| Wheels on the ground | `KartBody` +0x5A4 (`mTouchNum`) not 0 |

Not yet known: how `KartItem::DoItem` (0x802BCD68) decides between using and throwing, and how `Race2D::decideItem`
picks the icon.

### The bob-omb

A thrown bob-omb lands 4400 to 5200 ahead after about 30 frames and blows up (`ItemBomb::initRelease`, `doRelease`), so
a throw at a kart closer than 4000 flies over it. A dropped one moves at about 20 units a frame. Its states are 2 in
flight, 3 dropped, 8 blown up and 10 done. Bob-omb Blast's points are `KartChecker` +0xA6, and a count to win above 4
crashes `Race2D::calcMiniGame`.

## Moving a kart with Pipe Plaza's pipe

The pipe is the only teleport whose code is matched in the decompilation. `KartPipe::SetPose` sets the pose, position
and vectors, `DoKeep` zeroes the velocity, `MakePipe` clears the crash (`KartGame::MakeClear` 0x802AD298), and `DoCatch`
calls `KartChecker::beginWarp(nullptr)` so the jump doesn't count as progress.

## LAN play

- LAN play is a ring over UDP, port 26512. The first console starts a packet every retrace (`syncwork`) and it goes
  round twice, once to collect and once to hand out.
- The packet has 16 bytes per console, the pads of this frame and the one before, so a lost packet can be rebuilt
  from its neighbours.
- A pad is 2 bytes (`KartGamePad::compress`), with stick X -15 to 15, stick Y -3 to 3 and 8 buttons, and no C-stick or
  D-pad.
- It runs in lockstep with 2 frames of input delay. `adjustFrame` waits until every console's pads are in, so a late
  packet slows every console down, and after 300 retraces it gives error 7. A mismatch in the sum of the kart positions
  is error 6.
- Two Dolphins on a delaying hub run at full speed up to a ping of 20 ms, and at 42 frames a second at 40 ms.
- The game gets its address from DHCP, and when that fails it picks one itself (AutoIP, 169.254.x.x). Retail tries
  DHCP 3 times over 29 seconds; Ultra sets 2 tries over 13 seconds (`SOConfig` in `lan.c`). After that every path waits
  10 more seconds before the consoles show.
- Tournament Edition has a code that makes DHCP fail at once. It links GameCubes on a cable faster, but breaks linking
  with a Wii or with Dolphin's built-in adapter. Nintendont replaces the game's sockets with the Wii's, which use the
  Wii's address from the router, and Dolphin's built-in adapter sends the game's packets from the computer's address.
  Those end up on a different network than consoles on 169.254. In Dolphin with that code the game ends up on 169.254
  on the built-in adapter, and without it on the computer's network. Tournament Edition has a Wii build without it.
- Nintendont's notes say to start LAN on the GameCubes and Dolphins first and on the Wii last, or the Wii finds no one.
- `NetGameMgr::mspNetGameMgr` (0x803CBE18) has its state at +0x96C: 0xD while the consoles run in lockstep.
  `sleep()` (0x801D8E50, only in 0xD) asks for a pause, and the state is 0xF once every console sleeps. `awake()`
  (0x801D8E68, only in 0xF) sets 0x10, and the state is 0xD again once every console is awake; NetGateApp calls
  `initPadConv` (0x801D6910) after it. NetGateApp sleeps before it loads the course (its state 5 and 6).
- NetGateApp (0x34 bytes, `calc` 0x801D9E0C, `loadTask` 0x801D9C78) has its heap of 0x400000 at +0x4, its state at
  +0xC, `LANPlay.arc` at +0x14, `lanentry.arc` +0x18, `titleline.arc` +0x1C, LANSelectMode +0x20, LANTitle +0x24
  (constructor 0x801E48A4), LANEntry +0x28 (constructor 0x801E4F34 with `LANPlay.arc` and `lanentry.arc`) and its
  PrintMemoryCard +0x2C. It makes `MenuTitleLine` itself.

## The course and stage select outside SequenceApp

MKDD Extender v1.2 shows both in LAN play. This is what the two scenes need:

- `SceneFactory` (0x48 bytes, `s_instance` 0x803CB738) is made by SequenceApp and deleted with it. It holds
  `m_archives[15]` (courseselect +0xC, mapselect +0x10, titleline +0x20, back +0x24, battlename +0x2C, cup2d +0x30),
  and `BattleName2D` at +0x40 and `Cup2D` at +0x44, which `createScene` also keeps in globals (r13-0x5C60, r13-0x5C58).
  Constructor 0x8013EFE4 zeroes it; the destructor 0x8013F014 clears `s_instance` and deletes +0x3C, +0x40 and +0x44,
  not the archives. `loadData(type, heap)` (0x8013F09C) mounts what is missing, blocking: course select (type 3)
  titleline, back, cup2d and courseselect; stage select (4) titleline, back, battlename and mapselect.
  `createScene(type, heap)` (0x8013F6B8) makes `Cup2D` or `BattleName2D` and the scene (0x398 and 0x270 bytes).
- Both constructors read titleline and back from `SceneFactory::s_instance` and make `MenuBackground` (r13-0x5590,
  on the current heap) and `MenuTitleLine` (r13-0x5588) when they are null. SequenceApp's destructor deletes those, the
  factory and `CharacterSelect3D`.
- `SceneCourseSelect` keeps its step at +0x338: 0 opens, 1 takes input, 2 closes, then 3 goes to the scene at +0x350
  through `SequenceApp::ready` (`FUN_8016B530`) and 4 sets up the race once the course is loaded (`FUN_8016B5B0`,
  `SequenceApp::checkFinishAllLoading`). OK closes in `FUN_8016B128`, which fades the music and calls
  `ResMgr::loadCourseData` (0x8016B244 to 0x8016B2F0). `init` calls `SequenceApp::ready` at 0x8016A170 and 0x8016A1A0.
- `SceneMapSelect` keeps its step at +0x24C the same way (3 `FUN_801748D8`, 4 `FUN_80174928`), loads the stage in
  `FUN_801742B4` and calls `SequenceApp::ready` in `init` at 0x80173E48.
- So a scene outside SequenceApp works if `calc` runs only while the step is below 3, and the `ready` calls in `init`
  and the course loads are skipped. `JKRHeap::freeAll` is 0x80014CB8.

## Screens from a `.blo`

For a `J2DScreen` of our own over the menus. Called from C, `this` goes in r3 and a u64 tag in r5:r6, a color passed
by value goes through a hidden pointer, and the destructor takes MWCC's hidden argument. An animation is loaded with
`J2DAnmLoaderDataBase::load` and set with `setAnimation` on the screen or a pane. Its frame is the float at +8.

| What | USA |
|---|---|
| `J2DScreen` (0x118 bytes): constructor, destructor, `set`, `setPriority`, `draw`, `animation` | 0x8002FFC0, 0x80030068, 0x80030170, 0x80030284, 0x80030F4C, 0x80031774 |
| `J2DPane::appendChild`, `getBox`; vtable `setAlpha` 0x24, `calcMtx` 0x2C, `search(u64)` 0x3C, `setAnimation` 0x5C; fields box 0x20, visible 0xB0, alpha 0xB2, scale 0xCC, offset 0xD4 | 0x80028D84, 0x80029778 |
| `J2DPicture`: vtable `changeTexture(ResTIMG*, u8)` 0x110, `changeTexture(const char*, u8)` 0x114, `setBlackWhite` 0x130; corner colors at 0x150; `getBlackWhite` | 0x800483B4 |
| `J2DAnmLoaderDataBase::load(const void*)`, `J2DMaterial::animation` | 0x8003875C, 0x800432FC |
| `operator new(size, heap, align)`, `operator delete`, `JKRHeap::becomeCurrentHeap`, `getFreeSize`, `JKRExpHeap::Create` | 0x8001563C, 0x800157A8, 0x80014B28, 0x80014D3C, 0x800127A8 |
| `JKRFileLoader::getGlbResource`, `JKRArchive::Mount(path, mode, heap, dir)`, `Mount(void*, heap, dir)` | 0x80014594, 0x8000DB44, 0x8000DB98 |
| `SequenceApp::s_instance` (its heap at +0x4), `SceneFactory::s_instance` (`m_archives[15]` at +0) | 0x803CBE20, 0x803CB738 |

## How a course loads

`ResMgr::loadCourseData` frees the course heap and queues `ResMgr::loadCourseTask` on `System::getLoTask()`. The course
heap is a `JKRSolidHeap` of 0x280000 bytes from the root heap, separate from the race heap. Our biggest archive (Wii
Toad's Factory) leaves about 37 KB of it. The task loads the course name, the staff ghost and then `/Course/<Crs>.arc`
(or `<Crs>L.arc` for split screen) in one `DVDReadPrio`. Inside the archive the game finds files by name
(`<Crs>_<file>`), which is why an archive is renamed for its slot.

A custom course's archive comes out of its package's ZIP instead (`course_mount_ex` in `src/custom/load.c` hooks the
mount, 0x801CEA08): inflated into the course heap, checked against its CRC and mounted from memory with
`JKRArchive::mount(void*, ...)`. Any other mount goes to the game's own code. The game's own compression, Yaz0, does
worse: about 17% bigger than deflate, hardly smaller in the gzipped patch, and read through a 1 KB buffer
(`JKRDvdRipper::sSZSBufferSize`, 0x803C9444) with a DVD command per piece. A debug build shows how long the mount took
over the race intro. Measured on a GameCube: 0.62 s for Wii Toad's Factory from a ZIP against 0.88 s for the
uncompressed Mario Circuit of page 0, both 2.5 MB unpacked.

Every read ends in these functions, which take 32-bit byte offsets.

| Function | USA |
|---|---|
| `DVDConvertPathToEntrynum` (walks the FST in memory) | 0x800AB56C |
| `DVDFastOpen(entrynum, info)` | 0x800AB860 |
| `DVDReadAsyncPrio` | 0x800ABBE4 |
| `DVDReadPrio` | 0x800ABCD4 |
| `DVDReadAbsAsyncPrio(block, addr, len, offset, cb, prio)` (chunks of 0x80000) | 0x800AD9FC |
