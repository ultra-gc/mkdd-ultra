#ifndef ULTRA_GAME_H
#define ULTRA_GAME_H

// The game's structures, globals and functions (USA), with helpers to read them. The addresses are in game.ld. A class
// is a struct of the fields we use, with the decompilation's name in the comment. Many layouts that only one part
// needs are declared in that part instead.

#include "geckokit.h"           // the hooks, FIELD, COUNT, STATE and the like
#include "dvd.h"                // the SDK's DVDCommandBlock

typedef float Mtx[3][4];                // an SDK matrix, three rows of four

#define SCREEN_WIDTH 608
#define SCREEN_HEIGHT 448

// A sound that plays, or music
typedef struct
{
    union
    {
        FIELD(0x18, unsigned int, id);              // soundID_
        FIELD(0x1C, unsigned char, status);         // the first byte of status_, with mute (0x80) and paused
    };
} JAISound;

#define SOUND_PAUSED 0x40

// The game's sound
typedef struct
{
    union
    {
        FIELD(0x68, JAISound*, stream);             // the JAISoundHandle of music streamed from disc (startStreamBgm)
        FIELD(0x6C, JAISound*, sequence);           // the JAISoundHandle of sequenced music
    };
} GameAudio_Main;

extern GameAudio_Main sJAudio;          // GAMEAUDIO_MAIN_ADDRESSES in the Extender's code_patcher.py
#define SE_CURSOR 0x00020000            // the menus' sounds: up and down, left and right, A and B
#define SE_CHANGE 0x0002000C
#define SE_DECIDE 0x00020003
#define SE_CANCEL 0x00020005

// The audio's sections, with the wave banks of the loaded one and the streams
typedef struct JASSimpleWaveBank JASSimpleWaveBank; // skin_voices.c
typedef struct TStreamDataMgr TStreamDataMgr;       // pages.c
typedef struct
{
    union
    {
        FIELD(0xEC, JASSimpleWaveBank**, wave_banks);   // sectionHeapData_.waveBankTable, by ws slot
        FIELD(0xF0, unsigned int, wave_bank_count);
        FIELD(0x520, const TStreamDataMgr*, streams);   // sectionHeapData_.streamDataMgr_
    };
} JAUSectionHeap;
extern JAUSectionHeap* JAUSectionHeap__sInstance;  // JASGlobalInstance<JAUSectionHeap>::sInstance

// The ports' PADStatus and the KartGamePads the screens read
extern PADStatus JUTGamePad__mPadStatus[4];    // of the four ports (BUTTONS_STATE_ADDRESSES in code_patcher.py)
#define STICK_LEFT 0x1000000            // JUTGamePad::CButton bits of the main stick
#define STICK_RIGHT 0x2000000
#define STICK_DOWN 0x4000000
#define STICK_UP 0x8000000

typedef struct
{
    union
    {
        FIELD(0x18, unsigned int, buttons);         // CButton::mButton, the buttons held
        FIELD(0x1C, unsigned int, trigger);         // the buttons pressed this frame
        FIELD(0x20, unsigned int, release);
        FIELD(0x30, unsigned int, repeat);
        FIELD(0x48, float, stick_x);                // mMainStick, -1 to 1, up is positive
        FIELD(0x4C, float, stick_y);
        FIELD(0xA8, int, type);                     // KartGamePad::mPadType, PAD_TYPE_CONTROLLER or PAD_TYPE_LAN
        FIELD(0xAC, int, port);                     // KartGamePad::mPadPort, -2 for a kart on another console
    };
} KartGamePad;
#define PAD_TYPE_CONTROLLER 0
#define PAD_TYPE_LAN 1

// The SDK's GXRenderModeObj
typedef struct
{
    unsigned int tv_mode;               // viTVmode: the TV format above the two progressive bits
    unsigned short fb_width, efb_height, xfb_height;
    unsigned short vi_x, vi_y, vi_width, vi_height;
    unsigned int xfb_mode;              // a single field for progressive, both for interlaced
    unsigned char field_rendering, aa;
    unsigned char sample_pattern[12][2];
    unsigned char vfilter[7];           // the weights of a line and its neighbours when copied out, 64 in all
} GXRenderModeObj;
_Static_assert(sizeof(GXRenderModeObj) == 0x3C, "GXRenderModeObj isn't laid out as the SDK's");
typedef struct JUTVideo JUTVideo;

extern KartGamePad* gpaGamePad[4];      // the KartGamePads of the four ports
extern KartGamePad* gpaKartPad[16];     // the karts' pads, the same on every console in LAN

// KartPadData is two bytes per pad (KartGamePad::compress). The first has stick X in its top five bits and Y in the
// low three, the second has the buttons.
#define DATA_STICK_X 3                  // how far X is shifted
#define DATA_STICK_Y 7                  // the bits of Y
#define DATA_A 1
#define DATA_B 2
#define DATA_X 4
#define DATA_Y 8
#define DATA_R 0x20
#define DATA_Z 0x40

// Globals of a class that is declared in this file come right after the class
extern int ResMgr__msCourseID;          // the race's ECourseID (COURSE_ID_OFFSET in the Extender's lib.c)
void ResMgr__loadCourseData(int course, int order);    // starts loading that ECourseID's course
extern bool PauseManager__mIsPause;
extern int CardAgent__msState;          // 0 while the memory card is idle

// One copy of the save data
typedef struct
{
    union
    {
        FIELD(0x614, unsigned char, noise[6620]);   // mScrambleData, random numbers
        SIZE(0x2000);
    };
} FileData;

// The game's system file, which is its save
typedef struct
{
    union
    {
        FIELD(0x2020, FileData, data[2]);           // mFileData, two copies
        FIELD(0x6020, unsigned char, index);        // mCurrentIndex, the copy that was read
        FIELD(0x6024, bool, save_later);            // _6024: when it's set the game saves after the race
    };
} SystemFile;

extern SystemFile gSystemFile;

// The settings, records and unlocks of the save that was read
typedef struct
{
    union
    {
        FIELD(0x4, unsigned int, unlocks);          // mSecretKart, the karts, then mGameFlag: cups, characters, classes
    };
} SystemRecord;

extern SystemRecord gSystemRecord;

// KartInfo::SCharDB, a character
typedef struct
{
    unsigned short id;                  // ECharID
    unsigned short partner;             // the ECharID it comes with
    unsigned short weight;
    unsigned short kart;                // its EKartID
    unsigned char rest[4];
} SCharDB;

// KartInfo::SKartDB, a kart
typedef struct
{
    int id;                             // EKartID
} SKartDB;

// KartInfo, a kart in the race
typedef struct
{
    const SKartDB* kart_db;             // mKartDB
    struct
    {
        KartGamePad* pad;               // none for a CPU
        const SCharDB* character;
    } drivers[2];                       // mKartCharacters: its first driver, then its second
    int ghost;                          // mGhostKind
} KartInfo;

typedef struct
{
    union
    {
        FIELD(0x000, bool, tiny);                   // mIsTinyProcess
        FIELD(0x001, bool, lan);                    // mIsLanMode
        FIELD(0x004, unsigned int, random);         // mRandomSeed, the same on every LAN console
        FIELD(0x008, int, mode);                    // mRaceMode
        FIELD(0x010, int, level);                   // mRaceLevel
        FIELD(0x01C, short, karts);                 // mKartNum
        FIELD(0x01E, short, players);               // mPlayerNum, the karts players drive
        FIELD(0x020, short, screens);               // mConsoleNum
        FIELD(0x022, short, panels);                // mStatusNum, the result panels: one per player
        FIELD(0x028, int, demo);                    // mDemoType, nonzero for the demo race the title screen plays
        FIELD(0x02C, bool, mirror);                 // mIsMirror
        FIELD(0x030, KartInfo, kart_info[8]);       // mKartInfo
        FIELD(0x114, short, screen_karts[4]);       // mTargetKarts: the kart each screen follows
        FIELD(0x11C, bool, watching[4]);            // mIsDemoKart: a screen that only watches, like the fourth of three
    };
} RaceInfo;

#define TIME_ATTACK 1                   // RaceInfo::mRaceMode
#define GRAND_PRIX 2
#define VERSUS_RACE 3
#define BALLOON_BATTLE 4
#define BOMB_BATTLE 6                   // Bob-omb Blast
#define ESCAPE_BATTLE 7                 // the last battle, the demos come after it
#define BATTLE_MODE(mode) ((mode) >= BALLOON_BATTLE && (mode) <= ESCAPE_BATTLE)
#define BATTLE_KARTS 8                  // as many as a stage has starts for (start_point_ex)
#define LEVEL_200CC 3                   // RaceInfo::mRaceLevel of Mirror
extern RaceInfo gRaceInfo;              // which the menus fill in before a race

// A player's kart in a Grand Prix, SequenceInfo::_318
typedef struct
{
    union
    {
        FIELD(0x00, int, characters[2]);            // _0: the driver's ECharID, then the other one's
        FIELD(0x08, int, kart);                     // _8: EKartID
        FIELD(0x0C, bool, coop);                    // _C: two players in it
        FIELD(0x10, int, time);                     // mTime: of the races so far, in RaceTime's milliseconds
        FIELD(0x14, int, standing);                 // _14: its place in the standings
        FIELD(0x18, KartGamePad*, pad);             // _18: its driver's
        SIZE(0x1C);
    };
} GrandPrixKart;

// SequenceInfo, what the game keeps from one race to the next
typedef struct
{
    union
    {
        FIELD(0x04, int, start[8]);                 // mStartNo: each kart's starting place in the next race
        FIELD(0x40, int, places[4][4]);             // _40: how often each kart came in first to fourth in Versus
        FIELD(0x80, int, wins[4]);                  // _80: how often each kart won a battle, both at most 99
        FIELD(0x94, int, course);                   // mMapInfo.course: the races of the cup so far
        FIELD(0x98, int, race_places[8][16]);       // _98: each kart's place in each race of the cup
        FIELD(0x298, int, points[8]);               // mRankPoint: each kart's Grand Prix points
        FIELD(0x2B8, int, finish[8]);               // _2b8: the karts in the order they finished the last race
        FIELD(0x2D8, int, standings[8]);            // _2d8: the karts by their points, the leader first
        FIELD(0x2F8, int, last_standings[8]);       // _2f8: the standings before the last race
        FIELD(0x318, GrandPrixKart, player_karts[2]);   // _318, for one or two players
        FIELD(0x350, int, players);                 // _350: whose pads rumble at the award (MotorManager)
        FIELD(0x354, int, player_kart_count);       // _354
        FIELD(0x358, int, level);                   // mLevel: the class
    };
} SequenceInfo;

extern SequenceInfo gSequenceInfo;

// KartChecker tracks how a kart is doing in the race
typedef struct
{
    union
    {
        FIELD(0x02, short, kart);                   // mTargetKartNo
        FIELD(0x0C, int, laps);                     // mMaxLap
        FIELD(0x14, int*, lap_times);               // mLapTimes, per lap, in RaceTime's milliseconds
        FIELD(0x18, int*, lap_splits);              // mLapSplits
        FIELD(0x1C, int, color);                    // mPlayerKartColor
        FIELD(0x29, bool, goal);                    // mRaceEnd
        FIELD(0x2C, int, lap);                      // mLap, -1 before the start line
        FIELD(0x54, float, progress);               // mRaceProgression: how far it is in the race, in laps
        FIELD(0x84, int, total_time);               // mTotalTime
        FIELD(0x7C, int, frame);                    // mCurFrame: frames from the start until the goal, 60 a second
        FIELD(0x88, int, rank);                     // mRank
        FIELD(0x90, short, balloons);               // mBalloonNum: the balloons it has
        FIELD(0xA8, short, shine_clock);            // mRabbitWinFrame: the frames it still has to hold the Shine
    };
} KartChecker;
#define RACE_TIME_NONE 5999999          // RaceTime::reset: shows as dashes

