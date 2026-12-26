// The custom courses in cups and on pages for the CUSTOM pages of the cup and stage select, from the packs' inis and
// the courses' folders (docs/custom-courses.md)

// A cup of race courses for the cup select, or a page of up to six stages for the stage select. A pack's ini lists its
// own (pack_read). The courses no ini has fill the rest: a ZIP's folders are its page and its cup, or a stage's page.
typedef struct
{
    char page[CUP_TEXT];                // the name of the cup's page, empty for a numbered CUSTOM page
    char name[CUP_TEXT];                // the cup's name, empty to keep the game's, and empty on a stage page
    unsigned char courses[STAGES];
    unsigned char count;
    unsigned char pack;                 // a page holds one pack: an ini, or a source's courses that no ini has
    bool stages;
    unsigned short icon;                // its icon's file in its pack's source plus 1, 0 for the game's
} CustomCup;

static CustomCup* s_custom_cups STATE;
static int s_custom_cup_count STATE;
static int s_custom_cup_room STATE;

// Folders by name, then courses in no folder
static bool folder_before(const char* const a, const char* const b)
{
    return !a[0] != !b[0] ? a[0] != 0 : name_before(a, b);
}

// The race courses or the stages into to in source order: each pak's in the pak's order, then the card folder's from
// *card on, which the caller sorts by name
static int courses_in_order(unsigned char* const to, const bool stages, int* const card)
{
    int count = 0;
    for (int source = 1; source <= s_pak_count; ++source)
    {
        for (unsigned int index = 0; index < s_paks[source - 1]->count; ++index)
        {
            for (int i = 0; i < custom_count; ++i)
            {
                const CustomCourse* const course = &s_custom_courses[i];
                if (course->source == source && course->index == index && (course->slot >= RACE_COURSES) == stages)
                {
                    to[count++] = i;
                }
            }
        }
    }
    *card = count;
    for (int i = 0; i < custom_count; ++i)
    {
        if (!s_custom_courses[i].source && (s_custom_courses[i].slot >= RACE_COURSES) == stages)
        {
            to[count++] = i;
        }
    }
    return count;
}

// A course into the pack's last cup of that page and name, or stage page of that name, or a new one when that is full;
// false without room for another
static bool cup_take(const char* const page, const char* const name, const int pack, const bool stages,
                     const int course)
{
    CustomCup* cup = 0;
    for (int i = s_custom_cup_count - 1; i >= 0 && !cup; --i)
    {
        CustomCup* const last = &s_custom_cups[i];
        if (last->pack == pack && last->stages == stages && same_text(last->page, page) && same_text(last->name, name))
        {
            cup = last;
        }
    }
    if ((!cup || cup->count == (stages ? STAGES : CUP_COURSES)) && s_custom_cup_count < s_custom_cup_room)
    {
        // A further cup of the same name gets the same icon
        const int icon = cup ? cup->icon : 0;
        cup = &s_custom_cups[s_custom_cup_count++];
        __builtin_memset(cup, 0, sizeof(*cup));
        snprintf_(cup->page, sizeof(cup->page), "%s", page);
        snprintf_(cup->name, sizeof(cup->name), "%s", name);
        cup->pack = pack;
        cup->stages = stages;
        cup->icon = icon;
    }
    const bool room = cup && cup->count < (stages ? STAGES : CUP_COURSES);
    if (room)
    {
        cup->courses[cup->count++] = course;
    }
    return room;
}

// The icon of a pack's cups of that page and name that have none yet
static void cups_icon(const char* const page, const char* const name, const int pack, const int icon)
{
    for (int i = 0; icon && i < s_custom_cup_count; ++i)
    {
        CustomCup* const cup = &s_custom_cups[i];
        if (cup->pack == pack && !cup->stages && !cup->icon && same_text(cup->page, page) && same_text(cup->name, name))
        {
            cup->icon = icon;
        }
    }
}

static CustomFolder s_pack_files STATE;

