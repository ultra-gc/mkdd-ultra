// A tabbed list of courses as a second view of the cup and stage select. The screen-specific parts are in
// cup_select.c and stage_select.c.

#define COURSE_ROWS 7                    // shown at a time
#define COURSE_ROW_TOP 176               // the middle of the first
#define COURSE_ROW_GAP 36
#define COURSE_ROW_X 164
#define COURSE_ROW_HALF 15
#define COURSE_ROW_WIDTH 230             // as the game's
#define COURSE_ROW_HEIGHT 29
#define CURSOR_FRAMES 5
#define COURSE_ROW_DIM 0xB4B4B4FF        // SceneCourseSelect's row_colors
#define TAB_OUT_FRAMES 5
#define LIST_ROLL_MIN 30                // frames L+R rolls at least
#define LIST_ROLL_WAIT 7                // frames per course while it rolls, as on the game's cups
#define SE_ROULETTE_CUP 0x00020028
#define LIST_JUMP 5                     // rows per right or left
#define LIST_ARROW_WIDTH 21
#define LIST_ARROW_HEIGHT 13
#define LIST_ARROW_GAP (-1)
#define RAINBOW_STRIPS 12
#define RAINBOW_ROUND 1400              // of the wheel's 1536, across the width of a label
#define RAINBOW_SPEED 6
#define RAINBOW_PALE 56
#define RAINBOW_UNDER 78
#define FIRE_TOP 0xFFA53CFF
#define FIRE_BOTTOM 0xD20F08FF
#define TABS_LEFT 17
#define TABS_RIGHT 590
#define TABS_HEIGHT 24
#define TABS_SIZE 14
#define CHOSEN_COURSE_TAB 15
#define TABS_CURSOR_GROW 2              // with the cursor on the tabs
#define TABS_CURSOR_LIGHT 110
#define TABS_PAD 10                     // beside a tab's name, less when the tabs wouldn't fit
#define TABS_GAP 2                      // between tabs at least, besides the room a pill leaves around itself
#define MOST_TABS 16
_Static_assert(TABS < MOST_TABS && STAGE_TABS < MOST_TABS, "more tabs than draw_list_tabs has room for");
#define CUSTOM_ITEM 0x8000              // an item from here on is a custom course, by its index
#define CUSTOM_HELP 0xFFFF              // the CUSTOM tab's last row, about adding courses
#define ROW_LABELS (COURSE_ROWS + 2)    // row pictures used in turn, as many as can show at a time
#define ALL_TAB_LEFT 7
#define CUSTOM_BOX_LINE 22              // the lines over a preview of the CUSTOM tab
#define CUSTOM_BOX_SIZE 14
#define CUSTOM_BOX_GAP 8                // beside the lines

// Each tab's courses, as indexes into COURSE_NAMES from first_slot. slots is how many slots the screen has.
typedef struct
{
    int tabs;
    const char* const* names;
    const char* const* titles;
    const unsigned char* sizes;
    const unsigned char* items;         // longest per tab
    int longest;
    int slots, first_slot;
    int tabs_y;
    int rows_x;
    const char* custom_title;           // of the CUSTOM tab
    const char* custom_empty;           // its last row without courses
    const char* custom_more;            // its last row with courses
} ListData;

// The screen's own cursor follows the current row's course, so the screen's code after the list runs as without it
typedef struct
{
    const ListData* data;
    char* labels;                       // the row pictures, followed by the title's
    short printed[ROW_LABELS];          // the tab and row each holds
    short title_printed;                // the tab the title is printed for, or title_label's key
    bool on;
    bool on_tabs;
    int tab;
    int last_tab;                       // the tab the gold pill glides from
    int row;                            // the cursor's row in the tab
    int top;                            // the first row in view
    int last_top;                       // the first row in view of the rows going out
    int from;                           // the visible row the cursor glides from
    int roll;                           // frames of the L+R roll
    int breath;
    signed char scroll_by;              // 1 when it scrolled down a row, -1 up
    signed char turn_by;                // 1 when R turned the tab, -1 for L
    bool waiting;                       // for the old content to go before the new comes in
    // The data's tabs, plus the CUSTOM tab before ALL in a race on its own (list_build)
    int tabs;
    const char* names[MOST_TABS];
    const char* titles[MOST_TABS];
    unsigned short sizes[MOST_TABS];
    unsigned short* items;              // longest per tab, on the scene's heap
    int longest;
    int custom;                         // how many custom courses items has room for
    int custom_tab;                     // the CUSTOM tab, or -1
    CourseName help;                    // the CUSTOM tab's last row
    // Frames since each, up to LONG_AGO
    struct
    {
        unsigned char viewed, turned, scrolled, moved, tabbed, left;
    } since;
} List;