// RaceMgr, and the objects it points to
#define PHASE_TO_LAN 10                 // ERacePhase: a LAN race's end, back to LAN Entry (checkPauseChoice)
#define PHASE_WAIT 18                   // fading out to the next phase (setPhaseWait)
typedef struct
{
    union
    {
        FIELD(0x0C, int, phase);                    // mRacePhase
        FIELD(0x2A, bool, race_end);                // mIsRaceEnd: the battle or race is over
    };
} RaceDirector;

typedef struct
{
    union
    {
        FIELD(0x18, unsigned short, hidden);        // mHiddenDrivers, a bit per screen it isn't drawn on
        FIELD(0x2C, unsigned short, flash[2]);      // mFlashState, followed by the blink frame
        SIZE(0x178);
    };
} KartDrawer;

typedef struct
{
    union
    {
        FIELD(0x44, KartDrawer*, karts);            // mKartDrawer, one for every kart
    };
} RaceDrawer;

typedef struct Course Course;                       // its known fields are in ways.c

typedef struct
{
    union
    {
        FIELD(0x00, unsigned int, state);           // mState of RaceBGMPlayer::calc
        FIELD(0x0A, short, goal_kart);              // mGoalKartNo: the kart the goal music plays for
    };
} RaceBGMPlayer;

typedef struct
{
    union
    {
        FIELD(0x18, RaceDirector*, director);       // mRaceDirector
        FIELD(0x1C, RaceDrawer*, drawer);           // mRaceDrawer
        FIELD(0x28, void*, heap);                   // mRaceHeap, freed with the race
        FIELD(0x2E, short, laps);                   // mTotalLapNumber
        FIELD(0x38, RaceInfo*, info);               // mRaceInfo
        FIELD(0x3C, RaceBGMPlayer*, bgm);           // mRaceBGMPlayer
        FIELD(0x44, Course*, course);               // mCourse
        FIELD(0x48, KartChecker*, checkers[8]);     // mKartChecker
    };
} RaceMgr;
extern RaceMgr* RaceMgr__sRaceManager;

// CrsData, the course data, with its collision (the .bco, SColHeader) and its objects (the .bol)
typedef struct SColHeader SColHeader;               // ways.c

// An object in the .bol
typedef struct
{
    union
    {
        FIELD(0x00, float, pos[3]);                 // position
        FIELD(0x24, unsigned short, id);            // objID: what it is
        FIELD(0x36, short, box_item);               // mParam4: an item box's item plus one, 0 for the roulette
        SIZE(0x40);
    };
} SObject;

typedef struct
{
    union
    {
        FIELD(0x1E, unsigned short, object_count);  // objEntries
        FIELD(0x3B, unsigned char, start_count);    // mStartPointNum
        FIELD(0x40, unsigned int, sections[12]);    // each part's offset from the header, in file order
        FIELD(0x54, unsigned int, objects);         // objectsOffset
        FIELD(0x58, unsigned int, starts);          // startPointOffset
    };
} SOblHeader;

// CrsData::StartPoint, a kart's start
typedef struct
{
    union
    {
        FIELD(0x00, float, pos[3]);                 // mPos
        FIELD(0x18, short, front[3]);               // mRot: its direction times 10000, y unused
        FIELD(0x25, unsigned char, kart);           // mPlayerID: the kart's number in a battle, 0xFF in a race
        SIZE(0x28);
    };
} StartPoint;

typedef struct
{
    union
    {
        FIELD(0x00, const SColHeader*, collision);  // mCollionData
        FIELD(0x04, const SOblHeader*, objects);    // mObjectData
    };
} CrsData;

// What's under or near a point on the course
typedef struct
{
    union
    {
        FIELD(0x28, float, normal[3]);              // mNormal
        FIELD(0x4C, unsigned int, attribute);       // mAttribute
        FIELD(0x58, float, height);                 // mHeight
        FIELD(0x5C, float, depth);                  // mDepth: how far a wall reaches into the sphere, negative for none
        SIZE(0x60);
    };
} CrsGround;

// A triangle of a course's collision, CrsData::Ground
typedef struct
{
    union
    {
        FIELD(0x12, short, normal_y);               // normDir.y, out of 10000
        FIELD(0x16, unsigned char, attribute);      // 2 and 18 are the walls
        SIZE(0x24);
    };
} CrsTriangle;
#define NO_GROUND 0xFF                  // the attribute where search found no ground

// The Shine in Shine Thief, and the object that courses it
typedef struct
{
    union
    {
        FIELD(0x004, float, pos[3]);                // GeographyObj::mPos
        FIELD(0x1AE, short, owner);                 // the kart that has it, -1 for none (getRabbitKartNo)
    };
} GeoRabbitMark;

typedef struct
{
    union
    {
        FIELD(0x3C, const GeoRabbitMark*, shine);
        FIELD(0x40, short, win_time);               // mWinTime: the seconds a kart has to hold it, less after a drop
    };
} GeoRabbitMarkSupervisor;
extern GeoRabbitMarkSupervisor* GeoRabbitMark__sSupervisor;  // in Shine Thief (KartChecker::isRabbit)

// A .bmd's J3DModelData, its J3DModels and the game's ExModel that wraps them
typedef struct J3DJoint J3DJoint;
typedef struct J3DShape J3DShape;
typedef struct J3DModel J3DModel;
typedef struct J3DMaterial J3DMaterial;
typedef struct J3DDrawBuffer J3DDrawBuffer;
typedef struct JUTNameTab JUTNameTab;
typedef struct ExModelVtable ExModelVtable;

typedef struct
{
    union
    {
        FIELD(0x04, unsigned short, count);         // mMaterialNum
        FIELD(0x08, J3DMaterial**, materials);      // mMaterials
    };
} J3DMaterialTable;

typedef struct
{
    union
    {
        FIELD(0x18, unsigned int, joint_flags);     // mJointTree.mFlags: the scaling mode a J3DMtxCalc has to match
        FIELD(0x20, J3DJoint*, root);               // mJointTree.mRootNode
        FIELD(0x54, JUTNameTab*, joint_names);      // mJointTree's name table
        FIELD(0x58, J3DMaterialTable, material_table);
        FIELD(0x7C, unsigned short, shape_count);   // mShapeTable
        FIELD(0x80, J3DShape**, shapes);
    };
} J3DModelData;

typedef struct
{
    union
    {
        FIELD(0x00, const ExModelVtable*, vtable);
        FIELD(0x08, J3DModelData**, data);          // mModelData, one per level of detail
        FIELD(0x0C, J3DModel**, models);            // mModel
        SIZE(0x8C);
    };
} ExModel;

// KartCtrl, and a kart's parts
typedef struct KartItem KartItem;
typedef struct KartStrat KartStrat;
typedef struct KartSound KartSound;
typedef struct KartCheck KartCheck;

typedef struct
{
    union
    {
        FIELD(0x8C, unsigned char, flags);          // the low four bits: the screens it's drawn on
    };
} KartShadowModel;

struct KartSound
{
    union
    {
        FIELD(0x00, void*, manager);                // mSoundMgr
    };
};


typedef struct KartBody KartBody;

// Whether lightning struck a kart, and how small that made it
typedef struct
{
    union
    {
        FIELD(0x00, KartBody*, body);               // mBody
        FIELD(0x04, unsigned char, flags);          // mFlags
        FIELD(0x08, float, size);                   // mScale: the kart's size, for the lightning
    };
} KartThunder;
#define THUNDER_STRUCK 1                // in flags: small from the lightning, which doesn't strike it again

typedef struct
{
    union
    {
        FIELD(0x00, KartBody*, body);               // mBody
        FIELD(0x10, unsigned short, matchless);     // mMatchlessTimer: after a hit in battle it blinks and can't be hit
    };
} KartCrash;

typedef struct
{
    union
    {
        FIELD(0x00, KartBody*, body);               // mBody
    };
} KartTumble;

struct KartBody
{
    union
    {
        FIELD(0x14, ExModel*, model);               // mBodyModel
        FIELD(0x28, KartShadowModel*, shadow);      // mShadowModel
        FIELD(0x2C, CrsGround, ground);             // the ground under the kart
        FIELD(0xC8, KartCheck*, check);             // mKartCheck
        FIELD(0xD8, KartThunder*, thunder);         // mKartThunder
        FIELD(0xDC, KartCrash*, crash);             // mKartCrash
        FIELD(0xEC, KartStrat*, strat);             // mKartStrat
        FIELD(0xF0, void*, game);                   // mKartGame
        FIELD(0xF4, KartItem*, item);               // mKartItem
        FIELD(0x10C, KartBody*, rammer);            // mUnkSub10c, the kart with a star that bumped it last
        FIELD(0x110, Mtx, pose);                    // _110, the physics pose the wheels are drawn from
        FIELD(0x15C, float, air_y);                 // _15c, the height KartGame::DoAirCheck holds against the ground's
        FIELD(0x1A0, Mtx, mtx);                     // _1a0, the matrix the kart is drawn with
        FIELD(0x23C, float, pos[3]);                // mPos
        FIELD(0x260, float, vel[3]);                // mVel
        FIELD(0x2CC, float, force[3]);              // _2cc: the force on it this frame
        FIELD(0x308, float, front[3]);              // _308, the kart's heading
        FIELD(0x3A4, float, mass);                  // _3a4
        FIELD(0x3A8, float, radius);                // _3a8, 90 for every kart
        FIELD(0x3EC, float, limit);                 // _3ec, the speed limit KartStrat::DoSpeedCrl applies
        FIELD(0x3F0, float, top_speed[4]);          // _3f0, on road, then on the other ground types
        FIELD(0x420, float, weight);                // _420, the weight ratio of the kart's .set
        FIELD(0x444, float, speed);                 // mSpeed
        FIELD(0x470, float, speed_scale);           // mSpeedScale, from mVel to a frame
        FIELD(0x568, float, scale);                 // KartDisp::MakeScaleMatrix scales mtx by this
        FIELD(0x570, unsigned int, car_status_high);    // mCarStatus, its high word
        FIELD(0x574, unsigned int, car_status);     // and its low word
        FIELD(0x578, unsigned int, game_status);    // mGameStatus, 1 with two players in the kart
        FIELD(0x57C, unsigned int, throwing);       // bit 0: the back rider throws, bit 3: a press waits for it
        FIELD(0x59E, unsigned short, mini_turbo);   // mMTBoost, frames of a mini-turbo (KartStrat::DoDash)
        FIELD(0x5A4, int, touch);                   // mTouchNum, the wheels on the ground
        FIELD(0x5B2, unsigned char, driver);        // mDriver: which of its two characters drives
        FIELD(0x5B3, unsigned char, kart);          // mMynum, the kart's number
        FIELD(0x5C4, unsigned char, engine_class);  // mClass, 0 in 50cc
        FIELD(0x5C7, unsigned char, mini_turbo_level);  // 2 once the stick was shaken enough in a drift
    };
};
#define SPEED_SHOWN 2.16f               // KartCtrl::GetCarSpeed shows speed times this
#define CAR_CHANGE 0x40                 // in car_status_high: both riders held an item
#define CAR_CANNON 0x80
#define CAR_MINI_TURBO 0x200
#define CAR_SPECIAL_RAMP 0x400          // the dash from a jump ramp over a gap
#define CAR_PIPE 0x1000
#define CAR_DRIFT 3                     // in car_status: drifting right or left
#define GAME_IN_PLAY 0x2000             // in game_status: without it a kart stands still and nothing hits it
#define CAR_SLIDE_ATTACK 4               // the rider in the back bashes (KartGame::DoSlide)
#define CAR_CHOMP 0x1000                // pulled by a Chain Chomp
#define CAR_MUSHROOM 0x4000             // a mushroom's dash, set with CAR_DASH
#define CAR_DASH 0x8000                 // a mushroom, the start, a dash panel
#define CAR_STAR 0x40000                // KartStar::MakeStar
#define CAR_CRASHING 0x100000
#define CAR_HIT 0x1B80000               // crashing, spinning, tumbling, blown up
#define CAR_RESCUE 0x400000             // Lakitu brings it back
#define CAR_RAMP 0x20000000             // the dash from a jump ramp, for 20 frames after it
#define THROWING 9                      // in throwing: the back rider throws, or a press waits for it
#define THROWS 1                        // until KartItem::DoTandemItemRelease lets the item go
#define MOTOR_MINI_TURBO 6              // the MotorManager::MotorType of a mini-turbo (KartStrat::DoMotor)
typedef struct KartDisp KartDisp;                   // tricks.c
typedef struct Goal2D Goal2D;                       // a screen's GOAL! and LOSE

