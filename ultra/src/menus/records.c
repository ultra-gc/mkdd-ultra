// Time Trial records of the courses the game has no place for: a retro page's and a custom course's best time and
// best lap, kept in the game's save beside the settings (save.c). The game's own 16 keep their five times.

#define RECORDS_MARK 0x55524543         // UREC
#define RECORDS_AT 0x40                 // in a save's noise, past the settings
#define RECORDS 200
#define NO_KART 0xFF                    // TARecord::mKartID of a record nobody set
#define NO_TIME 5999999                 // RaceTime's MAX_TIME
#define GHOST_LOADED 2                  // GhostFile::mGhostType of a ghost from a memory card
#define GHOST_MOST 0xC000               // room for a staff ghost in the course heap (COURSE_HEAP_OTHERS)
#define GHOST_SIZE 0x8BB8               // a KartPadRecord, which a staff ghost file is
#define CUSTOM_KEY 0x80000000           // so a key is never the 0 of the game's own

struct TARecord
{
    unsigned char characters[2], kart, course;
    char name[4];
    int time;
};

typedef struct
{
    unsigned int key;                   // record_key's
    TARecord best, lap;
} CourseRecord;

// The newest first, so a full list loses the course that was driven longest ago
typedef struct
{
    unsigned int mark;
    int count;
    CourseRecord records[RECORDS];
} CourseRecords;

struct GhostFile
{
    union
    {
        FIELD(0xA048, int, type);       // mGhostType
    };
};

static CourseRecords s_records STATE;
static TARecord s_no_record STATE;      // what the game gets for a time nobody set
unsigned int ghost_key STATE;           // the course the ghost in memory was driven on, not static for the asm

_Static_assert(RECORDS_AT + sizeof(CourseRecords) <= sizeof(((FileData*)0)->noise), "the records don't fit the save");

// The key of a course's records: a custom course's checksum, 0 for the game's own. In a race that is the custom
// course that loaded; the cup select asks for the game's course in a place of a CUSTOM page.
static unsigned int record_key(const int course)
{
    int custom = custom_course - 1;
    for (int place = 0; custom_page && !RaceMgr__sRaceManager && place < RACE_COURSES; ++place)
    {
        if (SceneCourseSelect__mCourseData[place].id == course)
        {
            custom = place_custom(place);
        }
    }
    return custom >= 0 ? s_custom_courses[custom].crc | CUSTOM_KEY : 0;
}

static TARecord* no_record(void)
{
    s_no_record = (TARecord){.kart = NO_KART, .time = NO_TIME};
    return &s_no_record;
}

// A course's records, or null without them. To set one they come to the front of the list, new if need be.
static CourseRecord* course_record(const unsigned int key, const bool set)
{
    int at = 0;
    while (at < s_records.count && s_records.records[at].key != key)
    {
        ++at;
    }
    if (!set)
    {
        return at < s_records.count ? &s_records.records[at] : 0;
    }
    CourseRecord record = {key, *no_record(), *no_record()};
    if (at < s_records.count)
    {
        record = s_records.records[at];
    }
    else if (s_records.count < RECORDS)
    {
        ++s_records.count;
    }
    at = at < s_records.count ? at : s_records.count - 1;
    for (; at > 0; --at)
    {
        s_records.records[at] = s_records.records[at - 1];
    }
    s_records.records[0] = record;
    return &s_records.records[0];
}

// Only the best time is kept, so the other four ranks are empty
ENTRY_HOOK(0x801DB840, 0x3804FFDF, SystemRecord__getTARecord, record_time_ex)  // addi r0,r4,-0x21
TARecord* record_time_ex(SystemRecord* const record, const int course, const int rank)
{
    const unsigned int key = record_key(course);
    if (!key)
    {
        return SystemRecord__getTARecord(record, course, rank);
    }
    CourseRecord* const kept = rank ? 0 : course_record(key, 0);
    return kept ? &kept->best : no_record();
}

// The rank a time gets, from 1, or 0 for none
ENTRY_HOOK(0x801DB904, 0x9421FFE0, SystemRecord__rankTARecord, record_rank_ex)  // stwu r1,-0x20(r1)
int record_rank_ex(SystemRecord* const record, const int course, const TARecord* const driven)
{
    const unsigned int key = record_key(course);
    if (!key)
    {
        return SystemRecord__rankTARecord(record, course, driven);
    }
    CourseRecord* const kept = course_record(key, 1);
    if (kept->best.kart != NO_KART && driven->time >= kept->best.time)
    {
        return 0;
    }
    kept->best = *driven;
    return 1;
}

