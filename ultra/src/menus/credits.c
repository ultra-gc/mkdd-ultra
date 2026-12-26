// The credits (Y in the Ultra menu), which scroll to the game's ending music, and the courses screen (X)

#define CREDITS_TOP 62
#define CREDITS_BOTTOM 396
#define CREDITS_FADE 24
#define CREDITS_WAIT 300    // frames before they roll on their own
#define CREDITS_SLOW 3      // frames per pixel, or CREDITS_FAST pixels a frame by hand
#define CREDITS_FAST 4
#define CREDITS_COLUMN 120  // two names side by side, from the middle
#define CREDITS_MUSIC 0x02000028  // JA_STRM_ENDING, doesn't loop
#define MUSIC_FADE 30
#define CREDITS_SCREEN 1   // in front of the Ultra menu
#define COURSES_SCREEN 2

// Kinds of credit lines, with the height of each
#define CREDIT_TITLE 0
#define CREDIT_HEAD 1
#define CREDIT_NAME 2
#define CREDIT_ROLE 3       // what was made, with who made it under it
#define CREDIT_GAP 4
#define CREDIT_AUTHOR 5     // flashing like a kart with a star
static const char CREDIT_HEIGHTS[] = {30, 22, 19, 36, 20, 30};
#define AUTHOR_SIZE 20
#define AUTHOR_STAR 18

// Colors of a kart with a star, a step every 8 frames, and the wave of the letters, a step every 4
static const unsigned int STAR_COLORS[] = {0xFF5050FF, 0xFFA030FF, 0xFFE040FF, 0x60E060FF, 0x50D0FFFF, 0x6080FFFF,
                                           0xC070FFFF, 0xFF70C0FF};
static const signed char WAVE[] = {0, 1, 2, 3, 3, 3, 2, 1, 0, -1, -2, -3, -3, -3, -2, -1};

typedef struct
{
    char kind;
    const char* text;
    const char* more;     // a second name beside the first, or who made what the text says
} Credit;

// Keep in step with CREDITS.md
static const Credit CREDITS[] = {
    {CREDIT_TITLE, "Ultra", 0},
    {CREDIT_AUTHOR, "by", "AsmGecko"},
    {CREDIT_GAP, 0, 0},
    {CREDIT_HEAD, "Thanks to", 0},
    {CREDIT_NAME, "Double Dash Deluxe", 0},
    {CREDIT_NAME, "That1loser4 for MKDD Plus", 0},
    {CREDIT_NAME, "cristian64 for MKDD Extender", 0},
    {CREDIT_NAME, "AdolescentSeagull for LAN course select", 0},
    {CREDIT_NAME, "RenolY2 for gc-c-kit", 0},
    {CREDIT_NAME, "XAYRGA for jatast", 0},
    {CREDIT_NAME, "the doldecomp team", 0},
    {CREDIT_NAME, "the Mario Kart 64 decompilation", 0},
    {CREDIT_NAME, "the Mario Kart Wii decompilation", 0},
    {CREDIT_NAME, "Kinoko by vabold", 0},
    {CREDIT_GAP, 0, 0},
    {CREDIT_HEAD, "Skins", 0},
    {CREDIT_NAME, "Crow8028", "tarsa129"},
    {CREDIT_NAME, "ThijsFire", "M64"},
    {CREDIT_NAME, "LuvrosIV", "Insidious NX"},
    {CREDIT_NAME, "NGT", "EZKSupernova"},
    {CREDIT_NAME, "Some-Crappy-Edits", "Whipinsnapper"},
    {CREDIT_NAME, "New Super Bowser World DX", 0},
    {CREDIT_NAME, "Rain Weatherly", 0},
    {CREDIT_NAME, "Annn Dhalia Snfl", "ordartz"},
    {CREDIT_NAME, "RenolY2", "travixman"},
    {CREDIT_GAP, 0, 0},
    {CREDIT_HEAD, "Codes", 0},
    {CREDIT_ROLE, "Widescreen", "Ralf and Kester"},
    {CREDIT_ROLE, "CPU level", "Ralf"},
    {CREDIT_ROLE, "Grand Prix for 3 and 4 + results animation", "AdolescentSeagull"},
    {CREDIT_ROLE, "Everything unlocked", "cristian64"},
    {CREDIT_ROLE, "200cc", "Robichu"},
    {CREDIT_ROLE, "LAN play", "cristian64 + stebler + AdolescentSeagull"},
    {CREDIT_ROLE, "P1 to P8 in LAN", "Pickpickles"},
    {CREDIT_GAP, 0, 0},
    {CREDIT_GAP, 0, 0},
    {CREDIT_NAME, "Thank you for playing!", 0},
};

static int credits_height(const Credit* const lines, const int count)
{
    int height = 0;
    for (int i = 0; i < count; ++i)
    {
        height += CREDIT_HEIGHTS[(int)lines[i].kind];
    }
    return height;
}

static int s_rolled STATE;      // CREDITS_SLOW per pixel
static int s_waiting STATE;     // frames until they roll on again on their own
static bool s_by_hand STATE;    // scrolled by hand, so they no longer roll on their own

