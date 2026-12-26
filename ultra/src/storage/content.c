// Ultra's own files (menus.py, skins.py, font.py): from /mkddu on the disc, else from the end of boot.dol on its card
// (dol_files.py). The card is only read on the game's lo task, so other threads queue their reads there and wait.

#define CONTENT_DISC "/" CARD_FOLDER "/"
#define CONTENT_PATH 32
#define CONTENT_CHUNK 0x8000            // bytes per copy into ARAM through main memory
#define DOL_FILES_MAGIC 0x55444F4C      // "UDOL" in boot.dol's last 32 bytes, followed by the index's offset and size
#define DOL_FILES_MOST 8
#define DOL_NAME_SIZE 24

typedef struct
{
    char name[DOL_NAME_SIZE];
    unsigned int at, size;              // in boot.dol
} DolFile;

typedef struct
{
    bool card;
    unsigned int size;
    DVDFileInfo disc;
    FIL fat;
    unsigned int at;                    // on the card: offset in boot.dol
} Content;

// A read request for the lo task
typedef struct
{
    Content* file;
    const char* name;
    void* to;
    unsigned int size, at;
    bool done;
} ContentAsk;

typedef struct
{
    void (*task)(void*);
    void* argument;
    OSMessageQueue queue;
    void* message;
} LoAsk;

// Opens a file listed in boot.dol's index
static bool content_in_dol(Content* const file, const char* const name)
{
    static unsigned int trailer[8] STATE;
    static DolFile index[DOL_FILES_MOST] STATE;
    UINT got = 0;
    if (!booted_by_dol() || !boot_iso.dol_path[0] || f_open(&file->fat, boot_iso.dol_path, FA_READ) != FR_OK)
    {
        return 0;
    }
    const FSIZE_t size = f_size(&file->fat);
    bool found = size > sizeof(trailer) && f_lseek(&file->fat, size - sizeof(trailer)) == FR_OK &&
                 f_read(&file->fat, trailer, sizeof(trailer), &got) == FR_OK && got == sizeof(trailer) &&
                 trailer[0] == DOL_FILES_MAGIC && trailer[2] <= sizeof(index) && trailer[2] % sizeof(DolFile) == 0 &&
                 trailer[1] <= size - trailer[2] && f_lseek(&file->fat, trailer[1]) == FR_OK &&
                 f_read(&file->fat, index, trailer[2], &got) == FR_OK && got == trailer[2];
    const unsigned int count = found ? trailer[2] / sizeof(DolFile) : 0;
    for (unsigned int i = 0; i < count; ++i)
    {
        index[i].name[DOL_NAME_SIZE - 1] = 0;
        if (same_text(index[i].name, name) && index[i].at <= size && index[i].size <= size - index[i].at)
        {
            file->at = index[i].at;
            file->size = index[i].size;
            return 1;
        }
    }
    f_close(&file->fat);
    return 0;
}

static void content_open_task(void* const argument)
{
    ContentAsk* const ask = argument;
    files_mount();
    ask->done = s_disk_mounted && content_in_dol(ask->file, ask->name);
}

static void content_read_task(void* const argument)
{
    ContentAsk* const ask = argument;
    UINT got = 0;
    ask->done = f_lseek(&ask->file->fat, ask->file->at + ask->at) == FR_OK &&
                f_read(&ask->file->fat, ask->to, ask->size, &got) == FR_OK && got == ask->size;
}

static void content_close_task(void* const argument)
{
    ContentAsk* const ask = argument;
    ask->done = f_close(&ask->file->fat) == FR_OK;
}

static void lo_answer(void* const argument)
{
    LoAsk* const ask = argument;
    ask->task(ask->argument);
    OSSendMessage(&ask->queue, 0, OS_MESSAGE_NOBLOCK);
}

static int s_lo_asked STATE, s_lo_done STATE;  // requests from other threads, for debug builds

// Runs task on the lo task and waits for it, directly when already on it; false if the request fails
static bool lo_run(void (*const task)(void*), void* const argument)
{
    const JKRTask* const lo = System__mspLoTask;
    if (lo && lo->thread == OSGetCurrentThread())
    {
        task(argument);
        return 1;
    }
    LoAsk ask = {.task = task, .argument = argument};
    OSInitMessageQueue(&ask.queue, &ask.message, 1);
    // Interrupts off as in songs.c, since other threads also use the lo task
    const int interrupts = OSDisableInterrupts();
    const bool asked = lo && JKRTask__request(System__mspLoTask, lo_answer, &ask, 0);
    OSRestoreInterrupts(interrupts);
    s_lo_asked += asked;
    if (asked)
    {
        void* message;
        OSReceiveMessage(&ask.queue, &message, OS_MESSAGE_BLOCK);
        ++s_lo_done;
    }
    return asked;
}

static bool content_ask(void (*const task)(void*), ContentAsk* const ask)
{
    ask->done = 0;
    return lo_run(task, ask) && ask->done;
}

static void content_close(Content* const file)
{
    if (!file->card)
    {
        DVDClose(&file->disc);
        return;
    }
    ContentAsk ask = {.file = file};
    content_ask(content_close_task, &ask);
}

// False without the file
static bool content_open(Content* const file, const char* const name)
{
    char path[CONTENT_PATH];
    snprintf_(path, sizeof(path), CONTENT_DISC "%s", name);
    file->card = !DVDOpen(path, &file->disc);
    if (file->card)
    {
        ContentAsk ask = {.file = file, .name = name};
        return content_ask(content_open_task, &ask);
    }
    file->size = file->disc.length;
    return 1;
}

// Same rules as a disc read: to aligned to 32, at to 4, and past the end only up to the next 32 bytes
static bool content_read(Content* const file, void* const to, const unsigned int size, const unsigned int at)
{
    if (!file->card)
    {
        DCInvalidateRange(to, size);
        return DVDReadPrio(&file->disc, to, size, at, DVD_PRIORITY) == (int)size;
    }
    const unsigned int left = at < file->size ? file->size - at : 0;
    const unsigned int part = size < left ? size : left;
    ContentAsk ask = {.file = file, .to = to, .size = part, .at = at};
    if (size - part >= 32 || !content_ask(content_read_task, &ask))
    {
        return 0;
    }
    __builtin_memset((unsigned char*)to + part, 0, size - part);
    // Flush to memory, where a disc DMA would have put it
    DCFlushRange(to, size);
    return 1;
}

// A whole file into to, with room for its size rounded to 32
static bool content_whole(const char* const name, void* const to, const unsigned int room)
{
    Content file;
    if (!content_open(&file, name))
    {
        return 0;
    }
    const bool read = ((file.size + 31) & ~31) <= room && content_read(&file, to, (file.size + 31) & ~31, 0);
    content_close(&file);
    return read;
}

// Copies size bytes from at to ARAM address aram (all 32-byte aligned) through a system heap buffer
static bool content_to_aram(Content* const file, const unsigned int aram, const unsigned int at,
                            const unsigned int size)
{
    unsigned char* const chunk = operator_new(CONTENT_CHUNK, JKRHeap__sSystemHeap, 32);
    bool done = chunk != 0;
    for (unsigned int from = 0; done && from < size; from += CONTENT_CHUNK)
    {
        const unsigned int part = size - from < CONTENT_CHUNK ? size - from : CONTENT_CHUNK;
        done = content_read(file, chunk, part, at + from) &&
               JKRAram__mainRamToAram(chunk, aram + from, part, 0, 0, 0, -1, 0);
    }
    if (chunk)
    {
        JKRHeap__free(chunk, JKRHeap__sSystemHeap);
    }
    return done;
}
