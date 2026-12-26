// A custom course loaded for a race: its archive, name picture, minimap and songs out of its package, and its preview
// for the select screens. Only from the game's lo task.

// Whether the course being loaded is custom_course: the game loads its slot in a Versus race, a battle, a Grand Prix,
// Time Trials or LAN play, and not in the title's demo
static bool custom_course_loads(void)
{
    const bool mode = gRaceInfo.mode == VERSUS_RACE || gRaceInfo.mode == GRAND_PRIX ||
                      gRaceInfo.mode == TIME_ATTACK || BATTLE_MODE(gRaceInfo.mode);
    return custom_course && mode && !gRaceInfo.demo &&
           ResMgr__msCourseID == COURSE_IDS[custom_chosen()->slot];
}

static void course_package_close(Package* const package)
{
    if (package->read)
    {
        package_close(package);
        JKRHeap__free(package->read, JKRHeap__sSystemHeap);
    }
    if (package->work)
    {
        JKRHeap__free(package->work, JKRHeap__sSystemHeap);
    }
}

// Opens a course's package and checks it has its trackinfo.ini; false with nothing left open
static bool course_package_open(const CustomCourse* const course, Package* const package)
{
    static CustomFolder folder STATE;
    static char name[CUSTOM_NAME] STATE;
    ZipEntry ini;
    package->read = zip_stream_new(ZIP_STREAM_CHUNK);
    package->work = operator_new(PACKAGE_DIRECTORY, JKRHeap__sSystemHeap, -32);
    if (package->read && package->work && folder_file(&folder, course->source, course->index, name) &&
        package_open(package, &folder, name) && package_entry(package, "trackinfo.ini", &ini))
    {
        return 1;
    }
    course_package_close(package);
    return 0;
}

// Unpacks a file of a custom course's package: into to if it has exactly size bytes, or without to into a new block
// on heap if it's no bigger than size. With had, to also takes a smaller file and had gets its size.
static void* custom_file(const CustomCourse* const course, const char* const name, void* to, const unsigned int size,
                      void* const heap, unsigned int* const had)
{
    static Package package STATE;
    ZipEntry entry;
    if (!course_package_open(course, &package))
    {
        return 0;
    }
    bool found = package_entry(&package, name, &entry) &&
                 (to && !had ? entry.size == size : entry.size <= size);
    const bool fresh = found && !to && entry.size <= JKRHeap__getFreeSize(heap);
    to = fresh ? operator_new((entry.size + 31) & ~31, heap, 32) : to;
    found = found && to && zip_unpack(package.read, &entry, to);
    if (fresh && to && !found)
    {
        JKRHeap__free(to, heap);
    }
    if (fresh && found)
    {
        DCStoreRange(to, entry.size);
    }
    if (found && had)
    {
        *had = entry.size;
    }
    course_package_close(&package);
    return found ? to : 0;
}

#define NAME_MOST 0x20000               // a name picture bigger than this isn't one

static int s_preview_course STATE;      // the custom course whose preview custom_preview_task reads
static unsigned char* s_image_to STATE;
static short s_image_width STATE, s_image_height STATE;
static unsigned int s_row_size STATE;   // the bytes custom_previews_task reads

// A package's preview comes in one of a few formats and any size, and picture.c turns it into the game's. It is read
// into the scene's s_picture_work, as the system heap has no room for it after a race with a custom song.
static void custom_preview_task(void* const unused)
{
    (void)unused;
    CustomCourse* const course = &s_custom_courses[s_preview_course];
    unsigned int size = BTI_HEADER + s_image_width * s_image_height / 2;
    Picture picture;
    // A pak has it ready, in one read
    if (course->source && pak_preview(s_paks[course->source - 1], course->index, s_image_to, size) &&
        picture_open(s_image_to, size, &picture) && picture_fits(&picture, s_image_to, s_image_width, s_image_height))
    {
        picture_head(s_image_to, s_image_width, s_image_height);
        course->no_image = 0;
        s_custom_reading = 0;
        return;
    }
    course->no_image = !custom_file(course, "course_images/english/track_image.bti", s_picture_work, PICTURE_MOST, 0,
                                    &size) ||
                       !picture_open(s_picture_work, size, &picture);
    if (!course->no_image)
    {
        picture_fit(&picture, s_image_to, s_image_width, s_image_height);
    }
    s_custom_reading = 0;
}