static void start_credits(const bool by_hand)
{
    s_rolled = 0;
    s_waiting = CREDITS_WAIT;
    s_by_hand = by_hand;
}

static void roll_credits(const unsigned short held, const Credit* const lines, const int count)
{
    const int end = CREDITS_SLOW * (credits_height(lines, count) + 2 * CREDITS_FADE - (CREDITS_BOTTOM - CREDITS_TOP));
    const int fast = CREDITS_FAST * CREDITS_SLOW;

    if (held & (PAD_UP | PAD_DOWN))
    {
        s_rolled += held & PAD_DOWN ? fast : -fast;
        s_waiting = CREDITS_WAIT;
    }
    else if (s_waiting > 0)
    {
        s_waiting -= !s_by_hand;
    }
    else
    {
        ++s_rolled;
    }
    if (s_rolled > end)
    {
        s_rolled = end;
    }
    if (s_rolled < 0)
    {
        s_rolled = 0;
    }
}

// Restarts the ending music when it ends and keeps the screen's own sequence paused meanwhile
static void credits_music(const bool on)
{
    static bool playing STATE;
    JAISound* const sequence = sJAudio.sequence;

    if (on != playing)
    {
        if (sequence)
        {
            pause_music(sequence, on);
        }
        if (!on)
        {
            GameAudio_Main_stopStreamBgm(&sJAudio, MUSIC_FADE);
        }
        playing = on;
    }
    if (on && !sJAudio.stream)
    {
        GameAudio_Main_startStreamBgm(&sJAudio, CREDITS_MUSIC);
    }
}

static void draw_author(const Credit* const credit, const int y, const unsigned int alpha)
{
    static unsigned int frames STATE;
    const int by = line_width(credit->text, 13) + 6;
    const int name = line_width(credit->more, AUTHOR_SIZE);
    int x = (SCREEN_WIDTH - by - name) / 2;

    ++frames;
    for (int side = 0; side < 2; ++side)
    {
        const int star = side ? x + by + name + 10 : x - AUTHOR_STAR - 10;
        draw_colored_icon("item_star.bti", star, y + 1 + WAVE[(frames / 4 + 8 * side) % COUNT(WAVE)], AUTHOR_STAR,
                          faded(WHITE, alpha));
    }
    draw_line(x, y + AUTHOR_SIZE - 13, 13, credit->text, faded(WHITE, alpha), faded(PALE, alpha));
    x += by;
    for (int i = 0; credit->more[i]; ++i)
    {
        const unsigned int color = STAR_COLORS[(frames / 8 + i) % COUNT(STAR_COLORS)];
        x = draw_text(x, y + WAVE[(frames / 4 + 2 * i) % COUNT(WAVE)], AUTHOR_SIZE, &credit->more[i], 1,
                      faded(WHITE, alpha), faded(color, alpha));
    }
}

static void draw_credit(const Credit* const credit, const int y, const unsigned int alpha)
{
    const int middle = SCREEN_WIDTH / 2;

    if (credit->kind == CREDIT_AUTHOR)
    {
        draw_author(credit, y, alpha);
    }
    else if (credit->kind == CREDIT_TITLE || credit->kind == CREDIT_HEAD)
    {
        draw_middle(middle, y, credit->kind == CREDIT_TITLE ? 22 : 14, credit->text, faded(LIGHT_GOLD, alpha),
                    faded(DARK_GOLD, alpha));
    }
    else if (credit->kind == CREDIT_ROLE)
    {
        draw_middle(middle, y, 11, credit->text, faded(CYAN, alpha), faded(DARK_CYAN, alpha));
        draw_middle(middle, y + 14, 13, credit->more, faded(WHITE, alpha), faded(PALE, alpha));
    }
    else if (credit->kind == CREDIT_NAME)
    {
        const int x = credit->more ? middle - CREDITS_COLUMN : middle;
        draw_middle(x, y, 13, credit->text, faded(WHITE, alpha), faded(PALE, alpha));
        if (credit->more)
        {
            draw_middle(middle + CREDITS_COLUMN, y, 13, credit->more, faded(WHITE, alpha), faded(PALE, alpha));
        }
    }
}

static void draw_credits(const Credit* const lines, const int count)
{
    int y = CREDITS_TOP + CREDITS_FADE - s_rolled / CREDITS_SLOW;

    for (int i = 0; i < count; ++i)
    {
        const int height = CREDIT_HEIGHTS[(int)lines[i].kind];
        const int above = y - CREDITS_TOP, below = CREDITS_BOTTOM - y - height;
        const int room = above < below ? above : below;
        if (room > 0)
        {
            draw_credit(&lines[i], y, room < CREDITS_FADE ? 255 * room / CREDITS_FADE : 255);
        }
        y += height;
    }
}

// The courses screen: each source's packs with their course counts (from the cups they fill), the skipped ZIPs and
// some scan stats
#define COURSE_LINES 44
#define COURSE_COUNT 16

static Credit s_course_lines[COURSE_LINES] STATE;
static char s_course_counts[COURSE_LINES][COURSE_COUNT] STATE;
static int s_course_line_count STATE;
static bool s_course_lines_done STATE;  // built after the scan