// A pack's ini into text, and the folder it is in, with its slash, into folder; false if it can't be read
static bool pack_text(const PackIni* const ini, char* const text, char folder[CUSTOM_NAME])
{
    static CustomFile file STATE;
    if (!folder_file(&s_pack_files, ini->source, ini->index, folder) || !file_open(&file, &s_pack_files, folder))
    {
        return 0;
    }
    const unsigned int size = file_size(&file);
    const bool read = size < PACK_INI_MOST && file_read(&file, 0, text, size);
    file_close(&file);
    text[read ? size : 0] = 0;
    folder[file_part(folder) - folder] = 0;
    return read;
}

// The file of its source a pack's ini names, whatever its case: its index plus 1, or 0
static int pack_file(const PackIni* const ini, const char* const folder, const char* const name)
{
    static char found[CUSTOM_NAME] STATE;
    const unsigned int path = path_key(folder, name);
    bool more = folder_open(&s_pack_files, ini->source);
    for (int index = 0; more && (more = folder_next(&s_pack_files, found)); ++index)
    {
        if (path_key("", found) == path)
        {
            return index + 1;
        }
    }
    return 0;
}

// The course a pack's ini names, or -1. With shared also one that an earlier source had already, which a cup can
// have but a [course] can't change.
static int pack_course(const PackIni* const ini, const char* const folder, const char* const name,
                       const bool shared)
{
    const unsigned int path = path_key(folder, name);
    for (int i = 0; i < custom_count; ++i)
    {
        if (s_custom_courses[i].source == ini->source && s_custom_courses[i].path_hash == path)
        {
            return i;
        }
    }
    return shared ? custom_double(ini->source, path) : -1;
}

// What a [course] says to show of one
static void pack_course_line(CustomCourse* const course, const PackLine* const line, const char* const folder)
{
    if (same_word(line->key, "music"))
    {
        course->songs_path = path_key(folder, line->value);
    }
    else if (same_word(line->key, "name"))
    {
        label_text(line->value, CUSTOM_TEXT, course->name, sizeof(course->name));
        const int console = name_console(course->name);
        course->console = console != FAN_CONSOLE ? console : course->console;
    }
    else if (same_word(line->key, "author"))
    {
        label_text(line->value, CUSTOM_TEXT, course->author, sizeof(course->author));
    }
    else if (same_word(line->key, "console"))
    {
        for (int console = 0; console <= FAN_CONSOLE; ++console)
        {
            course->console = same_word(line->value, CONSOLE_PILLS[console]) ? console : course->console;
        }
    }
    for (int i = 0; i < COUNT(RACE_LENGTHS); ++i)
    {
        course->length = same_word(line->key, "length") && same_word(line->value, RACE_LENGTHS[i])
                             ? i + 1
                             : course->length;
        course->difficulty = same_word(line->key, "difficulty") && same_word(line->value, DIFFICULTIES[i])
                                 ? i + 1
                                 : course->difficulty;
    }
}

// A pack's version as its ini has it: up to four digits and dots
static bool pack_version_good(const char* const text)
{
    int size = 0;
    for (; text[size]; ++size)
    {
        if (size >= PACK_VERSION - 1 || ((text[size] < '0' || text[size] > '9') && text[size] != '.'))
        {
            return 0;
        }
    }
    return size > 0;
}

