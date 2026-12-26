// The Class and Balloons rules, kart balloons (also in balloon race), Bob-omb Blast's bombs-to-win marks, and starts
// for a stage that has too few. Bomb karts are in bomb_karts.c.

#define COUNTER_SIZE 26                 // the balloon counter, in a bottom corner of every screen
#define COUNTER_MARGIN 16

// Indexed by RaceInfo::mRaceLevel. The game plays battles at 50cc, and level 3 (Mirror) is 200cc here.
static const char* const BATTLE_CLASSES[] = {"50cc", "100cc", "150cc", "200cc"};

static const char* const BALLOONS[] = {"normal", "1", "2", "4", "5", "6", "7", "8", "9", "10"};
static const char BALLOON_COUNTS[] = {3, 1, 2, 4, 5, 6, 7, 8, 9, 10};
SAME_COUNT(BALLOONS, BALLOON_COUNTS);

// GeographyObjManager::createAllBalloonObj gives balloons to mKartNum karts instead of mPlayerNum, so bots get them
WORD_HOOK(0x801F1D30, 0xA8A7001E, 0xA8A7001C)  // lha r5,0x1E(r7) -> lha r5,0x1C(r7)

// A battle puts each kart on the start with its number, and the game reads a missing one from address 0 (a crash on a
// console). DS Tart Top claims eight starts and has four, followed by the file's next part, so karts 5 to 8 would read
// that part as starts. The missing numbers get, in order, the starts whose number repeats or isn't a kart's, then a
// copy of a start moved ahead along its direction.
#define START_AHEAD 700.0f              // how far a copy moves ahead, per round of the starts

static StartPoint s_extra_starts[BATTLE_KARTS] STATE;

// The starts the table has room for before the file's next part. None counts as one, as the game reads it.
static int start_room(const SOblHeader* const bol)
{
    const unsigned int claimed = bol->start_count ? bol->start_count : 1;
    unsigned int end = ~0u;
    for (int i = 0; i < COUNT(bol->sections); ++i)
    {
        end = bol->sections[i] > bol->starts && bol->sections[i] < end ? bol->sections[i] : end;
    }
    const unsigned int room = end == ~0u ? claimed : (end - bol->starts) / sizeof(StartPoint);
    return room < claimed ? (int)room : (int)claimed;
}

static int start_of(const StartPoint* const starts, const int count, const int kart)
{
    for (int i = 0; i < count; ++i)
    {
        if (starts[i].kart == kart)
        {
            return i;
        }
    }
    return -1;
}

ENTRY_HOOK(0x8017DA10, 0x80C30004, CrsData__getStartPoint, start_point_ex)  // lwz r6,4(r3)
const StartPoint* start_point_ex(const CrsData* const crs, const unsigned char kart)
{
    const SOblHeader* const bol = crs->objects;
    const int count = start_room(bol);

    if (kart >= BATTLE_KARTS || !count)
    {
        return CrsData__getStartPoint(crs, kart);
    }
    const StartPoint* const starts = (const StartPoint*)((const char*)bol + bol->starts);
    const int own = start_of(starts, count, kart);
    if (own >= 0)
    {
        return &starts[own];
    }
    int missing = 0;                    // numbers below this one without a start, which take the spares first
    for (int k = 0; k < kart; ++k)
    {
        missing += start_of(starts, count, k) < 0;
    }
    for (int i = 0; i < count; ++i)
    {
        if ((starts[i].kart >= BATTLE_KARTS || start_of(starts, i, starts[i].kart) >= 0) && missing-- == 0)
        {
            return &starts[i];
        }
    }
    StartPoint* const extra = &s_extra_starts[kart];
    *extra = starts[missing % count];
    const float ahead = START_AHEAD * (missing / count + 1) / 10000.0f;
    extra->pos[0] += extra->front[0] * ahead;
    extra->pos[2] += extra->front[2] * ahead;
    return extra;
}

// The balloons on a kart
struct TBalloonManager
{
    union
    {
        FIELD(0x148, TBalloonString*, strings[3]);  // balloon n, up to 3
        FIELD(0x16D, unsigned char, shown);         // how many balloons it shows
        FIELD(0x16E, unsigned char, kart);          // mKartIdx
    };
};

// KartChecker starts with 3 balloons and incBalloon stops at 3
BRANCH_HOOK(0x80185948, 0x38A00003, balloons_start)  // li r5,3
BRANCH_HOOK(0x80187048, 0x2C040003, balloons_most)   // cmpwi r4,3
asm(R"(
    .pushsection .text
    .globl balloons_start
balloons_start:
    lis     5, race_balloons@ha
    lbz     5, race_balloons@l(5)
    b       balloons_start_return

    .globl balloons_most
balloons_most:
    lis     12, race_balloons@ha
    lbz     12, race_balloons@l(12)
    cmpw    4, 12                   # instead of cmpwi r4,3
    b       balloons_most_return
    .popsection
)");

