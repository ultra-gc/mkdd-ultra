// Shared code for the host tests (ultra.sh unit): a fake race on a stage drawn in characters, and stubs for the game.
// Each test is its own program.

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/ultra.h"

// Windows has no aligned_alloc, and what _aligned_malloc gives needs _aligned_free
#ifdef _WIN32
#include <malloc.h>
#define aligned_alloc(alignment, size) _aligned_malloc(size, alignment)
#define heap_free _aligned_free
#else
#define heap_free free
#endif

static int s_failures;

#define CHECK(check) ((check) ? (void)0 : (void)(++s_failures, printf("%s:%d: %s\n", __FILE__, __LINE__, #check)))

void JUTException__panic_f(const char* const file, const int line, const char* const format, ...)
{
    va_list args;
    va_start(args, format);
    printf("%s:%d: ULTRA_ASSERT(", file, line);
    vprintf(format, args);
    printf(")\n");
    va_end(args);
    exit(1);
}

static int test_end()
{
    if (s_failures)
    {
        printf("%d failed\n", s_failures);
        return 1;
    }
    printf("ok\n");
    return 0;
}

// The stage: rows of characters, each a cell STAGE_CELL wide starting at x 0 and z 0, with the ground at height 0:
// . ground, # a wall, ~ where a kart sinks, B a bridge STAGE_BRIDGE above ground, and a space for nothing
#define STAGE_CELL 500.0f
#define STAGE_BRIDGE 1000.0f

static const char* const* s_stage;
static int s_stage_rows;

static char stage_at(const int column, const int row)
{
    return row >= 0 && row < s_stage_rows && column >= 0 && column < (int)strlen(s_stage[row]) ? s_stage[row][column]
                                                                                                 : ' ';
}

void CrsGround__CrsGround(CrsGround* const ground, Course* const course)
{
    (void)course;
    memset(ground, 0, sizeof(*ground));
}

// The ground under a point, as the game finds it: the highest up to 100 above the point (Course::sGndThickness)
void CrsGround__search(CrsGround* const ground, const float* const position)
{
    const char at = stage_at((int)floorf(position[0] / STAGE_CELL), (int)floorf(position[2] / STAGE_CELL));
    const bool bridge = at == 'B' && position[1] + 100.0f >= STAGE_BRIDGE;
    ground->attribute = at == '.' || at == 'B' ? 1 : at == '#' ? 2 : at == '~' ? 5 : NO_GROUND;
    ground->height = bridge ? STAGE_BRIDGE : 0.0f;
    ground->normal[0] = ground->normal[2] = 0.0f;
    ground->normal[1] = 1.0f;
}

// How far the nearest wall reaches into the sphere, negative for none
void CrsGround__searchWall(CrsGround* const ground, const float* const position, const float* const before,
                           const float radius, const bool objects)
{
    (void)before;
    (void)objects;
    ground->depth = -1.0f;
    for (int row = 0; row < s_stage_rows; ++row)
    {
        for (int column = 0; column < (int)strlen(s_stage[row]); ++column)
        {
            const float x = fmaxf(column * STAGE_CELL, fminf(position[0], (column + 1) * STAGE_CELL));
            const float z = fmaxf(row * STAGE_CELL, fminf(position[2], (row + 1) * STAGE_CELL));
            const float away = hypotf(position[0] - x, position[2] - z);
            if (s_stage[row][column] == '#' && away < radius && radius - away > ground->depth)
            {
                ground->depth = radius - away;
            }
        }
    }
}

// Stubs for the rest of Ultra
static inline bool armed_bomb(const int kart)
{
    (void)kart;
    return 0;
}

static inline bool holdable(const ItemObj* const item)
{
    (void)item;
    return 0;
}

static inline int cpu_color(const RaceInfo* const info, const int kart)
{
    (void)info;
    return kart;
}

// No teams in these tests
static inline bool with_teams()
{
    return 0;
}

static inline bool teammates(const int kart, const int other)
{
    (void)kart;
    (void)other;
    return 0;
}

static inline bool rivals(const int kart, const int other)
{
    return kart != other;
}

static inline int team_color(const int kart)
{
    (void)kart;
    return -1;
}

#include "../src/battle/ways.c"

