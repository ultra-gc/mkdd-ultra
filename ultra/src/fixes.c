// Always-on changes that fit nowhere else. They swap Mirror for 200cc, center mono music, allow more than nine laps,
// unlock everything, add the D-pad to the menus and grow the race heap.

#define EVERYTHING 0x1FFF01FF

// Clamps register reg to no more than most
asm(R"(
    .macro at_most reg, most
    cmpwi   \reg, \most
    ble     1f
    li      \reg, \most
1:
    .endm
)");

// 200cc replaces Mirror. The values come from Robichu's 200cc code as MKDD Plus uses it, the addresses from Ralf's
// table on gc-forever. Mirror races otherwise use the 150cc class (KartBody::InitBodyParam).
static float* const SPEEDS[] = {
    (float*)0x80361D4C,  // 150cc speed multiplier, 1.15 (50cc and 100cc before it, 0.9 and 1.0)
    SPEED_CAP,
    (float*)0x803C9EB4,  // red shell
    (float*)0x8035581C,  // green shell
    (float*)0x803C9E80,  // Bowser's shell
    (float*)0x803CA368,  // Spiny shell
    (float*)0x803CA420,  // Yoshi and Birdo's eggs
    (float*)0x803C9F54,  // fireballs
};
static const float SPEEDS_200CC[] = {1.5f, 248.0f, 128.0f, 128.0f, 512.0f, 46.5f, 160.0f, 696.0f};
static float s_speeds[COUNT(SPEEDS)] STATE;
static bool s_speeds_saved STATE;

static void set_speeds(const bool fast)
{
    if (!s_speeds_saved)
    {
        for (int i = 0; i < COUNT(SPEEDS); ++i)
        {
            s_speeds[i] = *SPEEDS[i];
        }
        s_speeds_saved = 1;
    }
    for (int i = 0; i < COUNT(SPEEDS); ++i)
    {
        *SPEEDS[i] = fast ? SPEEDS_200CC[i] : s_speeds[i];
    }
}

// In STEREO the game pans channel 0 left, so mono music plays only on the left. In JASAramStream::channelProc a
// one-channel stream gets channel 2's mChannelPan instead, which is centered (r0 = number of channels).
BRANCH_HOOK(0x8009AAF8, 0xC0430194, mono_stream_pan)  // lfs f2,0x194(r3)
asm(R"(
    .pushsection .text
    .globl mono_stream_pan
mono_stream_pan:
    lfs     2, 0x194(3)
    cmplwi  0, 1
    bne     1f
    lfs     2, 0x19C(3)
1:  b       mono_stream_pan_return
    .popsection
)");

// The class select starts on 150cc instead of 50cc, as in Tournament Edition (SceneMenu::reset, from the title)
BRANCH_HOOK(0x80158B04, 0x90DE2104, first_class)  // stw r6,0x2104(r30)
asm(R"(
    .pushsection .text
    .globl first_class
first_class:
    li      12, 2                   # 150cc, the index in mLevelID
    stw     12, 0x2104(30)
    b       first_class_return
    .popsection
)");

// A Chain Chomp that breaks loose goes 115 instead of 80 in 200cc, as in Robichu's code
BRANCH_HOOK(0x80221F90, 0xA80D8CB4, chain_chomp_speed)  // lha r0,-29516(r13)
asm(R"(
    .pushsection .text
    .globl chain_chomp_speed
chain_chomp_speed:
    lis     12, race_200cc@ha
    lbz     12, race_200cc@l(12)
    cmpwi   12, 0
    beq     1f
    lis     0, 0x42E6               # 115.0f
    stw     0, 0x30(31)
1:  lha     0, -29516(13)
    b       chain_chomp_speed_return
    .popsection
)");

struct PreRace2D
{
    union
    {
        FIELD(0x20, J2DScreen*, screen);
        FIELD(0x30, J2DPicture*, digits[3]);        // the class, ones first
        FIELD(0x80, J2DPicture*, laps);             // the digit after LAPS:
    };
};

static void show_digit(J2DPicture* const picture, const int digit)
{
    picture->vtable->change_texture(picture, kart_2d()->numbers[digit], 0);
}

// The race intro shows 200 CC instead of MIRROR
void prerace_200cc(PreRace2D* const prerace)
{
    static const unsigned char digits[] = {0, 0, 2};  // the ones, the tens, the hundreds

    for (int i = 0; i < COUNT(digits); ++i)
    {
        show_digit(prerace->digits[i], digits[i]);
    }
    PreRace2D__setLap(prerace);
}