// Reads s_pack_inis[pack]. With details it applies the [course] sections, before the courses are sorted by name;
// without, it makes the cups and stage pages, after.
static void pack_read(const int pack, char* const text, const bool details)
{
    static char folder[CUSTOM_NAME] STATE;
    const PackIni* const ini = &s_pack_inis[pack];
    PackLine line = {.at = text};
    char page[CUP_TEXT] = "", cup[CUP_TEXT] = "";    // the pack's name is its pages'
    int course = -1, icon = 0;          // the [cup]'s icon file plus 1
    bool tabbed = 1;
    if (!pack_text(ini, text, folder))
    {
        return;
    }
    while (pack_line(&line))
    {
        if (line.opens)
        {
            label_text(line.value, CUP_TEXT, cup, CUP_TEXT);
            course = line.section == PACK_COURSE ? pack_course(ini, folder, line.value, 0) : -1;
            icon = 0;
        }
        else if (line.section == PACK_PACK && line.key && same_word(line.key, "format") &&
                 !same_word(line.value, "1"))
        {
            return;     // a newer format
        }
        else if (line.section == PACK_PACK && line.key && same_word(line.key, "name"))
        {
            label_text(line.value, CUP_TEXT, page, CUP_TEXT);
        }
        else if (line.section == PACK_PACK && line.key && same_word(line.key, "custom"))
        {
            tabbed = !same_word(line.value, "no");
        }
        else if (line.section == PACK_PACK && line.key && same_word(line.key, "version") &&
                 pack_version_good(line.value))
        {
            snprintf_(s_pack_inis[pack].version, PACK_VERSION, "%s", line.value);
        }
        else if (line.section == PACK_COURSE && details && line.key && course >= 0)
        {
            pack_course_line(&s_custom_courses[course], &line, folder);
        }
        else if (line.section == PACK_CUP && !details && line.key && same_word(line.key, "icon") && !icon)
        {
            icon = pack_file(ini, folder, line.value);
            cups_icon(page, cup, pack, icon);
        }
        else if ((line.section == PACK_CUP || line.section == PACK_BATTLE) && !details && !line.key)
        {
            const int listed = pack_course(ini, folder, line.value, 1);
            const bool stages = line.section == PACK_BATTLE;
            if (listed >= 0 && (s_custom_courses[listed].slot >= RACE_COURSES) == stages &&
                cup_take(page, stages ? "" : cup, pack, stages, listed))
            {
                // In the tab unless every pack that lists it says custom = no
                s_custom_courses[listed].in_custom_tab = tabbed || (s_custom_courses[listed].in_pack &&
                                                                    s_custom_courses[listed].in_custom_tab);
                s_custom_courses[listed].in_pack = 1;
                cups_icon(page, cup, pack, icon);
            }
        }
    }
}

// Every pack's ini, a source's by name
static void packs_read(const bool details)
{
    char* const text = s_pack_ini_count ? operator_new(PACK_INI_MOST, JKRHeap__sSystemHeap, 32) : 0;
    for (int i = 1; text && details && i < s_pack_ini_count; ++i)
    {
        for (int j = i; j > 0 && s_pack_inis[j].source == s_pack_inis[j - 1].source &&
                        name_before(s_pack_inis[j].name, s_pack_inis[j - 1].name); --j)
        {
            const PackIni swap = s_pack_inis[j];
            s_pack_inis[j] = s_pack_inis[j - 1];
            s_pack_inis[j - 1] = swap;
        }
    }
    for (int pack = 0; text && pack < s_pack_ini_count; ++pack)
    {
        pack_read(pack, text, details);
    }
    if (text)
    {
        JKRHeap__free(text, JKRHeap__sSystemHeap);
    }
}

// The packs' cups and stage pages, then those of the courses no ini has: by name, a folder's together. More than
// four courses of one cup make more cups of its name, and more than six stages more pages.
static void custom_cups_fill(void)
{
    unsigned char* const order = custom_count ? operator_new(custom_count, JKRHeap__sSystemHeap, 4) : 0;
    // Room for a cup per course and per double, which cup_take keeps to
    const int room = custom_count + s_custom_double_count;
    s_custom_cups = order ? operator_new(room * sizeof(CustomCup), JKRHeap__sSystemHeap, 4) : 0;
    s_custom_cup_room = s_custom_cups ? room : 0;
    packs_read(0);
    for (int stages = 0; s_custom_cups && stages < 2; ++stages)
    {
        int card = 0;
        const int count = courses_in_order(order, stages, &card);
        // The card's folders by name, then what is in none
        for (int i = card + 1; i < count; ++i)
        {
            for (int j = i; j > card; --j)
            {
                if (!folder_before(s_custom_courses[order[j]].cup, s_custom_courses[order[j - 1]].cup))
                {
                    break;
                }
                const unsigned char swap = order[j];
                order[j] = order[j - 1];
                order[j - 1] = swap;
            }
        }
        for (int i = 0; i < count; ++i)
        {
            const CustomCourse* const course = &s_custom_courses[order[i]];
            if (!course->in_pack)
            {
                // A stage's folder is its page
                cup_take(stages ? course->cup : course->page, stages ? "" : course->cup,
                         s_pack_ini_count + course->source, stages, order[i]);
            }
        }
    }
    if (order)
    {
        JKRHeap__free(order, JKRHeap__sSystemHeap);
    }
}

