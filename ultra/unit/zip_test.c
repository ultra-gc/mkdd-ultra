// custom/zip.c and custom/package.c on ZIPs made here: a whole package, the same unpacked, entries that lie about
// their sizes, the texts of a package, and a song read at the offsets a stream asks for. A deflated entry here is made
// of stored blocks, as inflate_test.c covers the rest of inflate.

#include "test.h"

#include "inflate.h"

// A file in memory in place of files.c
typedef struct
{
    const unsigned char* data;
    unsigned int size;
} CustomFile;

typedef struct
{
    int next;
    bool unpacked;
} CustomFolder;

#define CUSTOM_NAME 256
#define SECTOR_SIZE 512
#define ZIP_MOST (1 << 22)

static unsigned char s_zip[ZIP_MOST];
static unsigned int s_zip_size;

static bool file_open(CustomFile* const file, const CustomFolder* const folder, const char* const name)
{
    (void)folder;
    (void)name;
    file->data = s_zip;
    file->size = s_zip_size;
    return 1;
}

// An unpacked package's files are the stored ones of the ZIP made last (s_entries, below), by name whatever its case
static int unpacked_entry(const char* const name);

static bool file_open_in(CustomFile* const file, const char* const folder, const char* const name);

static bool file_find_in(const char* const folder, const char* const name, unsigned int* const size,
                         unsigned int* const date)
{
    CustomFile file;
    if (!file_open_in(&file, folder, name))
    {
        return 0;
    }
    *size = file.size;
    *date = 0x5A2B1C3D;
    return 1;
}

static void file_close(CustomFile* const file)
{
    (void)file;
}

static unsigned int file_size(const CustomFile* const file)
{
    return file->size;
}

static bool file_read(CustomFile* const file, const unsigned int at, void* const to, const unsigned int size)
{
    if (at > file->size || size > file->size - at)
    {
        return 0;
    }
    memcpy(to, file->data + at, size);
    return 1;
}

void* JKRHeap__sSystemHeap;

void JKRHeap__free(void* const data, void* const heap)
{
    (void)heap;
    heap_free(data);
}

// The ZIP format's CRC
unsigned int SaveFile__getCRC(void* const file, unsigned char* const begin, unsigned char* const end)
{
    (void)file;
    unsigned int crc = ~0u;
    for (const unsigned char* at = begin; at < end; ++at)
    {
        crc ^= *at;
        for (int bit = 0; bit < 8; ++bit)
        {
            crc = crc >> 1 ^ (crc & 1 ? 0xEDB88320 : 0);
        }
    }
    return ~crc;
}

// What package.c reads of the game and of the generated headers: the game's courses and the labels' consoles
#define SLOTS 22
#define RACE_COURSES 16
#define FAN_CONSOLE 8
typedef struct
{
    const char* name;
    const char* author;
    int console;
} CourseName;
static const char* const CONSOLE_PILLS[] = {"NGC", "SNES", "N64", "GBA", "DS", "Wii", "3DS", "GP", "FAN"};
static const char* const ARCHIVES[SLOTS] = {"Luigi",  "Peach",    "BabyLuigi", "Desert", "Nokonoko", "Mario",
                                            "Daisy",  "Waluigi",  "Snow",      "Patapata", "Yoshi",  "Donkey",
                                            "Wario",  "Diddy",    "Koopa",     "Rainbow", "Mini7",   "Mini2",
                                            "Mini3",  "Mini8",    "Mini1",     "Mini5"};
static const int COURSE_IDS[SLOTS] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21};
static const CourseName COURSE_NAMES[SLOTS] = {
    {"LUIGI CIRCUIT", "", 0}, {"PEACH BEACH", "", 0}, {"BABY PARK", "", 0}, {"DRY DRY DESERT", "", 0},
    {"MUSHROOM BRIDGE", "", 0}, {"MARIO CIRCUIT", "", 0}, {"DAISY CRUISER", "", 0}, {"WALUIGI STADIUM", "", 0},
    {"SHERBET LAND", "", 0}, {"MUSHROOM CITY", "", 0}, {"YOSHI CIRCUIT", "", 0}, {"DK MOUNTAIN", "", 0},
    {"WARIO COLOSSEUM", "", 0}, {"DINO DINO JUNGLE", "", 0}, {"BOWSER'S CASTLE", "", 0}, {"RAINBOW ROAD", "", 0},
    {"COOKIE LAND", "", 0}, {"NINTENDO GAMECUBE", "", 0}, {"BLOCK CITY", "", 0}, {"PIPE PLAZA", "", 0},
    {"LUIGI'S MANSION", "", 0}, {"TILT-A-KART", "", 0}};