BRANCH_HOOK(0x80154484, 0x48000134, prerace_200cc_case)  // b 0x801545B8, the Mirror case in PreRace2D::init
asm(R"(
    .pushsection .text
    .globl prerace_200cc_case
prerace_200cc_case:
    mr      3, 31                   # the PreRace2D
    bl      prerace_200cc
    b       PreRace2D__init_rest
    .popsection
)");

// RaceMgr::setRaceResult copies the lap times to RaceInfo::mLapTimes[8][10], which holds at most ten
BRANCH_HOOK(0x80189AB4, 0xA803002E, lap_times_cap)  // lha r0,0x2E(r3), in the lap times loop
asm(R"(
    .pushsection .text
    .globl lap_times_cap
lap_times_cap:
    lha     0, 0x2E(3)              # RaceMgr::mTotalLapNumber, the instruction that was here
    at_most 0, 10
    b       lap_times_cap_return
    .popsection
)");

// At the goal Race2D shows a pane per lap, but it has only nine per screen. Past nine it writes into the next
// screen's panes and crashes.
BRANCH_HOOK(0x8014F658, 0xA885002E, goal_laps_cap)  // lha r4,0x2E(r5), the loop's lap count
asm(R"(
    .pushsection .text
    .globl goal_laps_cap
goal_laps_cap:
    lha     4, 0x2E(5)              # RaceMgr::mTotalLapNumber, the instruction that was here
    at_most 4, 9
    b       goal_laps_cap_return
    .popsection
)");

// The lap counter (LAP 1/3) has digits 1 to 9 only, so ten laps show a green shell. From 10 on each picture is
// drawn twice, tens and ones, and the counter grows toward the middle of the screen.
enum { LAP_LABEL, LAP_NOW, LAP_SLASH, LAP_TOTAL };

// How much further right the ones go than the tens, or 0 for one digit
static float ones_shift(const int number, const float width)
{
    if (number < 10)
    {
        return 0.0f;
    }
    const int tens = glyph('0' + number / 10), ones = glyph('0' + number % 10);
    return width * (GLYPH_LEFT[tens] + GLYPH_WIDTH[tens] - GLYPH_OVERLAP - GLYPH_LEFT[ones]) / GLYPH;
}

static float pane_width(const J2DPicture* const picture)
{
    const J2DPane* const pane = (const J2DPane*)picture;
    return pane->bounds[2] - pane->bounds[0];
}

void lap_counter_ex(J2DPicture* const picture, float x, const float y, const float width, const float height,
                    const bool tev_mode)
{
    const Race2D* const race2d = Race2D__mThis;
    int screen = 0, part = 0;

    while (screen < COUNT(race2d->lap_counter) && race2d->lap_counter[screen][part] != picture)
    {
        if (++part == 4)
        {
            part = 0;
            ++screen;
        }
    }
    if (screen == COUNT(race2d->lap_counter) || part == LAP_LABEL)
    {
        K2DPicture__drawK2D(picture, x, y, width, height, tev_mode);
        return;
    }
    J2DPicture* const* const parts = race2d->lap_counter[screen];
    const int lap = ((const Race2D*)((const char*)race2d + screen * RACE2D_SCREEN))->lap + 1;
    const int laps = race_mgr()->laps;
    const float scale = width / pane_width(picture);
    const float now = ones_shift(lap, scale * pane_width(parts[LAP_NOW]));
    const float total = ones_shift(laps, scale * pane_width(parts[LAP_TOTAL]));
    const int number = part == LAP_NOW ? lap : part == LAP_TOTAL ? laps : 0;

    if (x > SCREEN_WIDTH / 2)
    {
        x -= total + (part == LAP_NOW ? now : 0.0f);
    }
    else if (part != LAP_NOW)
    {
        x += now;
    }
    if (number < 10)
    {
        K2DPicture__drawK2D(picture, x, y, width, height, tev_mode);
        return;
    }
    show_digit(picture, number / 10);
    K2DPicture__drawK2D(picture, x, y, width, height, tev_mode);
    show_digit(picture, number % 10);
    K2DPicture__drawK2D(picture, x + (part == LAP_NOW ? now : total), y, width, height, tev_mode);
}

