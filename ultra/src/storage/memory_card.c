// A virtual memory card in an empty slot A, as in Double Dash Deluxe. Each file is a .gci in mkddu/card on our card,
// named the way Dolphin names them, except Ultra's save and ghosts (course and time). Dolphin accepts any name, so
// saves can be copied between the two. MKDD's CardMgr uses the blocking CARD calls, so each call is queued on the lo
// task, where all card access happens (fat.c), and waits for it.

#include "save.h"                       // dol_patch.py: SAVE_MAKER

#define CARD_FILES_FOLDER CARD_FOLDER "/card"
#define CARD_SLOT 0
#define CARD_FILES 16                   // the most files of this game in the folder
#define CARD_SECTOR 0x2000
#define CARD_BLOCKS 2043                // usable blocks of a 128 Mbit card
#define CARD_MEGABITS 128               // that card's size
#define CARD_HEAD 0x40                  // a .gci's directory entry
#define CARD_PATH (sizeof(CARD_FILES_FOLDER "/") + CARD_FILE_NAME)
#define CARD_FILE_NAME 208              // a .gci name with all 32 characters escaped
#define CARD_SAVE_NAME "MarioKart Double Dash Ultra"    // our save's file name; the name inside stays the retail one

#define CARD_READY 0
#define CARD_BUSY (-1)
#define CARD_WRONG_DEVICE (-2)
#define CARD_NO_CARD (-3)
#define CARD_NO_FILE (-4)
#define CARD_IO_ERROR (-5)
#define CARD_EXIST (-7)
#define CARD_NO_ROOM (-9)
#define CARD_NAME_TOO_LONG (-12)

typedef struct
{
    char name[32];
    unsigned int length, time;
    unsigned char game[4], company[2], banner_format, unused;
    unsigned int icon_at;
    unsigned short icon_format, icon_speed;
    unsigned int comment_at;
    unsigned int offsets[12];           // banner, its palette, 8 icons, the icon palette, data; from icon_at
} CardStat;

// The layout on a real card, big-endian like the CPU
typedef struct
{
    unsigned char game[4], company[2], unused, banner_format;
    char name[32];
    unsigned int time, icon_at;
    unsigned short icon_format, icon_speed;
    unsigned char permission, copies;
    unsigned short first_block, blocks, unused_2;
    unsigned int comment_at;
} CardEntry;

typedef struct
{
    int slot, file, offset, length;
    unsigned short block;
} CardFile;

int CARDProbeEx(int slot, int* size, int* sector_size);
int CARDMount(int slot, void* work, void* detached);
int CARDUnmount(int slot);
int CARDCheck(int slot);
int CARDFreeBlocks(int slot, int* bytes, int* files);
int CARDFormat(int slot);
int CARDFastOpen(int slot, int file, CardFile* info);
int CARDOpen(int slot, const char* name, CardFile* info);
int CARDClose(CardFile* info);
int CARDCreate(int slot, const char* name, unsigned int size, CardFile* info);
int CARDRead(CardFile* info, void* to, int length, int offset);
int CARDWrite(CardFile* info, const void* from, int length, int offset);
int CARDFastDelete(int slot, int file);
int CARDDelete(int slot, const char* name);
int CARDGetStatus(int slot, int file, CardStat* stat);
int CARDSetStatus(int slot, int file, CardStat* stat);
int CARDRename(int slot, const char* name, const char* new_name);
void CARDUpdateIconOffsets(const CardEntry* entry, CardStat* stat);

static struct
{
    bool there;
    CardStat stat;
    char file[CARD_FILE_NAME];          // file name in the folder, found or generated
} s_card_files[CARD_FILES] STATE;
static bool s_card_next STATE;          // the last probe found the slot empty and our card writable
static bool s_card_ours STATE;          // slot A has our virtual card since the last mount
static bool s_card_mounted STATE;

// A CARD call for the lo task
typedef struct
{
    int result, file;
    const char* name;
    unsigned char* data;
    unsigned int length, offset;
    CardStat* stat;
    void (*task)(void*);                // what card_task runs
} CardCall;

static bool card_ours(const int slot)
{
    return slot == CARD_SLOT && s_card_ours;
}

