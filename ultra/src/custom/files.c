// Course package files: those in mkddu/courses on the card and its subfolders, through FatFs, and those in the paks
// (pak.c), which include the card's paks in that folder. A file in a subfolder is named <folder>/<file>. On the card
// a package may also be unpacked: a folder with a trackinfo.ini, in mkddu/courses or one of its subfolders. A source
// is 0 for the card's folder, or a pak's index in s_paks plus 1. Only call from the game's lo task.

#define CUSTOM_FOLDER CARD_FOLDER "/courses"
#define CUSTOM_NAME (FF_LFN_BUF + 1)

typedef struct
{
    Pak* pak;                           // the pak it is in, null for a file on the card
    FIL fat;
    const PakFile* in;
} CustomFile;

typedef struct
{
    Pak* pak;
    DIR fat;
    DIR inner;                          // the subfolder being listed, while within is set
    char within[CUSTOM_NAME];           // that folder's name
    unsigned int next;                  // the next file in the pak's index
    bool unpacked;                      // the name folder_next gave last is an unpacked package's folder
} CustomFolder;

// Opens a source for folder_next
static bool folder_open(CustomFolder* const folder, const int source)
{
    folder->pak = source ? s_paks[source - 1] : 0;
    folder->next = 0;
    folder->within[0] = 0;
    return source ? source <= s_pak_count : s_disk_mounted && f_opendir(&folder->fat, CUSTOM_FOLDER) == FR_OK;
}

// The path on the card of name in folder, a name folder_next gave; false if it doesn't fit
static bool custom_path(char* const path, const unsigned int room, const char* const folder, const char* const name)
{
    const bool fits = sizeof(CUSTOM_FOLDER) + __builtin_strlen(folder) + 1 + __builtin_strlen(name) < room;
    if (fits)
    {
        snprintf_(path, room, "%s/%s/%s", CUSTOM_FOLDER, folder, name);
    }
    return fits;
}

// The size and date of file name in the unpacked package folder; false if it isn't there
static bool file_find_in(const char* const folder, const char* const name, unsigned int* const size,
                         unsigned int* const date)
{
    static FILINFO info STATE;
    char path[sizeof(CUSTOM_FOLDER) + 2 * CUSTOM_NAME];
    if (!custom_path(path, sizeof(path), folder, name) || f_stat(path, &info) != FR_OK || info.fattrib & AM_DIR)
    {
        return 0;
    }
    *size = info.fsize;
    *date = (unsigned int)info.fdate << 16 | info.ftime;
    return 1;
}

// Whether name, a folder of the card's, is an unpacked package
static bool is_unpacked(const char* const name)
{
    unsigned int size, date;
    return file_find_in(name, "trackinfo.ini", &size, &date);
}

// The next file into name. A subfolder is listed in place, one level deep, or given as one name if it's an unpacked
// package. Skips hidden entries, dot folders, __MACOSX, deeper folders and names that don't fit. False at the end.
static bool folder_next(CustomFolder* const folder, char name[CUSTOM_NAME])
{
    static FILINFO info STATE;
    char path[sizeof(CUSTOM_FOLDER) + CUSTOM_NAME];
    folder->unpacked = 0;
    if (folder->pak)
    {
        const bool more = folder->next < folder->pak->count;
        snprintf_(name, CUSTOM_NAME, "%s", more ? folder->pak->files[folder->next++].name : "");
        return more;
    }
    for (;;)
    {
        DIR* const from = folder->within[0] ? &folder->inner : &folder->fat;
        if (f_readdir(from, &info) != FR_OK || !info.fname[0])
        {
            if (!folder->within[0])
            {
                return 0;
            }
            folder->within[0] = 0;
            continue;
        }
        const bool dir = info.fattrib & AM_DIR;
        const int length = __builtin_strlen(info.fname);
        const bool mac = info.fname[0] == '.' || (length == 8 && same_name((unsigned char*)info.fname, "__macosx", 8));
        const int within = folder->within[0] ? __builtin_strlen(folder->within) + 1 : 0;
        if (info.fattrib & AM_HID || (dir && mac) || within + length >= CUSTOM_NAME)
        {
            continue;
        }
        snprintf_(name, CUSTOM_NAME, folder->within[0] ? "%s/%s" : "%s%s", folder->within, info.fname);
        folder->unpacked = dir && is_unpacked(name);
        if (!dir || folder->unpacked)
        {
            return 1;
        }
        snprintf_(path, sizeof(path), "%s/%s", CUSTOM_FOLDER, name);
        if (!folder->within[0] && f_opendir(&folder->inner, path) == FR_OK)
        {
            snprintf_(folder->within, sizeof(folder->within), "%s", info.fname);
        }
    }
}