// A kart shows at most three balloons. TBalloonManager::robRivalOfBalloon indexes them by the counts and writes past
// the array above 3, so then only the counts change.
CALL_HOOK(0x8018A974, TBalloonManager__robRivalOfBalloon, rob_balloon_ex)  // in RaceMgr::robRivalOfBalloon
void rob_balloon_ex(TBalloonManager* const thief_balloons, const int rival)
{
    const int thief = thief_balloons->kart;

    if (kart_checker(rival)->balloons < 3 && kart_checker(thief)->balloons <= 3)
    {
        TBalloonManager__robRivalOfBalloon(thief_balloons, rival);
    }
}

// TBalloonManager::calc only pops the top balloon, so starting with fewer than 3 leaves one floating. Removes every one
// above the count.
CALL_HOOK(0x8027DC84, TBalloonManager__killBalloon, pop_balloons_ex)
void pop_balloons_ex(TBalloonManager* const balloons, TBalloonString* const top)
{
    const int have = kart_checker(balloons->kart)->balloons;

    TBalloonManager__killBalloon(balloons, top);
    for (int n = balloons->shown - 1; n > have && n > 0; --n)
    {
        TBalloonString** const string = &balloons->strings[n];
        if (*string)
        {
            TBalloonManager__killBalloon(balloons, *string);
            *string = 0;
        }
    }
}

// The lowest port among a kart's pads (KartChecker::setPlayerKartColor), -1 for a CPU or bot
static int player_color(const KartInfo* const kart)
{
    int color = -1;
    for (int seat = 0; seat < 2; ++seat)
    {
        const KartGamePad* const pad = kart->drivers[seat].pad;
        if (pad && pad->port >= 0 && pad->port < 4 && (color < 0 || pad->port < color))
        {
            color = pad->port;
        }
    }
    return color;
}

// The next of the eight LAN colors no player uses (KartChecker::sPlayerKartColorTable), which all have pop effects
static int cpu_color(const RaceInfo* const info, const int kart)
{
    unsigned int used = 0;
    int before = 0;

    for (int k = 0; k < info->karts && k < RACE_KARTS; ++k)
    {
        const int color = player_color(&info->kart_info[k]);
        used |= color >= 0 ? 1u << color : 0;
        before += color < 0 && k < kart;
    }
    for (int color = 0; color < 8; ++color)
    {
        if (!(used >> color & 1) && before-- == 0)
        {
            return color;
        }
    }
    return kart;
}

// The CPUs' colors in balloon race. Not static, since the asm reads them.
unsigned char balloon_colors[RACE_KARTS] STATE;

// GeographyObjManager::checkGenObjList only creates kart balloons in Balloon Battle. The model falls back to MRAM.arc
// through main_file_ex in mram.c, but TBalloon::loadAnimation doesn't, so it gets the same fallback here.
CALL_HOOK(0x801F2150, GeographyObjManager__checkGenObjList, balloon_objects)  // in setObjectByCrsData
void balloon_objects(GeographyObjManager* const objects, const void* const course)
{
    const RaceInfo* const info = race_info();

    GeographyObjManager__checkGenObjList(objects, course);
    if (race_game_mode == MODE_BALLOON_RACE && info && !objects->made && !objects->balloon_battle)
    {
        for (int kart = 0; kart < RACE_KARTS; ++kart)
        {
            balloon_colors[kart] = cpu_color(info, kart);
        }
        objects->balloon_battle = 1;
        GeographyObjManager__createAllBalloonObj(objects);
        objects->balloon_battle = 0;
    }
}

void* main_file_ex(const char* path);  // mram.c

CALL_HOOK(0x8027E4C8, ObjUtility__getPtrCourseArc, balloon_animation)
void* balloon_animation(const char* const path)
{
    void* const file = ObjUtility__getPtrCourseArc(path);
    return file ? file : main_file_ex(path);
}