ENTRY_HOOK(0x801DBA7C, 0x3804FFDF, SystemRecord__getBestLap, record_lap_ex)  // addi r0,r4,-0x21
TARecord* record_lap_ex(SystemRecord* const record, const int course)
{
    const unsigned int key = record_key(course);
    if (!key)
    {
        return SystemRecord__getBestLap(record, course);
    }
    CourseRecord* const kept = course_record(key, 0);
    return kept ? &kept->lap : no_record();
}

ENTRY_HOOK(0x801DBB38, 0x3804FFDF, SystemRecord__setBestLap, record_set_lap_ex)  // addi r0,r4,-0x21
void record_set_lap_ex(SystemRecord* const record, const int course, const TARecord* const lap)
{
    const unsigned int key = record_key(course);
    if (!key)
    {
        SystemRecord__setBestLap(record, course, lap);
        return;
    }
    course_record(key, 1)->lap = *lap;
}

// Into a copy of the save that is about to be written (save_checksum_ex)
static void records_to_save(FileData* const data)
{
    s_records.mark = RECORDS_MARK;
    __builtin_memcpy(data->noise + RECORDS_AT, &s_records, sizeof(s_records));
}

static void records_from_save(const FileData* const data)
{
    __builtin_memcpy(&s_records, data->noise + RECORDS_AT, sizeof(s_records));
    if (s_records.mark != RECORDS_MARK || s_records.count < 0 || s_records.count > RECORDS)
    {
        s_records.count = 0;
    }
}

// The game keeps a ghost by its course's slot, which a retro or custom course shares with one of the game's own. The
// ghost in memory only races on the course it was driven on, and one from a memory card is always of the game's own.
ENTRY_HOOK(0x801DE010, 0x3CA30001, GhostFile__updateKartPadRecord, ghost_driven_ex)  // addis r5,r3,1
bool ghost_driven_ex(GhostFile* const ghost, const void* const driven)
{
    const unsigned int key = record_key(ResMgr__msCourseID);
    // A slower ghost of this course doesn't replace it, any ghost of another course does
    if (ghost->type && (ghost->type == GHOST_LOADED ? 0 : ghost_key) != key)
    {
        ghost->type = 0;
    }
    const bool taken = GhostFile__updateKartPadRecord(ghost, driven);
    ghost_key = taken ? key : ghost_key;
    return taken;
}

ENTRY_HOOK(0x801DE0FC, 0x3CA30001, GhostFile__available, ghost_available_ex)  // addis r5,r3,1
bool ghost_available_ex(GhostFile* const ghost, const int course)
{
    if ((ghost->type == GHOST_LOADED ? 0 : ghost_key) != record_key(course))
    {
        ghost->type = 0;
        return 0;
    }
    return GhostFile__available(ghost, course);
}

// A memory card's ghost file can't say which course of a slot it is, so only ghosts of the game's own are saved. For
// the others the menu after a Time Trial sees no ghost to save, in each of the three places it checks.
LINK_HOOK(0x8013A17C, 0x8003A048, ghost_to_save_r3)  // lwz r0,-0x5FB8(r3), GhostFile::mGhostType
LINK_HOOK(0x8013BBA0, 0x8003A048, ghost_to_save_r3)
LINK_HOOK(0x8013C0CC, 0x8004A048, ghost_to_save_r4)  // lwz r0,-0x5FB8(r4)
asm(R"(
    .macro ghost_to_save file
    lwz     0, -0x5FB8(\file)
    lis     12, ghost_key@ha
    lwz     12, ghost_key@l(12)
    cmpwi   12, 0
    beqlr
    li      0, 0
    blr
    .endm

    .pushsection .text
    .globl ghost_to_save_r3
ghost_to_save_r3:
    ghost_to_save 3
    .globl ghost_to_save_r4
ghost_to_save_r4:
    ghost_to_save 4
    .popsection
)");

// A custom course's staff ghost is its package's, in a Time Trial; without one there is none
CALL_HOOK(0x801CE96C, JKRDvdToMainRam, staff_ghost_ex)  // in ResMgr::loadCourseTask
void* staff_ghost_ex(const char* const path, void* const to, const int expand, const unsigned int size,
                     void* const heap, const int direction, const unsigned int offset, int* const compression,
                     unsigned int* const got)
{
    if (custom_course_loads())
    {
        const CustomCourse* const course = custom_chosen();
        unsigned int had = 0;
        void* ghost = gRaceInfo.mode == TIME_ATTACK ? custom_file(course, "staffghost.ght", 0, GHOST_MOST, heap, &had)
                                                    : 0;
        // The game reads a whole record, so a short file is dropped
        if (ghost && had < GHOST_SIZE)
        {
            JKRHeap__free(ghost, heap);
            ghost = 0;
        }
        return ghost;
    }
    return JKRDvdToMainRam(path, to, expand, size, heap, direction, offset, compression, got);
}