const char* ResMgr__getCrsArcName(const int course)
{
    return ARCHIVES[course];
}

#include "../src/text.c"
#include "../src/custom/zip.c"
#include "../src/custom/ini.c"
#include "../src/custom/package.c"

// As menus/pages.c has it
static unsigned int mixed(const unsigned int from, const unsigned int to, const int step, const int steps)
{
    unsigned int color = 0;
    for (int shift = 0; shift < 32; shift += 8)
    {
        const int a = from >> shift & 0xFF, b = to >> shift & 0xFF;
        color |= (unsigned int)(a + (b - a) * step / steps) << shift;
    }
    return color;
}

#include "../src/custom/picture.c"

// The ZIP under construction: its entries, then zip_end's central directory
#define ENTRIES 8
static struct
{
    char name[64];
    unsigned int crc, packed, size, header, method, flags;
} s_entries[ENTRIES];
static int s_entry_count;

static void put(const unsigned int value, const int bytes)
{
    for (int i = 0; i < bytes; ++i)
    {
        s_zip[s_zip_size++] = value >> (8 * i);
    }
}

static void zip_begin(void)
{
    s_zip_size = s_entry_count = 0;
}

// A file of the ZIP: stored, or deflated as stored blocks of block bytes
static void zip_add(const char* const name, const unsigned char* const data, const unsigned int size, const int block)
{
    const int entry = s_entry_count++;
    const unsigned int blocks = block ? (size + block - 1) / block : 0;
    strcpy(s_entries[entry].name, name);
    s_entries[entry].crc = SaveFile__getCRC(0, (unsigned char*)data, (unsigned char*)data + size);
    s_entries[entry].size = size;
    s_entries[entry].packed = block ? size + 5 * (blocks ? blocks : 1) : size;
    s_entries[entry].header = s_zip_size;
    s_entries[entry].method = block ? 8 : 0;
    s_entries[entry].flags = 0;
    put(0x04034B50, 4);
    put(20, 2);
    put(0, 2);
    put(s_entries[entry].method, 2);
    put(0, 4);
    put(s_entries[entry].crc, 4);
    put(s_entries[entry].packed, 4);
    put(size, 4);
    put(strlen(name), 2);
    put(0, 2);
    memcpy(s_zip + s_zip_size, name, strlen(name));
    s_zip_size += strlen(name);
    if (!block)
    {
        memcpy(s_zip + s_zip_size, data, size);
        s_zip_size += size;
    }
    for (unsigned int at = 0; block && (at < size || !at); at += block)
    {
        const unsigned int part = size - at < (unsigned int)block ? size - at : (unsigned int)block;
        put(at + part >= size, 1);
        put(part, 2);
        put(~part, 2);
        memcpy(s_zip + s_zip_size, data + at, part);
        s_zip_size += part;
        if (!size)
        {
            break;
        }
    }
}

static int unpacked_entry(const char* const name)
{
    for (int i = 0; i < s_entry_count; ++i)
    {
        if (!strcasecmp(s_entries[i].name, name) && !s_entries[i].method)
        {
            return i;
        }
    }
    return -1;
}

static bool file_open_in(CustomFile* const file, const char* const folder, const char* const name)
{
    (void)folder;
    const int entry = unpacked_entry(name);
    if (entry < 0)
    {
        return 0;
    }
    file->data = s_zip + s_entries[entry].header + 30 + strlen(s_entries[entry].name);
    file->size = s_entries[entry].size;
    return 1;
}