static bool card_same_name(const char* a, const char* b)
{
    for (int i = 0; i < (int)sizeof(((CardStat*)0)->name); ++i)
    {
        if (a[i] != b[i])
        {
            return 0;
        }
        if (!a[i])
        {
            return 1;
        }
    }
    return 1;
}

// Game code plus our maker code, as the SDK sets them for our saves (save.c)
static void card_identity(CardStat* const stat)
{
    __builtin_memcpy(stat->game, (const void*)0x80000000, sizeof(stat->game));
    __builtin_memcpy(stat->company, SAVE_MAKER, sizeof(stat->company));
}

// Our file with that name, or -1; like the SDK, another game's file of the same name doesn't count
static int card_named(const char* const name)
{
    CardStat ours;
    card_identity(&ours);
    for (int i = 0; i < CARD_FILES; ++i)
    {
        const CardStat* const stat = &s_card_files[i].stat;
        if (s_card_files[i].there && card_same_name(stat->name, name) &&
            !__builtin_memcmp(stat->game, ours.game, sizeof(ours.game)) &&
            !__builtin_memcmp(stat->company, ours.company, sizeof(ours.company)))
        {
            return i;
        }
    }
    return -1;
}

static bool card_name_fits(const char* const name)
{
    return __builtin_strlen(name) < sizeof(((CardStat*)0)->name);
}

// Escapes a name as Dolphin does: characters FAT doesn't allow become __xx__ in hex, and __ becomes __5f____5f__
static void card_escape(const char* const plain, char file[CARD_FILE_NAME])
{
    int at = 0;
    for (const char* letter = plain; *letter && at < CARD_FILE_NAME - 13; ++letter)
    {
        if (letter[0] == '_' && letter[1] == '_')
        {
            at += snprintf_(file + at, CARD_FILE_NAME - at, "__5f____5f__");
            ++letter;
        }
        else if ((unsigned char)*letter < ' ' || *letter == 0x7F || __builtin_strchr("\\/:*?\"<>|", *letter))
        {
            at += snprintf_(file + at, CARD_FILE_NAME - at, "__%02x__", (unsigned char)*letter);
        }
        else
        {
            file[at++] = *letter;
        }
    }
    snprintf_(file + at, CARD_FILE_NAME - at, ".gci");
}

// A ghost's card name is its record, uuencoded (GhostFile::makeFileName)
struct GhostRecord
{
    unsigned char characters[2], kart, course;
    char name[4];
    int time;                           // in milliseconds
    unsigned char rest[8];
};

// A readable name for a ghost file, "Ghost Luigi Circuit 1m23s456"; false for other files
static bool card_ghost_name(const CardStat* const stat, char* const name, const int size)
{
    GhostRecord record;
    char card_name[sizeof(stat->name) + 1];
    snprintf_(card_name, sizeof(card_name), "%.*s", (int)sizeof(stat->name), stat->name);
    if (!GhostFile__analysisFileName(&record, card_name) || record.time < 0)
    {
        return 0;
    }
    for (int slot = 0; slot < SLOTS; ++slot)
    {
        if (COURSE_IDS[slot] == record.course)
        {
            snprintf_(name, size, "Ghost %s %dm%02ds%03d", GAME_COURSE_NAMES[slot], record.time / 60000,
                      record.time / 1000 % 60, record.time % 1000);
            return 1;
        }
    }
    return 0;
}

// A .gci name as Dolphin makes it (company-game-name, escaped), except CARD_SAVE_NAME for our save and course and
// time for a ghost. A name that's already taken gets " 2" and up.
static void card_file_name(const CardStat* const stat, const int self, char file[CARD_FILE_NAME])
{
    char name[sizeof(stat->name) + 32], plain[sizeof(name) + 16];
    if (!card_ghost_name(stat, name, sizeof(name)))
    {
        const bool save = card_same_name(stat->name, SystemFile__mspFileNameString) &&
                          !__builtin_memcmp(stat->company, SAVE_MAKER, sizeof(stat->company));
        snprintf_(name, sizeof(name), "%.*s", (int)sizeof(stat->name), save ? CARD_SAVE_NAME : stat->name);
    }
    for (int copy = 1;; ++copy)
    {
        snprintf_(plain, sizeof(plain), copy > 1 ? "%.2s-%.4s-%s %d" : "%.2s-%.4s-%s", stat->company, stat->game, name,
                  copy);
        card_escape(plain, file);
        bool taken = 0;
        for (int i = 0; i < CARD_FILES && !taken; ++i)
        {
            taken = i != self && s_card_files[i].there && same_text(s_card_files[i].file, file);
        }
        if (!taken)
        {
            return;
        }
    }
}