// A line with text and more next to it; more is copied into the line's own buffer
static void course_fact(const int kind, const char* const text, const char* const more)
{
    if (s_course_line_count < COURSE_LINES)
    {
        char* const room = s_course_counts[s_course_line_count];
        snprintf_(room, COURSE_COUNT, "%s", more ? more : "");
        s_course_lines[s_course_line_count++] = (Credit){kind, text, more ? room : 0};
    }
}

static void course_line(const int kind, const char* const text, const int courses)
{
    char count[COURSE_COUNT];
    snprintf_(count, sizeof(count), courses == 1 ? "1 course" : "%d courses", courses);
    course_fact(kind, text, courses > 0 ? count : 0);
}

// Skipped ZIPs and why, then the ZIP count, scan time, card speed and pages code
static void scan_lines(void)
{
    static const char* const WHY[] = {"", "Not a course", "Too big", "Code patches", "Unknown course"};
    static char more[COURSE_COUNT] STATE;
    char fact[COURSE_COUNT];
    if (s_custom_skip_count)
    {
        course_fact(CREDIT_GAP, 0, 0);
        course_fact(CREDIT_HEAD, "SKIPPED", 0);
        for (int i = 0; i < s_custom_skip_count && i < CUSTOM_SKIPS; ++i)
        {
            course_fact(CREDIT_NAME, s_custom_skips[i].name, WHY[(int)s_custom_skips[i].why]);
        }
        if (s_custom_skip_count > CUSTOM_SKIPS)
        {
            snprintf_(more, sizeof(more), "and %d more", s_custom_skip_count - CUSTOM_SKIPS);
            course_fact(CREDIT_NAME, more, 0);
        }
    }
    course_fact(CREDIT_GAP, 0, 0);
    course_fact(CREDIT_HEAD, "INFO", 0);
    snprintf_(fact, sizeof(fact), "%d", s_custom_packages);
    course_fact(CREDIT_NAME, "ZIPs", fact);
    snprintf_(fact, sizeof(fact), "%d.%d s", s_custom_scan_ms / 1000, s_custom_scan_ms / 100 % 10);
    course_fact(CREDIT_NAME, "Read in", fact);
    if (s_disk.port && s_disk_mounted)
    {
        snprintf_(fact, sizeof(fact), "%d MHz", 1 << sd_card(s_disk.port)->speed);
        course_fact(CREDIT_NAME, "Card speed", fact);
    }
    snprintf_(fact, sizeof(fact), "%06X", custom_pages_code());
    course_fact(CREDIT_NAME, "Packs code", fact);
}

// Number of courses in a pack's cups and stage pages, and the name of its first page
static int pack_courses(const int pack, const char** const name)
{
    int count = 0;
    for (int i = 0; i < s_custom_cup_count; ++i)
    {
        if (s_custom_cups[i].pack == pack)
        {
            *name = count ? *name : s_custom_cups[i].page;
            count += s_custom_cups[i].count;
        }
    }
    return count;
}

// A source's packs, then its courses not listed in any ini
static void source_lines(const int source)
{
    const char* name = 0;
    for (int i = 0; i < s_pack_ini_count; ++i)
    {
        const int count = s_pack_inis[i].source == source ? pack_courses(i, &name) : 0;
        if (count)
        {
            // course_fact keeps the text, not a copy
            static char named[PACK_INIS][CUP_TEXT + PACK_VERSION + 2] STATE;
            const char* const version = s_pack_inis[i].version;
            snprintf_(named[i], sizeof(named[i]), "%s v%s", name[0] ? name : s_pack_inis[i].name,
                      version[0] ? version : PACK_VERSION_NONE);
            course_line(CREDIT_NAME, named[i], count);
        }
    }
    const int rest = pack_courses(s_pack_ini_count + source, &name);
    if (rest)
    {
        const Pak* const pak = source ? s_paks[source - 1] : 0;
        course_line(CREDIT_NAME, !pak ? "Loose ZIPs" : pak->card ? pak->name : "Courses", rest);
    }
}

static void make_course_lines(void)
{
    const int disc = s_pak_count && !s_paks[0]->card;
    s_course_line_count = 0;
    s_course_lines_done = s_custom_ready;
    if (!s_custom_ready)
    {
        course_line(CREDIT_NAME, "Reading...", 0);
        return;
    }
    if (disc)
    {
        course_line(CREDIT_HEAD, "DISC", 0);
        source_lines(1);
        course_line(CREDIT_GAP, 0, 0);
    }
    course_line(CREDIT_HEAD, s_disk_mounted ? s_disk.name : "SD CARD", 0);
    const int card = s_course_line_count;
    for (int source = disc + 1; s_disk_mounted && source <= s_pak_count; ++source)
    {
        source_lines(source);
    }
    if (s_disk_mounted)
    {
        source_lines(0);
    }
    if (s_course_line_count == card)
    {
        course_line(CREDIT_NAME, s_disk_mounted ? "No courses" : "Not found", 0);
    }
    scan_lines();
}