// Opens the card's paks and sorts them by name
static void card_paks(void)
{
    static FILINFO info STATE;
    static DIR folder STATE;
    char path[sizeof(CUSTOM_FOLDER) + CUSTOM_NAME];
    const int first = s_pak_count;
    bool open = f_opendir(&folder, CUSTOM_FOLDER) == FR_OK;
    while (open && f_readdir(&folder, &info) == FR_OK && info.fname[0])
    {
        const int length = __builtin_strlen(info.fname);
        const unsigned char* const suffix = (const unsigned char*)info.fname + length - 4;
        // Skips the ._NAME.PAK files macOS puts beside every file
        if (info.fattrib & (AM_HID | AM_DIR) || info.fname[0] == '.' || length < 5 || !same_name(suffix, ".pak", 4))
        {
            continue;
        }
        snprintf_(path, sizeof(path), "%s/%s", CUSTOM_FOLDER, info.fname);
        Pak* const pak = pak_open(path, 1);
        if (pak)
        {
            snprintf_(pak->name, sizeof(pak->name), "%s", info.fname);
        }
    }
    for (int i = first + 1; i < s_pak_count; ++i)
    {
        for (int j = i; j > first && name_before(s_paks[j]->name, s_paks[j - 1]->name); --j)
        {
            Pak* const swap = s_paks[j];
            s_paks[j] = s_paks[j - 1];
            s_paks[j - 1] = swap;
        }
    }
}

// Mounts the card, then opens the disc's pak if any, then the card's paks
static void files_open(void)
{
    files_mount();
    if (pak_open(PAK_PATH, 0))
    {
        const int at = __builtin_strlen(disk_report);
        snprintf_(disk_report + at, sizeof(disk_report) - at, " DISC");
    }
    if (s_disk_mounted)
    {
        card_paks();
    }
}

// Opens the file folder_next gave last as name
static bool file_open(CustomFile* const file, const CustomFolder* const folder, const char* const name)
{
    char path[sizeof(CUSTOM_FOLDER) + CUSTOM_NAME];
    file->pak = folder->pak;
    if (file->pak)
    {
        file->in = &file->pak->files[folder->next - 1];
        return 1;
    }
    snprintf_(path, sizeof(path), "%s/%s", CUSTOM_FOLDER, name);
    return f_open(&file->fat, path, FA_READ) == FR_OK;
}

// Opens file name in the unpacked package folder; false if it isn't there
static bool file_open_in(CustomFile* const file, const char* const folder, const char* const name)
{
    char path[sizeof(CUSTOM_FOLDER) + 2 * CUSTOM_NAME];
    file->pak = 0;
    return custom_path(path, sizeof(path), folder, name) && f_open(&file->fat, path, FA_READ) == FR_OK;
}

static void file_close(CustomFile* const file)
{
    if (!file->pak)
    {
        f_close(&file->fat);
    }
}

static unsigned int file_size(const CustomFile* const file)
{
    return file->pak ? file->in->size : f_size(&file->fat);
}

// size bytes from at into to
static bool file_read(CustomFile* const file, const unsigned int at, void* const to, const unsigned int size)
{
    if (!file->pak)
    {
        UINT got = 0;
        return f_lseek(&file->fat, at) == FR_OK && f_read(&file->fat, to, size, &got) == FR_OK && got == size;
    }
    return pak_file_read(file->pak, file->in, at, to, size);
}
