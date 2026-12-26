// One course package, a ZIP from mkdd.org or the folder it unpacks to: its name, author, minimap and the slot it plays
// as, from its trackinfo.ini, minimap.json and the file names in its archive

const char* ResMgr__getCrsArcName(int course);

#define CUSTOM_MOST 200
#define PACKAGE_DIRECTORY 0x4000        // the largest central directory a package may have
#define NAME_SHORT 4                    // the letters of a course's name a package may leave out
#define PACKAGE_SNIFF 0x2000            // the start of its archive, which has the file names
#define NAME_PICTURE "course_images/english/track_big_logo.bti"   // the race intro's, CourseName in the game
#define CUP_TEXT 20
#define BOL_MUSIC 0x19                  // a bol's byte with the course whose music it plays
// Why a ZIP was left out, for the courses screen (credits.c)
enum
{
    SKIP_KEPT,
    SKIP_NOT_COURSE,                    // no trackinfo.ini, track.arc or name
    SKIP_TOO_BIG,                       // its archive doesn't fit the course heap
    SKIP_PATCHES,                       // it needs code patches
    SKIP_UNKNOWN,                       // its archive doesn't match any course in the game
};

#define COURSE_HEAP 0x280000            // ResMgr's course heap, which a course's archive has to fit
#define COURSE_HEAP_OTHERS 0xC000       // room in it beside the archive and the name picture: the ghost, 35,776 bytes
static const char* const RACE_LENGTHS[] = {"SHORT", "MEDIUM", "LONG"};
static const char* const DIFFICULTIES[] = {"EASY", "MEDIUM", "HARD"};

typedef struct
{
    char name[CUSTOM_TEXT], author[CUSTOM_TEXT];
    char page[CUP_TEXT], cup[CUP_TEXT]; // the folders its ZIP is in: <page>/<cup> or only <cup>, empty for none
    unsigned int crc, size;             // of its track.arc unpacked: the same in every ZIP of this course
    unsigned int path_hash;             // its ZIP's name in its source, as path_key has it
    bool in_pack;                       // a pack's ini has it in a cup or on a stage page
    bool in_custom_tab;                 // in the list's CUSTOM tab: not only in packs that say custom = no
    unsigned short index;               // among its source's files, which only change with a new boot
    unsigned char source;               // as files.c counts them
    unsigned char slot;
    unsigned char files_slot;           // the slot its archive's files are named for (luigi_course.bol)
    unsigned char console;              // from the name's prefix, FAN_CONSOLE without one
    unsigned char length, difficulty;   // from a pack's ini: 1 to 3 in RACE_LENGTHS and DIFFICULTIES, 0 without
    bool no_image;                      // its package has no preview that fits, found when it was read
    unsigned char music;                // the slot whose music it plays
    unsigned int songs_path;            // the path of the ZIP whose songs it plays, from a pack's ini, 0 for its own
    bool has_minimap;
    char orientation;
    float minimap[4];                   // its corners as Race2DParam has them, from minimap.json
} CustomCourse;

// A file with that suffix (".zip"), and not the ._NAME.ZIP a Mac puts beside every file; name may be in a folder
static bool is_kind(const char* const name, const char* const suffix)
{
    const char* const file = file_part(name);
    const int length = __builtin_strlen(file);
    return file[0] != '.' && length > 4 && same_name((const unsigned char*)file + length - 4, suffix, 4);
}

// An open package: a ZIP with its central directory in work, or an unpacked package's folder
typedef struct
{
    ZipStream* read;
    unsigned char* work;
    unsigned int directory;             // the central directory's size, 0 for an unpacked package
    ZipFolder folder;                   // the folder in the ZIP its trackinfo.ini is in
    char unpacked[CUSTOM_NAME];         // an unpacked package's folder, empty for a ZIP
} Package;

// The package folder_next gave last as name, with package's read and work; false if it can't be opened
static bool package_open(Package* const package, const CustomFolder* const folder, const char* const name)
{
    package->directory = 0;
    package->folder = (ZipFolder){0, -1};
    package->unpacked[0] = 0;
    if (folder->unpacked)
    {
        const unsigned int length = __builtin_strlen(name);
        if (length >= sizeof(package->unpacked))
        {
            return 0;
        }
        __builtin_memcpy(package->unpacked, name, length + 1);
        return 1;
    }
    if (!file_open(&package->read->file, folder, name))
    {
        return 0;
    }
    package->directory = zip_directory(&package->read->file, package->work, PACKAGE_DIRECTORY);
    return 1;
}

static void package_close(Package* const package)
{
    file_close(&package->read->file);
}

