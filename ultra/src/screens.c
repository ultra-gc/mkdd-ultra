// Ultra's changes to the game's screens, applied after a screen reads its BLO rather than in the disc's archives.
#define TAG_LETTERS 8                   // a pane's tag is its name in up to 8 letters

typedef struct
{
    const char* blo;
    const char* panes[TAG_LETTERS];     // hidden
} ScreenHides;

static const ScreenHides SCREEN_HIDES[] = {
    // L+R RANDOM, replaced by the page label
    {"CourseSelect_Under.blo", {"PICT_040", "PICT_041", "PICT_042", "PICT_043"}},
    {"SelectMapLayout.blo", {"Ran0", "Ran1", "Ran2", "Ran3"}},
    // The race intro's N_Remove, whose digits 8 and 9 showed in 16:9
    {"before_race.blo", {"N_Remove"}},
};

#define RESULT_PLACES 8
#define RESULT_PLACES_X (-200.0f)       // a column of places just left of 4:3, whose edges show in 16:9

static unsigned long long tag_of(const char* const name)
{
    unsigned long long tag = 0;
    for (int i = 0; i < TAG_LETTERS && name[i]; ++i)
    {
        tag = tag << 8 | (unsigned char)name[i];
    }
    return tag;
}

static J2DPane* screen_pane(J2DScreen* const screen, const char* const name)
{
    return pane_search(screen, tag_of(name));
}

static bool screen_is(const char* const name, const char* const blo)
{
    const char* const file = file_part(name);
    const int length = strlen_(blo);
    return same_letters(file, blo, length) && !file[length];
}

// Rebuilds a game BLO from one of our overlay deltas (delta in scrn.py). Format: BLOD and the chunk count, then per
// chunk 2 bytes for the source game chunk (0 for none), 2 for the patch count and 4 for the size, followed by the
// patches (offset, length and bytes, in words) or the chunk's bytes
#define BLO_HEADER 0x20
#define DELTA_HEAD 8
#define DELTA_CHUNK 8
#define DELTA_PATCH 4
#define DELTA_NAME 32

static const unsigned char* blo_chunk(const unsigned char* const blo, const int number)  // from 1
{
    const unsigned char* at = blo + BLO_HEADER;
    for (int i = 1; i < number; ++i)
    {
        at += big_endian(at + 4, 4);
    }
    return at;
}

static const unsigned char* delta_next(const unsigned char* const chunk)
{
    const unsigned char* at = chunk + DELTA_CHUNK;
    if (!big_endian(chunk, 2))
    {
        return at + big_endian(chunk + 4, 4);
    }
    for (int i = big_endian(chunk + 2, 2); i > 0; --i)
    {
        at += DELTA_PATCH + ((big_endian(at + 2, 2) + 3) & ~3);
    }
    return at;
}

// Allocated in the current heap, which is freed with the screen
static unsigned char* blo_rebuilt(const unsigned char* const blo, const unsigned char* const delta)
{
    const int count = big_endian(delta + 4, 4);
    int size = BLO_HEADER;
    const unsigned char* chunk = delta + DELTA_HEAD;
    for (int i = 0; i < count; ++i, chunk = delta_next(chunk))
    {
        size += big_endian(chunk + 4, 4);
    }
    size = (size + 31) & ~31;
    unsigned char* const out = operator_new(size, 0, 32);
    if (!out)
    {
        return 0;
    }
    __builtin_memset(out, 0, size);
    __builtin_memcpy(out, blo, BLO_HEADER);
    *(int*)(out + 8) = size;
    *(int*)(out + 12) = count;
    unsigned char* to = out + BLO_HEADER;
    chunk = delta + DELTA_HEAD;
    for (int i = 0; i < count; ++i, chunk = delta_next(chunk))
    {
        const int source = big_endian(chunk, 2), length = big_endian(chunk + 4, 4);
        const unsigned char* at = chunk + DELTA_CHUNK;
        __builtin_memcpy(to, source ? blo_chunk(blo, source) : at, length);
        for (int k = source ? big_endian(chunk + 2, 2) : 0; k > 0; --k)
        {
            const int bytes = big_endian(at + 2, 2);
            __builtin_memcpy(to + big_endian(at, 2), at + DELTA_PATCH, bytes);
            at += DELTA_PATCH + ((bytes + 3) & ~3);
        }
        to += length;
    }
    return out;
}

// While a screen reads a rebuilt BLO, its archive entry points at it, since the screen gets the size from the archive.
// The screen copies what it keeps, so the BLO is freed afterwards.
static ArchiveFile* s_rebuilt_file STATE;
static void* s_rebuilt STATE;
static void* s_game_blo STATE;
static unsigned int s_game_size STATE;