static void card_path(const char* const file, char path[CARD_PATH])
{
    snprintf_(path, CARD_PATH, CARD_FILES_FOLDER "/%s", file);
}

static void card_entry(const CardStat* const stat, CardEntry* const entry)
{
    __builtin_memset(entry, 0, sizeof(*entry));
    __builtin_memcpy(entry->game, stat->game, sizeof(entry->game));
    __builtin_memcpy(entry->company, stat->company, sizeof(entry->company));
    __builtin_memcpy(entry->name, stat->name, sizeof(entry->name));
    entry->banner_format = stat->banner_format;
    entry->time = stat->time;
    entry->icon_at = stat->icon_at;
    entry->icon_format = stat->icon_format;
    entry->icon_speed = stat->icon_speed;
    entry->permission = 4;              // CARD_ATTR_PUBLIC
    entry->blocks = stat->length / CARD_SECTOR;
    entry->comment_at = stat->comment_at;
}

static bool card_head_write(FIL* const file, const CardStat* const stat)
{
    static CardEntry entry STATE;
    UINT done = 0;
    card_entry(stat, &entry);
    return f_lseek(file, 0) == FR_OK && f_write(file, &entry, sizeof(entry), &done) == FR_OK && done == sizeof(entry);
}

static unsigned int card_now(void)
{
    return OSGetTime() / OS_TICKS;
}

static void card_mount_task(void* const argument)
{
    static DIR folder STATE;
    static FILINFO info STATE;
    static FIL file STATE;
    static CardEntry entry STATE;
    CardCall* const call = argument;
    char path[CARD_PATH];
    int count = 0;
    __builtin_memset(s_card_files, 0, sizeof(s_card_files));
    files_mount();
    call->result = s_disk_mounted ? CARD_READY : CARD_NO_CARD;
    if (!s_disk_mounted)
    {
        return;
    }
    f_mkdir(CARD_FOLDER);
    f_mkdir(CARD_FILES_FOLDER);
    bool open = f_opendir(&folder, CARD_FILES_FOLDER) == FR_OK;
    call->result = open ? CARD_READY : CARD_NO_CARD;
    while (open && count < CARD_FILES && f_readdir(&folder, &info) == FR_OK && info.fname[0])
    {
        const int length = __builtin_strlen(info.fname);
        UINT got = 0;
        card_path(info.fname, path);
        // Skips dot files, such as macOS's ._ files
        const bool gci = length > 4 && length < CARD_FILE_NAME && info.fname[0] != '.' &&
                         !(info.fattrib & (AM_DIR | AM_HID | AM_SYS)) &&
                         same_name((const unsigned char*)info.fname + length - 4, ".gci", 4);
        if (!gci || f_open(&file, path, FA_READ) != FR_OK)
        {
            continue;
        }
        const bool read = f_read(&file, &entry, sizeof(entry), &got) == FR_OK && got == sizeof(entry);
        f_close(&file);
        // Only this game's files, and only complete ones: a truncated file would fail its reads
        CardStat ours;
        card_identity(&ours);
        if (!read || __builtin_memcmp(entry.game, ours.game, sizeof(ours.game)) ||
            __builtin_memcmp(entry.company, ours.company, sizeof(ours.company)) ||
            info.fsize != CARD_HEAD + entry.blocks * (FSIZE_t)CARD_SECTOR)
        {
            continue;
        }
        CardStat* const stat = &s_card_files[count].stat;
        __builtin_memcpy(stat->name, entry.name, sizeof(stat->name));
        stat->name[sizeof(stat->name) - 1] = 0;
        __builtin_memcpy(stat->game, entry.game, sizeof(stat->game));
        __builtin_memcpy(stat->company, entry.company, sizeof(stat->company));
        stat->length = entry.blocks * CARD_SECTOR;
        stat->time = entry.time;
        stat->banner_format = entry.banner_format;
        stat->icon_at = entry.icon_at;
        stat->icon_format = entry.icon_format;
        stat->icon_speed = entry.icon_speed;
        stat->comment_at = entry.comment_at;
        CARDUpdateIconOffsets(&entry, stat);
        snprintf_(s_card_files[count].file, CARD_FILE_NAME, "%s", info.fname);
        s_card_files[count++].there = 1;
    }
    if (open)
    {
        f_closedir(&folder);
    }
}