// The package's file named wanted (lowercase). wanted has to be a literal, as an unpacked package's entry keeps it.
static bool package_entry(Package* const package, const char* const wanted, ZipEntry* const entry)
{
    if (!package->unpacked[0])
    {
        return zip_entry(package->work, package->directory, &package->folder, wanted, entry);
    }
    *entry = (ZipEntry){.method = ZIP_STORED, .folder = package->unpacked, .name = wanted};
    const bool found = file_find_in(package->unpacked, wanted, &entry->size, &entry->crc);
    entry->packed = entry->size;
    return found;
}

// What tells one course from another: its archive's CRC, or for an unpacked package, which has none, the archive's
// date mixed with the CRC of its first got bytes, which hold the archive's file names and sizes
static unsigned int package_key(const ZipEntry* const track, unsigned char* const start, const unsigned int got)
{
    return track->folder ? SaveFile__getCRC(0, start, start + got) ^ track->crc : track->crc;
}

static bool is_zip(const char* const name)
{
    return is_kind(name, ".zip");
}

// Whether name, which folder_next gave, is a package: a ZIP or an unpacked package
static bool is_package(const CustomFolder* const folder, const char* const name)
{
    return folder->unpacked || is_zip(name);
}

// The console of a name that starts with its pill (N64 KALIMARI DESERT), cutting the pill from the name
static int name_console(char* const name)
{
    for (int console = 0; console <= FAN_CONSOLE; ++console)
    {
        // GCN in FAN's place, as mkdd.org writes GCN for NGC
        const char* const pill = console < FAN_CONSOLE ? CONSOLE_PILLS[console] : "GCN";
        const int length = __builtin_strlen(pill);
        if (same_letters(name, pill, length) && name[length] == ' ' && name[length + 1])
        {
            // A name has no spaces at its end, so there's a letter after these
            int from = length + 1;
            while (name[from] == ' ')
            {
                ++from;
            }
            for (int i = 0; (name[i] = name[i + from]); ++i)
            {
            }
            return console < FAN_CONSOLE ? console : 0;
        }
    }
    return FAN_CONSOLE;
}