// CPUs have no balloon color (KartChecker::mPlayerKartColor) in a race, so they get balloon_colors
BRANCH_HOOK(0x801F1D18, 0x3BE00003, balloon_strings)  // li r31,3 in createAllBalloonObj
BRANCH_HOOK(0x8027D9D4, 0x8084001C, balloon_color)    // lwz r4,0x1C(r4) in TBalloonManager::reset
BRANCH_HOOK(0x8027DC48, 0x2C000004, balloon_pops)     // cmpwi r0,4 in TBalloonManager::calc
_Static_assert(MODE_BALLOON_RACE == 1, "balloon_strings and balloon_pops compare race_game_mode with 1");
_Static_assert(offsetof(TBalloonManager, kart) == 0x16E, "balloon_color reads it at 0x16E");
asm(R"(
    .pushsection .text
    .globl balloon_strings
balloon_strings:
    li      31, 3                   # the instruction that was here
    lis     12, race_game_mode@ha
    lbz     12, race_game_mode@l(12)
    cmpwi   12, 1                   # MODE_BALLOON_RACE
    bne     1f
    lis     12, race_balloons@ha
    lbz     12, race_balloons@l(12)
    cmpwi   12, 3
    bge     1f
    mr      31, 12
1:  b       balloon_strings_return

    .globl balloon_color
balloon_color:
    lwz     4, 0x1C(4)              # the instruction that was here
    cmplwi  4, 8
    blt     1f
    lbz     4, 0x16E(26)            # TBalloonManager::mKartIdx
    lis     12, balloon_colors@ha
    addi    12, 12, balloon_colors@l
    lbzx    4, 12, 4
1:  b       balloon_color_return

    .globl balloon_pops
balloon_pops:
    cmpwi   0, 4                    # the instruction that was here, for the bne after it
    beq     1f
    lis     12, race_game_mode@ha
    lbz     12, race_game_mode@l(12)
    cmpwi   12, 1                   # MODE_BALLOON_RACE
1:  b       balloon_pops_return
    .popsection
)");

// With more than three balloons the count is drawn, in Balloon Battle in a corner away from the radar
static void draw_balloons(const RaceMgr* const race)
{
    static const unsigned int colors[] = {0xFF5A50FF, 0x5A82FFFF, 0x5AE65AFF, 0xFFE646FF};
    const RaceInfo* const info = race->info;

    if (race_balloons <= 3 || !info || (info->mode != BALLOON_BATTLE && race_game_mode != MODE_BALLOON_RACE) ||
        race->director->race_end)
    {
        return;
    }
    const int screens = info->screens;
    set_race_port();
    for (int i = 0; i < screens && i < 4; ++i)
    {
        const int kart = screen_kart(info, i);
        const KartChecker* const checker = kart >= 0 ? race->checkers[kart] : 0;
        if (!checker)
        {
            continue;
        }
        const int balloons = checker->balloons < 0 ? 0 : checker->balloons > 99 ? 99 : checker->balloons;
        char text[4];
        snprintf_(text, sizeof(text), "X%d", balloons);
        const Screen screen = race_screen(info, i);
        const int y = screen.top + screen.height - COUNTER_MARGIN - COUNTER_SIZE;
        const unsigned int color = colors[checker->color >= 0 && checker->color < 4 ? checker->color : kart % 4];
        if (info->mode != BALLOON_BATTLE)
        {
            draw_middle(screen.left + screen.width / 2, y, COUNTER_SIZE, text, WHITE, color);
            continue;
        }
        const int width = line_width(text, COUNTER_SIZE);
        const int x = screens > 2 && i % 2 ? screen.left + screen.width - COUNTER_MARGIN - width
                                           : screen.left + COUNTER_MARGIN;
        draw_line(x, y, COUNTER_SIZE, text, WHITE, color);
    }
}

struct BombStart2D
{
    union
    {
        FIELD(0x1C, J2DScreen*, screen);
    };
};

// The second screen's marks in BombStart2P.blo ("StarA21" to "StarA23") and each screen's fourth, for three or more
// karts
static const unsigned long long SECOND_SCREEN_MARKS[] = {0x53746172413231ULL, 0x53746172413232ULL, 0x53746172413233ULL};
static const unsigned long long FOURTH_MARKS[] = {0x53746172413134ULL, 0x53746172423134ULL, 0x53746172433134ULL,
                                                  0x53746172413234ULL, 0x53746172423234ULL, 0x53746172433234ULL};

// BombStart2D loads no layout with one screen and then BombStart2D::init writes through null animations. One screen
// uses the two-screen layout with the second hidden.
WORD_HOOK(0x80178234, 0x48000200, 0x48000010)  // b 0x80178434 -> b 0x80178244: the b to the two-screen layout
CALL_HOOK(0x80178438, BombStart2D__init, bomb_marks_ex)  // in BombStart2D::BombStart2D
void bomb_marks_ex(BombStart2D* const marks)
{
    const RaceInfo* const info = race_info();
    const int screens = info->screens;
    J2DScreen* const screen = marks->screen;

    if (screens <= 2)
    {
        for (int i = 0; i < COUNT(FOURTH_MARKS); ++i)
        {
            pane_search(screen, FOURTH_MARKS[i])->visible = info->karts > 2;
        }
    }
    if (screens == 1)
    {
        for (int i = 0; i < COUNT(SECOND_SCREEN_MARKS); ++i)
        {
            pane_search(screen, SECOND_SCREEN_MARKS[i])->visible = 0;
        }
    }
    BombStart2D__init(marks);
}