// A race's 2D. modes.c has more fields.
typedef struct
{
    union
    {
        FIELD(0x10, unsigned char, ended[8]);       // mWinnerAnmFlag, per kart: shows GOAL!
        FIELD(0x18, unsigned char, retired[8]);     // mLoserAnmFlag, per kart: out of a battle, shows LOSE
    };
} J2DManager;
extern J2DManager* J2DManager__spManager;   // our own name

typedef struct
{
    union
    {
        FIELD(0x00, KartBody*, body);               // mBody
        FIELD(0x08, unsigned char, flags);
    };
} KartGame;
#define REAL_JUMP 1                     // in flags: more than 150 above the ground while rising

typedef struct
{
    union
    {
        FIELD(0x08, unsigned int, masks[4]);        // mTrigZ, mItemMask, mFaceBtnsMask, mBtnY
        FIELD(0x1C, unsigned int, l);               // mTrigL and mTrigR, which DoWarmUpRoll reads
        FIELD(0x20, unsigned int, r);
    };
} KartPad;
typedef struct KartAnime KartAnime;

typedef struct
{
    union
    {
        FIELD(0x00, KartBody*, body);               // mTargetBody, the kart it follows
        FIELD(0x80, Mtx, mtx);                      // mMtx, the view
        FIELD(0xE1, unsigned char, mode);           // mMode, 0 behind the kart (OutView)
        FIELD(0xE3, unsigned char, screen);         // mCamNo
        FIELD(0xF4, int, viewport_left);            // mVpPosV and mVpPosH
        FIELD(0xF8, int, viewport_top);
        FIELD(0x140, float, viewport_width);        // mVpWidth
        FIELD(0x144, float, viewport_height);       // mVpHeight
        FIELD(0x1E8, float, place[6]);              // mCameraPos, directly followed by mCameraLookPos
    };
} KartCam;

typedef struct
{
    union
    {
        FIELD(0x20, KartGamePad*, pads[16]);        // mGamePads: kart i's two drivers at 2i and 2i + 1
        FIELD(0x60, KartPad*, kart_pads[8]);        // mKartPads
        FIELD(0x80, KartAnime*, animes[8]);         // mKartAnimes, the riders'
        FIELD(0xA0, KartBody*, bodies[8]);          // mKartBodies
        FIELD(0x1A0, KartSound*, sounds[8]);        // mKartSounds
        FIELD(0x200, KartCam*, cams[8]);            // mKartCams, indexed by screen
    };
} KartCtrl;
extern KartCtrl* KartCtrl__mCtrl;
// The top speed KartStrat::DoSpeedCrl allows, an unnamed constant of 200, or 248 in 200cc
#define SPEED_CAP ((float*)0x803D1894)

// A JSystem list (JSUPtrList) and a link in it
typedef struct JSUPtrList JSUPtrList;
typedef struct JSUPtrLink
{
    void* value;
    JSUPtrList* list;                   // 0 when not in a list
    struct JSUPtrLink* prev;
    struct JSUPtrLink* next;
} JSUPtrLink;

struct JSUPtrList
{
    JSUPtrLink* head;
    JSUPtrLink* tail;
    int count;
};

// Items
typedef struct ItemObj ItemObj;
typedef struct ItemObjVtable ItemObjVtable;         // hold_items.c
typedef struct ItemFlyTurtle ItemFlyTurtle;         // the spiny (teams.c)

struct ItemObj
{
    union
    {
        FIELD(0x00, const ItemObjVtable*, vtable);
        FIELD(0x04, float, pos[3]);                 // mPos
        FIELD(0x64, float, size);                   // mEquipScale: 1 while held, a banana grows to 3.8 once let go
        FIELD(0x68, float, height);                 // mHeightOffset: 25 for a shell, 0 for a banana
        FIELD(0x7C, int, kind);                     // mKind, as ItemObjMgr::createAllObj numbers them
        FIELD(0x80, ExModel, model);                // mModel
        FIELD(0x118, int, state);                   // mState
        FIELD(0x11C, int, wait);                    // mWaitFrame, frames in its current state
        FIELD(0x120, int, owner);                   // mOwnerNum, the kart that threw it
        FIELD(0x12C, unsigned int, flags);          // _12c: bit 0, it collides with other items
        FIELD(0x130, unsigned short, transfer);     // mTransferFlags: 2 on the ground, BANANA_OPEN
        FIELD(0x138, unsigned int, karts);          // mEquipFlags: the karts it can hit, a bit each
        FIELD(0x1A4, JSUPtrList, shells);           // _1a4: a triple's (ItemObjSuc) shells
        FIELD(0x1B0, JSUPtrLink, triple_link);      // mSuccessionItemLink, in that list
        FIELD(0x1FD, unsigned char, spared);        // _1fd: frames ItemObj::doFrameNoColKart counted
        FIELD(0x1FF, bool, sparing);                // _1ff: it can't hit its own kart until that passes 10
    };
};
extern const char* const Race2D__mItemName[16];  // each kind's picture in race2d.arc
extern const char* const Race2D__mDriverName[20];  // race2d.arc's map icons, by ECharID - 1
extern const unsigned int Race2D__mPlayerNumberColor[10];  // P1 to P8 in the race, then two more; set at boot
#define GREEN_SHELL 0                   // the kinds, as ItemObjMgr::createAllObj numbers them
#define BOWSER_SHELL 1
#define RED_SHELL 2
#define BANANA 3
#define GIANT_BANANA 4
#define MUSHROOM 5
#define STAR 6
#define CHAIN_CHOMP 7
#define BOB_OMB 8
#define LIGHTNING 10
#define EGG 11
#define GOLDEN_MUSHROOM 12
#define SPINY 13                        // the blue shell
#define HEART 14
#define FAKE_ITEM_BOX 15
#define TRIPLE_GREEN_SHELLS 17          // an ItemObjSuc, which holds three of the kind above
#define TRIPLE_RED_SHELLS 19
#define DOUBLE_BOX 0xC                  // the item box kind that gives both riders a roulette
#define ITEM_IN_HAND 1                  // the states
#define ITEM_LET_GO 2                   // ItemObj::setStateRelease: thrown, or put down behind the kart
#define ITEM_PASSED 5                   // on its way to another hand
#define ITEM_FADING 7                   // forced out when too many are on the course
#define ITEM_BREAKING 8
#define ITEM_END 10                     // done, and soon free again
#define BANANA_OPEN 0x100               // in mTransferFlags: a banana lies open, as on the ground
#define COL_BREAKS 4                    // ItemObj::ItemColFlag: it breaks when it hits another item

// One rider's roulette (ItemShuffleMgr)
typedef struct
{
    union
    {
        FIELD(0x4, unsigned short, count);          // mSlotCount, frames it has spun
        FIELD(0x6, unsigned char, rolling);         // mRollFlags: 1 spinning, 2 stopped and showing what it gives
        FIELD(0x8, int, kart);                      // mKartNumber
    };
} ItemShuffleMgr;
#define ROULETTE_TURNS 1

// What a rider's roulette gave, until the item is in hand (ItemObjMgr::StockItem)
typedef struct
{
    union
    {
        FIELD(0x0, int, kind);                      // mKind, 16 for none
        SIZE(0x8);
    };
} StockItem;
#define NO_STOCK 16

typedef struct
{
    union
    {
        FIELD(0x24C, StockItem, stock[8][2]);       // mStockItem
        FIELD(0x2CC, ItemObj*, held[8][2]);         // mEquipItem, what both riders of each kart hold
        FIELD(0x35C, ItemShuffleMgr*, roulettes[8][2]);  // mShuffMgr
        FIELD(0x3E8, JSUPtrList, used[22]);         // _3e8: per kind, the objects taken from the free ones
        FIELD(0x4F0, JSUPtrList, free[22]);         // _4f0: per kind, the free objects
        FIELD(0x73C, JSUPtrList, released[16]);     // _73c: per kind, the ones thrown or dropped, oldest first
    };
} ItemObjMgr;
extern ItemObjMgr* ItemObjMgr__gItemMgr;
// Per kind, how many may be on the course before the oldest disappears, and how many the race creates
extern unsigned char ItemObjMgr__sMaxMoveItemNum[16];
extern int ItemObjMgr__sMaxCreateItemNum[16];

// ItemShuffleMgr::KartSlotRankDataSet, which a kart's roulette picks by (ItemShuffleMgr::calcSlot)
typedef struct
{
    union
    {
        FIELD(0xC, int, kart_rank);                 // the place, 0 for the leader
        SIZE(0x18);
    };
} KartSlotRankDataSet;

// ItemShuffleMgr::SlotItem has it on its stack after the kart and the character
typedef struct
{
    union
    {
        FIELD(0x0, int, kart);
        FIELD(0x4, char, character);
        FIELD(0x8, KartSlotRankDataSet, rank_data);
    };
} SlotItemStack;

// An effect
typedef struct
{
    union
    {
        FIELD(0x68, Mtx, rot);                      // mGlobalRot
        FIELD(0x98, float, scale[3]);               // mGlobalScl, and the scale of its particles
        FIELD(0xA4, float, pos[3]);                 // mGlobalTrs
        FIELD(0xB0, float, particle_scale[2]);      // mGlobalPScl
        FIELD(0xBB, unsigned char, alpha);          // mGlobalPrmClr.a, which every particle's alpha is multiplied by
        FIELD(0xD0, int, particles);                // the counts of mAlivePtclBase and mAlivePtclChld
        FIELD(0xDC, int, children);
        FIELD(0xF4, unsigned int, flags);           // mFlags: 1 stops new particles, 8 done, 0x200 we delete it
        FIELD(0x100, int, frame);                   // mCurrentFrame, up to the last frame it makes particles
    };
} JPABaseEmitter;

// A texture as in a .bti file
typedef struct
{
    union
    {
        FIELD(0x00, unsigned char, format);         // mTextureFormat, a GX_TF_*
        FIELD(0x02, unsigned short, width);         // mSizeX
        FIELD(0x04, unsigned short, height);        // mSizeY
        FIELD(0x1C, unsigned int, pixels_at);       // mImageDataOffset, from the header
    };
} ResTIMG;

// J2DPane, the parts of a J2DScreen (title.blo and the like), which is itself the root pane
typedef struct J2DPane J2DPane;
typedef J2DPane J2DScreen;
typedef void J2DPaneFn(J2DPane* pane);
typedef void J2DResizeFn(J2DPane* pane, float width, float height);
typedef void J2DAlphaFn(J2DPane* pane, unsigned char alpha);
typedef J2DPane* J2DSearchFn(J2DPane* pane, unsigned long long tag);

typedef struct
{
    union
    {
        FIELD(0x18, J2DResizeFn*, resize);          // resize(width, height)
        FIELD(0x24, J2DAlphaFn*, set_alpha);        // setAlpha, which a J2DPictureEx keeps in its material
        FIELD(0x2C, J2DPaneFn*, calc_mtx);          // calcMtx
        FIELD(0x3C, J2DSearchFn*, search);          // search(u64 tag)
    };
} J2DPaneVtable;

// A pane's children, and its link in its parent's list
typedef struct
{
    JSUPtrList children;
    JSUPtrLink link;
} JSUTree;

struct J2DPane
{
    union
    {
        FIELD(0x00, const J2DPaneVtable*, vtable);
        FIELD(0x20, float, bounds[4]);              // mBounds, x and y of the top left, then of the bottom right
        FIELD(0x30, float, global_bounds[4]);       // mGlobalBounds: the same in screen space, as draw left them
        FIELD(0xB0, bool, visible);                 // mIsVisible
        FIELD(0xB2, unsigned char, alpha);          // mAlpha
        FIELD(0xB3, unsigned char, color_alpha);    // mColorAlpha: multiplied by its parents' alpha, as draw left it
        FIELD(0xC4, float, anchor[2]);              // mAnchorPoint, from its top left, by mBasePosition
        FIELD(0xCC, float, scale[2]);               // mScale, about its anchor (mBasePosition)
        FIELD(0xD4, float, offset[2]);              // mOffset, from its parent
        FIELD(0xDC, JSUTree, tree);                 // mTree
    };
};