static int s_rainbow_frame STATE;
static const unsigned int COURSE_ROW_CORNERS[] = {0xFFFF00FF, 0xFF7300FF, 0xFF2D00FF, 0xFFFF00FF};  // as Course01

static int list_item_at(const List* const list, const int tab, const int row)
{
    return list->items[tab * list->longest + row];
}

static int list_item(const List* const list)
{
    return list_item_at(list, list->tab, list->row);
}

static const CourseName* row_course(const List* const list, const int tab, const int row)
{
    const ListData* const data = list->data;
    const int item = list_item_at(list, tab, row);
    return item == CUSTOM_HELP   ? &list->help
           : item >= CUSTOM_ITEM ? &s_custom_names[item - CUSTOM_ITEM]
                               : &COURSE_NAMES[data->first_slot + item];
}

static bool all_tab(const List* const list, const int tab)
{
    return tab == list->tabs - 1;
}

// ALL and CUSTOM have courses of every console, so a row says which
static bool mixed_tab(const List* const list, const int tab)
{
    return all_tab(list, tab) || tab == list->custom_tab;
}

static int row_pill(const List* const list, const int tab, const CourseName* const course)
{
    return mixed_tab(list, tab) && course != &list->help ? COLUMN_PILLS_AT + course->console : NO_PILL;
}

static int row_left(const List* const list, const int tab)
{
    return mixed_tab(list, tab) ? ALL_TAB_LEFT : LABEL_MIDDLE;
}

// The visible rows are consecutive, so two never share a picture
static const ResTIMG* row_label(List* const list, const int tab, const int row)
{
    char* const label = list->labels + row % ROW_LABELS * LABEL_SIZE;
    const int printed = tab << 8 | row;
    if (list->printed[row % ROW_LABELS] != printed)
    {
        const CourseName* const course = row_course(list, tab, row);
        list->printed[row % ROW_LABELS] = printed;
        print_label(label, row_pill(list, tab, course), row_left(list, tab), course->name);
    }
    return (const ResTIMG*)label;
}

// The title's picture with text in it, printed when key isn't the last one's
static const ResTIMG* title_label(List* const list, const int key, const char* const text)
{
    char* const title = list->labels + ROW_LABELS * LABEL_SIZE;
    if (list->title_printed != key)
    {
        list->title_printed = key;
        print_label(title, NO_PILL, LABEL_MIDDLE, text);
    }
    return (const ResTIMG*)title;
}

static const ResTIMG* list_title(List* const list)
{
    return title_label(list, list->waiting ? list->title_printed : list->tab, list->titles[list->tab]);
}

// Each picture gets the header of a game label
static void list_labels_ready(List* const list, const char* const label)
{
    for (int i = 0; i <= ROW_LABELS; ++i)
    {
        __builtin_memcpy(list->labels + i * LABEL_SIZE, label, LABEL_HEADER);
    }
    for (int i = 0; i < ROW_LABELS; ++i)
    {
        list->printed[i] = -1;
    }
    list->title_printed = -1;
}

// Room for list_build's items, with the custom courses if the scan is done
static unsigned int list_room(List* const list)
{
    list->custom = s_custom_ready ? custom_count : 0;
    return (list->data->tabs + 1) * (list->data->longest + list->custom) * sizeof(unsigned short);
}

static void list_reset(List* const list)
{
    list->since.viewed = list->since.turned = list->since.scrolled = list->since.moved = LONG_AGO;
    list->since.tabbed = list->since.left = LONG_AGO;
    list->waiting = 0;
    list->roll = 0;
    list->on_tabs = 0;
}

static void list_aim(List* const list, const int row)
{
    list->row = row;
    list->top = row < list->top ? row : row >= list->top + COURSE_ROWS ? row - COURSE_ROWS + 1 : list->top;
}

