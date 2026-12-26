// Card reads done as SDK disc reads in a window past the end of the disc, so they queue with the game's own. Before
// each read, swiss.c or gc_loader.c points the window at the wanted sector. Only call from the game's lo task.

#define WINDOW_AT 0x70000000            // the window's disc offset, past any ISO
#define WINDOW_SPAN 0x1000000           // the most one read can span

static DVDFileInfo s_window_disc STATE;     // the window as a disc file
static OSMessageQueue s_window_done STATE;
static void* s_window_message STATE;
static bool s_window_closed STATE;      // set once the game is resetting
static void (*s_window_aim)(unsigned int sector) STATE;    // 0 without a window; runs with interrupts off
static void (*s_window_restore)(void) STATE;   // after the read, or when it couldn't start

static void window_open(void (*const aim)(unsigned int sector), void (*const restore)(void))
{
    s_window_aim = aim;
    s_window_restore = restore;
    s_window_disc.start = WINDOW_AT;
    s_window_disc.length = WINDOW_SPAN;
    OSInitMessageQueue(&s_window_done, &s_window_message, 1);
}

static void window_dvd_done(const int result, DVDFileInfo* const file)
{
    (void)file;
    s_window_restore();
    OSSendMessage(&s_window_done, (void*)(result >= 0), OS_MESSAGE_NOBLOCK);
}

// Fails without reading once the game is resetting
static bool window_dvd(void* const to, const unsigned int size, const unsigned int sector)
{
    const int interrupts = OSDisableInterrupts();
    s_window_aim(sector);
    const bool asked =
        !s_window_closed && DVDReadAsyncPrio(&s_window_disc, to, size, 0, window_dvd_done, DVD_PRIORITY);
    if (!asked)
    {
        s_window_restore();
    }
    OSRestoreInterrupts(interrupts);
    void* read = 0;
    if (asked)
    {
        OSReceiveMessage(&s_window_done, &read, OS_MESSAGE_BLOCK);
    }
    return read != 0;
}

// Reads count sectors in window-sized pieces, or one at a time through the bounce buffer when to isn't on 32 bytes
static bool window_sectors(const unsigned int sector, const unsigned int count, void* const to)
{
    unsigned char* const into = to;
    for (unsigned int done = 0; (unsigned int)to % 32 == 0 && done < count; done += WINDOW_SPAN / SECTOR_SIZE)
    {
        const unsigned int part = count - done < WINDOW_SPAN / SECTOR_SIZE ? count - done : WINDOW_SPAN / SECTOR_SIZE;
        DCInvalidateRange(into + done * SECTOR_SIZE, part * SECTOR_SIZE);
        if (!window_dvd(into + done * SECTOR_SIZE, part * SECTOR_SIZE, sector + done))
        {
            return 0;
        }
    }
    for (unsigned int i = 0; (unsigned int)to % 32 && i < count; ++i)
    {
        DCInvalidateRange(s_sector_bounce, SECTOR_SIZE);
        if (!window_dvd(s_sector_bounce, SECTOR_SIZE, sector + i))
        {
            return 0;
        }
        __builtin_memcpy(into + i * SECTOR_SIZE, s_sector_bounce, SECTOR_SIZE);
    }
    return 1;
}

static bool window_get(const DiskSectors* const sectors)
{
    return window_sectors(sectors->sector, sectors->count, sectors->data);
}

// Before a reset, waits up to half a second for our last read and gives Swiss its own fragment list back, which it
// reloads the game with. In Wii mode, goes back to the Homebrew Channel (wii.c).
CALL_HOOK(0x801DEEB0, OSResetSystem, reset_ex)
void reset_ex(const int reset, const unsigned int code, const int menu)
{
    if (wii_mode())
    {
        wii_back();
    }
    if (s_window_aim)
    {
        s_window_closed = 1;
        const unsigned long long until = OSGetTime() + OS_TICKS / 2;
        while (DVDGetCommandBlockStatus(&s_window_disc) > 0 && OSGetTime() < until)
        {
        }
        s_window_restore();
    }
    OSResetSystem(reset, code, menu);
}