typedef struct
{
    union
    {
        SIZE(0x18);
    };
} JUTPalette;

// A ResTIMG ready to draw (storeTIMG)
typedef struct
{
    union
    {
        FIELD(0x20, const ResTIMG*, image);         // mTexInfo
        FIELD(0x28, JUTPalette*, palette);          // mEmbPalette, which storeTIMG makes with new unless OWN_PALETTE
        FIELD(0x3B, unsigned char, flags);          // mFlags
        SIZE(0x40);
    };
} JUTTexture;
#define OWN_PALETTE 2                   // JUTTexture flag: storeTIMG fills palette in place

// A pane with a texture
typedef struct J2DPicture J2DPicture;
typedef ResTIMG* J2DTextureFn(J2DPicture* picture, const ResTIMG* image, unsigned char id);
typedef JUTTexture* J2DGetTextureFn(const J2DPicture* picture, unsigned char id);

typedef struct
{
    union
    {
        FIELD(0x110, J2DTextureFn*, change_texture);    // changeTexture(const ResTIMG*, u8)
        FIELD(0x120, J2DGetTextureFn*, get_texture);    // getTexture(u8)
    };
} J2DPictureVtable;

struct J2DPicture
{
    union
    {
        FIELD(0x00, const J2DPictureVtable*, vtable);
        FIELD(0xB0, bool, visible);                 // mIsVisible
        FIELD(0x148, unsigned int, white);          // mWhite and mBlack, the colors its texture is mapped between
        FIELD(0x14C, unsigned int, black);
        FIELD(0x150, unsigned int, corners[4]);     // mCornerColors, which it's multiplied with
        SIZE(0x168);
    };
};

// Where a .blo picture keeps its colors
typedef struct J2DTevBlock J2DTevBlock;
typedef void J2DTevColorFn(J2DTevBlock* block, unsigned int index, const short* color);

typedef struct
{
    union
    {
        FIELD(0x34, J2DTevColorFn*, set_color);     // setTevColor, with 4 shorts
    };
} J2DTevBlockVtable;

struct J2DTevBlock
{
    const J2DTevBlockVtable* vtable;
};

typedef struct
{
    union
    {
        FIELD(0x10, unsigned int, color);           // mMatColor[0]
        FIELD(0x70, J2DTevBlock*, tev);             // mTevBlock
    };
} J2DMaterial;

typedef struct
{
    union
    {
        FIELD(0x168, J2DMaterial*, material);       // mMaterial
    };
} J2DPictureEx;

// The projection the 2D draws in, which setPort sets with the viewport and the scissor
typedef struct J2DOrthoGraph J2DOrthoGraph;
typedef void J2DGrafFn(J2DOrthoGraph* graf);

typedef struct
{
    union
    {
        FIELD(0x14, J2DGrafFn*, set_port);          // setPort
    };
} J2DOrthoGraphVtable;

struct J2DOrthoGraph
{
    union
    {
        FIELD(0x00, const J2DOrthoGraphVtable*, vtable);
        FIELD(0x04, float, viewport[4]);            // J2DGrafContext::mBounds, in pixels
        FIELD(0x14, float, scissor[4]);             // J2DGrafContext::mScissorBounds, the same
        FIELD(0xBC, float, box[4]);                 // mOrtho, what the viewport shows
        SIZE(0xD4);
    };
};
extern J2DOrthoGraph* System__mspJ2DOrtho;  // the game's 2D port, also the race's

// Kart2DCommon, the textures of race2d.arc
typedef struct
{
    union
    {
        FIELD(0x04, const ResTIMG*, numbers[10]);   // mNumberTex: 0 to 9
        FIELD(0x98, const ResTIMG*, faces[20]);     // mCharIconTex: race2d.arc's big faces, by ECharID - 1
        FIELD(0xE8, const ResTIMG*, karts[21]);     // mKartIconTex: by EKartID
    };
} Kart2DCommon;
extern Kart2DCommon* Kart2DCommon__mspKart2DCommon;

// The race's 2D: the Bob-omb Blast marks, the intro and the pause screen
typedef struct BombStart2D BombStart2D;             // battle.c
typedef struct PreRace2D PreRace2D;                 // fixes.c
typedef struct Pause2D Pause2D;                     // pause.c

// PauseManager and its results screen, Result2D
typedef struct
{
    union
    {
        FIELD(0x444, float, spots[8][2]);           // x and y of every place in its list
    };
} Result2D;
typedef struct
{
    union
    {
        FIELD(0x0E, bool, result_started);          // mResultStart: the results are showing
        FIELD(0x20, Result2D*, results);
    };
} PauseManager;
extern PauseManager* PauseManager__mspPauseManager;
typedef struct Award2D Award2D;                     // the record of the award ceremony after a Grand Prix

// Race2D, a race screen's 2D, with the character portraits at the goal (results.c)
typedef struct
{
    int frame;                          // of its animation
    int anms[2];                        // the two animations it plays
} GoalCharAnm;
typedef struct
{
    union
    {
        FIELD(0x28, float, x);                      // where it sits
        FIELD(0x2C, float, y);
        FIELD(0x32, unsigned char, alpha);
        SIZE(0x38);
    };
} GoalChar;
#define RACE2D_SCREEN 0x8E8               // from one screen's data in Race2D to the next
typedef struct
{
    union
    {
        FIELD(0x374, J2DPicture*, lap_counter[4][4]);   // per screen: LAP, the lap, the slash and the race's laps
        FIELD(0x594, J2DPicture*, ranks[4][8]);     // per screen: 1st to 8th, only its kart's one visible
        FIELD(0x614, J2DPicture*, ranks_two[2][8]); // plus pos11g to pos28g with two screens
        FIELD(0x1588, int, lap);                    // the first screen's lap minus one, each next one RACE2D_SCREEN on
        FIELD(0x4C3C, GoalCharAnm, anms[8]);        // per kart
        FIELD(0x4CA0, GoalChar, portraits[8]);
    };
} Race2D;
extern Race2D* Race2D__mThis;
void Race2D__drawPlayerMark(Race2D* race2d);
void Race2D__getStartLapTimePos(Race2D* race2d, int frame, int index, float* x);
void Race2D__getGoalCharPos(Race2D* race2d, int frame, int place, float* x);  // how far a place's portrait is off
void Race2D__getCharacterClr(Race2D* race2d, int kart, int side, int alpha, unsigned char* fill, unsigned char* light,
                             unsigned char* fade);

// SceneTitle, the title screen
typedef struct
{
    union
    {
        FIELD(0x004, J2DOrthoGraph*, ortho);        // Scene::mOrtho, which all scenes share
        FIELD(0x154, void*, card);                  // PrintMemoryCard
        FIELD(0x158, J2DScreen*, screen);           // title.blo
        FIELD(0x15C, int, state);                   // the switch case in SceneTitle::calc
        FIELD(0x169, bool, card_shows);             // and whether one shows
        FIELD(0x170, int, timer);                   // the frames on PRESS START
    };
} SceneTitle;
#define TAG_BACK 0x4261636B             // "Back": title.blo's picture, menu_back.blo's plain color

// SceneMenu, the menus from the player count to the characters
#define MENU_CHARACTER 13               // the character select, SceneMenu::character
#define CHARACTERS 20
#define KARTS 21                        // EKartID, and the slots of the kart choice
#define RACE_KARTS 8                    // the most karts in a race, and the bound of a kart's index in it
#define PARADE_KART 20                  // EKartID; any two characters can drive it
#define STEP_DONE 2                     // OK pressed, after which the game hides its stars
extern const int SceneMenu__mKartIndex[KARTS];     // the kart ID of each slot of the kart choice
extern const SCharDB KartInfo__cBabyMarioCharDB[CHARACTERS];  // and every other character's after it

// The rows of the mode select (SceneMenu +0x2100) and the parts of SceneMenu::calc that run it (+0x20E0)
#define MODE_GP 0
#define MODE_VS 1
#define MODE_TT 2
#define MODE_BATTLE 3
#define MENU_MODE_INIT 6                // opening,
#define MENU_MODE_SELECT 7              // running,
#define MENU_MODE_END 8                 // closing

// SceneMenu::BckData, a BLO animation
typedef struct
{
    void* animation;
    J2DPane* pane;
    float frame;
} BckData;

// A character select box, one per kart
typedef struct
{
    union
    {
        FIELD(0x00, int, cursor);                   // the face its cursor is on, of the 20
        FIELD(0x0C, int, characters[2]);
        FIELD(0x14, int, kart);                     // the slot of the kart choice
        FIELD(0x18, int, step);
        SIZE(0x1C);
    };
} MenuBox;

typedef struct
{
    union
    {
        FIELD(0x0004, J2DOrthoGraph*, ortho);       // Scene::mOrtho
        FIELD(0x01A4, BckData, icon_bcks[33]);      // of playericon.blo, by mPlayerIconBckTag
        FIELD(0x0C0C, BckData, mode_bcks[75]);      // of selectmode.blo, by mModeBckTag
        FIELD(0x0F90, BckData, mode_effects[62]);   // its BtkData (26), BrkData (30) and BpkData (6), the same shape
        FIELD(0x16E4, BckData, face_bcks[10][6]);   // of each column of faces, first CC1 and CC2 (characterAnm)
        FIELD(0x1FB0, float, face_screens[10][2]);  // where those screens are drawn
        FIELD(0x20E0, int, state);                  // the switch case in SceneMenu::calc
        FIELD(0x20EC, int, frame);                  // frames since that part of the menu started
        FIELD(0x20F4, int, last_player);            // the number of players, minus one
        FIELD(0x20FC, int, last_box);               // the number of character select kart boxes, minus one
        FIELD(0x2100, int, mode);                   // the cursor's row on the mode select
        FIELD(0x2108, bool, picked);                // A on the row: its class or name comes up
        FIELD(0x2118, int, battle);                 // the battle select row
        FIELD(0x211C, int, player_boxes[4]);        // each player's box
        FIELD(0x212C, MenuBox, boxes[4]);           // from left to right
        FIELD(0x22A0, bool, free_characters[CHARACTERS]);   // not taken by any kart yet, for the CPUs
        SIZE(0x22C0);
    };
} SceneMenu;

// SceneCourseSelect, the cup and course select
typedef struct
{
    union
    {
        FIELD(0x000, void*, archive);               // Scene::mArchive
        FIELD(0x004, J2DOrthoGraph*, ortho);        // Scene::mOrtho
        FIELD(0x014, float, flip);                  // the preview animation's frame
        FIELD(0x028, J2DPane*, best_times);         // NBest1, the best times in Time Trial
        FIELD(0x02C, float, best_frame);            // of its animation
        FIELD(0x034, J2DPane*, cursor);             // NCoCurs1, the cursor on the courses
        FIELD(0x040, J2DPane*, ok_box);             // N_OK, the OK? after a course is picked
        FIELD(0x23C, float, frame_color);           // its .brk frame: the frame's color per cup
        FIELD(0x27C, J2DScreen*, screen);           // CourseSelect_Under.blo
        FIELD(0x280, J2DScreen*, cup_ring);         // the ring around the cup under the cursor
        FIELD(0x284, J2DScreen*, cup_screens[5]);   // the cups
        FIELD(0x298, float, cup_homes[5][2]);       // the x and y of the cups in their row
        FIELD(0x2C0, J2DPicture*, cup_name);        // CupName
        FIELD(0x2F0, unsigned int, row_colors[2]);  // the white of a row, and of the cursor's row
        FIELD(0x2F8, JUTTexture*, frame_pattern);   // the frame's pattern per cup
        FIELD(0x334, int, mode);                    // 1 picks only a cup (Grand Prix), 2 a course
        FIELD(0x338, int, scene_state);             // 1 while it takes input
        FIELD(0x388, int, transition);              // frames of a change between states, 0 when none runs
        FIELD(0x354, int, all_cup_shows);           // the cup the preview shows on All-Cup Tour
        FIELD(0x358, float, cup_slide);             // the x offset of all cups,
        FIELD(0x35C, float, cup_places[5][2]);      // then each cup's x and y as draw places it
        FIELD(0x384, int, state);                   // 0 while picking a cup, 1 a course, 2 OK
        FIELD(0x390, int, cup_count);               // the cups in the row, 5 with All-Cup Tour
        FIELD(0x394, int, roulette);                // frames of the random cup roulette of L+R
    };
} SceneCourseSelect;