static void zip_end(const int comment)
{
    const unsigned int start = s_zip_size;
    for (int i = 0; i < s_entry_count; ++i)
    {
        put(0x02014B50, 4);
        put(20, 2);
        put(20, 2);
        put(s_entries[i].flags, 2);
        put(s_entries[i].method, 2);
        put(0, 4);
        put(s_entries[i].crc, 4);
        put(s_entries[i].packed, 4);
        put(s_entries[i].size, 4);
        put(strlen(s_entries[i].name), 2);
        put(0, 2);
        put(0, 2);
        put(0, 4);
        put(0, 4);
        put(s_entries[i].header, 4);
        memcpy(s_zip + s_zip_size, s_entries[i].name, strlen(s_entries[i].name));
        s_zip_size += strlen(s_entries[i].name);
    }
    const unsigned int size = s_zip_size - start;
    put(0x06054B50, 4);
    put(0, 4);
    put(s_entry_count, 2);
    put(s_entry_count, 2);
    put(size, 4);
    put(start, 4);
    put(comment, 2);
    memset(s_zip + s_zip_size, 'c', comment);
    s_zip_size += comment;
}

static const char INI[] = "trackname = Wii Luigi's   Mansion\xC3\xA9\r\nauthor=Someone Else\r\n"
                          "replaces_music = Peach Beach\n";
static const char JSON[] = "{\"Top Left Corner X\": -1500.5, \"Top Left Corner Z\":\n 250,"
                           " \"Bottom Right Corner X\": 3000, \"Bottom Right Corner Z\": -0.25, \"Orientation\": 2}";
static const unsigned char ARC[] = "RARC....\0luigi_course.bol\0luigi_course.bmd";

static const char* s_ini = INI;
static const char* s_json = JSON;

static void package_make(const char* const folder, const char* const arc_folder, const int block, const int comment)
{
    char name[64];
    zip_begin();
    snprintf(name, sizeof(name), "%strackinfo.ini", folder);
    zip_add(name, (const unsigned char*)s_ini, strlen(s_ini), block);
    snprintf(name, sizeof(name), "%sTrack.ARC", arc_folder);
    zip_add(name, ARC, sizeof(ARC) - 1, 0);
    snprintf(name, sizeof(name), "%sminimap.json", folder);
    zip_add(name, (const unsigned char*)s_json, strlen(s_json), block);
    zip_end(comment);
}

static bool package_reads_as(CustomCourse* const course, const bool unpacked)
{
    ZipStream* const read = zip_stream_new(ZIP_STREAM_CHUNK);
    unsigned char* const work = operator_new(PACKAGE_DIRECTORY + PACKAGE_TEXT + 1, 0, -32);
    const CustomFolder folder = {0, unpacked};
    memset(course, 0xEE, sizeof(*course));
    const bool kept = custom_package(read, work, &folder, unpacked ? "x" : "x.zip", course) == SKIP_KEPT;
    heap_free(work);
    heap_free(read);
    return kept;
}

static bool package_reads(CustomCourse* const course)
{
    return package_reads_as(course, 0);
}