// Reads or writes a file at offset
static void card_move_task(void* const argument)
{
    static FIL file STATE;
    CardCall* const call = argument;
    char path[CARD_PATH];
    UINT done = 0;
    const bool writing = call->name != 0;
    card_path(s_card_files[call->file].file, path);
    const bool open = f_open(&file, path, writing ? FA_WRITE : FA_READ) == FR_OK;
    bool moved = open && f_lseek(&file, CARD_HEAD + call->offset) == FR_OK &&
                 (writing ? f_write(&file, call->data, call->length, &done)
                          : f_read(&file, call->data, call->length, &done)) == FR_OK && done == call->length;
    // Writes only reach the card on close. CardAgent can't handle a read error, only a missing card.
    moved = open && f_close(&file) == FR_OK && moved;
    call->result = moved ? CARD_READY : writing ? CARD_IO_ERROR : CARD_NO_CARD;
}

static void card_create_task(void* const argument)
{
    static FIL file STATE;
    CardCall* const call = argument;
    char path[CARD_PATH];
    CardStat* const stat = &s_card_files[call->file].stat;
    card_file_name(stat, call->file, s_card_files[call->file].file);
    card_path(s_card_files[call->file].file, path);
    bool made = f_open(&file, path, FA_CREATE_NEW | FA_WRITE) == FR_OK;
    if (made)
    {
        made = card_head_write(&file, stat) && f_lseek(&file, CARD_HEAD + stat->length) == FR_OK &&
               f_tell(&file) == CARD_HEAD + stat->length;
        made = f_close(&file) == FR_OK && made;
        if (!made)
        {
            f_unlink(path);
        }
    }
    // Shows CardAgent's "couldn't save"; it only asserts when full
    call->result = made ? CARD_READY : CARD_IO_ERROR;
}

static void card_delete_task(void* const argument)
{
    CardCall* const call = argument;
    char path[CARD_PATH];
    card_path(s_card_files[call->file].file, path);
    call->result = f_unlink(path) == FR_OK ? CARD_READY : CARD_IO_ERROR;
}

// Rewrites the file's header, and renames the file if the name changed
static void card_status_task(void* const argument)
{
    static FIL file STATE;
    CardCall* const call = argument;
    char from[CARD_PATH], to[CARD_PATH], file_name[CARD_FILE_NAME];
    const bool renamed = !card_same_name(s_card_files[call->file].stat.name, call->stat->name);
    snprintf_(file_name, sizeof(file_name), "%s", s_card_files[call->file].file);
    if (renamed)
    {
        card_file_name(call->stat, call->file, file_name);
    }
    card_path(s_card_files[call->file].file, from);
    card_path(file_name, to);
    bool done = !renamed || f_rename(from, to) == FR_OK;
    if (done && renamed)
    {
        snprintf_(s_card_files[call->file].file, CARD_FILE_NAME, "%s", file_name);
    }
    done = done && f_open(&file, to, FA_WRITE) == FR_OK;
    if (done)
    {
        done = card_head_write(&file, call->stat);
        done = f_close(&file) == FR_OK && done;
    }
    call->result = done ? CARD_READY : CARD_IO_ERROR;
    if (done)
    {
        s_card_files[call->file].stat = *call->stat;
    }
}

static void card_disk_mount(void* const unused)
{
    (void)unused;
    files_mount();
}

// After a failed write FatFs keeps the dirty sector and retries it before every read, so drop it (a remount would
// close the paks). s_disk_unwritable also gives slot A back to the real card at the next probe.
static void card_task(void* const argument)
{
    CardCall* const call = argument;
    call->task(call);
    if (s_disk_unwritable)
    {
        s_disk_fs.wflag = 0;
        s_disk_fs.winsect = (LBA_t)-1;
    }
}