// Like read_start, but reads a custom course's preview on the lo task, as all package reads are: a CMPR picture of
// width by height with its header
static void custom_preview_start(char* const to, const int course, const int width, const int height)
{
    s_preview_course = course;
    s_image_to = (unsigned char*)to;
    s_image_width = width;
    s_image_height = height;
    // Set first: the task clears it
    s_custom_reading = 1;
    if (!JKRTask__request(System__mspLoTask, custom_preview_task, 0, 0))
    {
        s_custom_reading = 0;
    }
    s_read_to = s_custom_reading ? to : s_read_to;
    s_reading = s_custom_reading ? CUSTOM_READ + course + 1 : s_reading;
}

static void custom_previews_task(void* const unused)
{
    (void)unused;
    const CustomCourse* const first = &s_custom_courses[s_preview_course];
    if (!pak_preview(s_paks[first->source - 1], first->index, s_image_to, s_row_size))
    {
        __builtin_memset(s_image_to, 0, s_row_size);
    }
    s_custom_reading = 0;
}

// The previews of a pak's files in a row in one read, from a custom course's on: slots of PREVIEW_SLOT, the last
// one cut to size bytes
static void custom_previews_start(char* const to, const int first, const int slots, const int size)
{
    s_preview_course = first;
    s_image_to = (unsigned char*)to;
    s_row_size = (slots - 1) * PREVIEW_SLOT + size;
    s_custom_reading = 1;
    if (!JKRTask__request(System__mspLoTask, custom_previews_task, 0, 0))
    {
        s_custom_reading = 0;
    }
    s_read_to = s_custom_reading ? to : s_read_to;
    s_reading = s_custom_reading ? ROW_READ + first + 1 : s_reading;
}

// A slot of that read if it has a course's preview of width by height, ready to show
static char* custom_previews_slot(char* const row, const int slot, const int course, const int width,
                                  const int height)
{
    unsigned char* const at = (unsigned char*)row + slot * PREVIEW_SLOT;
    Picture picture;
    if (!picture_open(at, BTI_HEADER + width * height / 2, &picture) || !picture_fits(&picture, at, width, height))
    {
        return 0;
    }
    picture_head(at, width, height);
    s_custom_courses[course].no_image = 0;
    return (char*)at;
}

#define CUP_ICON_SIZE 4640              // a cup's icon as the game's: 96 by 96 CMPR after its header
#define CUP_ICON_SIDE 96

static const CustomCup* s_icon_cups[PAGE_CUPS] STATE;  // whose icons custom_icons_task reads, null for none
static unsigned char s_icons_whole STATE;  // a bit per place whose icon it read and the game can show

// Reads the icons of a page's cups in one go, each into its place in s_image_to if the game can show it unconverted
static void custom_icons_task(void* const unused)
{
    static CustomFolder folder STATE;
    static CustomFile file STATE;
    static char name[CUSTOM_NAME] STATE;
    (void)unused;
    s_icons_whole = 0;
    for (int place = 0; place < PAGE_CUPS; ++place)
    {
        const CustomCup* const cup = s_icon_cups[place];
        unsigned char* const icon = s_image_to + place * CUP_ICON_SIZE;
        Picture picture;
        if (!cup || !cup->icon || !folder_file(&folder, s_pack_inis[cup->pack].source, cup->icon - 1, name) ||
            !file_open(&file, &folder, name))
        {
            continue;
        }
        const bool read = file_size(&file) == CUP_ICON_SIZE && file_read(&file, 0, icon, CUP_ICON_SIZE);
        file_close(&file);
        if (read && picture_open(icon, CUP_ICON_SIZE, &picture) &&
            picture_fits(&picture, icon, CUP_ICON_SIDE, CUP_ICON_SIDE))
        {
            s_icons_whole |= 1 << place;
        }
    }
    s_custom_reading = 0;
}

// Like custom_preview_start, the icons of a CUSTOM page's cups into to, CUP_ICON_SIZE apart, with whole as
// custom_page_cup has it; false if the read can't start
static bool custom_icons_start(char* const to, const int page, const bool whole)
{
    for (int place = 0; place < PAGE_CUPS; ++place)
    {
        s_icon_cups[place] = custom_page_cup(page, place, whole);
    }
    s_image_to = (unsigned char*)to;
    s_custom_reading = 1;
    if (!JKRTask__request(System__mspLoTask, custom_icons_task, 0, 0))
    {
        s_custom_reading = 0;
    }
    s_read_to = s_custom_reading ? to : s_read_to;
    s_reading = s_custom_reading ? ICONS_READ + 1 : s_reading;
    return s_custom_reading;
}