static void test_package(void)
{
    CustomCourse course;
    for (int block = 0; block <= 7; block += 7)
    {
        package_make("pkg/", "pkg/", block, block ? 600 : 0);
        CHECK(package_reads(&course));
        // The pill leaves the name, and letters the labels don't have are left out
        CHECK(!strcmp(course.name, "LUIGI'S   MANSION") && !strcmp(course.author, "SOMEONE ELSE"));
        CHECK(course.console == 5 && course.slot == 0 && course.music == 1 && !course.no_image);
        CHECK(course.has_minimap && course.orientation == 2);
        CHECK(course.minimap[0] == -1500.5f && course.minimap[1] == 250 && course.minimap[3] == -0.25f);
    }
    // The archive in another folder with a name as long isn't this package's
    package_make("pkg/", "abc/", 0, 0);
    CHECK(!package_reads(&course));
    package_make("", "", 0, 0);
    CHECK(package_reads(&course));
    // A comment the end record isn't found behind
    package_make("pkg/", "pkg/", 0, 1100);
    CHECK(!package_reads(&course));
    // Code of its own leaves a package out; an orientation the game doesn't have leaves its minimap out
    s_ini = "trackname=x\ncode_patches=a.gct\n";
    package_make("", "", 0, 0);
    CHECK(!package_reads(&course));
    s_ini = INI;
    static const char* const TURNS[] = {"2.5", "4", "-1", "99999999999"};
    for (int i = 0; i < 4; ++i)
    {
        char json[sizeof(JSON) + 16];
        snprintf(json, sizeof(json), "%.*s%s}", (int)sizeof(JSON) - 3, JSON, TURNS[i]);
        s_json = json;
        package_make("", "", 0, 0);
        CHECK(package_reads(&course) && !course.has_minimap && course.orientation == 0);
    }
    s_json = JSON;
    // Unpacked it reads the same, with a key of its own as it has no CRC
    CustomCourse zipped;
    package_make("", "", 0, 0);
    CHECK(package_reads(&zipped) && package_reads_as(&course, 1));
    CHECK(!strcmp(course.name, zipped.name) && !strcmp(course.author, zipped.author) && course.slot == zipped.slot);
    CHECK(course.music == zipped.music && course.size == zipped.size && course.has_minimap && course.crc != zipped.crc);
    CHECK(!memcmp(course.minimap, zipped.minimap, sizeof(course.minimap)));
    // A folder without its archive isn't a package
    s_entry_count = 1;
    CHECK(!package_reads_as(&course, 1));
    // An archive the course heap can't take
    package_make("", "", 0, 0);
    s_entries[1].size = COURSE_HEAP;
    s_zip_size = s_entries[2].header + 30 + strlen(s_entries[2].name) + s_entries[2].packed;
    zip_end(0);
    CHECK(!package_reads(&course));
}

static void test_damage(void)
{
    static unsigned char work[PACKAGE_DIRECTORY];
    static unsigned char to[256];
    ZipStream* const read = zip_stream_new(ZIP_STREAM_CHUNK);
    CustomFile file;
    ZipEntry entry;
    ZipFolder folder = {0, -1};
    package_make("pkg/", "pkg/", 7, 0);
    file_open(&file, 0, "");
    read->file = file;
    const unsigned int directory = zip_directory(&file, work, sizeof(work));
    CHECK(directory && zip_entry(work, directory, &folder, "trackinfo.ini", &entry) && folder.length == 4);
    CHECK(zip_unpack(read, &entry, to) && !memcmp(to, INI, sizeof(INI) - 1));
    CHECK(zip_peek(read, &entry, to, 9) == 9 && !memcmp(to, INI, 9));
    // A name one byte longer than the directory has, in each record, in a block of just the directory's size
    for (unsigned int at = 0; at < directory; at += 46 + work[at + 28])
    {
        unsigned char* const exact = malloc(directory);
        ZipFolder any = {0, -1};
        memcpy(exact, work, directory);
        exact[at + 28] = directory - at - 46 + 1;
        CHECK(!zip_entry(exact, directory, &any, "x", &entry));
        free(exact);
    }
    // The directory cut short at every byte: its last entry is never found
    for (unsigned int size = 0; size < directory; ++size)
    {
        unsigned char* const cut = malloc(size ? size : 1);
        ZipFolder any = {0, -1};
        memcpy(cut, work, size);
        CHECK(!zip_entry(cut, size, &any, "minimap.json", &entry));
        free(cut);
    }
    // An encrypted entry, a wrong CRC, and data that isn't all in the file
    CHECK(zip_entry(work, directory, &folder, "minimap.json", &entry));
    ZipEntry damaged = entry;
    damaged.crc ^= 1;
    CHECK(!zip_unpack(read, &damaged, to));
    damaged = entry;
    damaged.packed = s_zip_size;
    CHECK(!zip_open(read, &damaged));
    // A stored entry that says it unpacks to more than it has
    ZipFolder in = {0, -1};
    ZipEntry arc;
    CHECK(zip_entry(work, directory, &in, "track.arc", &arc) && arc.method == ZIP_STORED && zip_open(read, &arc));
    arc.size += 1;
    CHECK(!zip_open(read, &arc));
    for (unsigned int at = 0; at < directory; at += 46 + work[at + 28])
    {
        work[at + 8] |= 1;
    }
    CHECK(!zip_entry(work, directory, &folder, "minimap.json", &entry));
    heap_free(read);
}

