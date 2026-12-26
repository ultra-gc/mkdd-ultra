// The course packages, ZIPs from mkdd.org or the folders they unpack to, on the card and the disc (files.c), found
// once at boot on the game's lo task. A package plays as the slot of the course its archive's files are named for, the
// course it replaces. cups.c puts them in cups and on pages, load.c loads one for a race.

static CustomCourse* s_custom_courses STATE;  // by name
static CourseName* s_custom_names STATE;   // the same, for the list
int custom_count STATE;                    // the courses found
static int s_custom_packages STATE;        // the packages read, less doubles
#define CUSTOM_SKIPS 4                      // skipped ZIPs listed on the courses screen
#define CUSTOM_SKIP_NAME 26
static struct
{
    char name[CUSTOM_SKIP_NAME];
    char why;                               // SKIP_*
} s_custom_skips[CUSTOM_SKIPS] STATE;
static int s_custom_skip_count STATE;
static unsigned long long s_custom_scan_start STATE;
static unsigned int s_custom_scan_ms STATE;   // how long the scan took
static bool s_custom_ready STATE;          // the scan has finished, even if it found nothing

#define PACK_VERSION 5                  // up to four digits and dots, like 1.0 or 1.12
#define PACK_VERSION_NONE "1.0"         // a pack that doesn't say, or says something else

// A pack's ini among its source's files
typedef struct
{
    unsigned char source;
    unsigned short index;
    char name[PAK_NAME];                // the start of its file's name, which a source's are sorted by
    char version[PACK_VERSION];         // from its [pack]
} PackIni;

#define PACK_INIS 16
#define PACK_INI_MOST 0x8000            // the largest ini text

static PackIni s_pack_inis[PACK_INIS] STATE;
static int s_pack_ini_count STATE;

static bool s_custom_started STATE;

static void packs_read(bool details);   // cups.c
static void custom_cups_fill(void);

// The course custom_course has, or null
static CustomCourse* custom_chosen(void)
{
    return custom_course ? &s_custom_courses[custom_course - 1] : 0;
}

// A source's file at index, its name into name
static bool folder_file(CustomFolder* const folder, const int source, const int index, char name[CUSTOM_NAME])
{
    bool found = folder_open(folder, source);
    for (int i = 0; found && i <= index; ++i)
    {
        found = folder_next(folder, name);
    }
    return found;
}

// How many packages a source has, up to most
static int source_packages(CustomFolder* const folder, char name[CUSTOM_NAME], const int source, const int most)
{
    int packages = 0;
    const bool open = folder_open(folder, source);
    while (open && packages < most && folder_next(folder, name))
    {
        packages += is_package(folder, name);
    }
    return packages;
}

// A ZIP of a course an earlier ZIP already had: its pack's ini can still put the course in a cup by this path
typedef struct
{
    unsigned int path, crc, size;
    unsigned char source;
} CustomDouble;

static CustomDouble* s_custom_doubles STATE;
static int s_custom_double_count STATE;

// The course with that archive, or -1
static int custom_by_archive(const unsigned int crc, const unsigned int size)
{
    for (int i = 0; i < custom_count; ++i)
    {
        if (s_custom_courses[i].crc == crc && s_custom_courses[i].size == size)
        {
            return i;
        }
    }
    return -1;
}

// Whether a course is there already, by its archive; its ZIP is kept as a double then
static bool custom_twice(const CustomCourse* const course)
{
    if (custom_by_archive(course->crc, course->size) < 0)
    {
        return 0;
    }
    if (s_custom_doubles)
    {
        s_custom_doubles[s_custom_double_count++] = (CustomDouble){course->path_hash, course->crc, course->size,
                                                                   course->source};
    }
    return 1;
}

// The course a source's ZIP of that path was a double of, or -1
static int custom_double(const int source, const unsigned int path)
{
    for (int i = 0; i < s_custom_double_count; ++i)
    {
        const CustomDouble* const twice = &s_custom_doubles[i];
        if (twice->source == source && twice->path == path)
        {
            return custom_by_archive(twice->crc, twice->size);
        }
    }
    return -1;
}

// Notes a pack's ini among a source's files
static void pack_ini_found(const char* const name, const int source, const int index)
{
    if (s_pack_ini_count < PACK_INIS && is_kind(name, ".ini"))
    {
        PackIni* const ini = &s_pack_inis[s_pack_ini_count++];
        ini->source = source;
        ini->index = index;
        snprintf_(ini->name, sizeof(ini->name), "%s", name);
        ini->version[0] = 0;
    }
}

// Where the scan is among the sources' files
static struct
{
    CustomFolder folder;
    char name[CUSTOM_NAME];
    ZipStream* read;
    unsigned char* work;
    int left, turn, index;
    bool begun, open;
} s_scan STATE;