// Whether at and length fit in a span of size, without overflowing
static bool within(const unsigned int at, const unsigned int length, const unsigned int size)
{
    return at <= size && length <= size - at;
}

// Whether the name at at ends before size; tools pad the table with text, so its last byte needn't be 0
static bool name_ends(const unsigned char* const names, const unsigned int size, const unsigned int at)
{
    for (unsigned int i = at; i < size; ++i)
    {
        if (!names[i])
        {
            return 1;
        }
    }
    return 0;
}

// Checks that every folder, name and file lies inside the archive. JKRMemArchive only checks the header, so a Yaz0
// archive (as in Deluxe's packages) or a damaged one would crash it.
static bool rarc_whole(const unsigned char* const arc, const unsigned int size)
{
    if (size < 0x40 || big_endian(arc, 4) != 0x52415243 || big_endian(arc + 4, 4) > size)     // RARC
    {
        return 0;
    }
    const unsigned int info = big_endian(arc + 8, 4), data_at = big_endian(arc + 12, 4);
    if (!within(info, 0x20, size) || !within(info, data_at, size))
    {
        return 0;
    }
    const unsigned char* const tables = arc + info;
    const unsigned int room = size - info, data = info + data_at;
    const unsigned int folders = big_endian(tables, 4), folders_at = big_endian(tables + 4, 4);
    const unsigned int files = big_endian(tables + 8, 4), files_at = big_endian(tables + 12, 4);
    const unsigned int names_size = big_endian(tables + 16, 4), names_at = big_endian(tables + 20, 4);
    if (!folders || folders > room / 16 || files > room / 20 || !within(folders_at, folders * 16, room) ||
        !within(files_at, files * 20, room) || !names_size || !within(names_at, names_size, room))
    {
        return 0;
    }
    for (unsigned int i = 0; i < folders; ++i)
    {
        const unsigned char* const folder = tables + folders_at + i * 16;
        if (!name_ends(tables + names_at, names_size, big_endian(folder + 4, 4)) ||
            !within(big_endian(folder + 12, 4), big_endian(folder + 10, 2), files))
        {
            return 0;
        }
    }
    for (unsigned int i = 0; i < files; ++i)
    {
        const unsigned char* const file = tables + files_at + i * 20;
        const unsigned int name = big_endian(file + 4, 4) & 0xFFFFFF, at = big_endian(file + 8, 4);
        // Folder entries hold the folder index instead, or all ones for the root's ..
        const bool folder = file[4] & 0x02;
        if (!name_ends(tables + names_at, names_size, name) || (folder ? at >= folders && at != ~0u
                                          : !within(at, big_endian(file + 12, 4), size - data)))
        {
            return 0;
        }
    }
    return 1;
}

// The archive of custom_course mounted from memory, track_mp.arc for split screen (path <Crs>L.arc) if the package
// has it. Null when the package can't be read any more, doesn't fit or is damaged.
static void* custom_mount(const char* const path, void* const heap, const int direction)
{
    const CustomCourse* const course = custom_chosen();
    const int length = __builtin_strlen(path);
    const bool split = length > 5 && path[length - 5] == 'L';
    static Package package STATE, other STATE;
    ZipEntry track;
    if (!course_package_open(course, &package))
    {
        return 0;
    }
    // Checks it's the archive the scan saw, as a pak's scan file could be wrong. An unpacked package's key needs the
    // archive's start.
    const bool has_track = package_entry(&package, "track.arc", &track);
    const unsigned int got = has_track && track.folder ? zip_peek(package.read, &track, package.work, PACKAGE_SNIFF)
                                                       : 0;
    const bool same = has_track && package_key(&track, package.work, got) == course->crc && track.size == course->size;
    const bool found = same && ((split && package_entry(&package, "track_mp.arc", &track)) ||
                                package_entry(&package, "track.arc", &track));
    const unsigned int room = found ? (track.size + 31) & ~31 : 0;
    unsigned char* const to = found && room <= JKRHeap__getFreeSize(heap) ? operator_new(room, heap, 32) : 0;
    const bool whole = to && zip_unpack(package.read, &track, to) && rarc_whole(to, track.size);
    if (whole)
    {
        DCStoreRange(to, room);
    }
    void* const archive = whole ? JKRArchive__mountMemory(to, heap, direction) : 0;
    if (!archive)
    {
        if (to)
        {
            JKRHeap__free(to, heap);
        }
        course_package_close(&package);
        return 0;
    }
    // Only a race course has its own streams
    if (course->slot < RACE_COURSES)
    {
        // Another package's songs when the pack's ini says so (music), so courses can share songs
        const CustomCourse* from = course;
        for (int i = 0; course->songs_path && i < custom_count; ++i)
        {
            if (s_custom_courses[i].source == course->source && s_custom_courses[i].path_hash == course->songs_path)
            {
                from = &s_custom_courses[i];
            }
        }
        if (from == course)
        {
            songs_ready(course->music, &package);
        }
        else if (course_package_open(from, &other))
        {
            songs_ready(course->music, &other);
            course_package_close(&other);
        }
    }
    course_package_close(&package);
    // Sets the bol's music byte, if the bol lies inside the archive
    char bol[CUSTOM_TEXT];
    snprintf_(bol, sizeof(bol), "%s_course.bol", ResMgr__getCrsArcName(COURSE_IDS[course->files_slot]));
    unsigned char* const data = JKRFileLoader__getGlbResource(bol, archive);
    if (data >= to && data + BOL_MUSIC < to + track.size)
    {
        data[BOL_MUSIC] = COURSE_IDS[course->music];
    }
    return archive;
}