static int card_run(void (*const task)(void*), CardCall* const call)
{
    call->result = CARD_NO_CARD;
    call->task = task;
    lo_run(card_task, call);
    return call->result;
}

static bool card_file_there(const int file)
{
    return s_card_mounted && file >= 0 && file < CARD_FILES && s_card_files[file].there;
}

static int card_missing(const int file)
{
    return !s_card_mounted ? CARD_NO_CARD : card_file_there(file) ? CARD_READY : CARD_NO_FILE;
}

// Our card when slot A is empty and our card is writable (Swiss's isn't), as in Deluxe. With boot.dol it is used even
// with a real memory card in slot A, so the saves stay next to boot.dol, unless memory card emulation is off in its
// settings.
ENTRY_HOOK(0x800B7624, 0x7C0802A6, CARDProbeEx, card_probe_ex)  // mflr r0
int card_probe_ex(const int slot, int* const size, int* const sector_size)
{
    // A slot with our SD card has no memory card, and probing it would take the EXI channel from our reads
    const bool sd = sd_in_slot(s_disk.port, slot) || sd_in_slot(iso_port(), slot) || sd_in_slot(dol_port(), slot);
    const int probed = sd ? CARD_WRONG_DEVICE : CARDProbeEx(slot, size, sector_size);
    if (slot != CARD_SLOT || probed == CARD_BUSY)
    {
        return probed;
    }
    // A real memory card stays unless boot.dol emulates one; an SD Gecko (wrong device) counts as empty
    if (probed != CARD_NO_CARD && probed != CARD_WRONG_DEVICE &&
        (!booted_by_dol() || boot_iso.emulation_off))
    {
        s_card_next = 0;
        return probed;
    }
    // With boot.dol, mount our card here so slot A doesn't fall back to the real card first
    if (booted_by_dol() && !s_disk_mounted)
    {
        lo_run(card_disk_mount, 0);
    }
    s_card_next = s_disk_mounted && !s_disk_unwritable && s_disk.put;
    if (!s_card_next)
    {
        return probed;
    }
    if (size)
    {
        *size = CARD_MEGABITS;
    }
    if (sector_size)
    {
        *sector_size = CARD_SECTOR;
    }
    return CARD_READY;
}

ENTRY_HOOK(0x800B7E88, 0x7C0802A6, CARDMount, card_mount_ex)  // mflr r0
int card_mount_ex(const int slot, void* const work, void* const detached)
{
    if (slot == CARD_SLOT)
    {
        s_card_ours = s_card_next;
    }
    if (!card_ours(slot))
    {
        return CARDMount(slot, work, detached);
    }
    CardCall call = {0};
    s_card_mounted = card_run(card_mount_task, &call) == CARD_READY;
    return call.result;
}

ENTRY_HOOK(0x800B7F6C, 0x7C0802A6, CARDUnmount, card_unmount_ex)  // mflr r0
int card_unmount_ex(const int slot)
{
    if (!card_ours(slot))
    {
        return CARDUnmount(slot);
    }
    s_card_mounted = 0;
    return CARD_READY;
}

ENTRY_HOOK(0x800B7504, 0x7C0802A6, CARDCheck, card_check_ex)  // mflr r0
int card_check_ex(const int slot)
{
    return !card_ours(slot) ? CARDCheck(slot) : s_card_mounted ? CARD_READY : CARD_NO_CARD;
}

ENTRY_HOOK(0x800B87B4, 0x7C0802A6, CARDFormat, card_format_ex)  // mflr r0
int card_format_ex(const int slot)
{
    // Never wipes the folder
    return !card_ours(slot) ? CARDFormat(slot) : s_card_mounted ? CARD_READY : CARD_NO_CARD;
}