static void custom_packages_start(void)
{
    int packages = 0;
    for (int source = 0; source <= s_pak_count; ++source)
    {
        packages += source_packages(&s_scan.folder, s_scan.name, source, CUSTOM_MOST - packages);
    }
    s_custom_packages = packages;
    s_custom_courses = packages ? operator_new(packages * sizeof(CustomCourse), JKRHeap__sSystemHeap, 4) : 0;
    s_custom_doubles = packages ? operator_new(packages * sizeof(CustomDouble), JKRHeap__sSystemHeap, 4) : 0;
    s_scan.read = packages ? zip_stream_new(ZIP_STREAM_CHUNK) : 0;
    s_scan.work = packages ? operator_new(PACKAGE_DIRECTORY + PACKAGE_TEXT + 1, JKRHeap__sSystemHeap, -32) : 0;
    s_scan.left = packages;
}

// The next package of the paks, then the card's folder, into s_custom_courses; false after the last. A course shows
// once, from its first source.
static bool custom_package_next(void)
{
    while (s_scan.read && s_scan.work && s_custom_courses && s_scan.turn <= s_pak_count)
    {
        const int source = (s_scan.turn + 1) % (s_pak_count + 1);
        if (!s_scan.begun)
        {
            s_scan.begun = 1;
            s_scan.open = folder_open(&s_scan.folder, source);
            s_scan.index = 0;
            if (s_scan.open && s_scan.folder.pak)
            {
                pak_scan_open(s_scan.folder.pak);
            }
        }
        if (!s_scan.open || !folder_next(&s_scan.folder, s_scan.name))
        {
            ++s_scan.turn;
            s_scan.begun = 0;
            continue;
        }
        CustomCourse* const course = &s_custom_courses[custom_count];
        const int index = s_scan.index++;
        pack_ini_found(s_scan.name, source, index);
        if (!s_scan.left || !is_package(&s_scan.folder, s_scan.name))
        {
            continue;
        }
        --s_scan.left;
        course->index = index;
        course->source = source;
        course->path_hash = path_key("", s_scan.name);
        course->in_pack = 0;
        course->in_custom_tab = 1;
        course->length = course->difficulty = 0;
        course->songs_path = 0;
        if (s_scan.folder.pak)
        {
            pak_scan_file(s_scan.folder.pak, index);
        }
        const int skip = custom_package(s_scan.read, s_scan.work, &s_scan.folder, s_scan.name, course);
        if (!skip)
        {
            const bool twice = custom_twice(course);
            custom_count += !twice;
            s_custom_packages -= twice;
        }
        else if (s_custom_skip_count++ < CUSTOM_SKIPS)
        {
            snprintf_(s_custom_skips[s_custom_skip_count - 1].name, CUSTOM_SKIP_NAME, "%s", file_part(s_scan.name));
            s_custom_skips[s_custom_skip_count - 1].why = skip;
        }
        pak_scan_file_end();
        return 1;
    }
    return 0;
}

static void custom_packages_end(void)
{
    pak_scan_close();
    if (!custom_count && s_custom_courses)
    {
        JKRHeap__free(s_custom_courses, JKRHeap__sSystemHeap);
        s_custom_courses = 0;
    }
    if (!s_custom_double_count && s_custom_doubles)
    {
        JKRHeap__free(s_custom_doubles, JKRHeap__sSystemHeap);
        s_custom_doubles = 0;
    }
    if (s_scan.work)
    {
        JKRHeap__free(s_scan.work, JKRHeap__sSystemHeap);
    }
    if (s_scan.read)
    {
        JKRHeap__free(s_scan.read, JKRHeap__sSystemHeap);
    }
}

// One package per turn of the lo task, so the game's own loads go on between them
static void custom_scan(void* const later)
{
    if (!later)
    {
        s_custom_scan_start = OSGetTime();
        files_open();
        custom_packages_start();
    }
    while (custom_package_next())
    {
        if (JKRTask__request(System__mspLoTask, custom_scan, (void*)1, 0))
        {
            return;
        }
    }
    custom_packages_end();
    packs_read(1);
    // By name, as the list shows them
    for (int i = 1; i < custom_count; ++i)
    {
        for (int j = i; j > 0 && name_before(s_custom_courses[j].name, s_custom_courses[j - 1].name); --j)
        {
            const CustomCourse swap = s_custom_courses[j];
            s_custom_courses[j] = s_custom_courses[j - 1];
            s_custom_courses[j - 1] = swap;
        }
    }
    s_custom_names = custom_count ? operator_new(custom_count * sizeof(CourseName), JKRHeap__sSystemHeap, 4) : 0;
    custom_count = s_custom_names ? custom_count : 0;
    for (int i = 0; s_custom_names && i < custom_count; ++i)
    {
        s_custom_names[i] = (CourseName){s_custom_courses[i].name, s_custom_courses[i].author,
                                         s_custom_courses[i].console};
    }
    custom_cups_fill();
    s_custom_scan_ms = (OSGetTime() - s_custom_scan_start) / (*(volatile unsigned int*)0x800000F8 / 4000);
    s_custom_ready = 1;
}

// What the scan made of the card, for the CUSTOM tab's last row
static const char* custom_card_status(void)
{
    return !s_custom_ready ? "READING" : !s_disk.name ? "NONE" : s_disk_mounted ? "FOUND" : "UNREADABLE";
}

// Once, from the first title screen
static void custom_start(void)
{
    if (!s_custom_started)
    {
        s_custom_started = JKRTask__request(System__mspLoTask, custom_scan, 0, 0);
    }
}