// The cup in a place of a CUSTOM page, which has up to four cups of one pack and page name, or null. With whole only
// the cups with all four courses count, which a Grand Prix needs.
static const CustomCup* custom_page_cup(const int page, const int place, const bool whole)
{
    const CustomCup* first = 0;
    int at = -1, filled = 0;
    for (int i = 0; i < s_custom_cup_count && at <= page; ++i)
    {
        const CustomCup* const cup = &s_custom_cups[i];
        if (cup->stages || (whole && cup->count < CUP_COURSES))
        {
            continue;
        }
        if (!first || filled == PAGE_CUPS || cup->pack != first->pack || !same_text(cup->page, first->page))
        {
            ++at;
            filled = 0;
            first = cup;
        }
        if (at == page && filled == place)
        {
            return cup;
        }
        ++filled;
    }
    return 0;
}

// The first cup that has a race course, with its CUSTOM page and its place there, or null; whole as custom_page_cup
// has it
static const CustomCup* custom_course_cup(const int course, const bool whole, int* const page, int* const place)
{
    for (*page = 0; custom_page_cup(*page, 0, whole); ++*page)
    {
        const CustomCup* cup;
        for (*place = 0; *place < PAGE_CUPS && (cup = custom_page_cup(*page, *place, whole)); ++*place)
        {
            for (int i = 0; i < cup->count; ++i)
            {
                if (cup->courses[i] == course)
                {
                    return cup;
                }
            }
        }
    }
    return 0;
}

// A hash of what is on the CUSTOM pages: LAN consoles with the same code load the same course from the same place
static unsigned int custom_pages_code(void)
{
    unsigned int code = 0x811C9DC5;
    for (int i = 0; i < s_custom_cup_count; ++i)
    {
        const CustomCup* const cup = &s_custom_cups[i];
        code = (code ^ (cup->pack << 16 | cup->stages << 8 | cup->count)) * 0x01000193;
        for (int letter = 0; cup->page[letter]; ++letter)
        {
            code = (code ^ cup->page[letter]) * 0x01000193;
        }
        for (int place = 0; place < cup->count; ++place)
        {
            const CustomCourse* const course = &s_custom_courses[cup->courses[place]];
            code = (code ^ course->crc) * 0x01000193;
            code = (code ^ course->size) * 0x01000193;
            code = (code ^ course->slot) * 0x01000193;
        }
    }
    return code >> 8;
}

static int custom_pages(const bool whole)
{
    int pages = 0;
    while (custom_page_cup(pages, 0, whole))
    {
        ++pages;
    }
    return pages;
}

// A CUSTOM stage page, or null
static const CustomCup* stage_page_at(int page)
{
    for (int i = 0; i < s_custom_cup_count; ++i)
    {
        if (s_custom_cups[i].stages && !page--)
        {
            return &s_custom_cups[i];
        }
    }
    return 0;
}

// The stage in a place of a CUSTOM stage page, or -1
static int custom_page_stage(const int page, const int place)
{
    const CustomCup* const stages = stage_page_at(page);
    return stages && place < stages->count ? stages->courses[place] : -1;
}

// A CUSTOM page's name, a cup page's with whole as custom_page_cup has it: its pack's or folder's, with a number when
// more pages have it, or CUSTOM and its number among the pages without one
static const char* custom_page_name(const int page, const bool stages, const bool whole, char numbered[PAGE_NAME])
{
    const CustomCup* cup = 0;
    int number = 0, unnamed = 0;
    bool more = 0;
    for (int at = 0; at <= page + 1; ++at)
    {
        const CustomCup* const other = stages ? stage_page_at(at) : custom_page_cup(at, 0, whole);
        const bool same = cup && other && other->pack == cup->pack && same_text(other->page, cup->page);
        more = at <= page ? same : more || same;
        if (at <= page)
        {
            number = same ? number + 1 : 1;
            unnamed += other && !other->page[0];
            cup = other;
        }
    }
    if (!cup)
    {
        return "";
    }
    if (!cup->page[0])
    {
        snprintf_(numbered, PAGE_NAME, "CUSTOM %d", unnamed);
    }
    else if (more)
    {
        snprintf_(numbered, PAGE_NAME, "%s %d", cup->page, number);
    }
    return cup->page[0] && !more ? cup->page : numbered;
}
