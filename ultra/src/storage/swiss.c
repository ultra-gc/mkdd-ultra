// The card Swiss reads during the game, through the disc window (disc_window.c) added to a copy of Swiss's fragment
// list (swiss_open). Only call from the game's lo task.

#define SWISS_VARS ((void* volatile*)0x800009B4)  // Swiss's VAR_FRAG_LIST and VAR_EXI_REGS, swapped before v0.6r1788
#define SWISS_EXI2 10                   // VAR_EXI2_REGS in SWISS_VARS
#define SWISS_DISC (*(volatile unsigned char*)0x800009B0)   // VAR_CURRENT_DISC, the file of the disc's fragments
#define SWISS_MOST 256                  // fragments in its list
#define SWISS_SECTOR 0xFFFFFFFFFFFFull  // a fragment's first sector in data

// One of Swiss's: offset and size on the disc, then 8 bits of file, 8 of device and 48 of the first sector
typedef struct
{
    unsigned int offset, size;
    unsigned long long data;
} SwissFrag;

static SwissFrag* s_swiss_frags STATE;  // a copy of Swiss's list with the window added at its end, 0 without
static SwissFrag* s_swiss_list STATE;   // Swiss's own
static void* volatile* s_swiss_var STATE;   // Swiss's pointer to its list, aimed at the copy during our reads
static int s_swiss_count STATE;         // Swiss's fragments
static const SdPort* s_swiss_port STATE;  // where Swiss's card is

static bool is_exi(const void* const registers)
{
    const unsigned int at = (unsigned int)registers;
    return at >= (unsigned int)SPI_SD_EXI && at < (unsigned int)(SPI_SD_EXI + 3 * 5) &&
           (at - (unsigned int)SPI_SD_EXI) % 0x14 == 0;
}

static bool swiss_uses(const int channel)
{
    const void* const registers = (const void*)(SPI_SD_EXI + channel * 5);
    return SWISS_VARS[0] == registers || SWISS_VARS[2] == registers || SWISS_VARS[SWISS_EXI2] == registers;
}

// Points Swiss at the copy for one of our reads. Swiss never finishes a read outside every fragment, so our reads stay
// inside the window.
static void swiss_aim(const unsigned int sector)
{
    SwissFrag* const window = &s_swiss_frags[s_swiss_count];
    window->data = (window->data & ~SWISS_SECTOR) | sector;
    *s_swiss_var = s_swiss_frags;
}

static void swiss_back(void)
{
    *s_swiss_var = s_swiss_list;
}

// Swiss's list in that slot of its variables, with count fragments and the disc among them; 0 if it isn't one
static SwissFrag* swiss_list(const int slot, int* const count)
{
    SwissFrag* const list = SWISS_VARS[slot];
    const unsigned int at = (unsigned int)list;
    bool disc = 0, ended = 0;
    if (at < 0x80000000 || at % 4)
    {
        return 0;
    }
    // Swiss keeps it at the top of main memory
    for (*count = 0; *count < SWISS_MOST && at + (*count + 1) * sizeof(SwissFrag) <= 0x81800000 && !ended; ++*count)
    {
        ended = !list[*count].size;
        disc |= list[*count].data >> 56 == SWISS_DISC && !list[*count].offset && list[*count].size >= 0x600;
    }
    *count -= ended;
    return disc && ended ? list : 0;
}

// Whether Swiss reads this fragment from a card by sector: the disc itself on a card over EXI, or a file of Swiss's
// patches laid over the disc (device 1), which on a GC Loader is on the card in it. Other devices keep a path or a
// file handle in data.
static bool swiss_by_sector(const SwissFrag* const frag, const bool exi)
{
    const unsigned int device = frag->data >> 48 & 0xFF;
    const unsigned long long sector = frag->data & SWISS_SECTOR;
    return frag->data >> 56 == SWISS_DISC && frag->size >= 2 * SECTOR_SIZE && !(frag->offset % 4) && sector &&
           !(sector >> 32) && (device == 1 || (exi && !device && !frag->offset));
}