static char name_letter(const char c)
{
    return c >= 'a' && c <= 'z' ? c + 'A' - 'a' : (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ? c : 0;
}

// How many letters of a course's name the text leaves out, spaces and marks aside: one in BOWSER CASTLE, four in
// DINO JUNGLE, as packages write those two. -1 if it has other letters.
static int letters_short(const char* text, const char* name)
{
    for (int left_out = 0;;)
    {
        while (*text && !name_letter(*text))
        {
            ++text;
        }
        while (*name && !name_letter(*name))
        {
            ++name;
        }
        if (!*name)
        {
            return *text ? -1 : left_out;
        }
        const bool same = name_letter(*text) == name_letter(*name);
        text += same;
        left_out += !same;
        ++name;
    }
}

// Of the first slots, the one with the game's course of that name (DRY DRY DESERT), or otherwise
static int named_slot(const char* const name, const int slots, const int otherwise)
{
    int found = otherwise, least = NAME_SHORT + 1;
    for (int slot = 0; slot < slots; ++slot)
    {
        const int left_out = letters_short(name, COURSE_NAMES[slot].name);
        if (left_out >= 0 && left_out < least)
        {
            found = slot;
            least = left_out;
        }
    }
    return found;
}

// A hash of a file's path in its source, ignoring case, so a ZIP's own name matches the one a pack's ini uses
static unsigned int path_key(const char* const folder, const char* const name)
{
    unsigned int key = 0x811C9DC5;
    const char* const parts[] = {folder, name};
    for (int part = 0; part < 2; ++part)
    {
        for (const char* c = parts[part]; *c; ++c)
        {
            key = (key ^ (unsigned char)(*c >= 'A' && *c <= 'Z' ? *c + 'a' - 'A' : *c)) * 0x01000193;
        }
    }
    return key;
}

// The slot whose course an archive's files are named for (luigi_course.bol), from the names at its start; -1 if none
static int sniffed_slot(const unsigned char* const start, const int size)
{
    static const char BOL[] = "_course.bol";
    const int bol = sizeof(BOL) - 1;
    for (int at = 0; at + bol <= size; ++at)
    {
        if (!same_name(start + at, BOL, bol))
        {
            continue;
        }
        int name = at;
        while (name > 0 && start[name - 1])
        {
            --name;
        }
        for (int slot = 0; slot < SLOTS; ++slot)
        {
            const char* const base = ResMgr__getCrsArcName(COURSE_IDS[slot]);
            const int length = __builtin_strlen(base);
            unsigned char lower[CUSTOM_TEXT];
            for (int i = 0; i < length && i < CUSTOM_TEXT; ++i)
            {
                lower[i] = base[i] >= 'A' && base[i] <= 'Z' ? base[i] + 'a' - 'A' : base[i];
            }
            if (at - name == length && length < CUSTOM_TEXT && same_name(start + name, (const char*)lower, length))
            {
                return slot;
            }
        }
    }
    return -1;
}

// A package's entry from its ZIP: SKIP_KEPT, or why it's left out
static int custom_package(ZipStream* const read, unsigned char* const work, const CustomFolder* const folder,
                          const char* const file, CustomCourse* const course)
{
    static Package package STATE;
    package.read = read;
    package.work = work;
    if (!package_open(&package, folder, file))
    {
        return SKIP_NOT_COURSE;
    }
    ZipEntry ini, track, split, name;
    bool kept = package_entry(&package, "trackinfo.ini", &ini) && ini.size < PACKAGE_TEXT;
    // The name picture loads into the course heap before the archive
    const unsigned int room = COURSE_HEAP - COURSE_HEAP_OTHERS -
                              (kept && package_entry(&package, NAME_PICTURE, &name) ? name.size : 0);
    const bool has_track = kept && package_entry(&package, "track.arc", &track);
    kept = has_track && track.size <= room &&
           (!package_entry(&package, "track_mp.arc", &split) || split.size <= room);
    int skip = !has_track ? SKIP_NOT_COURSE : !kept ? SKIP_TOO_BIG : SKIP_KEPT;
    course->no_image = 0;
    course->crc = 0;
    course->size = kept ? track.size : 0;
    unsigned char* const text = work + PACKAGE_DIRECTORY;
    char patches[CUSTOM_TEXT], replaces[CUSTOM_TEXT], music[CUSTOM_TEXT], extra[CUSTOM_TEXT];
    kept = kept && zip_unpack(read, &ini, text);
    skip = skip || kept ? skip : SKIP_NOT_COURSE;
    if (kept)
    {
        text[ini.size] = 0;
        const char* const slash = __builtin_strchr(file, '/');
        const char* const second = slash ? __builtin_strchr(slash + 1, '/') : 0;
        const char* const cup = second ? slash + 1 : file;
        label_text(file, second ? slash - file : 0, course->page, sizeof(course->page));
        label_text(cup, second ? second - cup : slash ? slash - cup : 0, course->cup, sizeof(course->cup));
        ini_value((const char*)text, "trackname", course->name);
        ini_value((const char*)text, "author", course->author);
        ini_value((const char*)text, "code_patches", patches);
        ini_value((const char*)text, "replaces", replaces);
        ini_value((const char*)text, "replaces_music", music);
        ini_value((const char*)text, "auxiliary_audio_track", extra);
        course->console = name_console(course->name);
        skip = !course->name[0] ? SKIP_NOT_COURSE : patches[0] ? SKIP_PATCHES : SKIP_KEPT;
        kept = !skip;
    }
    ZipEntry minimap;
    course->has_minimap = kept && package_entry(&package, "minimap.json", &minimap) &&
                          minimap.size < PACKAGE_TEXT && zip_unpack(read, &minimap, text);
    if (course->has_minimap)
    {
        text[minimap.size] = 0;
        static const char* const CORNERS[] = {"Top Left Corner X", "Top Left Corner Z", "Bottom Right Corner X",
                                              "Bottom Right Corner Z"};
        float orientation = 0;
        for (int i = 0; i < 4; ++i)
        {
            course->has_minimap &= json_number((const char*)text, CORNERS[i], &course->minimap[i]);
        }
        // The four ways the game turns a minimap
        course->has_minimap &= json_number((const char*)text, "Orientation", &orientation) && orientation >= 0 &&
                               orientation <= 3 && orientation == (int)orientation;
        course->orientation = course->has_minimap ? (int)orientation : 0;
    }
    // Last, as it overwrites the directory in work
    if (kept)
    {
        const int got = zip_peek(read, &track, work, PACKAGE_SNIFF);
        const int files = sniffed_slot(work, got);
        // The course in replaces, as the track patcher picks it, if it's a race course or a stage like the archive
        const int named = named_slot(replaces, SLOTS, files);
        const int slot = (named < RACE_COURSES) == (files < RACE_COURSES) ? named : files;
        kept = files >= 0;
        skip = kept ? SKIP_KEPT : SKIP_UNKNOWN;
        course->crc = package_key(&track, work, got);
        course->files_slot = files;
        course->slot = slot;
        course->music = named_slot(extra, RACE_COURSES, named_slot(music, RACE_COURSES, slot));
    }
    package_close(&package);
    return skip;
}