ENTRY_HOOK(0x800B4870, 0x7C0802A6, CARDFreeBlocks, card_free_blocks_ex)  // mflr r0
int card_free_blocks_ex(const int slot, int* const bytes, int* const files)
{
    if (!card_ours(slot))
    {
        return CARDFreeBlocks(slot, bytes, files);
    }
    int blocks = CARD_BLOCKS, free = CARD_FILES;
    for (int i = 0; i < CARD_FILES; ++i)
    {
        blocks -= s_card_files[i].there ? s_card_files[i].stat.length / CARD_SECTOR : 0;
        free -= s_card_files[i].there;
    }
    if (bytes)
    {
        *bytes = blocks > 0 ? blocks * CARD_SECTOR : 0;
    }
    if (files)
    {
        *files = free;
    }
    return s_card_mounted ? CARD_READY : CARD_NO_CARD;
}

static int card_open(const int file, CardFile* const info)
{
    const int missing = card_missing(file);
    if (!missing)
    {
        *info = (CardFile){CARD_SLOT, file, 0, s_card_files[file].stat.length, 0};
    }
    return missing;
}

ENTRY_HOOK(0x800B8C7C, 0x7C0802A6, CARDFastOpen, card_fast_open_ex)  // mflr r0
int card_fast_open_ex(const int slot, const int file, CardFile* const info)
{
    return !card_ours(slot) ? CARDFastOpen(slot, file, info) : card_open(file, info);
}

ENTRY_HOOK(0x800B8D80, 0x7C0802A6, CARDOpen, card_open_ex)  // mflr r0
int card_open_ex(const int slot, const char* const name, CardFile* const info)
{
    if (!card_ours(slot))
    {
        return CARDOpen(slot, name, info);
    }
    return !card_name_fits(name) ? CARD_NAME_TOO_LONG
           : !s_card_mounted     ? CARD_NO_CARD
                                 : card_open(card_named(name), info);
}

ENTRY_HOOK(0x800B8E9C, 0x7C0802A6, CARDClose, card_close_ex)  // mflr r0
int card_close_ex(CardFile* const info)
{
    return !card_ours(info->slot) ? CARDClose(info) : CARD_READY;
}

ENTRY_HOOK(0x800B9248, 0x7C0802A6, CARDCreate, card_create_ex)  // mflr r0
int card_create_ex(const int slot, const char* const name, const unsigned int size, CardFile* const info)
{
    if (!card_ours(slot))
    {
        return CARDCreate(slot, name, size, info);
    }
    if (!card_name_fits(name))
    {
        return CARD_NAME_TOO_LONG;
    }
    if (!s_card_mounted)
    {
        return CARD_NO_CARD;
    }
    if (card_named(name) >= 0)
    {
        return CARD_EXIST;
    }
    int file = 0;
    while (file < CARD_FILES && s_card_files[file].there)
    {
        ++file;
    }
    if (file == CARD_FILES)
    {
        return CARD_NO_ROOM;
    }
    CardStat* const stat = &s_card_files[file].stat;
    __builtin_memset(stat, 0, sizeof(*stat));
    snprintf_(stat->name, sizeof(stat->name), "%s", name);
    card_identity(stat);
    stat->length = (size + CARD_SECTOR - 1) / CARD_SECTOR * CARD_SECTOR;
    stat->time = card_now();
    stat->icon_at = stat->comment_at = ~0u;
    static CardEntry entry STATE;
    card_entry(stat, &entry);
    CARDUpdateIconOffsets(&entry, stat);
    CardCall call = {.file = file};
    if (card_run(card_create_task, &call) == CARD_READY)
    {
        s_card_files[file].there = 1;
        card_open(file, info);
    }
    return call.result;
}

static int card_move(CardFile* const info, unsigned char* const data, const int length, const int offset,
                     const bool writing)
{
    const int missing = card_missing(info->file);
    if (missing)
    {
        return missing;
    }
    if (offset < 0 || length < 0 || (unsigned int)offset + length > s_card_files[info->file].stat.length)
    {
        return CARD_NO_FILE;
    }
    CardCall call = {.file = info->file, .name = writing ? "" : 0, .data = data, .length = length, .offset = offset};
    return card_run(card_move_task, &call);
}

ENTRY_HOOK(0x800B96BC, 0x7C0802A6, CARDRead, card_read_ex)  // mflr r0
int card_read_ex(CardFile* const info, void* const to, const int length, const int offset)
{
    if (!card_ours(info->slot))
    {
        return CARDRead(info, to, length, offset);
    }
    const int result = card_move(info, to, length, offset, 0);
    DCFlushRange(to, length);
    return result;
}

