// custom/pak.c on a pak in memory: every read the disc gets is one a console's drive takes (a buffer on 32 bytes, an
// offset on 4, a length on 32, ending less than 32 bytes past the file), the same pak as a file on a card, and a
// damaged index is turned down

#include "test.h"

#define PAK_ROOM 4096

static unsigned char s_disc[PAK_ROOM];
static unsigned int s_disc_size;

int DVDOpen(const char* const path, DVDFileInfo* const info)
{
    (void)path;
    info->length = s_disc_size;
    return 1;
}

int DVDClose(DVDFileInfo* const info)
{
    (void)info;
    return 1;
}

int DVDReadPrio(DVDFileInfo* const info, void* const address, const int length, const int offset, const int priority)
{
    (void)priority;
    CHECK((__UINTPTR_TYPE__)address % 32 == 0);
    CHECK(offset % 4 == 0 && length % 32 == 0 && length > 0);
    CHECK(offset >= 0 && offset + length < (int)info->length + 32);
    memcpy(address, s_disc + offset, length);
    return length;
}

// The card's file is the same memory
typedef struct
{
    unsigned int at;
} FIL;
typedef unsigned int UINT;
enum { FR_OK, FR_NO_FILE, FA_READ };

static int f_open(FIL* const file, const char* const path, const int mode)
{
    (void)path;
    (void)mode;
    file->at = 0;
    return FR_OK;
}

static int f_close(FIL* const file)
{
    (void)file;
    return FR_OK;
}

static unsigned int f_size(const FIL* const file)
{
    (void)file;
    return s_disc_size;
}

static int f_lseek(FIL* const file, const unsigned int at)
{
    file->at = at;
    return FR_OK;
}

static int f_read(FIL* const file, void* const to, const unsigned int size, UINT* const got)
{
    *got = file->at + size <= s_disc_size ? size : 0;
    memcpy(to, s_disc + file->at, *got);
    return FR_OK;
}

void DCInvalidateRange(void* const start, const unsigned int size)
{
    (void)start;
    (void)size;
}

void* JKRHeap__sSystemHeap;

void JKRHeap__free(void* const data, void* const heap)
{
    (void)heap;
    heap_free(data);
}

#include "../src/custom/pak.c"

// In the host's byte order, since pak.c reads words natively
static void word(const unsigned int at, const unsigned int value)
{
    memcpy(s_disc + at, &value, 4);
}

// Two ZIPs of 100 and 1000 bytes, byte i of the pak being i * 7
static void pak_make(void)
{
    for (int i = 0; i < PAK_ROOM; ++i)
    {
        s_disc[i] = i * 7;
    }
    memset(s_disc, 0, PAK_HEAD + 2 * sizeof(PakFile));
    word(0, PAK_MAGIC);
    word(4, 2);
    word(8, PAK_VERSION);
    word(12, 1312);
    word(32, 160);
    word(36, 100);
    strcpy((char*)s_disc + 40, "first.zip");
    word(96, 288);
    word(100, 1000);
    strcpy((char*)s_disc + 104, "second.zip");
    s_disc_size = 1312;
}

static bool reads(Pak* const pak, const int index, const unsigned int at, const unsigned int size, const int skew)
{
    static unsigned char room[2048] __attribute__((aligned(32)));
    const PakFile* const file = &pak->files[index];
    memset(room, 0xEE, sizeof(room));
    if (!pak_file_read(pak, file, at, room + 32 + skew, size))
    {
        return 0;
    }
    for (unsigned int i = 0; i < size; ++i)
    {
        if (room[32 + skew + i] != (unsigned char)((file->offset + at + i) * 7))
        {
            return 0;
        }
    }
    // Nothing before or behind it
    return room[31 + skew] == 0xEE && room[32 + skew + size] == 0xEE;
}

static void pak_shut(Pak* const pak)
{
    heap_free(pak->files);
    heap_free(pak);
    --s_pak_count;
}

static bool opens_with(const unsigned int at, const unsigned int value)
{
    pak_make();
    word(at, value);
    Pak* const pak = pak_open(PAK_PATH, 0);
    if (pak)
    {
        pak_shut(pak);
    }
    return pak != 0;
}

int main()
{
    for (int card = 0; card < 2; ++card)
    {
        pak_make();
        Pak* const pak = pak_open(PAK_PATH, card);
        CHECK(pak && s_pak_count == 1 && s_paks[0] == pak);
        CHECK(pak->count == 2 && !strcmp(pak->files[1].name, "second.zip"));
        for (int skew = 0; skew <= 3; skew += 3)
        {
            for (unsigned int at = 0; at <= 40; ++at)
            {
                for (unsigned int size = 1; size <= 960; size += 37)
                {
                    CHECK(reads(pak, 1, at, size, skew));
                }
            }
        }
        // Up to the pak's last byte, and not past a ZIP's end
        CHECK(reads(pak, 1, 0, 1000, 0) && reads(pak, 1, 999, 1, 1));
        CHECK(!pak_file_read(pak, &pak->files[0], 99, s_disc, 2) && !pak_file_read(pak, &pak->files[0], 101, s_disc, 0));
        pak_shut(pak);
    }

    CHECK(!opens_with(0, 0x504B0304));
    CHECK(!opens_with(4, 0) && !opens_with(4, 21) && !opens_with(4, 0x4000001));
    // Another version, and a pak that was cut short or has something after it
    CHECK(!opens_with(8, 0) && !opens_with(8, PAK_VERSION + 1) && !opens_with(12, 1311) && !opens_with(12, 1344));
    CHECK(!opens_with(96, 1313) && !opens_with(100, 1025) && !opens_with(96, 290));
    CHECK(!opens_with(96, 0xFFFFFFF0) && !opens_with(100, 0xFFFFFFF0));
    CHECK(opens_with(100, 1024));
    // No more than PAKS of them
    pak_make();
    for (int i = 0; i < PAKS; ++i)
    {
        CHECK(pak_open(PAK_PATH, i > 0));
    }
    CHECK(!pak_open(PAK_PATH, 1) && s_pak_count == PAKS);
    return test_end();
}