static void test_texts(void)
{
    char to[CUSTOM_TEXT];
    float value = 0;
    ini_value("Author = a\r\nauthorurl=b\nTRACKNAME\t=\t n64  kalimari desert \r\n", "trackname", to);
    CHECK(!strcmp(to, "N64  KALIMARI DESERT"));
    ini_value("authorurl=b\nauthor=c", "author", to);
    CHECK(!strcmp(to, "C"));
    ini_value("trackname=0123456789012345678901234567890123456789", "trackname", to);
    CHECK(strlen(to) == CUSTOM_TEXT - 1);
    ini_value("trackname", "trackname", to);
    CHECK(!to[0]);
    ini_value("a=b\nt", "trackname", to);
    CHECK(!to[0]);

    char wii[] = "WII LUIGI CIRCUIT", gcn[] = "GCN X", bare[] = "N64", none[] = "SOMETHING ELSE";
    CHECK(name_console(wii) == 5 && !strcmp(wii, "LUIGI CIRCUIT"));
    CHECK(name_console(gcn) == 0 && !strcmp(gcn, "X"));
    CHECK(name_console(bare) == FAN_CONSOLE && name_console(none) == FAN_CONSOLE);
    CHECK(!strcmp(none, "SOMETHING ELSE"));
    CHECK(named_slot("PEACH BEACH", RACE_COURSES, 5) == 1 && named_slot("COOKIE LAND", RACE_COURSES, 5) == 5);
    CHECK(named_slot("", SLOTS, 5) == 5 && named_slot("COOKIE LAND", SLOTS, 5) == 16);
    // As packages spell them, and not a name with other letters
    CHECK(named_slot("BOWSER CASTLE", SLOTS, 5) == 14 && named_slot("DINO JUNGLE", SLOTS, 5) == 13);
    CHECK(named_slot("LUIGIS MANSION", SLOTS, 5) == 20 && named_slot("BLOCK PLAZA", SLOTS, 5) == 5);
    CHECK(named_slot("CIRCUIT", SLOTS, 5) == 5 && named_slot("LUIGI CIRCUITS", SLOTS, 5) == 5);

    CHECK(json_number("{\"a\": 12.5}", "a", &value) && value == 12.5f);
    CHECK(json_number("{\"a\":\r\n\t-3}", "a", &value) && value == -3);
    CHECK(!json_number("{\"ab\": 1}", "a", &value) && !json_number("{\"a\": x}", "a", &value));
    CHECK(!json_number("{\"a\": 99999999999999999999999999999999999999999999999}", "a", &value));
    CHECK(!json_number("\"", "Orientation", &value) && !json_number("{\"Orientatio", "Orientation", &value));

    CHECK(sniffed_slot((const unsigned char*)"\0peach_course.bol", 17) == 1);
    CHECK(sniffed_slot((const unsigned char*)"\0xpeach_course.bol", 18) == -1);
    CHECK(sniffed_slot((const unsigned char*)"peach_course.bo", 15) == -1);
    CHECK(is_zip("A.ZIP") && is_zip("a b.zip") && !is_zip("._a.zip") && !is_zip(".zip") && !is_zip("a.zip.txt"));
    CHECK(is_zip("cup/a.zip") && !is_zip("cup/._a.zip") && is_kind("x/Pack.INI", ".ini") && !is_kind("a.zip", ".ini"));
    CHECK(path_key("Cup/", "A.zip") == path_key("", "cup/a.ZIP") && path_key("", "a.zip") != path_key("", "b.zip"));

    // A pack's ini, line by line: sections, a ZIP's name, a key and its value, and what is skipped
    char ini[] = "# a pack\r\n[Pack]\r\n name = My = Pack \r\n\r\n[page  Retro 1 ]\n[cup]\n a b.zip \n"
                 "[nothing here]\nx.zip\n[broken\n[COURSE a b.zip]\nConsole=s\n[battle Arenas]\nlast.zip";
    static const struct
    {
        int section;
        bool opens;
        const char* key;
        const char* value;
    } LINES[] = {{PACK_PACK, 1, 0, ""},          {PACK_PACK, 0, "name", "My = Pack"}, {PACK_OTHER, 1, 0, "Retro 1"},
                 {PACK_CUP, 1, 0, ""},           {PACK_CUP, 0, 0, "a b.zip"},         {PACK_OTHER, 1, 0, "here"},
                 {PACK_OTHER, 0, 0, "x.zip"},    {PACK_COURSE, 1, 0, "a b.zip"},      {PACK_COURSE, 0, "Console", "s"},
                 {PACK_BATTLE, 1, 0, "Arenas"},  {PACK_BATTLE, 0, 0, "last.zip"}};
    PackLine line = {.at = ini};
    for (unsigned int i = 0; i < sizeof(LINES) / sizeof(LINES[0]); ++i)
    {
        CHECK(pack_line(&line) && line.section == LINES[i].section && line.opens == LINES[i].opens);
        CHECK(!line.key == !LINES[i].key && (!line.key || !strcmp(line.key, LINES[i].key)));
        CHECK(!strcmp(line.value, LINES[i].value));
    }
    CHECK(!pack_line(&line));
    CHECK(same_word("Format", "format") && !same_word("format2", "format") && !same_word("form", "format"));
}