// SceneMapSelect, the battle stage select
typedef struct
{
    union
    {
        FIELD(0x004, J2DOrthoGraph*, ortho);        // Scene::mOrtho
        FIELD(0x020, float, ok_frame);              // of its OK? animation, 0 without one
        FIELD(0x1F8, J2DScreen*, screen);           // SelectMapLayout.blo
        FIELD(0x204, J2DScreen*, sets[6]);          // SelectMap1.blo: the stages, set_count of them shown
        FIELD(0x24C, int, scene_state);             // 1 while it takes input
        FIELD(0x258, int, frame);                   // of its opening animation in map_init
        FIELD(0x260, int, stage);                   // the cursor's stage, in columns of two
        FIELD(0x268, int, set_count);
        FIELD(0x264, bool, picked);                 // A on the stage: its OK? comes up
        FIELD(0x26C, int, roulette);                // the frames of the random stage of L+R
    };
} SceneMapSelect;

// The LAN play screens, which NetGateApp runs instead of scenes
typedef struct LANEntry LANEntry;
typedef struct LANSelectMode LANSelectMode;
typedef struct LANTitle LANTitle;

struct LANEntry
{
    union
    {
        FIELD(0x00, int, state);
        FIELD(0x10, unsigned char, consoles);       // linked
        FIELD(0x11, unsigned char, own);            // this console's number, from 0
        FIELD(0x14, unsigned char, entered);        // a bit for every console that entered
        FIELD(0x15, unsigned char, karts[8]);       // per console
        FIELD(0x1D, bool, pairs);                   // co-op: two players in every kart
        FIELD(0x1E, bool, left);                    // everyone left LAN Entry, which goes back to its title
        FIELD(0x2C, int, waved);                    // this console entered (1) or left (3), for its animation
    };
};

typedef struct
{
    union
    {
        FIELD(0x00, unsigned char, mode);           // SELECT MODE's game mode: 0 a race, else a battle
        FIELD(0x01, unsigned char, level);          // its class
        FIELD(0x06, bool, pairs);                   // co-op
        FIELD(0x07, unsigned char, screens);        // 1, 2 or 4 screens
        FIELD(0x18, unsigned int, random);          // the same on every console, as shuffleKart needs
        FIELD(0x3C, unsigned char, karts[8]);       // per console, which LANEntry::start begins with
        SIZE(0x44);
    };
} LANPlayInfo;
extern LANPlayInfo gLANPlayInfo;
void LANPlayInfo__saveInfo(LANPlayInfo* info, LANSelectMode* mode);

// The screen fader, which the LAN play screens start themselves
#define FADER_BLACK 0
typedef struct JUTFader JUTFader;
typedef bool JUTFadeFn(JUTFader* fader, int frames);

typedef struct
{
    union
    {
        FIELD(0x0C, JUTFadeFn*, start_fade_in);     // startFadeIn
        FIELD(0x10, JUTFadeFn*, start_fade_out);    // startFadeOut
    };
} JUTFaderVtable;

struct JUTFader
{
    union
    {
        FIELD(0x00, const JUTFaderVtable*, vtable);
        FIELD(0x04, int, status);                   // mStatus: FADER_BLACK when the screen is black
    };
};

typedef struct
{
    union
    {
        FIELD(0x04, JUTFader*, fader);              // mFader
    };
} JFWDisplay;
extern JFWDisplay* System__mspDisplay;

// CharacterSelect3D, the character select's 3D preview. Only its tables are decompiled.
#define PREVIEW_PLAYERS 4
#define MOTIONS 3
#define KART_PART_COUNT 5               // KART_PARTS in skins.c
#define WHEELS 6
typedef struct LightObj LightObj;                   // character_select.c

// Per character (ECharID - 1), then Toadette's hair
typedef struct
{
    J3DModelData* data;
    ExModel* model;
    void* motions[2 * MOTIONS];         // its three animations, each followed by its J3DMtxCalc,
    void* blends[MOTIONS];              // then three that blend two of them
    void* eyes;                         // gut.btp in selectAnm.arc
} PreviewCharacter;

// Two per box, the right one first
typedef struct
{
    union
    {
        FIELD(0x00, bool, shown);                   // this frame
        FIELD(0x04, int, character);                // ECharID
        FIELD(0x08, float, position[3]);
        FIELD(0x14, float, rotation[3]);
        FIELD(0x20, float, scale);
        SIZE(0x38);
    };
} PreviewSeat;

// A box's kart
typedef struct
{
    union
    {
        FIELD(0x00, bool, shown);
        FIELD(0x04, int, kart);                     // EKartID
        SIZE(0x24);
    };
} PreviewKart;

typedef struct
{
    union
    {
        FIELD(0x08, J3DDrawBuffer*, opaque[PREVIEW_PLAYERS]);       // each box's draw buffers
        FIELD(0x18, J3DDrawBuffer*, translucent[PREVIEW_PLAYERS]);
        FIELD(0x28, PreviewCharacter, characters[CHARACTERS + 1]);
        FIELD(0x41C, ExModel*, shine);              // King Boo's, without a J3DModel
        FIELD(0x428, J3DModelData*, kart_parts[KARTS][KART_PART_COUNT]);    // 0 for a part the kart lacks
        FIELD(0x5CC, ExModel*, kart_bodies[KARTS]);         // a kart's ExModels: one for its body,
        FIELD(0x620, ExModel*, kart_arms[KARTS][WHEELS]);   // and per wheel one for its arm, shock and tire
        FIELD(0x818, ExModel*, kart_shocks[KARTS][WHEELS]);
        FIELD(0xA10, ExModel*, kart_tires[KARTS][WHEELS]);
        FIELD(0xC08, PreviewSeat, seats[PREVIEW_PLAYERS][2]);
        FIELD(0xDC8, PreviewKart, karts[PREVIEW_PLAYERS]);
        FIELD(0xFAC, LightObj*, lights[3]);         // for the right seat, and at [2] for the left one
    };
} CharacterSelect3D;
extern CharacterSelect3D* CharacterSelect3D__mCharacterSelect3D;

// The menus
void SceneCourseSelect__draw(SceneCourseSelect* scene);
void SceneCourseSelect__calc(SceneCourseSelect* scene);
void SceneCourseSelect__calcAnm(SceneCourseSelect* scene);
SceneCourseSelect* SceneCourseSelect__SceneCourseSelect(SceneCourseSelect* scene, void* archive, void* heap);
void SceneCourseSelect__init(SceneCourseSelect* scene);
void SceneCourseSelect__setTexture(SceneCourseSelect* scene);  // an ENTRY_HOOK of pages.c
void SceneMenu__draw(SceneMenu* menu);
void SceneMenu__calc(SceneMenu* menu);
void SceneMenu__mode_init(SceneMenu* menu);     // the parts of calc for the mode select
void SceneMenu__mode(SceneMenu* menu);
void SceneMenu__mode_end(SceneMenu* menu);
void SceneMenu__getCharSel(SceneMenu* menu, int* first, int* second);
void SceneMenu__setRaceData(SceneMenu* menu);
void SceneTitle__draw(SceneTitle* title);
void PrintMemoryCard__draw(void* card);
void SceneTitle__calc(SceneTitle* title);
void SceneMapSelect__draw(SceneMapSelect* scene);
void SceneMapSelect__calc(SceneMapSelect* scene);
void SceneMapSelect__calcAnm(SceneMapSelect* scene);
extern void* MenuBackground__mspMenuBackground;  // its J2DScreen at +0

// The title bar of the menus, which drops as a screen opens
typedef struct
{
    union
    {
        FIELD(0x004, int, shown);                   // which title
        FIELD(0x120, J2DPane*, title);              // T_Mozi, the title picture
    };
} MenuTitleLine;
#define TITLE_CHARACTERS 1

extern MenuTitleLine* MenuTitleLine__mspMenuTitleLine;

SceneMapSelect* SceneMapSelect__SceneMapSelect(SceneMapSelect* scene, void* archive, void* heap);
void SceneMapSelect__init(SceneMapSelect* scene);
void SceneMapSelect__reset(SceneMapSelect* scene);             // an ENTRY_HOOK of pages.c
void SceneMapSelect__map_init(SceneMapSelect* scene);
void CardAgent__ask(int command, int channel);
void NetGameMgr__start(void* net);
int LANEntry__calc(LANEntry* entry);
void LANEntry__draw(LANEntry* entry, const J2DOrthoGraph* graf);
int LANSelectMode__calc(LANSelectMode* mode);
void LANSelectMode__draw(LANSelectMode* mode, const J2DOrthoGraph* graf);
int LANTitle__calc(LANTitle* title);
void LANTitle__draw(LANTitle* title, const J2DOrthoGraph* graf);
void LANEntry__setRaceInfo(LANEntry* entry);

// A Scene, with its vtable after Scene's fields
typedef struct Scene Scene;
typedef void SceneFn(Scene* scene);
typedef void SceneDestroyFn(Scene* scene, short flags);
typedef struct
{
    union
    {
        FIELD(0x08, SceneDestroyFn*, destroy);
        FIELD(0x0C, SceneFn*, init);
        FIELD(0x10, SceneFn*, draw);
        FIELD(0x14, SceneFn*, calc);
    };
} SceneVtable;
struct Scene
{
    union
    {
        FIELD(0x08, const SceneVtable*, vtable);
    };
};
#define SCENE_MENU 1                    // Scene::SceneType
#define SCENE_COURSE 3
#define SCENE_MAP_SELECT 4

// SceneFactory, which SequenceApp makes and deletes with itself
typedef struct
{
    union
    {
        FIELD(0x00, void*, archives[15]);           // m_archives
        SIZE(0x48);
    };
} SceneFactory;
#define TITLELINE_ARCHIVE 8             // SceneFactory::m_archives
extern SceneFactory* SceneFactory__sInstance;
SceneFactory* SceneFactory__SceneFactory(SceneFactory* factory);
void SceneFactory__destroy(SceneFactory* factory, short flags);
void SceneFactory__loadData(SceneFactory* factory, int type, void* heap);
Scene* SceneFactory__createScene(SceneFactory* factory, int type, void* heap);
extern void* SequenceApp__mspSequenceApp;
bool SequenceApp__ready(void* app, int type);
extern void* Cup2D__mspCup2D;
extern void* BattleName2D__mspBattleName2D;

typedef struct
{
    union
    {
        FIELD(0x96C, int, state);
    };
} NetGameMgr;
#define NET_RUNNING 0xD                 // NetGameMgr's state: every console in lockstep
#define NET_ASLEEP 0xF                  // every console paused after sleep
extern NetGameMgr* NetGameMgr__mspNetGameMgr;
void NetGameMgr__sleep(NetGameMgr* net);
void NetGameMgr__awake(NetGameMgr* net);
void NetGameMgr__initPadConv(NetGameMgr* net);
void LANEntry__start(LANEntry* entry);
unsigned int SaveFile__getCRC(void* file, unsigned char* begin, unsigned char* end);
void SystemRecord__applyAudioSetting(SystemRecord* record);
typedef struct TARecord TARecord;                   // a Time Trial's time with who drove it
typedef struct GhostFile GhostFile;
TARecord* SystemRecord__getTARecord(SystemRecord* record, int course, int rank);     // ENTRY_HOOKs of records.c
int SystemRecord__rankTARecord(SystemRecord* record, int course, const TARecord* driven);
TARecord* SystemRecord__getBestLap(SystemRecord* record, int course);
void SystemRecord__setBestLap(SystemRecord* record, int course, const TARecord* lap);
bool GhostFile__updateKartPadRecord(GhostFile* ghost, const void* driven);
bool GhostFile__available(GhostFile* ghost, int course);
typedef struct GhostRecord GhostRecord;     // memory_card.c
bool GhostFile__analysisFileName(GhostRecord* record, const char* name);
extern char* SystemFile__mspFileNameString;
void CharacterSelect3D__calc(CharacterSelect3D* preview);
void CharacterSelect3D__draw(CharacterSelect3D* preview, int player, float aspect);
// The position and rotation (JGeometry::TVec3f) are passed by value, which means by pointer
void CharacterSelect3D__calcCharacter(CharacterSelect3D* preview, int player, int seat, int character,
                                      const float* position, const float* rotation, float scale);