// In LAN play the list only has the custom courses on CUSTOM pages, which the packs code covers, so consoles that
// show the same code have the same list
static bool listed_in_lan(const int course)
{
    int page, place;
    if (s_custom_courses[course].slot < RACE_COURSES)
    {
        return custom_course_cup(course, 0, &page, &place) != 0;
    }
    for (page = 0; custom_page_stage(page, 0) >= 0; ++page)
    {
        for (place = 0; place < STAGES; ++place)
        {
            if (custom_page_stage(page, place) == course)
            {
                return 1;
            }
        }
    }
    return 0;
}

// The tabs from the data: one per console in the order of CONSOLE_PILLS, then ALL. With custom set the custom courses
// for these slots go into their console's tab and ALL, by name, and into a CUSTOM tab before ALL, which ends with a
// row about adding courses. A pack that says custom = no keeps its courses out of that tab. A console without courses
// has no tab. The cursor stays in range.
static void list_build(List* const list, const bool custom)
{
    const ListData* const data = list->data;
    unsigned short listed[CUSTOM_MOST];
    int count = 0, tabbed = 0;
    for (int i = 0; custom && i < list->custom; ++i)
    {
        const int slot = s_custom_courses[i].slot - data->first_slot;
        if (slot >= 0 && slot < data->slots && (!lan_scene || listed_in_lan(i)))
        {
            listed[count++] = CUSTOM_ITEM + i;
            tabbed += s_custom_courses[i].in_custom_tab;
        }
    }
    list->help = (CourseName){!s_custom_ready ? "READING ZIPS" : tabbed ? data->custom_more : data->custom_empty, "",
                              0};
    list->tabs = 0;
    list->custom_tab = -1;
    list->longest = data->longest + count;
    for (int from = 0; from < data->tabs; ++from)
    {
        const bool all = from == data->tabs - 1;
        const unsigned char* const baked = data->items + from * data->longest;
        if (custom && all)
        {
            unsigned short* const items = list->items + list->tabs * list->longest;
            list->custom_tab = list->tabs;
            list->names[list->tabs] = "CUSTOM";
            list->titles[list->tabs] = data->custom_title;
            list->sizes[list->tabs++] = tabbed + 1;
            // Without the courses of a pack that says custom = no, which are in their consoles' tabs and ALL
            for (int i = 0, at = 0; i < count; ++i)
            {
                if (s_custom_courses[listed[i] - CUSTOM_ITEM].in_custom_tab)
                {
                    items[at++] = listed[i];
                }
            }
            items[tabbed] = CUSTOM_HELP;
        }
        // The custom courses in their place by name, as both are sorted
        unsigned short* const items = list->items + list->tabs * list->longest;
        int size = 0;
        for (int i = 0, j = 0; i < data->sizes[from] || j < count;)
        {
            if (j < count && !all && s_custom_names[listed[j] - CUSTOM_ITEM].console != from)
            {
                ++j;
                continue;
            }
            const bool take_custom = j < count &&
                                     (i == data->sizes[from] ||
                                      name_before(s_custom_names[listed[j] - CUSTOM_ITEM].name,
                                                  COURSE_NAMES[data->first_slot + baked[i]].name));
            items[size++] = take_custom ? listed[j] : baked[i];
            j += take_custom;
            i += !take_custom;
        }
        if (!size && !all)
        {
            continue;
        }
        list->names[list->tabs] = data->names[from];
        list->titles[list->tabs] = data->titles[from];
        list->sizes[list->tabs++] = size;
    }
    list->tab = list->tab < list->tabs ? list->tab : list->tabs - 1;
    list->last_tab = list->last_tab < list->tabs ? list->last_tab : list->tabs - 1;
    list->row = list->row < list->sizes[list->tab] ? list->row : 0;
    list_aim(list, list->row);
}

static void list_go(List* const list, const int row)
{
    const int top = list->top;

    list->from = list->row - top;
    list_aim(list, row);
    list->scroll_by = list->top - top;
    list->since.scrolled = list->scroll_by == 1 || list->scroll_by == -1 ? 0 : LONG_AGO;
    list->since.moved = 0;
}

// No buttons while the list opens or closes, and no A or B while a read is pending, so the screen isn't left before
// the read is done. In LAN play the consoles read at their own pace, so A and B work there and LAN play keeps the
// heap until the read is done.
static void list_hold_pad(const List* const list, KartGamePad* const pad)
{
    if (list->since.viewed < (list->on ? OPEN_FRAMES : CLOSE_FRAMES))
    {
        pad->trigger = pad->repeat = pad->buttons = 0;
    }
    if (s_reading && !lan_scene)
    {
        pad->trigger &= ~(PAD_A | PAD_B);
    }
}

