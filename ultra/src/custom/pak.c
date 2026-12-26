// Course paks: mkddu/courses.pak on the disc and mkddu/courses/*.pak on the card. A pak is a header, an index and the
// course ZIPs unchanged (course_pak.py). The disc's pak is how players without a card, such as on Dolphin, get custom
// courses. Only call from the game's lo task.

#define PAK_PATH "mkddu/courses.pak"
#define PAK_MAGIC 0x5550414B            // "UPAK", then the number of ZIPs, PAK_VERSION and the pak's size, in 32 bytes
#define PAK_VERSION 1
#define PAK_HEAD 32
#define PAK_BOUNCE 512
#define PAKS 8
#define PAK_NAME 20

// A ZIP in the pak's index, which follows the header
typedef struct
{
    unsigned int offset, size;          // in the pak
    char name[56];
} PakFile;

typedef struct
{
    bool card;                          // a file on the card, else the disc's
    DVDFileInfo disc;
    FIL fat;
    PakFile* files;                     // its index
    unsigned int count;
    char name[PAK_NAME];                // the start of its file name on the card, which the paks are sorted by
} Pak;

static unsigned char s_pak_bounce[PAK_BOUNCE] __attribute__((aligned(32))) STATE;     // for aligned DVD reads
static Pak* s_paks[PAKS] STATE;         // the disc's first, then the card's
static int s_pak_count STATE;

static bool pak_read(Pak* const pak, void* const to, const unsigned int size, const unsigned int at)
{
    if (pak->card)
    {
        UINT got = 0;
        return f_lseek(&pak->fat, at) == FR_OK && f_read(&pak->fat, to, size, &got) == FR_OK && got == size;
    }
    DCInvalidateRange(to, size);
    return DVDReadPrio(&pak->disc, to, size, at, DVD_PRIORITY) == (int)size;
}

#define SCAN_NAME "scan"                // a pak's last file: copies of the bytes the scan reads of each other file
#define SCAN_MOST 0x8000                // the largest part of one file
#define SCAN_PIECES 16

static const Pak* s_scan_pak STATE;
static unsigned int* s_scan_table STATE;        // where each file's part is in the scan file, and where the last ends
static unsigned int* s_scan_part STATE;         // a file's part: piece count, each piece's offset and size, their bytes
static const PakFile* s_scan_of STATE;          // the file s_scan_part is of, or null

static bool pak_file_read(Pak* pak, const PakFile* file, unsigned int at, void* to, unsigned int size);

static void pak_scan_close(void)
{
    if (s_scan_table)
    {
        JKRHeap__free(s_scan_table, JKRHeap__sSystemHeap);
    }
    if (s_scan_part)
    {
        JKRHeap__free(s_scan_part, JKRHeap__sSystemHeap);
    }
    s_scan_table = s_scan_part = 0;
    s_scan_pak = 0;
    s_scan_of = 0;
}

// Opens the pak's scan file if it has one, so the scan reads the pak front to back instead of all over the disc
static void pak_scan_open(Pak* const pak)
{
    const PakFile* const scan = &pak->files[pak->count - 1];
    const unsigned int bytes = pak->count * sizeof(unsigned int);
    pak_scan_close();
    if (__builtin_memcmp(scan->name, SCAN_NAME, sizeof(SCAN_NAME)) || scan->size < bytes)
    {
        return;
    }
    s_scan_table = operator_new((bytes + 31) & ~31u, JKRHeap__sSystemHeap, 32);
    s_scan_part = operator_new(SCAN_MOST, JKRHeap__sSystemHeap, 32);
    if (s_scan_table && s_scan_part && pak_file_read(pak, scan, 0, s_scan_table, bytes))
    {
        s_scan_pak = pak;
        return;
    }
    pak_scan_close();
}

// Moves the scan on to the pak's file at index and reads that file's part of the scan file, if the part is valid
static void pak_scan_file(Pak* const pak, const unsigned int index)
{
    s_scan_of = 0;
    if (pak != s_scan_pak || index >= pak->count - 1)
    {
        return;
    }
    const PakFile* const scan = &pak->files[pak->count - 1];
    const unsigned int from = s_scan_table[index], end = s_scan_table[index + 1];
    if (from % 4 || from >= end || end - from > SCAN_MOST || end > scan->size ||
        !pak_file_read(pak, scan, from, s_scan_part, end - from))
    {
        return;
    }
    const unsigned int pieces = s_scan_part[0];
    unsigned int bytes = sizeof(unsigned int) * (1 + 2 * (pieces <= SCAN_PIECES ? pieces : 0));
    for (unsigned int i = 0; i < pieces && pieces <= SCAN_PIECES && bytes <= end - from; ++i)
    {
        const unsigned int size = s_scan_part[2 + 2 * i];
        bytes = size <= SCAN_MOST ? bytes + size : SCAN_MOST + 1;
    }
    if (pieces && pieces <= SCAN_PIECES && bytes <= end - from)
    {
        s_scan_of = &pak->files[index];
    }
}

// Later reads of the file go to the pak again
static void pak_scan_file_end(void)
{
    s_scan_of = 0;
}