// The race
void RaceInfo__setRace(RaceInfo* info, int mode, int karts, int players, int consoles, int panels);
extern const int SequenceInfo__RANKPOINT[8];        // the Grand Prix points for each place
Award2D* Award2D__Award2D(Award2D* award, void* heap);
void KartCam__DoCameraMode(KartCam* cam);
// Where a point on the course is on a screen, below 0 when it's behind the camera
int SiUtil__getScreenPosCheckMirror(int screen, const float* position, float* place);
void RaceInfo__setKart(RaceInfo* info, int kart, int kart_id, int driver, KartGamePad* pad, int co_driver,
                       KartGamePad* co_pad);
int KartInfo__getKartWeight(int kart_id);   // 0 light, 1 medium, 2 heavy
void GameAudio_Parameters_setKartType(unsigned char kart, int weight);
void GameAudio_Parameters_setChrType(unsigned char kart, int kart_id);
void RaceMgr__checkRank(RaceMgr* race);
unsigned int RaceBGMPlayer__getGoalBGMLabel(RaceBGMPlayer* player);  // an ENTRY_HOOK of teams.c
void RaceMgr__drawRace(RaceMgr* race);
bool RaceDirector__checkRaceEndForRace(RaceDirector* director);
bool RaceDirector__checkRaceEndForBalloonBattle(RaceDirector* director);
bool RaceDirector__checkRaceEndForBombBattle(RaceDirector* director);
bool RaceDirector__checkRaceEndForEscapeBattle(RaceDirector* director);
void RaceDirector__setPhaseWait(RaceDirector* director, int phase, bool fade_audio, bool fade_video, int frames);
extern const int RaceDirector__cFadeOutTime;
void KartChecker__setForceGoal(KartChecker* checker);
void KartCtrl__DynamicsReset(KartCtrl* ctrl);
void KartChecker__setPlayerKartColor(KartChecker* checker, KartInfo* kart_info);
void BombStart2D__init(BombStart2D* marks);
void PreRace2D__setLap(PreRace2D* prerace);
void Pause2D__setPadText(Pause2D* pause);
int Pause2D__getPauseStatus(void);       // Pause2D::PauseStatus, PAUSE_IDLE and the others in pause.c
void JUTVideo__setRenderMode(JUTVideo* video, const GXRenderModeObj* mode);
int VIGetTvFormat(void);
int VIGetDTVStatus(void);                // a component cable
void VISetNextFrameBuffer(void* frame_buffer);
void VISetBlack(int black);
void VIFlush(void);
const StartPoint* CrsData__getStartPoint(const CrsData* crs, unsigned char kart);
int CrsData__Ground__checkPosition(const CrsTriangle* triangle, void* plane, const float* position, const float* before,
                                   const float* corners);
void CrsGround__CrsGround(CrsGround* ground, Course* course);  // always the race's course, whatever course says
void CrsGround__search(CrsGround* ground, const float* position);   // the ground under it
float CrsGround__getHeight(const CrsGround* ground);
// The walls a sphere touches, dynamic objects included
void CrsGround__searchWall(CrsGround* ground, const float* position, const float* before, float radius, bool objects);

// The karts
void KartBody__RigidReflection(KartBody* body, KartBody* kart, KartBody* enemy, float* contact, float* normal, float a,
                               float b, float depth);
void KartCrash__MakeBombCrash(KartCrash* crash, void* item);
void KartCrash__MakeSpin(KartCrash* crash, void* item);
void KartCrash__MakeFreezeCrash(KartCrash* crash);
bool KartCtrl__CheckItem(KartCtrl* ctrl, int kart);
bool KartCtrl__CheckTandemItmGet(KartCtrl* ctrl, int kart);         // an item in the back rider's hand
bool KartCtrl__CheckTandemItmRollingGet(KartCtrl* ctrl, int kart);  // the roulette spinning for them
int KartCtrl__CheckWinner(KartCtrl* ctrl);
bool KartGame__CheckBalloon(KartGame* game);
bool KartAnime__IsGetItemAnime(KartAnime* anime, int kart);
bool KartAnime__IsRun(KartAnime* anime, int kart);  // the back rider turned around
// back as KartAnime::IsBack (1 for a banana), behind 1 to throw backwards
void KartAnime__MakeThrowAnime(KartAnime* anime, int back, int behind, int triple);
void KartGame__DoSlide(KartGame* game);
float KartGame__DoWarmUpRoll(KartGame* game);    // the drift: 150, -150 or 0
KartGamePad* KartCtrl__GetDriveCont(KartCtrl* ctrl, int kart);     // the pad of whoever drives the kart
KartGamePad* KartCtrl__GetCoDriveCont(KartCtrl* ctrl, int kart);   // and of the back rider, who uses the items
void KartDisp__MakeKartDisp(KartDisp* disp);
void Goal2D__calc(Goal2D* goal);
void Goal2D__drawGoal(Goal2D* goal);
void Goal2D__drawRetire(Goal2D* goal);
void Goal2D__sequenceVS(Goal2D* goal);
void Goal2D__sequenceMG(Goal2D* goal);
void Goal2D__setVSMGRank(Goal2D* goal);
int J2DManager__getStatus2Kart(int panel);
bool J2DManager__isHideRace2D(J2DManager* manager);
void KartDisp__MakeDispBodyPos(KartDisp* disp);
void KartGame__DoChapterOne(KartGame* game);
void KartGame__ItemWatchMan(KartGame* game, ItemObj* item);   // an ENTRY_HOOK of countdown.c
void KartTumble__MakeStarTumble(KartTumble* tumble);          // an ENTRY_HOOK of countdown.c
// How hard two bumping karts push each other. Returns true when the second isn't pushed.
bool KartBody__RigidReflectionPower(KartBody* body, KartBody* one, KartBody* two, float* power_one, float* power_two);
void KartThunder__ClearThunder(KartThunder* thunder);
void KartThunder__MakeThunder(KartThunder* thunder);          // an ENTRY_HOOK of teams.c
void KartItem__FallStealItem(KartItem* kart_item, int victim, int thief);   // the thief's KartItem
void JUTGamePad__CButton__update(void* button, const PADStatus* status, unsigned int stick);
void KartGamePad__compress(const PADStatus* status, unsigned char* data);
void KartGamePad__expand(KartGamePad* pad, const unsigned char* data);   // an ENTRY_HOOK of race.c
void KartItem__FallAllItem(KartItem* kart_item);
void KartStrat__DoMotor(KartStrat* strat, int motor);
void KartSound__DoKartMiniTuroboSound(KartSound* sound);
void KartSound__DoTandemVoice(KartSound* sound, int voice);
void KartSound__DoKartsetSeSound(KartSound* sound, unsigned int id);
void KartSound__DoHorn(KartSound* sound);
bool KartCtrl__CheckCamera(KartCtrl* ctrl, int kart);
void KartGame__DoStopItm(void* game);
void KartItem__ReleseWanWan(KartItem* item);
bool KartCheck__CheckSpecialDyn(KartCheck* check);  // in a rescue, a cannon, a pipe and so on
void KartCrash__ClearMatchlessTimer(KartCrash* crash);
void KartSound__DoStarStopSound(KartSound* sound);
void KartSoundMgr__dispose(void* sound);
void stEffectMgr__setExhaustStop(void* manager, int kart, bool stop);
extern void* stEffectMgr__spManager;
void GeographyObjManager__Collide_norm(void* manager, void* object, const int* kart, void* pos, void* radius);
int KartCtrl__GetCameraNum(KartCtrl* ctrl, int kart);
void JPEffectPerformer__setEffect(int effect, int kart, const float* position, int flag);
void JPEffectPerformer__setEffectEachCam(int effect, int kart, int screen, int flag);
void JPEffectPerformer__deleteKartEfctKoukasen(int kart, int screen);
JPABaseEmitter* JPEffectMgr__createEmt(void* effects, const char* name, const float* position);
void JPEffectMgr__deleteEmt(void* effects, JPABaseEmitter* emitter);
void J3DEfctBomb__changeColor(void* effect, unsigned char color);  // the bob-omb explosion's model

// Items and balloons
bool ItemObjMgr__IsSpecialCharacter(int character);
bool ItemObjMgr__IsAvailableRollingSlot(ItemObjMgr* items, int kart, unsigned int kind);
void ItemObjMgr__startItemShuffleSingle(ItemObjMgr* items, int kart, int color);
void ItemObjMgr__startItemShuffleDouble(ItemObjMgr* items, int kart);
bool ItemObjMgr__equipItemToKart(ItemObjMgr* items, int kind, int kart, int rider, bool effect, int color);
ItemObj* ItemObjMgr__getKartEquipItem(ItemObjMgr* items, int kart);    // in the back rider's hand, or 0
void ItemObjMgr__calc(ItemObjMgr* items);
// The hit between two items, by their JSUListIterators, when both collide
void ItemObjMgr__calcIsHitItem(ItemObjMgr* items, JSUPtrLink** first, JSUPtrLink** second);
int ItemShuffleMgr__calcSlot(void* shuffle, const KartSlotRankDataSet* rank_data, int special, int normal, bool combi);
int ItemObj__getSpecialKind(const int* kart, const char* character);
void ItemObj__setStateDisappear(ItemObj* item, bool start);
// Whether an item touches a kart, which gives the kart its hit. The bob-omb has its own.
bool ItemObj__IsHitKart(ItemObj* item, int kart, const float* position, float radius);
bool ItemBomb__IsHitKart(ItemObj* bomb, int kart, const float* position, float radius);
bool ItemRTurtle__searchTarget(ItemObj* shell, float range, bool battle);   // true when it found a kart to chase
void ItemFlyTurtle__find1StKartNo(ItemFlyTurtle* spiny);
bool ItemObj__tstAnyObjectHitting(const ItemObj* item);  // it touched an object, item or kart
void ItemObjMgr__initItemMaxNums(ItemObjMgr* items);
void ItemObjMgr__deleteMaxOverItem(ItemObjMgr* items, const JSUPtrList* released);  // removes the oldest
bool ItemShuffleMgr__doShuffle(ItemShuffleMgr* roulette);     // true when it stops
int ItemShuffleMgr__calcRndSpecialSlot(ItemShuffleMgr* roulette, int rank, const void* slots, bool combi);
int ItemGTurtleBig__calcColReaction(ItemObj* shell, ItemObj* other);
bool ItemGTurtleBig__checkKartColDisappear(ItemObj* shell, int kart);
typedef struct TBalloonManager TBalloonManager;     // battle.c
typedef struct TBalloonString TBalloonString;
void TBalloonManager__robRivalOfBalloon(TBalloonManager* thief_balloons, int rival);
void TBalloonManager__killBalloon(TBalloonManager* balloons, TBalloonString* string);
void KartCrash__DoDecBalloon(KartCrash* crash);     // one balloon fewer after a hit, in Balloon Battle
void KartCrash__DoMatchlessTimer(KartCrash* crash);  // counts mMatchlessTimer down and blinks, in a battle
// Creates a course's objects, and the balloons on the karts in Balloon Battle
typedef struct
{
    union
    {
        FIELD(0x490, bool, made);                   // the objects exist, and a race reset keeps them
        FIELD(0x491, bool, balloon_battle);         // three balloons on every kart, not one
    };
} GeographyObjManager;
void GeographyObjManager__checkGenObjList(GeographyObjManager* objects, const void* course);
void GeographyObjManager__createAllBalloonObj(GeographyObjManager* objects);
void GeographyObjManager__getKartCollidePosRadius(GeographyObjManager* objects, float* pos, float* radius, int kart);
extern GeographyObjManager* GeographyObjManager__gMgr;
void* ObjUtility__getPtrCourseArc(const char* path);    // a file in the course's archive, or 0
void* ObjUtility__getPtrMainArc(const char* path);      // in MRAM.arc