static void list_find(List* const list, const int item)
{
    for (int tab = 0; tab < list->tabs && list_item(list) != item; ++tab)
    {
        for (int row = 0; row < list->sizes[tab]; ++row)
        {
            if (list_item_at(list, tab, row) == item)
            {
                list->tab = list->last_tab = tab;
                list->row = row;
            }
        }
    }
    list_aim(list, list->row);
}

static void list_switch(List* const list, const int item)
{
    list->on = !list->on;
    flash_page();
    list->since.viewed = list->since.left = 0;
    list->since.tabbed = LONG_AGO;
    list->waiting = 1;
    list->turn_by = 0;
    list->on_tabs = 0;
    if (list->on)
    {
        list->top = 0;
        list_find(list, item);
        list->from = list->row - list->top;
    }
    list->last_tab = list->tab;
    list->last_top = list->top;
}

// L+R rolls a random course and presses A for it once released. The tabs are a row above the first. Returns true
// when the cursor moved to another row.
static bool list_input(List* const list, KartGamePad* const pad, const int l_r_step, const unsigned int repeat,
                       const bool random, const bool still)
{
    const int rows = list->sizes[list->tab];
    const int tab_step = !list->on_tabs ? 0 : repeat & STICK_RIGHT ? 1 : repeat & STICK_LEFT ? -1 : 0;
    const int step = l_r_step ? l_r_step : tab_step;
    const bool both = (pad->buttons & (PAD_L | PAD_R)) == (PAD_L | PAD_R);

    if (list->roll || (both && random && rows > 1))
    {
        pad->trigger = 0;
        list->on_tabs = 0;
        const bool roll = list->roll++ % LIST_ROLL_WAIT == 0;
        if (roll)
        {
            play_sound(SE_ROULETTE_CUP);
            list_go(list, (list->row + 1 + roulette_random() % (rows - 1)) % rows);
        }
        if (list->roll >= LIST_ROLL_MIN && !both)
        {
            list->roll = 0;
            pad->trigger = PAD_A;
        }
        return roll;
    }
    if (step)
    {
        if (!list->waiting)
        {
            list->last_top = list->top;
            list->since.left = 0;
        }
        list->last_tab = list->tab;
        list->tab = (list->tab + step + list->tabs) % list->tabs;
        list->top = 0;
        list->turn_by = step;
        list->waiting = 1;
        list->since.tabbed = 0;
        flash_page();
        list_go(list, 0);
        return 1;
    }
    if (list->on_tabs)
    {
        const bool to_rows = (pad->trigger & PAD_A) != 0;
        pad->trigger &= ~PAD_A;
        if (to_rows || repeat & STICK_DOWN)
        {
            list->on_tabs = 0;
            play_sound(SE_CURSOR);
            list_go(list, 0);
            return 1;
        }
        return 0;
    }
    if (repeat & STICK_UP && list->row == 0 && still)
    {
        list->on_tabs = 1;
        play_sound(SE_CURSOR);
        return 0;
    }
    const int last = rows - 1, row = list->row;
    const int moved = repeat & STICK_UP ? row - 1 : repeat & STICK_DOWN ? row + 1
                      : repeat & STICK_RIGHT ? (row + LIST_JUMP > last ? last : row + LIST_JUMP)
                      : repeat & STICK_LEFT ? (row < LIST_JUMP ? 0 : row - LIST_JUMP) : row;
    if (moved != row && moved <= last && still)
    {
        play_sound(SE_CURSOR);
        list_go(list, moved);
        return 1;
    }
    return 0;
}

static float list_shown(const List* const list, const bool on)
{
    if (on)
    {
        return eased(list->since.viewed, OPEN_FRAMES);
    }
    if (list->since.viewed < CLOSE_FRAMES)
    {
        const float out = (float)(list->since.viewed + 1) / CLOSE_FRAMES;
        return 1 - out * out;
    }
    return 0;
}

static bool list_rows_show(const List* const list, const bool on)
{
    return on ? list->since.viewed >= OPEN_FRAMES / 2 : list->since.viewed < CLOSE_FRAMES / 2;
}

static float list_turned(const List* const list)
{
    return list->waiting ? 1 - eased(list->since.left, TAB_OUT_FRAMES) : eased(list->since.turned, TURN_FRAMES);
}