// size bytes of the scanned file from at, if a piece has them all
static bool pak_scanned(const unsigned int at, void* const to, const unsigned int size)
{
    const unsigned int pieces = s_scan_part[0];
    const unsigned char* bytes = (const unsigned char*)&s_scan_part[1 + 2 * pieces];
    for (unsigned int i = 0; i < pieces; ++i)
    {
        const unsigned int from = s_scan_part[1 + 2 * i], length = s_scan_part[2 + 2 * i];
        if (at >= from && at - from <= length && size <= length - (at - from))
        {
            __builtin_memcpy(to, bytes + (at - from), size);
            return 1;
        }
        bytes += length;
    }
    return 0;
}

#define PREVIEWS_NAME "previews"        // a pak's file before its scan file: a slot per other file, with its preview
#define PREVIEW_SLOT 0x5C20             // as a select screen shows it, or zeros (PREVIEW_SIZE in menus/pages.c)

// size bytes of the previews file from the slot of the pak's file at index on, in one read if both are on 32 bytes
static bool pak_preview(Pak* const pak, const unsigned int index, void* const to, const unsigned int size)
{
    for (unsigned int back = 1; back <= 2 && back <= pak->count; ++back)
    {
        const PakFile* const previews = &pak->files[pak->count - back];
        if (!__builtin_memcmp(previews->name, PREVIEWS_NAME, sizeof(PREVIEWS_NAME)))
        {
            return index + (size - 1) / PREVIEW_SLOT < pak->count - back &&
                   pak_file_read(pak, previews, index * PREVIEW_SLOT, to, size);
        }
    }
    return 0;
}

// The pak at that path into s_paks, if it is this version's, whole, and every ZIP in its index is inside it
static Pak* pak_open(const char* const path, const bool card)
{
    const unsigned int* const head = (const unsigned int*)s_pak_bounce;
    Pak* const pak = s_pak_count < PAKS ? operator_new(sizeof(Pak), JKRHeap__sSystemHeap, 4) : 0;
    if (!pak)
    {
        return 0;
    }
    pak->card = card;
    pak->files = 0;
    pak->name[0] = 0;
    if (!(card ? f_open(&pak->fat, path, FA_READ) == FR_OK : DVDOpen(path, &pak->disc)))
    {
        JKRHeap__free(pak, JKRHeap__sSystemHeap);
        return 0;
    }
    const unsigned int length = card ? f_size(&pak->fat) : pak->disc.length;
    bool fine = length >= PAK_HEAD && pak_read(pak, s_pak_bounce, PAK_HEAD, 0) && head[0] == PAK_MAGIC && head[1] &&
                head[1] <= (length - PAK_HEAD) / sizeof(PakFile) && head[2] == PAK_VERSION && head[3] == length;
    pak->count = head[1];
    pak->files = fine ? operator_new(pak->count * sizeof(PakFile), JKRHeap__sSystemHeap, 32) : 0;
    fine = pak->files && pak_read(pak, pak->files, pak->count * sizeof(PakFile), PAK_HEAD);
    for (unsigned int i = 0; fine && i < pak->count; ++i)
    {
        PakFile* const file = &pak->files[i];
        fine = file->offset % 4 == 0 && file->offset <= length && file->size <= length - file->offset;
        file->name[sizeof(file->name) - 1] = 0;
    }
    if (fine)
    {
        s_paks[s_pak_count++] = pak;
        return pak;
    }
    if (pak->files)
    {
        JKRHeap__free(pak->files, JKRHeap__sSystemHeap);
    }
    if (card)
    {
        f_close(&pak->fat);
    }
    else
    {
        DVDClose(&pak->disc);
    }
    JKRHeap__free(pak, JKRHeap__sSystemHeap);
    return 0;
}

// size bytes of a ZIP from at into to. A disc read goes straight into to when to is on 32 bytes and at on 4, the rest
// through the bounce buffer.
static bool pak_file_read(Pak* const pak, const PakFile* const file, unsigned int at, void* const to,
                          const unsigned int size)
{
    unsigned char* const into = to;
    const unsigned int straight = (__UINTPTR_TYPE__)to % 32 || at % 4 ? 0 : size & ~31u;
    if (at > file->size || size > file->size - at)
    {
        return 0;
    }
    if (file == s_scan_of && pak_scanned(at, to, size))
    {
        return 1;
    }
    at += file->offset;
    if (pak->card)
    {
        return pak_read(pak, to, size, at);
    }
    if (straight && !pak_read(pak, into, straight, at))
    {
        return 0;
    }
    for (unsigned int done = straight; done < size;)
    {
        const unsigned int skew = (at + done) % 4, left = size - done;
        const unsigned int part = left < PAK_BOUNCE - skew ? left : PAK_BOUNCE - skew;
        if (!pak_read(pak, s_pak_bounce, (skew + part + 31) & ~31, at + done - skew))
        {
            return 0;
        }
        __builtin_memcpy(into + done, s_pak_bounce + skew, part);
        done += part;
    }
    return 1;
}