// 2D
void J2DFillBox(float x, float y, float width, float height, const unsigned int* color);
void J2DScreen__draw(J2DScreen* screen, float x, float y, const J2DOrthoGraph* graf);
bool J2DScreen__set(J2DScreen* screen, const char* name, unsigned int flags, void* archive);
bool J2DScreen__setPriority(J2DScreen* screen, const char* name, unsigned int flags, void* archive);
// One pane and its children, where the screen's last draw left its parents (clip is J2DScreen's mIsScissor)
void J2DPane__draw(J2DPane* pane, float x, float y, const J2DOrthoGraph* graf, bool clip, bool shown);
void J2DOrthoGraph__J2DOrthoGraph(J2DOrthoGraph* graf, float left, float top, float right, float bottom, float near,
                                  float far);
void J2DOrthoGraph__setPort(J2DOrthoGraph* graf);
void GXLoadPosMtxImm(float matrix[3][4], unsigned int id);
#define GX_LEQUAL 3
void GXSetZMode(int compare, int func, int update);
void J2DPicture__J2DPicture(J2DPicture* picture, JUTTexture* texture);
void J2DPicture__drawOut(J2DPicture* picture, const float* position, const float* texture);
void JUTTexture__storeTIMG(JUTTexture* texture, const ResTIMG* image, unsigned char tlut);
const ResTIMG* Kart2DCommon__getAsciiTexture(Kart2DCommon* common, char letter);
void K2DPicture__drawK2D(J2DPicture* picture, float x, float y, float width, float height, bool tev_mode);

// 3D
CharacterSelect3D* CharacterSelect3D__CharacterSelect3D(CharacterSelect3D* preview, void* heap);
J3DModelData* J3DModelLoaderDataBase__load(const void* file, unsigned int flags);
void J3DModelData__newSharedDisplayList(J3DModelData* model_data, unsigned int flags);
void J3DModelData__simpleCalcMaterial(J3DModelData* model_data, unsigned short index, const void* matrix);
void J3DModelData__makeSharedDL(J3DModelData* model_data);
void J3DAnmTexPattern__searchUpdateMaterialID(void* animation, J3DModelData* model_data);
void J3DMaterialTable__entryTexNoAnimator(J3DMaterialTable* materials, void* animation);
void* J3DNewMtxCalcAnm(unsigned int scaling, void* animation);
void* J3DUNewMtxCalcAnm(unsigned int scaling, void* first, void* second, void* third, void* fourth, int flag);
void ExModel__setModelData(ExModel* model, J3DModelData* model_data);
bool ExModel__createModel(ExModel* model, void* heap, unsigned int views, unsigned int flags, bool tex_mtx);
void ExModel__makeDL(ExModel* model);
void ExModel__lockDL(ExModel* model);
void ExModel__disableMipmap(J3DModelData* model_data);
void ExModel__newMaterialAnm(J3DMaterial* material);    // a J3DMaterialAnm for a material without one
void ExModel__setLightMask(J3DModelData* model_data, int light);
void ExModel__setEffectMtx(ExModel* model, void* matrix, unsigned int flag);
void ExModel__setBaseTRMtx(ExModel* model, Mtx matrix);
void ExModel__setBaseScale(ExModel* model, const float* scale);
void ExModel__simpleDraw(ExModel* model, unsigned int view, void* matrix, unsigned int flag);
void J3DDrawBuffer__frameInit(J3DDrawBuffer* buffer);
void J3DDrawBuffer__draw(J3DDrawBuffer* buffer);
int JUTNameTab__getIndex(JUTNameTab* names, const char* name);
typedef struct
{
    unsigned int words[4];
} SimpleDrawer;                         // draws a model one material at a time
void SimpleDrawer__SimpleDrawer(SimpleDrawer* drawer);
void SimpleDrawer__drawInit(SimpleDrawer* drawer, ExModel* model);
bool SimpleDrawer__loadPreDrawSetting(SimpleDrawer* drawer);

// The system
int strlen_(const char* text);
int snprintf_(char* text, unsigned int size, const char* format, ...);
void JUTException__panic_f(const char* file, int line, const char* format, ...);
// The crash screen's callbacks. The pre one runs before it shows, the post one after its dump.
typedef void (*JUTErrorHandler)(unsigned short error, void* context, unsigned int dsisr, unsigned int dar);
JUTErrorHandler JUTException__setPreUserCallback(JUTErrorHandler callback);
extern JUTErrorHandler JUTException__sPostUserCallback;
typedef struct
{
    union
    {
        FIELD(0x48, unsigned int, lines);   // mHeight, the screen's height in lines
        FIELD(0x54, float, line_height);    // mFontSizeY, a line is 2 more
    };
} JUTConsole;
extern JUTConsole* JUTException__sConsole;  // the crash screen's lines
void JUTConsole__print_f(JUTConsole* console, const char* format, ...);
typedef struct JUTConsoleManager JUTConsoleManager;
extern JUTConsoleManager* JUTConsoleManager__sManager;
void JUTConsoleManager__drawDirect(const JUTConsoleManager* manager, bool wait_retrace);
typedef struct
{
    union
    {
        FIELD(0x04, unsigned short, width);  // of the XFB it draws into
        FIELD(0x06, unsigned short, height);
        FIELD(0x08, unsigned short, stride);
        FIELD(0x0C, unsigned int, size);
        FIELD(0x14, unsigned short*, pixels);
    };
} JUTDirectPrint;
typedef struct
{
    union
    {
        FIELD(0x80, JUTDirectPrint*, print);
        FIELD(0x84, void*, pad);            // the JUTGamePad readPad reads, -1 for all four ports
    };
} JUTException;
extern JUTException* JUTException__sErrorManager;
void JUTException__readPad(JUTException* exception, unsigned int* trigger, unsigned int* button);
extern int SequenceApp__msScene;        // Scene::SceneType of the screen before a race, or the last one
void GameAudio_Main_startSystemSe(GameAudio_Main* audio, unsigned int sound);
void GameAudio_Main_startStreamBgm(GameAudio_Main* audio, unsigned int sound);
void GameAudio_Main_stopStreamBgm(GameAudio_Main* audio, unsigned int fade);  // in frames
void GameAudio_Main_startSequenceBgm(GameAudio_Main* audio, unsigned int sound);
void GameAudio_Main_fadeOutAll(GameAudio_Main* audio, unsigned int fade);      // in frames
void* JKRFileLoader__getGlbResource(const char* name, void* loader);
// By its path, like /mram/kart/mario_all/mario_k_body.bmd
void* JKRFileLoader__getGlbResourceByPath(const char* path);
void* ResMgr__getPtrFromArchive(int archive, const char* path);  // a file in one of ResMgr's archives, 0 is MRAM.arc
extern const char* const* const kartBody_settingPtr2[KARTS];  // kartBody.cpp: by kart ID, its .set paths in MRAM.arc
void* ResMgr__getDriverPtr(int data, int driver);   // ResMgr::getPtr(DriverDataId, DriverId), ECharID - 1
void* ResMgr__getKartPtr(int data, int kart);       // ResMgr::getPtr(KartDataId, EKartID)
void* operator_new(unsigned int size, void* heap, int alignment);
unsigned long long OSGetTime();          // in timebase ticks
#define OS_TICKS (*(unsigned int*)0x800000F8 / 4)  // timebase ticks a second: a quarter of the bus clock
typedef struct
{
    void* head;
    void* tail;
} OSThreadQueue;
typedef struct
{
    union
    {
        SIZE(0x318);
    };
} __attribute__((aligned(8))) OSThread;
void OSInitThreadQueue(OSThreadQueue* queue);
int OSCreateThread(OSThread* thread, void* (*function)(void*), void* argument, void* stack_top, unsigned int stack_size,
                   int priority, unsigned short attributes);
int OSResumeThread(OSThread* thread);
void OSSleepThread(OSThreadQueue* queue);
void OSWakeupThread(OSThreadQueue* queue);
bool EXILock(int channel, int device, void* unlocked);     // false while someone else has the channel
bool EXIUnlock(int channel);
int EXIGetID(int channel, int device, unsigned int* id);   // 0 without a device
int EXIGetType(int channel, int device, unsigned int* type);   // 0 without a device
void* JKRHeap__becomeCurrentHeap(void* heap);       // returns the previously current one
void JKRHeap__destroy(void* heap);
void* JKRExpHeap__create(unsigned int size, void* parent, bool error);
unsigned int JKRHeap__getFreeSize(void* heap);     // of a JKRExpHeap: its largest free block
extern void* JKRHeap__sSystemHeap;
void JKRHeap__free(void* data, void* heap);
void* JKRArchive__mount(const char* path, int mode, void* heap, int direction);
void* JKRDvdToMainRam(const char* path, void* to, int expand, unsigned int size, void* heap, int direction,
                      unsigned int offset, int* compression, unsigned int* got);
void* JKRArchive__mountMemory(void* buffer, void* heap, int direction);
void JKRArchive__destroy(void* archive, short flags);
void* JKRArchive__getGlbResource(unsigned int type, const char* name, void* archive);
// A file of an archive (SDIFileEntry)
typedef struct
{
    unsigned short id;
    unsigned short hash;
    unsigned int flags;                 // its kind in the top byte, then where its name is
    unsigned int offset;
    unsigned int size;
    void* data;                         // once loaded
} ArchiveFile;

// A JKRMemArchive, an archive read whole into memory
typedef struct
{
    union
    {
        FIELD(0x44, const unsigned int*, info);     // mArcInfoBlock, with the number of files at [2]
        FIELD(0x4C, ArchiveFile*, files);           // mFileEntries
        FIELD(0x64, const char*, header);           // mArcHeader, where the archive's file starts
        FIELD(0x6C, bool, owns_file);               // mIsOpen: the file is freed with the archive
    };
} JKRMemArchive;
typedef struct
{
    void* callback;                     // mCb, set while it waits or runs
    void* argument;                     // mArg
    void* message;                      // mMsg
} JKRTaskRequest;

typedef struct
{
    union
    {
        FIELD(0x2C, const void*, thread);           // mThreadRecord, its OSThread
        FIELD(0x8C, const JKRTaskRequest*, requests);   // mRequest
        FIELD(0x90, int, request_count);            // mRequestCnt
    };
} JKRTask;
extern JKRTask* System__mspLoTask;      // the JKRTask that loads in the background
bool JKRTask__request(JKRTask* task, void (*callback)(void*), void* argument, void* message);
const void* OSGetCurrentThread();
void __CARDSetDiskID(const void* id);
// Copies size bytes from to into ARAM at aram, both 32-byte aligned; plain copy: expand, size_out, heap 0, group -1
void* JKRAram__mainRamToAram(void* to, unsigned int aram, unsigned int size, int expand, unsigned int size_out,
                             void* heap, int group, unsigned int* done);
#define ARAM_STREAM_ROOM 0x8400         // JKRAramStream's buffer from the system heap, with room for its header
void* JKRDvdAramRipper__loadToAram(int entry, unsigned int aram, int expand, unsigned int offset, unsigned int end,
                                   unsigned int* read);    // 0 on failure, -1 into a given address
void* JKRAram__aramToMainRam(unsigned int aram, void* to, unsigned int size, int expand, unsigned int most, void* heap,
                             int group, unsigned int* read);