static int list_shown_tab(const List* const list)
{
    return list->waiting ? list->last_tab : list->tab;
}

static int list_shown_top(const List* const list)
{
    return list->waiting ? list->last_top : list->top;
}

static float list_scrolled(const List* const list)
{
    return list->scroll_by * (1 - eased(list->since.scrolled, SCROLL_FRAMES));
}

static float course_row_y(const float shown)
{
    return COURSE_ROW_TOP + shown * COURSE_ROW_GAP;
}

static float list_cursor_y(const List* const list)
{
    return course_row_y(list->from + (list->row - list->top - list->from) * eased(list->since.moved, CURSOR_FRAMES));
}

static bool list_arrive(List* const list, const bool ready)
{
    if (list->waiting && list->since.left >= TAB_OUT_FRAMES &&
        list->since.viewed >= (list->on ? OPEN_FRAMES : CLOSE_FRAMES) / 2 && ready)
    {
        list->waiting = 0;
        list->since.turned = 0;
        return 1;
    }
    return 0;
}

static void list_frame_done(List* const list)
{
    count_frames((unsigned char*)&list->since, sizeof(list->since));
    list->breath = next_breath(list->breath);
}

static void draw_list_tabs(const List* const list, const unsigned int alpha)
{
    const int tabs = list->tabs, y = list->data->tabs_y;
    float left[MOST_TABS + 1];
    int names = 0;
    for (int tab = 0; tab < tabs; ++tab)
    {
        names += line_width(list->names[tab], TABS_SIZE);
    }
    const float room = TABS_RIGHT - TABS_LEFT - 2 * LR_BUTTON - names;
    const float fits = (room - TABS_GAP * (tabs + 1)) / (2 * tabs);
    const float pad = fits < TABS_PAD ? fits : TABS_PAD;
    const float gap = (room - 2 * pad * tabs) / (tabs + 1);
    const int top = y - TABS_HEIGHT / 2, bottom = y + TABS_HEIGHT / 2;
    float x = TABS_LEFT + LR_BUTTON + gap;
    for (int tab = 0; tab < tabs; ++tab)
    {
        const float end = x + line_width(list->names[tab], TABS_SIZE) + 2 * pad;
        left[tab] = x;
        draw_colored_pill(x, top, end, bottom, ROW_PILL_FILL, faded(ROW_PILL_EDGE, alpha));
        x = end + gap;
    }
    left[tabs] = x;
    const float glided = eased(list->since.tabbed, TURN_FRAMES);
    const int last = list->last_tab, now = list->tab;
    const float x0 = left[last] + (left[now] - left[last]) * glided;
    const float x1 = left[last + 1] - gap + (left[now + 1] - left[last + 1]) * glided;
    const int grown = list->on_tabs ? TABS_CURSOR_GROW : 0;
    const unsigned int edge = list->on_tabs ? mixed(PILL_GOLD, WHITE, breath(list->breath) * TABS_CURSOR_LIGHT, 0xFF)
                                            : PILL_GOLD;
    draw_colored_pill(x0 - grown, top - grown, x1 + grown, bottom + grown, PILL_GOLD_FILL, faded(edge, alpha));
    for (int tab = 0; tab < tabs; ++tab)
    {
        const float middle = left[tab] + (left[tab + 1] - gap - left[tab]) / 2;
        if (tab == now)
        {
            draw_lit_name(middle, y - CHOSEN_COURSE_TAB / 2, CHOSEN_COURSE_TAB, list->names[tab], alpha, 0);
        }
        else
        {
            draw_middle(middle, y - TABS_SIZE / 2, TABS_SIZE, list->names[tab], faded(GRAY, alpha),
                        faded(DARK_GRAY, alpha));
        }
    }
    draw_colored_icon("l_trigger.bti", TABS_LEFT, y - LR_BUTTON / 2, LR_BUTTON, faded(WHITE, alpha));
    draw_colored_icon("r_trigger.bti", TABS_RIGHT - LR_BUTTON, y - LR_BUTTON / 2, LR_BUTTON,
                      faded(WHITE, alpha));
}