// A custom course's files keep the names its archive has, whichever course it plays as
CALL_HOOK(0x801CF4A0, ResMgr__getCrsArcName, course_files_name)  // in ResMgr::getPtr(CourseDataId)
const char* course_files_name(const int course)
{
    const bool custom = custom_course_loads();
    return ResMgr__getCrsArcName(custom ? COURSE_IDS[custom_chosen()->files_slot] : course);
}

// The minimap of the course the race loads: a custom course's own, else the game's, which a custom course in the
// same slot may have changed
static void custom_minimap(void)
{
    const CustomCourse* const course = custom_course_loads() ? custom_chosen() : 0;
    const bool own = course && course->has_minimap;
    for (int slot = 0; slot < SLOTS; ++slot)
    {
        if (COURSE_IDS[slot] != ResMgr__msCourseID)
        {
            continue;
        }
        for (int i = 0; i < 4; ++i)
        {
            MINIMAP_CORNERS[slot][i] = own ? course->minimap[i] : MINIMAPS[slot][i];
        }
        const int orientation = own ? course->orientation : ORIENTATIONS[slot];
        write_code(MINIMAP_ORIENTATIONS[slot], (*MINIMAP_ORIENTATIONS[slot] & ~0xFFFF) | orientation);
    }
}

// The race intro's name picture of a custom course from its package, none without one. This is the course's first
// load, so the minimap is set here as well.
CALL_HOOK(0x801CE91C, JKRDvdToMainRam, course_name_ex)  // in ResMgr::loadCourseTask
void* course_name_ex(const char* const path, void* const to, const int expand, const unsigned int size,
                     void* const heap, const int direction, const unsigned int offset, int* const compression,
                     unsigned int* const got)
{
    songs_end();
    custom_minimap();
    if (custom_course_loads())
    {
        return custom_file(custom_chosen(), NAME_PICTURE, 0, NAME_MOST, heap, 0);
    }
    return JKRDvdToMainRam(path, to, expand, size, heap, direction, offset, compression, got);
}

#ifdef GECKOKIT_DEBUG
static float s_course_load STATE;       // seconds the last course mount took, over the race intro (race.c)
#endif

// ResMgr::loadCourseTask's mount of the course archive: a custom course's comes out of its package. One whose package
// fails leaves the race to the course it replaces.
CALL_HOOK(0x801CEA08, JKRArchive__mount, course_mount_ex)
void* course_mount_ex(const char* const path, const int mode, void* const heap, const int direction)
{
#ifdef GECKOKIT_DEBUG
    const unsigned long long start = OSGetTime();
#endif
    void* archive = custom_course_loads() ? custom_mount(path, heap, direction) : 0;
    if (!archive)
    {
        if (custom_course_loads())
        {
            custom_course = 0;
            custom_minimap();
        }
        archive = JKRArchive__mount(path, mode, heap, direction);
    }
#ifdef GECKOKIT_DEBUG
    s_course_load = (float)(unsigned int)(OSGetTime() - start) / OS_TICKS;
#endif
    return archive;
}