ENTRY_HOOK(0x800B9A38, 0x7C0802A6, CARDWrite, card_write_ex)  // mflr r0
int card_write_ex(CardFile* const info, const void* const from, const int length, const int offset)
{
    return !card_ours(info->slot) ? CARDWrite(info, from, length, offset)
                                  : card_move(info, (unsigned char*)from, length, offset, 1);
}

static int card_delete(const int file)
{
    const int missing = card_missing(file);
    if (missing)
    {
        return missing;
    }
    CardCall call = {.file = file};
    if (card_run(card_delete_task, &call) == CARD_READY)
    {
        s_card_files[file].there = 0;
    }
    return call.result;
}

ENTRY_HOOK(0x800B9C50, 0x7C0802A6, CARDFastDelete, card_fast_delete_ex)  // mflr r0
int card_fast_delete_ex(const int slot, const int file)
{
    return !card_ours(slot) ? CARDFastDelete(slot, file) : card_delete(file);
}

ENTRY_HOOK(0x800B9DA8, 0x7C0802A6, CARDDelete, card_delete_ex)  // mflr r0
int card_delete_ex(const int slot, const char* const name)
{
    if (!card_ours(slot))
    {
        return CARDDelete(slot, name);
    }
    return !card_name_fits(name) ? CARD_NAME_TOO_LONG : !s_card_mounted ? CARD_NO_CARD : card_delete(card_named(name));
}

ENTRY_HOOK(0x800B9FE8, 0x7C0802A6, CARDGetStatus, card_get_status_ex)  // mflr r0
int card_get_status_ex(const int slot, const int file, CardStat* const stat)
{
    if (!card_ours(slot))
    {
        return CARDGetStatus(slot, file, stat);
    }
    const int missing = card_missing(file);
    if (!missing)
    {
        *stat = s_card_files[file].stat;
    }
    return missing;
}

// Stores the banner, icons, comment and time the game sets
ENTRY_HOOK(0x800BA270, 0x7C0802A6, CARDSetStatus, card_set_status_ex)  // mflr r0
int card_set_status_ex(const int slot, const int file, CardStat* const stat)
{
    if (!card_ours(slot))
    {
        return CARDSetStatus(slot, file, stat);
    }
    const int missing = card_missing(file);
    if (missing)
    {
        return missing;
    }
    static CardStat changed STATE;
    static CardEntry entry STATE;
    changed = s_card_files[file].stat;
    changed.banner_format = stat->banner_format;
    changed.icon_at = stat->icon_at;
    changed.icon_format = stat->icon_format;
    changed.icon_speed = stat->icon_speed;
    changed.comment_at = stat->comment_at;
    changed.time = card_now();
    card_entry(&changed, &entry);
    CARDUpdateIconOffsets(&entry, &changed);
    CardCall call = {.file = file, .stat = &changed};
    const int result = card_run(card_status_task, &call);
    if (result == CARD_READY)
    {
        *stat = changed;
    }
    return result;
}

ENTRY_HOOK(0x800BA4B4, 0x7C0802A6, CARDRename, card_rename_ex)  // mflr r0
int card_rename_ex(const int slot, const char* const name, const char* const new_name)
{
    if (!card_ours(slot))
    {
        return CARDRename(slot, name, new_name);
    }
    if (!card_name_fits(name) || !card_name_fits(new_name))
    {
        return CARD_NAME_TOO_LONG;
    }
    if (!s_card_mounted)
    {
        return CARD_NO_CARD;
    }
    const int file = card_named(name);
    if (file < 0)
    {
        return CARD_IO_ERROR;      // CardAgent can't handle a missing file on rename
    }
    if (card_named(new_name) >= 0)
    {
        return CARD_EXIST;
    }
    static CardStat renamed STATE;
    renamed = s_card_files[file].stat;
    snprintf_(renamed.name, sizeof(renamed.name), "%s", new_name);
    renamed.time = card_now();
    CardCall call = {.file = file, .stat = &renamed};
    return card_run(card_status_task, &call);
}