// The race
static RaceMgr s_race;
static RaceInfo s_info;
static Course s_course;
static CrsData s_crs_data;
static SColHeader s_collision;
static SOblHeader s_objects;
static KartChecker s_checkers[8];
static KartCtrl s_ctrl;
static KartBody s_bodies[8];
static KartCrash s_crashes[8];
static ItemObjMgr s_items;
static ItemObj* s_equipped[8];          // what ItemObjMgr::getKartEquipItem gives
RaceMgr* RaceMgr__sRaceManager;         // the game's globals, set by new_race
KartCtrl* KartCtrl__mCtrl;
ItemObjMgr* ItemObjMgr__gItemMgr;
bool PauseManager__mIsPause;

ItemObj* ItemObjMgr__getKartEquipItem(ItemObjMgr* const items, const int kart)
{
    (void)items;
    return s_equipped[kart];
}

// The game's heaps
void* operator_new(const unsigned int size, void* const heap, const int alignment)
{
    (void)heap;
    (void)alignment;
    return aligned_alloc(32, (size + 31) & ~31u);
}

unsigned int JKRHeap__getFreeSize(void* const heap)
{
    (void)heap;
    return 0x1000000;
}

void KartChecker__setPlayerKartColor(KartChecker* const checker, KartInfo* const kart_info)
{
    (void)checker;
    (void)kart_info;
}

// A new race on a stage, the karts at 0, 0 until they're placed
static void new_race(const char* const* const stage, const int rows, const int mode, const int karts)
{
    memset(&s_race, 0, sizeof(s_race));
    memset(&s_info, 0, sizeof(s_info));
    memset(s_checkers, 0, sizeof(s_checkers));
    memset(&s_ctrl, 0, sizeof(s_ctrl));
    memset(s_bodies, 0, sizeof(s_bodies));
    memset(s_crashes, 0, sizeof(s_crashes));
    memset(s_equipped, 0, sizeof(s_equipped));
    s_stage = stage;
    s_stage_rows = rows;
    int columns = 0;
    for (int row = 0; row < rows; ++row)
    {
        columns = (int)strlen(stage[row]) > columns ? (int)strlen(stage[row]) : columns;
    }
    s_collision.cells[0] = columns;
    s_collision.cells[1] = rows;
    s_collision.start[0] = s_collision.start[1] = 0;
    s_collision.cell[0] = s_collision.cell[1] = (unsigned int)STAGE_CELL;
    s_objects.object_count = 0;
    s_crs_data.collision = &s_collision;
    s_crs_data.objects = &s_objects;
    s_course.crs_data = &s_crs_data;
    s_info.mode = mode;
    s_info.karts = karts;
    s_race.info = &s_info;
    s_race.course = &s_course;
    for (int kart = 0; kart < karts; ++kart)
    {
        s_race.checkers[kart] = &s_checkers[kart];
        s_checkers[kart].kart = kart;
        s_checkers[kart].balloons = 3;
        s_checkers[kart].frame = 1;
        s_ctrl.bodies[kart] = &s_bodies[kart];
        s_bodies[kart].crash = &s_crashes[kart];
        s_bodies[kart].kart = kart;
    }
    RaceMgr__sRaceManager = &s_race;
    KartCtrl__mCtrl = &s_ctrl;
    ItemObjMgr__gItemMgr = &s_items;
    forget_costs();
    reset_map();
}

// A kart at a point on the stage, facing at an angle from +z towards +x (its left is +x when it faces +z)
static void place_kart(const int kart, const float x, const float z, const float degrees)
{
    const float angle = degrees * 3.14159265f / 180.0f;
    float(*const m)[4] = s_bodies[kart].mtx;
    memset(m, 0, sizeof(s_bodies[kart].mtx));
    m[0][0] = cosf(angle);
    m[2][0] = -sinf(angle);
    m[1][1] = 1.0f;
    m[0][2] = sinf(angle);
    m[2][2] = cosf(angle);
    m[0][3] = s_bodies[kart].pos[0] = x;
    m[2][3] = s_bodies[kart].pos[2] = z;
}

static void build_whole_map()
{
    while (!map_done())
    {
        build_map(0.0f);
    }
}

static void search_from(const int kart)
{
    search_map(costs_of(kart), open_node(s_bodies[kart].pos[0], s_bodies[kart].pos[1], s_bodies[kart].pos[2]));
    s_searched[kart] = 1;
}