CALL_HOOK(0x80146474, K2DPicture__drawK2D, lap_counter_ex)  // in Race2D::draw, for a screen's four pictures

// Race2D's array of digits has nine. Past nine it gets the 9, which lap_counter_ex draws over.
BRANCH_HOOK(0x80143358, 0x5464103A, laps_digit_cap)  // rlwinm r4,r3,2,0,29, the lap count in Race2D::Race2D
asm(R"(
    .pushsection .text
    .globl laps_digit_cap
laps_digit_cap:
    at_most 3, 9
    slwi    4, 3, 2                 # the instruction that was here
    b       laps_digit_cap_return
    .popsection
)");

BRANCH_HOOK(0x8014A9AC, 0x80121588, lap_digit_cap)  // lwz r0,0x1588(r18), a screen's lap minus one
asm(R"(
    .pushsection .text
    .globl lap_digit_cap
lap_digit_cap:
    lwz     0, 0x1588(18)           # the instruction that was here
    at_most 0, 8
    b       lap_digit_cap_return
    .popsection
)");

// Race2D::calcLap stores lap times in an array of ten, and setLayoutData reads past its end. Laps past ten go in the
// last slot.
#define LAP_TIMES 0x1600                // the first screen's array, the next screens' follow every RACE2D_SCREEN
#define LAP_TIME 0x20                   // one lap in it
#define LAST_LAP_TIME 10

WORD_HOOK(0x8014F3F0, 0x418100DC, 0x60000000)  // bgt 0x8014F4CC -> nop, the branch that skips laps past ten

BRANCH_HOOK(0x8014F44C, 0x57D72834, lap_time_slot)  // rlwinm r23,r30,5,0,26, the lap's slot in the array
asm(R"(
    .pushsection .text
    .globl lap_time_slot
lap_time_slot:
    mr      23, 30
    at_most 23, 10
    slwi    23, 23, 5
    b       lap_time_slot_return
    .popsection
)");

// Shows the last slot's time for a lap past ten. The offsets of the time's seven pictures and their digits in a lap
// slot are the ones setLayoutData uses.
void lap_time_past_ten(const char* const pictures, const char* const screen, const char* const race2d)
{
    static const unsigned short PICTURES[] = {0x698, 0x69C, 0x6A4, 0x6A8, 0x6B0, 0x6B4, 0x6B8};
    static const unsigned char DIGITS[] = {0x08, 0x04, 0x10, 0x0C, 0x1C, 0x18, 0x14};
    const char* const time = screen + LAP_TIMES + LAST_LAP_TIME * LAP_TIME;

    for (int i = 0; i < COUNT(PICTURES); ++i)
    {
        J2DPicture* const picture = *(J2DPicture* const*)(pictures + PICTURES[i]);
        const int digit = *(const int*)(time + DIGITS[i]);
        picture->vtable->change_texture(picture, *(const ResTIMG* const*)(race2d + 0x160 + 4 * digit), 0);
    }
}

BRANCH_HOOK(0x8014B154, 0x80121588, lap_time_shown)  // lwz r0,0x1588(r18), the lap whose time setLayoutData shows
asm(R"(
    .pushsection .text
    .globl lap_time_shown
lap_time_shown:
    lwz     0, 0x1588(18)           # the instruction that was here
    cmpwi   0, 10
    ble     1f
    mr      3, 14                   # the pictures of the screen
    mr      4, 18                   # what Race2D keeps of the screen
    mr      5, 28                   # Race2D
    bl      lap_time_past_ten
    b       Race2D__setLayoutData_lap_time_done
1:  b       lap_time_shown_return
    .popsection
)");

// The race intro hides lap counts above nine. From ten on, the digit shows the tens and LapO the ones (added to
// before_race.blo by menus.py, through screens.c).
#define TAG_LAP_ONES 0x4C61704F         // "LapO"

void prerace_laps(PreRace2D* const prerace)
{
    J2DPane* const ones = pane_search(prerace->screen, TAG_LAP_ONES);
    const int laps = race_mgr()->laps;

    if (!ones)
    {
        return;
    }
    ones->visible = laps >= 10 && laps < 100;
    if (!ones->visible)
    {
        return;
    }
    J2DPicture* const tens = prerace->laps;
    show_digit(tens, laps / 10);
    ((J2DPane*)tens)->visible = 1;
    J2DPicture* const picture = (J2DPicture*)ones;
    show_digit(picture, laps % 10);
    for (int i = 0; i < COUNT(picture->corners); ++i)
    {
        picture->corners[i] = tens->corners[i];
    }
    ones->offset[0] = ones_shift(laps, pane_width(tens));
    ones->vtable->calc_mtx(ones);
}