static void draw_list_arrows(const List* const list, const unsigned int alpha)
{
    const int below = list->sizes[list_shown_tab(list)] - COURSE_ROWS;
    if (below > 0)
    {
        const float top = list_shown_top(list) - list_scrolled(list), rest = below - top;
        const float bob = BOB * breath(list->breath);
        const float turned = list_turned(list);
        const int x = list->data->rows_x - LIST_ARROW_WIDTH / 2;
        draw_vertical_arrow(x, COURSE_ROW_TOP - COURSE_ROW_HALF - LIST_ARROW_GAP - LIST_ARROW_HEIGHT - bob,
                            LIST_ARROW_WIDTH, LIST_ARROW_HEIGHT, 0, 1, alpha * turned * (top < 1 ? top : 1));
        draw_vertical_arrow(x, course_row_y(COURSE_ROWS - 1) + COURSE_ROW_HALF + LIST_ARROW_GAP + bob,
                            LIST_ARROW_WIDTH, LIST_ARROW_HEIGHT, 1, 1, alpha * turned * (rest < 1 ? rest : 1));
    }
}

static bool name_has(const char* name, const char* const word)
{
    for (; *name; ++name)
    {
        int i = 0;
        while (word[i] && name[i] == word[i])
        {
            ++i;
        }
        if (!word[i])
        {
            return 1;
        }
    }
    return 0;
}

static unsigned int hue_color(const int hue)
{
    const int at = (hue % (6 * 256) + 6 * 256) % (6 * 256), part = at % 256, rest = 255 - part;
    enum { UP = 1, DOWN, FULL };
    static const unsigned char WHEEL[6][3] = {{FULL, UP, 0}, {DOWN, FULL, 0}, {0, FULL, UP},
                                              {0, DOWN, FULL}, {UP, 0, FULL}, {FULL, 0, DOWN}};
    unsigned int color = 0xFF;
    for (int i = 0; i < 3; ++i)
    {
        const int kind = WHEEL[at / 256][i];
        const int value = kind == FULL ? 255 : kind == UP ? part : kind == DOWN ? rest : 0;
        color |= (unsigned int)(RAINBOW_PALE + value * (255 - RAINBOW_PALE) / 255) << (24 - 8 * i);
    }
    return color;
}

static unsigned int shaded(const unsigned int color, const int percent)
{
    unsigned int shade = color & 0xFF;
    for (int i = 8; i < 32; i += 8)
    {
        shade |= ((color >> i & 0xFF) * percent / 100) << i;
    }
    return shade;
}

// A row is a single-colored picture, so Rainbow Road and Bowser courses are drawn over it again in their colors
static void draw_name_colors(const float* const bounds, const unsigned int alpha, const ResTIMG* const label,
                             const int pill, const int left, const char* const name, const bool chosen)
{
    const bool rainbow = name_has(name, "RAINBOW");
    if (!rainbow && !name_has(name, "BOWSER"))
    {
        return;
    }
    const LabelPlace place = label_place(pill, left, name);
    const int first = place.start + place.pill_width;
    const int from = first - GLYPH_MARGIN < 0 ? 0 : first - GLYPH_MARGIN;
    const int end = first + place.natural * WHOLE / place.squeeze + GLYPH_MARGIN;
    const int to = end > LABEL_WIDTH ? LABEL_WIDTH : end;
    const int strips = rainbow ? RAINBOW_STRIPS : 1, bright = chosen ? 100 : 85;
    const float across = (bounds[2] - bounds[0]) / LABEL_WIDTH;
    J2DPicture* const drawn = picture(label, CLEAR, WHITE, WHITE, WHITE);
    for (int i = 0; i < strips; ++i)
    {
        const int x0 = from + (to - from) * i / strips, x1 = from + (to - from) * (i + 1) / strips;
        for (int side = 0; side < 2; ++side)
        {
            const int hue = (side ? x1 : x0) * RAINBOW_ROUND / LABEL_WIDTH - s_rainbow_frame * RAINBOW_SPEED;
            const unsigned int color = rainbow ? hue_color(hue) : FIRE_TOP;
            const unsigned int under = rainbow ? shaded(color, RAINBOW_UNDER) : FIRE_BOTTOM;
            drawn->corners[side] = faded(shaded(color, bright), alpha);
            drawn->corners[2 + side] = faded(shaded(under, bright), alpha);
        }
        draw_part(drawn, bounds[0] + x0 * across, bounds[1], bounds[0] + x1 * across, bounds[3],
                  (float)x0 / LABEL_WIDTH, 0, (float)x1 / LABEL_WIDTH, 1);
    }
}