typedef struct
{
    union
    {
        FIELD(0x14, unsigned int, address);         // mAddress
        SIZE(0x24);
    };
} JKRAramBlock;
typedef struct
{
    union
    {
        FIELD(0x94, void*, heap);                   // mAramHeap
    };
} JKRAram;
extern JKRAram* JKRAram__sAramObject;
JKRAramBlock* JKRAramHeap__alloc(void* heap, unsigned int size, int tail);
void* GameApp__GameApp(void* app, unsigned int heap_size, const char* name, void* other_heap);
void* GameApp__destroy(void* app, int flags);
extern void* System__mspAppHeap;
void* JKRSolidHeap__create(unsigned int size, void* parent, bool report);
void JKRSolidHeap__adjustSize(void* heap);
bool JSUPtrList__remove(JSUPtrList* list, JSUPtrLink* link);
int DVDConvertPathToEntrynum(const char* path);
void DVDLow__Read(void* to, int size, int offset, void (*done)(unsigned int interrupt));
int DVDLowReadDiskID(void* id, void (*done)(unsigned int interrupt));
int DVDLowInquiry(void* info, void (*done)(unsigned int interrupt));
typedef struct
{
    union
    {
        FIELD(0x0C, int, state);                // of its command block
        FIELD(0x30, unsigned int, start);       // on the disc
        FIELD(0x34, unsigned int, length);
        FIELD(0x38, void*, callback);
        SIZE(0x3C);
    };
} DVDFileInfo;                          // a disc file opened by DVDOpen
int DVDOpen(const char* path, DVDFileInfo* info);
int DVDReadPrio(DVDFileInfo* info, void* address, int length, int offset, int priority);
#define DVD_PRIORITY 2                  // the one DVDRead uses
int DVDClose(DVDFileInfo* info);
int DVDFastOpen(int entry, DVDFileInfo* info);
unsigned int Course__getCourseBGM(const void* course);
unsigned int Course__getFinalLapBGM(const void* course);
extern unsigned int JASAramStream__sBlockSize;
extern unsigned int JASAramStream__sChannelMax;
extern bool JASAramStream__sFatalErrorFlag;
typedef struct
{
    unsigned char data[0x20];
} OSMessageQueue;
#define OS_MESSAGE_NOBLOCK 0
#define OS_MESSAGE_BLOCK 1
void OSInitMessageQueue(OSMessageQueue* queue, void** messages, int count);
int OSSendMessage(OSMessageQueue* queue, void* message, int flags);
int OSReceiveMessage(OSMessageQueue* queue, void** message, int flags);
int OSDisableInterrupts();
int OSRestoreInterrupts(int level);
unsigned int OSInterrupt__SetInterruptMask(unsigned int mask, unsigned int masked);    // the mask bits left to do
void __OSDispatchInterrupt(int exception, void* context);
typedef struct OSAlarm OSAlarm;
struct OSAlarm
{
    unsigned long long data[5];
};
void OSCreateAlarm(OSAlarm* alarm);
void OSSetAlarm(OSAlarm* alarm, long long ticks, void (*handler)(OSAlarm* alarm, void* context));
void OSCancelAlarm(OSAlarm* alarm);
int OSDisableScheduler();               // for wakes in an interrupt, with OSEnableScheduler and __OSReschedule after
int OSEnableScheduler();
void __OSReschedule();
typedef struct
{
    unsigned char data[0x18];
} OSMutex;
void OSInitMutex(OSMutex* mutex);
void OSLockMutex(OSMutex* mutex);
void OSUnlockMutex(OSMutex* mutex);
int DVDReadAbsAsyncPrio(DVDCommandBlock* block, void* address, int length, int offset, DVDCallback callback,
                        int priority);
int DVDGetDriveStatus(void);
int DVDCheckDisk(void);
int DVDCancelAsync(DVDCommandBlock* block, DVDCallback callback);
int DVDReadAsyncPrio(DVDFileInfo* info, void* address, int length, int offset, void* callback, int priority);
int DVDGetCommandBlockStatus(const DVDFileInfo* info);    // 0 when its read is done
void OSResetSystem(int reset, unsigned int code, int menu);
void DCInvalidateRange(void* address, unsigned int length);
void DCFlushRange(void* address, unsigned int length);
void DCStoreRange(void* address, unsigned int length);
void ICInvalidateRange(void* address, unsigned int length);
unsigned int ARInit(unsigned int* blocks, unsigned int count);    // ARAM's first free address
unsigned int ARAlloc(unsigned int size);
unsigned int ARGetSize(void);
void ARQInit(void);
struct ArqRequest;
void ARQPostRequest(struct ArqRequest* request, unsigned int owner, unsigned int type, unsigned int priority,
                    unsigned int source, unsigned int dest, unsigned int length, void (*done)(struct ArqRequest*));
void CARDInitCallback(void* task);      // runs when the memory card unlock's DSP task starts
// The SDK's sockets and IP address calls on the Broadband Adapter; wii_lan.c replaces them in Wii mode
typedef struct
{
    unsigned char length, family;
    unsigned short port;
    unsigned int address;
} SOSockAddr;
typedef struct
{
    int fd;
    short events, revents;
} SOPollFD;
int SOStartup(void* config);
int SOCleanup(void);
int SOSocket(int domain, int type, int protocol);
int SOClose(int socket);
int SOListen(int socket, int backlog);
int SOAccept(int socket, SOSockAddr* address);
int SOBind(int socket, const SOSockAddr* address);
int SOShutdown(int socket, int how);
int SORecvFrom(int socket, void* buffer, int length, int flags, SOSockAddr* address);
int SOSendTo(int socket, const void* buffer, int length, int flags, const SOSockAddr* address);
int SOSetSockOpt(int socket, int level, int name, const void* value, int length);
int SOFcntl(int socket, int command, int argument);     // takes ... in the SDK, an int at most
int SOPoll(SOPollFD* fds, unsigned int count, long long timeout);   // timeout in timebase ticks, negative for none
void IPGetMacAddr(const void* interface, unsigned char mac[6]);
void IPGetNetmask(const void* interface, unsigned char netmask[4]);
void IPGetAddr(const void* interface, unsigned char address[4]);
void IPGetAlias(const void* interface, unsigned char alias[4]);
void IPGetLinkState(const void* interface, int* state);
int IPGetConfigError(const void* interface);
int IPClearConfigError(void* interface);    // returns the error it cleared
typedef struct
{
    union
    {
        FIELD(0x4, int, state);         // 2: the link is up, then DHCP or AutoIP starts the stack
    };
} BBAMgr;
int BBAMgr__processDHCP(BBAMgr* manager);
int BBAMgr__processAutoIP(BBAMgr* manager);
bool BBAMgr__disconnecting(BBAMgr* manager, bool force);
extern volatile int UPnPHttpd__state;

// Reads size bytes at offset of a disc file into to; false on failure. The SDK wants to 32-byte aligned, size a
// multiple of 32 and offset a multiple of 4.
static bool disc_read(const char* const path, void* const to, const int size, const int offset)
{
    DVDFileInfo info;
    if (!DVDOpen(path, &info))
    {
        return 0;
    }
    DCInvalidateRange(to, size);
    const bool read = DVDReadPrio(&info, to, size, offset, DVD_PRIORITY) == size;
    DVDClose(&info);
    return read;
}
void C_MTXLookAt(void* mtx, const float* position, const float* up, const float* target);
float PSVECMag(const float* vector);
void GXDrawDone();
void GXInvalidateTexAll();

// A pane by its tag (its name in the BLO), in this one and its descendants, 0 if none
static inline J2DPane* pane_search(J2DPane* const pane, const unsigned long long tag)
{
    return pane->vtable->search(pane, tag);
}

// A screen's animation resets the pane every frame it runs, so call this after the animation, every frame
static inline void pane_move(J2DPane* const pane, const float x, const float y)
{
    pane->offset[0] += x;
    pane->offset[1] += y;
    pane->vtable->calc_mtx(pane);
}

// The pane and all its parents are visible
static inline bool pane_shows(const J2DPane* pane)
{
    while (pane)
    {
        if (!pane->visible)
        {
            return 0;
        }
        const JSUTree* const parent = (const JSUTree*)pane->tree.link.list;
        pane = parent ? parent->link.value : 0;
    }
    return 1;
}

// 0 outside a race
static inline RaceMgr* race_mgr()
{
    return RaceMgr__sRaceManager;
}

// 0 outside a race
static inline RaceInfo* race_info()
{
    const RaceMgr* const race = race_mgr();
    return race ? race->info : 0;
}

static inline KartChecker* kart_checker(const int kart)
{
    return race_mgr()->checkers[kart];
}

static inline KartCtrl* kart_ctrl()
{
    return KartCtrl__mCtrl;
}

static inline KartBody* kart_body(const int kart)
{
    return kart_ctrl()->bodies[kart];
}

// Out in knockout, balloon race or countdown. The kart still has a place, but nothing should rely on it.
static inline bool kart_gone(const int kart)
{
    return !(kart_body(kart)->game_status & GAME_IN_PLAY);
}

// Hit, or Lakitu brings it back
static inline bool kart_hit(const KartBody* const body)
{
    return (body->car_status & (CAR_HIT | CAR_RESCUE)) != 0;
}

static inline KartSound* kart_sound(const int kart)
{
    return kart_ctrl()->sounds[kart];
}

static inline unsigned int* pad_masks(const int kart)
{
    return kart_ctrl()->kart_pads[kart]->masks;
}

static inline ItemObjMgr* item_mgr()
{
    return ItemObjMgr__gItemMgr;
}

static inline Kart2DCommon* kart_2d()
{
    return Kart2DCommon__mspKart2DCommon;
}

// What its two riders hold
static inline ItemObj** held_items(const int kart)
{
    return item_mgr()->held[kart];
}

static inline const SCharDB* char_db(const int character)
{
    for (int i = 0; i < CHARACTERS; ++i)
    {
        if (KartInfo__cBabyMarioCharDB[i].id == character)
        {
            return &KartInfo__cBabyMarioCharDB[i];
        }
    }
    return KartInfo__cBabyMarioCharDB;
}

// A player, or in a battle a bot, which drives with a pad of its own
static inline bool kart_has_player(const int kart)
{
    const RaceInfo* const info = race_info();
    return info && kart < info->karts && info->kart_info[kart].drivers[0].pad;
}

// The kart a race screen follows, -1 for a screen that only watches
static inline int screen_kart(const RaceInfo* const info, const int screen)
{
    const int kart = info->screen_karts[screen];
    return info->watching[screen] || kart < 0 || kart >= info->karts ? -1 : kart;
}

// Where a race screen sits in the game's 2D port, which is as wide as the picture in 16:9
typedef struct
{
    int left, top, width, height;
} Screen;

static inline Screen race_screen(const RaceInfo* const info, const int screen)
{
    const float* const box = System__mspJ2DOrtho->box;
    const int screens = info->screens;
    const int width = (int)(box[2] - box[0]) / (screens > 2 ? 2 : 1);
    const int height = (int)(box[3] - box[1]) / (screens > 1 ? 2 : 1);
    const Screen place = {(int)box[0] + (screens > 2 ? screen % 2 * width : 0),
                          (int)box[1] + (screens > 2 ? screen / 2 * height : screen * height), width, height};
    return place;
}

static inline bool race_paused()
{
    return PauseManager__mIsPause;
}

// The highest KartChecker::mCurFrame, which stands still before the start and while paused
static inline int race_frame(KartChecker* const* const checkers, const int karts)
{
    int frame = 0;
    for (int i = 0; i < karts; ++i)
    {
        if (checkers[i]->frame > frame)
        {
            frame = checkers[i]->frame;
        }
    }
    return frame;
}

static inline void play_sound(const unsigned int sound)
{
    GameAudio_Main_startSystemSe(&sJAudio, sound);
}

// JAISound::pause
static inline void pause_music(JAISound* const sound, const bool pause)
{
    sound->status = pause ? sound->status | SOUND_PAUSED : sound->status & ~SOUND_PAUSED;
}

#define NOP 0x60000000

static inline void write_code(unsigned int* const word, const unsigned int value)
{
    if (*word != value)
    {
        *word = value;
        DCFlushRange(word, 4);
        ICInvalidateRange(word, 4);
    }
}

#endif