// Before a screen reads a BLO that has a delta in an overlay (pause2.bld for pause2.blo)
static void screen_rebuild(const char* const name, void* const archive)
{
    char delta_name[DELTA_NAME];
    const char* const file = file_part(name);
    const int length = strlen_(file);
    if (length >= DELTA_NAME || length < 1)
    {
        return;
    }
    __builtin_memcpy(delta_name, file, length + 1);
    delta_name[length - 1] = 'd';
    const unsigned char* const delta = archive ? overlay_resource(delta_name) : 0;
    void* const blo = delta ? JKRFileLoader__getGlbResource(name, archive) : 0;
    JKRMemArchive* const files = archive;
    for (int i = 0; blo && i < (int)files->info[2]; ++i)
    {
        ArchiveFile* const file = &files->files[i];
        unsigned char* const rebuilt = file->data == blo ? blo_rebuilt(blo, delta) : 0;
        if (rebuilt)
        {
            s_rebuilt_file = file;
            s_rebuilt = rebuilt;
            s_game_blo = file->data;
            s_game_size = file->size;
            file->data = rebuilt;
            file->size = big_endian(rebuilt + 8, 4);
            return;
        }
    }
}

static void screen_rebuilt(void)
{
    if (s_rebuilt_file)
    {
        s_rebuilt_file->data = s_game_blo;
        s_rebuilt_file->size = s_game_size;
        s_rebuilt_file = 0;
        JKRHeap__free(s_rebuilt, 0);
    }
}

// Resizes the pane as if the BLO had that size, around the same anchor
static void pane_resize(J2DPane* const pane, const float width, const float height)
{
    const float x = (pane->bounds[2] - pane->bounds[0]) / width, y = (pane->bounds[3] - pane->bounds[1]) / height;
    pane->bounds[0] /= x;
    pane->bounds[2] /= x;
    pane->bounds[1] /= y;
    pane->bounds[3] /= y;
    pane->anchor[0] /= x;
    pane->anchor[1] /= y;
    pane->vtable->calc_mtx(pane);
}

static void screen_changes(J2DScreen* const screen, const char* const name)
{
    for (int i = 0; i < COUNT(SCREEN_HIDES); ++i)
    {
        if (!screen_is(name, SCREEN_HIDES[i].blo))
        {
            continue;
        }
        for (int k = 0; k < TAG_LETTERS && SCREEN_HIDES[i].panes[k]; ++k)
        {
            J2DPane* const pane = screen_pane(screen, SCREEN_HIDES[i].panes[k]);
            if (pane)
            {
                pane->visible = 0;
            }
        }
    }
    if (screen_is(name, "menu_title_line.blo"))
    {
        J2DPicture* const title = (J2DPicture*)screen_pane(screen, "T_Mozi");
        if (title)
        {
            pane_resize((J2DPane*)title, TITLE_WIDTH, TITLE_HEIGHT);
            for (int i = 0; i < COUNT(title->corners); ++i)
            {
                title->corners[i] = WHITE;  // not yellow at the top
            }
        }
    }
    if (screen_is(name, "resultlayout.blo"))
    {
        for (int place = 1; place <= RESULT_PLACES; ++place)
        {
            char tag[] = "C4_0?";
            tag[4] = '0' + place;
            J2DPane* const pane = screen_pane(screen, tag);
            if (pane)
            {
                pane->offset[0] = RESULT_PLACES_X;
                pane->vtable->calc_mtx(pane);
            }
        }
    }
}

// A screen reads its BLO through one of these two
ENTRY_HOOK(0x80030170, 0x9421FFD0, J2DScreen__set, screen_set_ex)  // stwu r1,-0x30(r1)
bool screen_set_ex(J2DScreen* const screen, const char* const name, const unsigned int flags, void* const archive)
{
    screen_rebuild(name, archive);
    const bool read = J2DScreen__set(screen, name, flags, archive);
    screen_rebuilt();
    if (read)
    {
        screen_changes(screen, name);
    }
    return read;
}

ENTRY_HOOK(0x80030284, 0x9421FFD0, J2DScreen__setPriority, screen_set_priority_ex)  // stwu r1,-0x30(r1)
bool screen_set_priority_ex(J2DScreen* const screen, const char* const name, const unsigned int flags,
                            void* const archive)
{
    screen_rebuild(name, archive);
    const bool read = J2DScreen__setPriority(screen, name, flags, archive);
    screen_rebuilt();
    if (read)
    {
        screen_changes(screen, name);
    }
    return read;
}