// A song of size bytes, byte i being i * 31 + i / 251, read as a stream does: in blocks, then back to the loop
static void test_seek(const int block)
{
    enum { SIZE = 150000, STEP = 20192, LOOP = 40448 };
    static unsigned char song[SIZE], got[STEP];
    for (int i = 0; i < SIZE; ++i)
    {
        song[i] = i * 31 + i / 251;
    }
    zip_begin();
    zip_add("x/lap_music_normal.ast", song, SIZE, block);
    zip_end(0);
    ZipStream* const read = zip_stream_new(0x8000);
    unsigned char* const work = operator_new(PACKAGE_DIRECTORY, 0, -32);
    ZipSeek seek = {.started = 0, .window = block ? operator_new(ZIP_KEEP + ZIP_ROOM, 0, 32) : 0};
    ZipFolder folder = {0, -1};
    file_open(&read->file, 0, "");
    const unsigned int directory = zip_directory(&read->file, work, PACKAGE_DIRECTORY);
    CHECK(directory && zip_entry(work, directory, &folder, "lap_music_normal.ast", &seek.entry));
    CHECK(zip_open(read, &seek.entry));
    seek.data = read->at;
    for (int lap = 0; lap < 3; ++lap)
    {
        CHECK(!lap || zip_read_at(read, &seek, 0, 1, LOOP));
        for (unsigned int at = lap ? LOOP : 0; at < SIZE; at += STEP)
        {
            const unsigned int size = SIZE - at < STEP ? SIZE - at : STEP;
            memset(got, 0, sizeof(got));
            CHECK(zip_read_at(read, &seek, got, size, at) && !memcmp(got, song + at, size));
        }
    }
    // The header again, a skip ahead, and nothing past the end
    CHECK(zip_read_at(read, &seek, got, 64, 0) && !memcmp(got, song, 64));
    CHECK(zip_read_at(read, &seek, got, 100, 120000) && !memcmp(got, song + 120000, 100));
    CHECK(zip_read_at(read, &seek, got, 1, SIZE - 1) && got[0] == song[SIZE - 1]);
    CHECK(!zip_read_at(read, &seek, got, 2, SIZE - 1) && !zip_read_at(read, &seek, got, 1, SIZE));
    heap_free(seek.window);
    heap_free(work);
    heap_free(read);
}