static void draw_row_label(const ResTIMG* const label, const float x, const float y, const int width, const int height,
                           const unsigned int white, const unsigned int alpha, float* const bounds)
{
    bounds[0] = x - width / 2.0f;
    bounds[1] = y - height / 2.0f;
    bounds[2] = bounds[0] + width;
    bounds[3] = bounds[1] + height;
    J2DPicture* const drawn = picture(label, CLEAR, white, WHITE, WHITE);
    for (int corner = 0; corner < COUNT(COURSE_ROW_CORNERS); ++corner)
    {
        drawn->corners[corner] = faded(COURSE_ROW_CORNERS[corner], alpha);
    }
    draw_part(drawn, bounds[0], bounds[1], bounds[2], bounds[3], 0, 0, 1, 1);
}

// The CUSTOM tab's row about adding courses is chosen
static bool list_custom_help(const List* const list)
{
    return list->on && list_item(list) == CUSTOM_HELP;
}

// A dark box with lines of text, one of them in gold, each squeezed to fit; without text only the box
static void draw_text_box(const float* const bounds, const unsigned int alpha, const char* const* const lines,
                          const int count, const int gold, const bool text)
{
    draw_fill(bounds[0], bounds[1], bounds[2], bounds[3], faded(FRAME_FILL, alpha));
    const int middle = (bounds[0] + bounds[2]) / 2, room = bounds[2] - bounds[0] - 2 * CUSTOM_BOX_GAP;
    const int top = (bounds[1] + bounds[3]) / 2 - count * CUSTOM_BOX_LINE / 2;
    for (int i = 0; i < count && text; ++i)
    {
        const int width = line_width(lines[i], CUSTOM_BOX_SIZE);
        const float size = width > room ? (float)CUSTOM_BOX_SIZE * room / width : CUSTOM_BOX_SIZE;
        draw_middle(middle, top + i * CUSTOM_BOX_LINE + (CUSTOM_BOX_LINE - size) / 2, size, lines[i],
                    faded(i == gold ? LIGHT_GOLD : WHITE, alpha), faded(i == gold ? DARK_GOLD : PALE, alpha));
    }
}

// Over a preview: how to add courses, or the custom course's name when it has no picture
static void draw_custom_box(const List* const list, const float* const bounds, const unsigned int alpha,
                            const bool text, const bool pictured)
{
    static const char* const HELP[] = {"ADD COURSE ZIPS", "AND PACKS", "ON AN SD CARD IN",
                                       "MKDDU/COURSES"};
    const CustomCourse* const course = custom_chosen();
    if (list_custom_help(list))
    {
        draw_text_box(bounds, alpha, HELP, COUNT(HELP), 3, text);
    }
    else if (course && !pictured)
    {
        const char* const lines[] = {course->name};
        draw_text_box(bounds, alpha, lines, COUNT(lines), 0, text);
    }
}

// Relative to x, y, the screen's position as it moves
static void draw_list_rows(List* const list, const float x, const float y, const unsigned int alpha)
{
    const float turned = list_turned(list);
    const float shift = list->turn_by * TURN_SHIFT * (list->waiting ? turned - 1 : 1 - turned);
    const float scrolled = list_scrolled(list);
    const int tab = list_shown_tab(list), top = list_shown_top(list);

    for (int i = top - 1; i <= top + COURSE_ROWS; ++i)
    {
        const float shown = i - top + scrolled;
        const float out = shown < 0 ? -shown : shown > COURSE_ROWS - 1 ? shown - (COURSE_ROWS - 1) : 0;
        if (i >= 0 && i < list->sizes[tab] && out < 1)
        {
            const CourseName* const course = row_course(list, tab, i);
            const ResTIMG* const label = row_label(list, tab, i);
            const bool chosen = tab == list->tab && i == list->row && !list->on_tabs &&
                                list_item_at(list, tab, i) != CUSTOM_HELP;
            const unsigned int row_alpha = alpha * (1 - out) * turned;
            float bounds[4];
            draw_row_label(label, x + list->data->rows_x + shift, y + course_row_y(shown), COURSE_ROW_WIDTH,
                           COURSE_ROW_HEIGHT, chosen ? WHITE : COURSE_ROW_DIM, row_alpha, bounds);
            draw_name_colors(bounds, row_alpha, label, row_pill(list, tab, course), row_left(list, tab),
                             course->name, chosen);
        }
    }
}