// Whether the window reads that card in sectors of 512 bytes: frag's first two sectors have to match the disc. Two
// identical sectors prove nothing, as a drive ignores the sector and a FlippyDrive counts it in bytes.
static bool swiss_reads(const SwissFrag* const frag)
{
    static unsigned char start[2 * SECTOR_SIZE] __attribute__((aligned(32))) STATE;
    static DVDFileInfo disc STATE;
    const unsigned int sector = frag->data & SWISS_SECTOR;
    disc.start = frag->offset;
    disc.length = sizeof(start);
    DCInvalidateRange(start, sizeof(start));
    if (DVDReadPrio(&disc, start, sizeof(start), 0, DVD_PRIORITY) != sizeof(start) ||
        !__builtin_memcmp(start, start + SECTOR_SIZE, SECTOR_SIZE))
    {
        return 0;
    }
    for (int i = 0; i < 2; ++i)
    {
        if (!window_sectors(sector + i, 1, s_sector_bounce) ||
            __builtin_memcmp(s_sector_bounce, start + i * SECTOR_SIZE, SECTOR_SIZE))
        {
            return 0;
        }
    }
    return 1;
}

static bool swiss_failed(const char* const why, const unsigned int what)
{
    s_report_at += snprintf_(disk_report + s_report_at, sizeof(disk_report) - s_report_at, "SWISS %s %X. ", why, what);
    s_report_at = s_report_at < (int)sizeof(disk_report) ? s_report_at : (int)sizeof(disk_report) - 1;
    return 0;
}

// Adds a window past the disc to a copy of Swiss's fragment list and maps it to the card, so Swiss's own driver does
// the reads and we never touch the card. The window takes the device of a fragment Swiss reads by sector, and is
// checked against that fragment first.
static bool swiss_open(void)
{
    const bool swapped = is_exi(SWISS_VARS[0]), exi = swapped || is_exi(SWISS_VARS[2]);
    int count = 0, slot = swapped ? 2 : 0;
    SwissFrag* list = swiss_list(slot, &count);
    if (!list && !exi)
    {
        slot = 2;                       // before v0.6r1788, without a device on EXI
        list = swiss_list(slot, &count);
    }
    SwissFrag* const frags = list ? operator_new((count + 2) * sizeof(SwissFrag), JKRHeap__sSystemHeap, 8) : 0;
    if (!frags)
    {
        return swiss_failed(list ? "NO ROOM" : "NO LIST", (unsigned int)SWISS_VARS[0]);
    }
    __builtin_memcpy(frags, list, count * sizeof(SwissFrag));
    frags[count].offset = WINDOW_AT;
    frags[count].size = WINDOW_SPAN;
    frags[count + 1].offset = frags[count + 1].size = 0;
    frags[count + 1].data = 0;
    s_swiss_frags = frags;
    s_swiss_list = list;
    s_swiss_var = &SWISS_VARS[slot];
    s_swiss_count = count;
    window_open(swiss_aim, swiss_back);
    int tried[2] = {0, 0};              // up to three fragments per device, as one may start with two identical sectors
    for (int i = 0; i < count; ++i)
    {
        const int device = list[i].data >> 48 & 0xFF;
        if (!swiss_by_sector(&list[i], exi) || tried[device]++ >= 3)
        {
            continue;
        }
        frags[count].data = list[i].data & ~SWISS_SECTOR;
        if (swiss_reads(&list[i]))
        {
            const unsigned int registers = (unsigned int)SWISS_VARS[2 - slot] - (unsigned int)SPI_SD_EXI;
            const int channel = exi ? (int)(registers / 0x14) : -1;
            for (int port = 0; port < COUNT(SD_PORTS) && !s_swiss_port; ++port)
            {
                s_swiss_port = SD_PORTS[port].channel == channel && !SD_PORTS[port].device ? &SD_PORTS[port] : 0;
            }
            snprintf_(disk_report + s_report_at, sizeof(disk_report) - s_report_at, "SWISS %d DEVICE %d", channel,
                      device);
            return 1;
        }
    }
    s_swiss_frags = 0;
    s_window_aim = 0;
    JKRHeap__free(frags, JKRHeap__sSystemHeap);
    return swiss_failed(tried[0] || tried[1] ? "NOT BY SECTOR" : "NO CARD", count);
}

// Swiss only runs on a GameCube
static bool disk_open_swiss(void)
{
    if (wii_mode() || !swiss_open())
    {
        return 0;
    }
    s_disk = (Disk){s_swiss_port ? s_swiss_port->name : "SD CARD", window_get, 0, 0, 0, 0};
    return 1;
}