// A ZIP file as tests/package_rules.py asks: what the scan makes of it
static void judge(const char* const path)
{
    CustomCourse course;
    FILE* const file = fopen(path, "rb");
    s_zip_size = file ? fread(s_zip, 1, ZIP_MOST, file) : 0;
    if (file)
    {
        fclose(file);
    }
    // A picture: a checksum of it as the cup select and as the stage select get it
    if (strlen(path) > 4 && !strcmp(path + strlen(path) - 4, ".bti"))
    {
        static unsigned char fitted[BTI_HEADER + 256 * 184 / 2];
        static const int SIZES[][2] = {{256, 184}, {192, 136}};
        Picture picture;
        const bool opens = picture_open(s_zip, s_zip_size, &picture);
        printf(opens ? "yes" : "no");
        for (int i = 0; opens && i < 2; ++i)
        {
            unsigned int sum = 0x811C9DC5;
            picture_fit(&picture, fitted, SIZES[i][0], SIZES[i][1]);
            for (int at = 0; at < BTI_HEADER + SIZES[i][0] * SIZES[i][1] / 2; ++at)
            {
                sum = (sum ^ fitted[at]) * 0x01000193;
            }
            printf("|%08x", sum);
        }
        printf("\n");
        return;
    }
    if (package_reads(&course))
    {
        printf("yes|%s|%d|%d\n", course.name, course.slot, course.has_minimap);
    }
    else
    {
        printf("no\n");
    }
}

// A picture of four colored quarters, 16 by 8, halved in width: every quarter has to come out in its corner, and a
// header that says more than the file has is refused
static void test_picture(void)
{
    static const unsigned short QUARTERS[] = {0xF800, 0x07E0, 0x001F, 0xFFFF};
    static const unsigned int COLORS[] = {0xFF0000, 0x00FF00, 0x0000FF, 0xFFFFFF};
    unsigned char file[BTI_HEADER + 16 * 8 * 2] = {BTI_RGB565, 0, 0, 16, 0, 8};
    unsigned char small[BTI_HEADER + 32], again[sizeof(small)];
    Picture picture, packed;
    file[0x1F] = BTI_HEADER;
    for (int tile = 0; tile < 8; ++tile)
    {
        for (int i = 0; i < 16; ++i)
        {
            const unsigned short color = QUARTERS[tile / 4 * 2 + tile % 4 / 2];
            file[BTI_HEADER + (tile * 16 + i) * 2] = color >> 8;
            file[BTI_HEADER + (tile * 16 + i) * 2 + 1] = color;
        }
    }
    CHECK(picture_open(file, sizeof(file), &picture) && !picture_open(file, sizeof(file) - 1, &picture));
    picture_fit(&picture, small, 8, 8);
    CHECK(picture_open(small, sizeof(small), &packed) && packed.format == BTI_CMPR && packed.width == 8);
    for (int i = 0; i < 4; ++i)
    {
        CHECK(picture_pixel(&packed, i % 2 * 7, i / 2 * 7) == COLORS[i]);
        CHECK(picture_pixel(&packed, 3 + i % 2, 3 + i / 2) == COLORS[i]);
    }
    picture_fit(&packed, again, 8, 8);
    CHECK(!memcmp(small, again, sizeof(small)));

    file[0] = BTI_C8;       // a color the palette doesn't have is black, a palette past the file's end is refused
    file[9] = 1;
    file[0x0B] = 2;
    file[0x0F] = BTI_HEADER;
    CHECK(picture_open(file, sizeof(file), &picture) && !picture_pixel(&picture, 0, 0));
    file[0x0E] = 1;
    CHECK(!picture_open(file, sizeof(file), &picture));
    file[0] = 1;
    CHECK(!picture_open(file, sizeof(file), &picture));
    file[0] = BTI_CMPR;
    file[3] = 0;
    CHECK(!picture_open(file, sizeof(file), &picture));
}

int main(const int count, const char* const* const arguments)
{
    for (int i = 1; i < count; ++i)
    {
        judge(arguments[i]);
    }
    if (count > 1)
    {
        return 0;
    }
    test_package();
    test_damage();
    test_texts();
    test_picture();
    test_seek(0);
    test_seek(30000);
    test_seek(65535);
    return test_end();
}