BRANCH_HOOK(0x80154674, 0x38000000, prerace_laps_hook)  // li r0,0, after the lap count digit in PreRace2D::init
asm(R"(
    .pushsection .text
    .globl prerace_laps_hook
prerace_laps_hook:
    mr      3, 31                   # the PreRace2D
    bl      prerace_laps
    li      0, 0
    b       prerace_laps_hook_return
    .popsection
)");

// Unlocks everything every frame in the menus, from cristian64's Everything Unlocked (Fixed) code. It starts on the
// title screen because the character select lays out its characters when it's created.
static void unlock_everything()
{
    gSystemRecord.unlocks = EVERYTHING;
}

// Set by the crash screen, which reads the pads itself
static bool s_crashed STATE;

// Copies the D-pad to the stick's buttons, 24 bits above the D-pad's, so the menus accept it as the stick. Not while
// racing, where the D-pad does the slide attack and the look back.
CALL_HOOK(0x8001DEB8, JUTGamePad__CButton__update, pad_buttons_ex)  // in JUTGamePad::read, for a port with a pad
void pad_buttons_ex(void* const button, const PADStatus* const status, unsigned int stick)
{
    if (!s_crashed)
    {
        const RaceMgr* const race = race_mgr();
        if (!race || race_paused() || race->director->race_end || race->info->demo)
        {
            stick |= (status->buttons & PAD_DIRECTIONS) << 24;
        }
    }
    JUTGamePad__CButton__update(button, status, stick);
}

// A ground triangle nearly on its side has a normal y of 0 after rounding to 16 bits, and a wheel over it gets a height
// of infinity, which makes the whole kart NaN. 35 of the 110 courses have them; the wheel gets the next triangle down.
ENTRY_HOOK(0x8017DDD4, 0x9421FF00, CrsData__Ground__checkPosition, check_position_ex)  // stwu r1,-256(r1)
int check_position_ex(const CrsTriangle* const triangle, void* const plane, const float* const position,
                      const float* const before, const float* const corners)
{
    if (triangle->normal_y == 0 && triangle->attribute != 2 && triangle->attribute != 18)
    {
        return 0;
    }
    return CrsData__Ground__checkPosition(triangle, plane, position, before, corners);
}

// A race has 5 explosion models (Bob-omb Blast 60), and Bob-omb tag can use them all at the goal. Past the last one
// the game colors a null model and crashes; here the blast goes off without one.
CALL_HOOK(0x802265F4, J3DEfctBomb__changeColor, bomb_color_ex)  // in BombEffectObj::startEfct
void bomb_color_ex(void* const effect, const unsigned char color)
{
    if (effect)
    {
        J3DEfctBomb__changeColor(effect, color);
    }
}

// The race heap is 0x650000 instead of 6 MB, since four players with eight karts need that on the busiest courses
// (SuperSamus, Extender issue #31). The award ceremony keeps its own heap meanwhile, so the race heap gets what fits.
// MRAM.arc's item files go into the App heap first, in the room freed by shrinking the keep heap (mram.c).
#define RACE_HEAP 0x650000
#define HEAP_HEADER 0x20                // what JKRExpHeap::create needs beyond the size, alignment included
static void items_in(void);             // mram.c
static void items_out(void);

CALL_HOOK(0x801CCF2C, GameApp__GameApp, race_app_ex)
void* race_app_ex(void* const app, const unsigned int size, const char* const name, void* const other_heap)
{
    (void)size;     // the game's 6 MB
    items_in();
    const unsigned int room = (JKRHeap__getFreeSize(System__mspAppHeap) - HEAP_HEADER) & ~0xFFFF;
    return GameApp__GameApp(app, room < RACE_HEAP ? room : RACE_HEAP, name, other_heap);
}

// At the end of RaceApp::~RaceApp, after its RaceMgr and everything built from the item files are gone
CALL_HOOK(0x801CD8BC, GameApp__destroy, race_app_gone_ex)
void* race_app_gone_ex(void* const app, const int flags)
{
    void* const gone = GameApp__destroy(app, flags);
    items_out();
    return gone;
}
