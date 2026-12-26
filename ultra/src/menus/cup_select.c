// Opens the course list of the cup select with X or Y (list.c), shows the custom courses' cups on CUSTOM pages after
// the game's own, and reads a course's preview when the screen has another one's

// Moves the cups a little lower, under the page label (r2-0x6024, which only SceneCourseSelect loads)
WORD_HOOK(0x803CE57C, 0x430C0000, 0x43110000)  // 140.0f -> 145.0f, a float

#define CUP_ARROW 24                    // see draw_cup_arrow
#define LIST_CURSOR_HEIGHT 0.9f         // the list rows are closer together than a cup's
#define CUP_ARROW_GAP 50                // just past the cursor's ring
#define TAG_PANEL 0x57436F75727365ULL   // "WCourse": the frame under the cups
#define TAG_CUP_HEADER 0x4E4375704E616D65ULL    // "NCupName"
#define TAG_CUP_HEADER_LEFT 0x4375704E6D424CULL // "CupNmBL"
#define TAG_CUP_HEADER_RIGHT 0x4375704E6D4252ULL
#define TAG_FRAME_BACK 0x57436F4261636BULL      // "WCoBack"
#define TAG_PREVIEW 0x4E436F5F50696374ULL       // "NCo_Pict"
#define TAG_PREVIEW_PICTURE 0x436F5F50696374ULL // "Co_Pict"
#define TAG_COURSE_ROW 0x436F757273653031ULL     // "Course01" to 04
#define TAG_COURSE_PARTS 0x4E57436F75727365ULL  // "NWCourse"
#define TAG_CUP_PICTURE 0x43757031ULL   // "Cup1" to "Cup5": a cup's icon
#define COURSE_LABEL_Y 80               // where the game had L+R RANDOM
#define LIST_GROW 104                   // the frame grows up over the cups for the list
#define LIST_CUPS_GONE 0.7f             // the cups are gone at this much of the opening, before the frame reaches them
#define PREVIEW_UP 81                   // room for the best times below
#define HEADER_DOWN (-LIST_GROW - 3)
#define COURSE_INFO_LEFT 316             // as wide as the preview
#define COURSE_INFO_RIGHT 576
#define COURSE_INFO_Y 340
#define COURSE_INFO_LINE 24
#define COURSE_INFO_ROWS 3
#define COURSE_INFO_RULE 0xEFF57F50      // the color of the preview's edge
#define COURSE_INFO_SIZE 14
#define COURSE_LABEL_SIZE 12             // on the list
#define PREVIEW_LABEL_SIZE 10           // on the cups
#define PREVIEW_INFO_GAP 8
#define OK_BOX_RIGHT (-11)              // the OK? on the list, as the tabs take its place
#define OK_BOX_DOWN 35
#define BEST_RIGHT (-70)                // Time Trial's best times
#define BEST_DOWN 215
#define WINDOW_WIDTH 580
#define WINDOW_HEIGHT 219
#define BACK_WIDTH 573
#define BACK_HEIGHT 212
#define BEST_SHOWN 9.0f                 // the NBest1 frame as far as the game's calcAnm gets
#define CUPS 5
// Frames of the preview's flip animation. setTexture runs at FLIP_MIDDLE, with the preview on its edge.
#define FLIP_REST 10
#define FLIP_START 11
#define FLIP_MIDDLE 13

typedef struct
{
    int id;                             // ECourseID
    const char* name;
    const char* preview;
} CourseData;

extern CourseData SceneCourseSelect__mCourseData[RACE_COURSES];
extern const char* const SceneCourseSelect__mFramePatterns[CUPS];

extern int SceneCourseSelect__mCup;
extern int SceneCourseSelect__mCourse;
static char* s_read_preview STATE;
static int s_list_grown STATE;
static J2DPane* s_cup_row_panes[CUP_COURSES] STATE;
// What setTexture gave the cup rows, null without a course
static const CourseName* s_cup_row_names[CUP_COURSES] STATE;
static int s_cup_rows STATE;            // the cup plus one, 0 for All-Cup Tour
static int s_cup_count STATE;           // the cups as the game counted them for the mode
static int s_course_before STATE;       // before the game reads this frame's input
static bool s_course_loads STATE;       // the screen asked for its course, and custom_course stays on it
static J2DPane* s_window STATE;
static J2DPane* s_window_back STATE;
static J2DPane* s_preview_panes STATE;
static J2DPane* s_cup_header STATE;
static J2DPane* s_cup_header_parts[3] STATE;
static J2DPicture* s_cup_pictures[CUPS] STATE;
static const ResTIMG* s_game_icons[CUPS] STATE;    // the textures the game gave them
static char* s_cup_icons STATE;         // the icons a CUSTOM page's cups show, CUP_ICON_SIZE apart
static int s_icons_page STATE;          // the CUSTOM page whose icons were read last, -1 for none
static int s_icons_reading STATE;       // the CUSTOM page whose icons are being read
static unsigned char s_icons_whole_read STATE;     // s_icons_whole of that read
static bool s_icons_waiting STATE;      // that read's icons are in s_picture_work, not yet in s_cup_icons
static const ListData COURSE_LIST = {TABS, TAB_NAMES, TAB_TITLES, TAB_SIZES, &TAB_COURSES[0][0],
                                    sizeof(TAB_COURSES[0]), RACE_COURSES, 0, COURSE_LABEL_Y, COURSE_ROW_X,
                                    "CUSTOM COURSES", "NO COURSES YET", "ADD COURSES"};
static List s_courses STATE = {.data = &COURSE_LIST,
                              .since = {LONG_AGO, LONG_AGO, LONG_AGO, LONG_AGO, LONG_AGO, LONG_AGO}};

static char* select_picture(const SceneCourseSelect* const scene, const char* const name)
{
    return JKRFileLoader__getGlbResource(name, scene->archive);
}

// Where the game's own preview of a slot is in courseselect.arc
static int course_preview_at(const SceneCourseSelect* const scene, const int slot)
{
    return archive_offset(scene->archive, select_picture(scene, SceneCourseSelect__mCourseData[slot].preview));
}

static bool list_on(const SceneCourseSelect* const scene)
{
    return s_courses.on && scene->mode == 2;
}

static bool lan_menus(void);            // menu.c

// A Grand Prix only takes the custom cups with all four courses. The game runs LAN races as a Grand Prix, but LAN
// play's pages are laid out once, from the Courses row to the course that loads, with every cup.
static bool whole_cups(void)
{
    return gRaceInfo.mode == GRAND_PRIX && !lan_menus();
}

// The game's own page, then the CUSTOM ones for a race, a Grand Prix or a Time Trial on its own
static int cup_pages(void)
{
    const bool custom = (gRaceInfo.mode == VERSUS_RACE || gRaceInfo.mode == GRAND_PRIX ||
                         gRaceInfo.mode == TIME_ATTACK) && custom_here();
    return 1 + (custom ? custom_pages(whole_cups()) : 0);
}

// A CUSTOM page's cup, null on the game's own page and past the page's last cup
static const CustomCup* page_cup(const int cup)
{
    return custom_page && cup < PAGE_CUPS ? custom_page_cup(custom_page - 1, cup, whole_cups()) : 0;
}

// The custom course in a place of mCourseData on a CUSTOM page, or -1
static int place_custom(const int place)
{
    const CustomCup* const cup = page_cup(place / CUP_COURSES);
    return cup && place % CUP_COURSES < cup->count ? cup->courses[place % CUP_COURSES] : -1;
}

// The cursor's place in mCourseData
static int screen_place(const SceneCourseSelect* const scene)
{
    const int cup = SceneCourseSelect__mCup < CUPS - 1 ? SceneCourseSelect__mCup : scene->all_cup_shows;
    return cup * CUP_COURSES + SceneCourseSelect__mCourse;
}

// On a CUSTOM page custom_course follows the cursor, as on the list. A Grand Prix's cup goes on showing its courses
// after the first one is asked for.
static void aim_custom(const SceneCourseSelect* const scene)
{
    if (custom_page && !list_on(scene) && !s_course_loads)
    {
        custom_course = place_custom(screen_place(scene)) + 1;
    }
}

// The game takes a CUSTOM page's cups for its own, so where it loads a cup's course, this loads the custom course in
// that place, as the course it replaces. In LAN play it only notes the place, since NetGateApp loads the course.
CALL_HOOK(0x8016B244, ResMgr__loadCourseData, cup_course_ex)  // in SceneCourseSelect::course_end, a Grand Prix's first
CALL_HOOK(0x8016B264, ResMgr__loadCourseData, cup_course_ex)
CALL_HOOK(0x8016B2C4, ResMgr__loadCourseData, cup_course_ex)  // a picked course
CALL_HOOK(0x8016B2F0, ResMgr__loadCourseData, cup_course_ex)
CALL_HOOK(0x80135F08, ResMgr__loadCourseData, cup_course_ex)  // in SceneMap::map, a Grand Prix's next
CALL_HOOK(0x80135F2C, ResMgr__loadCourseData, cup_course_ex)
void cup_course_ex(int id, const int order)
{
    for (int place = 0; (custom_page || lan_scene) && place < RACE_COURSES; ++place)
    {
        if (SceneCourseSelect__mCourseData[place].id == id)
        {
            if (lan_scene)
            {
                lan_place = place;
                // On the game's page the custom course the list picked, if it plays here
                const bool listed = custom_course && s_custom_courses[custom_course - 1].slot == place;
                lan_custom = custom_page ? place_custom(place) : listed ? custom_course - 1 : -1;
                return;
            }
            const int custom = place_custom(place);
            custom_course = custom + 1;
            s_course_loads = 1;
            id = custom >= 0 ? COURSE_IDS[s_custom_courses[custom].slot] : id;
            break;
        }
    }
    ResMgr__loadCourseData(id, order);
}

// The preview to read, or -1 when the screen already has it
static int wanted_read(const SceneCourseSelect* const scene)
{
    const int slot = screen_place(scene);
    const unsigned char mark = select_picture(scene, SceneCourseSelect__mCourseData[slot].preview)[PAGE_MARK];
    if (custom_course)
    {
        return mark != CUSTOM_MARK + custom_course - 1 ? CUSTOM_READ + custom_course - 1 : -1;
    }
    return mark ? slot : -1;
}

// The list has its own pictures, so these stay unchanged when it turns the page. A custom course's name is marked
// like its preview.
static void print_cup_names(const SceneCourseSelect* const scene)
{
    s_cup_rows = SceneCourseSelect__mCup < CUPS - 1 ? SceneCourseSelect__mCup + 1 : 0;
    for (int i = 0; i < CUP_COURSES && SceneCourseSelect__mCup < CUPS - 1; ++i)
    {
        const int slot = SceneCourseSelect__mCup * CUP_COURSES + i, custom = place_custom(slot);
        const CourseName* const name = custom >= 0     ? &s_custom_names[custom]
                                       : custom_page ? 0
                                                     : &COURSE_NAMES[slot];
        s_cup_row_names[i] = name;
        if (name)
        {
            print_name(select_picture(scene, SceneCourseSelect__mCourseData[slot].name),
                       custom >= 0 ? CUSTOM_MARK + custom : 0, name);
        }
    }
}

// A custom course plays in the slot it replaces, from the game's own page
static void list_to_screen(void)
{
    const int course = list_item(&s_courses), custom = course >= CUSTOM_ITEM ? course - CUSTOM_ITEM : -1;
    if (course == CUSTOM_HELP)
    {
        custom_course = 0;
        return;
    }
    const int slot = custom >= 0 ? s_custom_courses[custom].slot : course;

    if (custom_page)
    {
        set_page(0);
    }
    custom_course = custom + 1;
    SceneCourseSelect__mCup = slot / 4;
    SceneCourseSelect__mCourse = slot % 4;
}

static int screen_course(void)
{
    return list_custom_help(&s_courses) ? CUSTOM_HELP
           : custom_course   ? CUSTOM_ITEM + custom_course - 1
                           : SceneCourseSelect__mCup * 4 + SceneCourseSelect__mCourse;
}

// The CUSTOM page and cup that have a custom course, with the cursor on it
static void cups_to_custom(const int custom)
{
    int page, place;
    const CustomCup* const cup = custom_course_cup(custom, whole_cups(), &page, &place);
    for (int i = 0; cup && i < cup->count; ++i)
    {
        if (cup->courses[i] == custom)
        {
            set_page(1 + page);
            SceneCourseSelect__mCup = place;
            SceneCourseSelect__mCourse = i;
            return;
        }
    }
}

// The list is the game's state 1, picking a course, without the cups
static void switch_view(SceneCourseSelect* const scene)
{
    const int custom = custom_course - 1;
    list_switch(&s_courses, screen_course());
    random_hint_start();
    scene->state = s_courses.on;
    scene->flip = FLIP_START;
    if (s_courses.on)
    {
        list_to_screen();
    }
    else
    {
        custom_course = 0;
        if (custom >= 0)
        {
            cups_to_custom(custom);
        }
        scene->cursor->visible = 1;
        scene->cursor->scale[1] = 1.0f;
        for (int cup = 0; cup < scene->cup_count; ++cup)
        {
            scene->cup_places[cup][0] = scene->cup_homes[cup][0];
            scene->cup_places[cup][1] = scene->cup_homes[cup][1];
        }
    }
}

// The game handles A and the OK?. B on the list leaves the screen, as on the cups.
static void cup_list_input(SceneCourseSelect* const scene)
{
    KartGamePad* const pad = gpaGamePad[0];
    const int step = page_step();
    const unsigned int repeat = pad->repeat;

    pad->repeat = 0;
    if (scene->state != 1 || scene->scene_state != 1 || scene->transition || s_courses.since.viewed < OPEN_FRAMES)
    {
        return;
    }
    if (pad->trigger & PAD_B)
    {
        scene->state = scene->flip == FLIP_REST ? 0 : scene->state;
    }
    else if (list_input(&s_courses, pad, step, repeat, gRaceInfo.mode != TIME_ATTACK, scene->flip == FLIP_REST))
    {
        list_to_screen();
        scene->flip = FLIP_START;
    }
}

static float list_in(const SceneCourseSelect* const scene)
{
    return list_shown(&s_courses, list_on(scene));
}

// The .bck resets it every frame. Resizing it may move it.
static void frame_pane(J2DPane* const pane, const float width, const float height, const int grow, const int up)
{
    if (grow != s_list_grown)
    {
        const float x = pane->offset[0], y = pane->offset[1];
        pane->vtable->resize(pane, width, height + grow);
        pane->offset[0] = x;
        pane->offset[1] = y;
    }
    pane_move(pane, 0, -up);
}

// Grows the frame over the cups as the list opens, redone every frame since the .bck resets the panes
static void list_frame(SceneCourseSelect* const scene, const float in)
{
    const int grow = LIST_GROW * in;

    if (!grow && !s_list_grown)
    {
        return;
    }
    frame_pane(s_window, WINDOW_WIDTH, WINDOW_HEIGHT, grow, grow / 2);  // from its middle
    frame_pane(s_window_back, BACK_WIDTH, BACK_HEIGHT, grow, grow);
    s_list_grown = grow;
    pane_move(s_preview_panes, 0, -PREVIEW_UP * in);
    const float cups = in < LIST_CUPS_GONE ? 1 - in / LIST_CUPS_GONE : 0;
    for (int cup = -1; cup < scene->cup_count; ++cup)
    {
        J2DScreen* const screen = cup < 0 ? scene->cup_ring : scene->cup_screens[cup];
        const bool keep = list_on(scene) && screen->scale[0] < cups;     // already shrank as a cup was picked
        screen->scale[0] = screen->scale[1] = keep ? screen->scale[0] : cups;
        screen->vtable->calc_mtx(screen);
    }
    if (scene->scene_state == 1)
    {
        scene->best_frame = in > 0.5f ? BEST_SHOWN * (2 * in - 1) : 0;
    }
    if (in > 0.5f)
    {
        pane_move(s_cup_header, 0, HEADER_DOWN);
        pane_move(scene->best_times, BEST_RIGHT, BEST_DOWN);
    }
}

static void list_header(const SceneCourseSelect* const scene, const float in, const float turned)
{
    const bool going = (in > 0.5f) != list_on(scene);
    const float shown = going ? (in > 0.5f ? 2 * in - 1 : 1 - 2 * in) : turned;
    const unsigned int alpha = 0xFF * shown;

    for (int i = 0; i < COUNT(s_cup_header_parts); ++i)
    {
        s_cup_header_parts[i]->vtable->set_alpha(s_cup_header_parts[i], alpha);
    }
}

static void list_cursor(SceneCourseSelect* const scene, const float turned)
{
    J2DPane* const cursor = scene->cursor;
    const bool new_view = s_courses.since.tabbed == LONG_AGO;

    cursor->visible = !s_courses.on_tabs && (!s_courses.waiting || !new_view);
    cursor->scale[1] = LIST_CURSOR_HEIGHT * (new_view && s_courses.since.turned <= TURN_FRAMES ? turned : 1.0f);
    cursor->offset[1] = list_cursor_y(&s_courses);
    cursor->vtable->calc_mtx(cursor);
    pane_move(scene->ok_box, OK_BOX_RIGHT, OK_BOX_DOWN);
}

static bool cup_list_rows_show(const SceneCourseSelect* const scene)
{
    return list_rows_show(&s_courses, list_on(scene));
}

// After SceneCourseSelect::calc has put the panes where the .bck has them
static void list_place(SceneCourseSelect* const scene)
{
    const float in = list_in(scene);
    const float turned = list_turned(&s_courses);
    const bool fading = s_courses.waiting || s_courses.since.turned < TURN_FRAMES;

    list_frame(scene, in);
    if (in > 0 || fading)
    {
        list_header(scene, in, turned);
    }
    if (list_on(scene))
    {
        list_cursor(scene, turned);
    }
    const bool list_rows = cup_list_rows_show(scene);
    for (int i = 0; i < CUP_COURSES; ++i)
    {
        // A CUSTOM page's last cup may have fewer courses
        s_cup_row_panes[i]->visible = !list_rows && (!s_cup_rows || s_cup_row_names[i]);
        if (list_rows || fading)
        {
            s_cup_row_panes[i]->vtable->set_alpha(s_cup_row_panes[i], 0xFF * turned);
        }
    }
    list_frame_done(&s_courses);
}

// A CUSTOM page has the cups there are, and the All-Cup Tour after four whole ones
static void fit_cups(SceneCourseSelect* const scene)
{
    int cups = s_cup_count;
    if (custom_page)
    {
        for (cups = 0; page_cup(cups); ++cups)
        {
        }
        cups += whole_cups() && cups == PAGE_CUPS && s_cup_count == CUPS;
    }
    scene->cup_count = cups;
    if (SceneCourseSelect__mCup >= cups)
    {
        SceneCourseSelect__mCup = cups - 1;
    }
}

// The cursor wraps past the last course of a cup with fewer than four
static void fit_course(void)
{
    const CustomCup* const cup = page_cup(SceneCourseSelect__mCup);
    if (cup && SceneCourseSelect__mCourse >= cup->count)
    {
        SceneCourseSelect__mCourse = s_course_before ? 0 : cup->count - 1;
    }
}

// A cup on its own has no end of the row to wrap around (went_round), so the stick turns the page at once
static int lone_cup_round(const SceneCourseSelect* const scene)
{
    const unsigned int repeat = gpaGamePad[0]->repeat;
    if (scene->cup_count != 1 || scene->state || scene->scene_state != 1 || scene->transition || scene->roulette)
    {
        return 0;
    }
    return repeat & STICK_RIGHT ? 1 : repeat & STICK_LEFT ? -1 : 0;
}

void course_select_frame(SceneCourseSelect* const scene)
{
    KartGamePad* const pad = gpaGamePad[0];

    page_step_frame();
    fit_cups(scene);
    s_select_cursor = SceneCourseSelect__mCup;
    s_course_before = SceneCourseSelect__mCourse;
    random_hint_frame(scene->state == list_on(scene) && !scene->roulette && !s_courses.roll);
    list_hold_pad(&s_courses, pad);
    if (pad->trigger & (PAD_X | PAD_Y) && scene->mode == 2 && scene->scene_state == 1 && scene->state < 2 &&
        !scene->transition && !scene->roulette && !s_courses.roll && scene->flip == FLIP_REST)
    {
        switch_view(scene);
    }
    else if (list_on(scene))
    {
        cup_list_input(scene);
    }
    // Nothing to race on the CUSTOM tab's last row
    if (list_on(scene) && list_custom_help(&s_courses))
    {
        pad->trigger &= ~PAD_A;
    }
}

// On the first or last cup, where the stick turns the page (went_round)
static void draw_cup_arrow(const SceneCourseSelect* const scene, const unsigned int alpha)
{
    static int frames STATE;
    const int cup = SceneCourseSelect__mCup, last = scene->cup_count - 1;

    if (scene->state || scene->roulette || (cup && cup != last))
    {
        return;
    }
    const float* const place = scene->cup_places[cup];
    const int nudge = ++frames / 4 % 8, out = CUP_ARROW_GAP + (nudge < 4 ? nudge : 8 - nudge);
    const int middle = (int)(scene->cup_slide + place[0]);
    draw_arrow("coomontriangle00.bti", ARROW_FILL, ARROW_RING, cup ? middle + out : middle - out - CUP_ARROW,
               (int)place[1] - CUP_ARROW / 2, CUP_ARROW, cup != 0, alpha);
}

#define LENGTH_LABEL "LENGTH"
#define DIFFICULTY_LABEL "DIFFICULTY"

static const char* race_length(const int slot)
{
    const unsigned int laps = rule_laps ? LAP_COUNTS[(int)rule_laps] : COURSE_LAPS[slot];
    const unsigned int length = LAP_LENGTHS[slot] * laps;
    return RACE_LENGTHS[length < MEDIUM_RACE ? 0 : length < LONG_RACE ? 1 : 2];
}

// A rule under it unless it's the last of rows
static void draw_course_stat(const int row, const int rows, const char* const label, const char* const value,
                            const unsigned int alpha)
{
    const int y = COURSE_INFO_Y + row * COURSE_INFO_LINE;
    draw_line(COURSE_INFO_LEFT, y + (COURSE_INFO_SIZE - COURSE_LABEL_SIZE) / 2, COURSE_LABEL_SIZE, label,
              faded(AQUA, alpha), faded(DARK_AQUA, alpha));
    draw_line(COURSE_INFO_RIGHT - line_width(value, COURSE_INFO_SIZE), y, COURSE_INFO_SIZE, value,
              faded(LIGHT_GOLD, alpha), faded(DARK_GOLD, alpha));
    if (row < rows - 1)
    {
        const int rule = y + COURSE_INFO_SIZE + (COURSE_INFO_LINE - COURSE_INFO_SIZE) / 2;
        draw_fill(COURSE_INFO_LEFT, rule, COURSE_INFO_RIGHT, rule + 1, faded(COURSE_INFO_RULE, alpha));
    }
}

// On the CUSTOM tab's last row: whether a card was read, and how many ZIPs there were
static void draw_custom_stats(const unsigned int alpha)
{
    char zips[8], skipped[8];
    snprintf_(zips, sizeof(zips), "%d", s_custom_packages);
    snprintf_(skipped, sizeof(skipped), "%d", s_custom_packages - custom_count);
    draw_course_stat(0, COURSE_INFO_ROWS, "SD CARD", custom_card_status(), alpha);
    draw_course_stat(1, COURSE_INFO_ROWS, "ZIPS", zips, alpha);
    draw_course_stat(2, COURSE_INFO_ROWS, "SKIPPED", skipped, alpha);
}

// The page a course is on, in the middle under the preview
static void draw_course_chip(const char* const name, const unsigned int alpha)
{
    draw_page_chip((COURSE_INFO_LEFT + COURSE_INFO_RIGHT) / 2,
                   COURSE_INFO_Y + (COURSE_INFO_SIZE - PAGE_CHIP_HEIGHT) / 2, name, alpha);
}

// A custom course's page, then its length and difficulty when a pack's ini has them
static void draw_custom_course_stats(const unsigned int alpha)
{
    static int shown STATE;
    static char numbered[PAGE_NAME] STATE;
    static const char* page_name STATE;
    const CustomCourse* const course = custom_chosen();
    if (shown != custom_course)
    {
        int page, place;
        const CustomCup* const cup = custom_course_cup(custom_course - 1, 0, &page, &place);
        shown = custom_course;
        page_name = cup ? custom_page_name(page, 0, 0, numbered) : "CUSTOM";
    }
    draw_course_chip(page_name, alpha);
    if (course->length && course->difficulty)
    {
        draw_course_stat(1, COURSE_INFO_ROWS, LENGTH_LABEL, RACE_LENGTHS[course->length - 1], alpha);
        draw_course_stat(2, COURSE_INFO_ROWS, DIFFICULTY_LABEL, DIFFICULTIES[course->difficulty - 1], alpha);
    }
}

// Draws the course's page, length and difficulty under the preview, where Time Trial has its times
static void draw_course_list(const unsigned int alpha)
{
    draw_list_tabs(&s_courses, alpha);
    draw_list_arrows(&s_courses, alpha);
    const float turned = list_turned(&s_courses);
    if (gRaceInfo.mode == TIME_ATTACK)
    {
        return;
    }
    if (list_item(&s_courses) == CUSTOM_HELP)
    {
        draw_custom_stats(alpha * turned);
    }
    else if (custom_course)
    {
        draw_custom_course_stats(alpha * turned);
    }
    else
    {
        const int slot = SceneCourseSelect__mCup * CUP_COURSES + SceneCourseSelect__mCourse;
        draw_course_chip(ORIGINAL_PAGE, alpha * turned);
        draw_course_stat(1, COURSE_INFO_ROWS, LENGTH_LABEL, race_length(slot), alpha * turned);
        draw_course_stat(2, COURSE_INFO_ROWS, DIFFICULTY_LABEL, DIFFICULTIES[COURSE_DIFFICULTY[slot]],
                         alpha * turned);
    }
}

// The list doesn't belong to a page
void course_background(const SceneCourseSelect* const scene)
{
    const J2DPane* const panel = scene->screen ? pane_search(scene->screen, TAG_PANEL) : 0;
    set_page_background(list_on(scene) ? 0 : custom_page, panel && pane_shows(panel) ? panel->color_alpha : 0);
}

static void draw_cup_names(const SceneCourseSelect* const scene)
{
    for (int i = 0; s_cup_rows && i < CUP_COURSES; ++i)
    {
        const J2DPane* const row = s_cup_row_panes[i];
        const int slot = (s_cup_rows - 1) * CUP_COURSES + i;
        const CourseName* const course = s_cup_row_names[i];
        if (row->visible && course)
        {
            draw_name_colors(row->global_bounds, row->color_alpha,
                             (const ResTIMG*)select_picture(scene, SceneCourseSelect__mCourseData[slot].name),
                             course_has_pill(course) ? PILLS_AT + course->console : NO_PILL, LABEL_MIDDLE, course->name,
                             scene->state == 1 && i == SceneCourseSelect__mCourse);
        }
    }
}

static void draw_preview_info(const SceneCourseSelect* const scene)
{
    const J2DPane* const preview = pane_search(scene->screen, TAG_PREVIEW_PICTURE);
    if (scene->mode != 2 || gRaceInfo.mode == TIME_ATTACK || scene->flip > FLIP_REST || !preview ||
        !pane_shows(preview))
    {
        return;
    }
    const int slot = SceneCourseSelect__mCup * CUP_COURSES + SceneCourseSelect__mCourse;
    const float* const bounds = preview->global_bounds;
    const int y = bounds[3] - PREVIEW_INFO_GAP - COURSE_INFO_SIZE, label_y = y - PREVIEW_LABEL_SIZE - 1;
    const int left = bounds[0] + PREVIEW_INFO_GAP, right = bounds[2] - PREVIEW_INFO_GAP;
    const unsigned int alpha = preview->color_alpha;
    const unsigned int top = faded(LIGHT_GOLD, alpha), bottom = faded(DARK_GOLD, alpha);
    const unsigned int label_top = faded(AQUA, alpha), label_bottom = faded(DARK_AQUA, alpha);
    const char* length = race_length(slot);
    const char* difficulty = DIFFICULTIES[COURSE_DIFFICULTY[slot]];
    // A custom course has what its pack's ini says
    if (custom_page)
    {
        const CustomCourse* const course = custom_chosen();
        length = course && course->length ? RACE_LENGTHS[course->length - 1] : 0;
        difficulty = course && course->difficulty ? DIFFICULTIES[course->difficulty - 1] : 0;
    }
    if (length)
    {
        draw_line(left, label_y, PREVIEW_LABEL_SIZE, LENGTH_LABEL, label_top, label_bottom);
        draw_line(left, y, COURSE_INFO_SIZE, length, top, bottom);
    }
    if (difficulty)
    {
        draw_line(right - line_width(DIFFICULTY_LABEL, PREVIEW_LABEL_SIZE), label_y, PREVIEW_LABEL_SIZE,
                  DIFFICULTY_LABEL, label_top, label_bottom);
        draw_line(right - line_width(difficulty, COURSE_INFO_SIZE), y, COURSE_INFO_SIZE, difficulty, top, bottom);
    }
}

// The CUSTOM tab's box over the preview, its text not while it turns on its edge
static void draw_custom_preview(const SceneCourseSelect* const scene, const unsigned int shown)
{
    const J2DPane* const preview = pane_search(scene->screen, TAG_PREVIEW_PICTURE);
    const CustomCourse* const course = custom_chosen();
    if (preview && pane_shows(preview))
    {
        draw_custom_box(&s_courses, preview->global_bounds, shown * preview->color_alpha / 0xFF,
                      scene->flip <= FLIP_REST, !course || !course->no_image);
    }
}

void draw_course_page(SceneCourseSelect* const scene)
{
    J2DScreen* const screen = scene->screen;
    const J2DPane* const panel = screen ? pane_search(screen, TAG_PANEL) : 0;
    if (panel && pane_shows(panel))
    {
        const float* const bounds = panel->global_bounds;
        const unsigned int alpha = panel->color_alpha;
        const float in = list_in(scene);
        set_port(scene->ortho);
        ++s_rainbow_frame;
        if (cup_list_rows_show(scene))
        {
            const float* const parts = pane_search(screen, TAG_COURSE_PARTS)->global_bounds;
            draw_list_rows(&s_courses, parts[0], parts[1], alpha);
        }
        if (in > 0.5f)
        {
            draw_course_list(alpha * (2 * in - 1));
            draw_custom_preview(scene, alpha * (2 * in - 1));
        }
        else
        {
            char numbered[PAGE_NAME];
            const char* const name = custom_page ? custom_page_name(custom_page - 1, 0, whole_cups(), numbered)
                                                 : ORIGINAL_PAGE;
            draw_page_label((bounds[0] + bounds[2]) / 2, COURSE_LABEL_Y, alpha * (1 - 2 * in), cup_pages(), name);
        }
        // X does nothing while an OK? is up
        if (scene->mode == 2 && scene->state != 2)
        {
            draw_view_hint(in > 0.5f ? "CUPS" : "LIST", alpha);
        }
        if (in == 0)
        {
            draw_cup_names(scene);
            if (custom_page)
            {
                draw_custom_preview(scene, alpha);
            }
            draw_preview_info(scene);
            draw_cup_arrow(scene, alpha);
        }
    }
}

// courseselect.arc has the game's previews. A custom course's preview comes from its package into its slot's picture,
// and the game's is read back from courseselect.arc on the disc. A custom course without one keeps the picture under
// draw_custom_box.
static void show_cup_read(const SceneCourseSelect* const scene, const int course)
{
    const int custom = course - CUSTOM_READ;
    const int slot = custom >= 0 ? screen_place(scene) : course;
    char* const picture = select_picture(scene, SceneCourseSelect__mCourseData[slot].preview);
    if (custom >= 0)
    {
        s_read_to[PAGE_MARK] = CUSTOM_MARK + custom;
    }
    if (custom >= 0 && s_custom_courses[custom].no_image)
    {
        picture[PAGE_MARK] = CUSTOM_MARK + custom;
        return;
    }
    show_read(picture, PREVIEW_SIZE);
}

// On the list the frame's pattern follows the tab instead of the cup. A custom cup from a folder has the folder's name.
static void set_frame_look(SceneCourseSelect* const scene)
{
    const CustomCup* const cup = list_on(scene) ? 0 : page_cup(SceneCourseSelect__mCup);
    if (cup && cup->name[0])
    {
        const ResTIMG* const name = title_label(&s_courses, MOST_TABS + (cup - s_custom_cups), cup->name);
        scene->cup_name->vtable->change_texture(scene->cup_name, name, 0);
    }
    if (list_on(scene))
    {
        const int look = s_courses.tab == s_courses.tabs - 1 ? CUPS - 1 : s_courses.tab % (CUPS - 1);
        const char* const pattern = SceneCourseSelect__mFramePatterns[look];
        JUTTexture__storeTIMG(scene->frame_pattern, (ResTIMG*)select_picture(scene, pattern), 0);
        scene->frame_color = look;
        const ResTIMG* const title = list_title(&s_courses);
        scene->cup_name->vtable->change_texture(scene->cup_name, title, 0);
    }
}

// A CUSTOM page with a cup that has an icon, whose icons aren't read yet
static bool icons_wanted(void)
{
    for (int place = 0; custom_page && s_icons_page != custom_page && place < PAGE_CUPS; ++place)
    {
        const CustomCup* const cup = page_cup(place);
        if (cup && cup->icon)
        {
            return 1;
        }
    }
    return 0;
}

// The icons of a CUSTOM page's cups, the game's for the rest. A cup whose icon isn't read yet shows none.
static void show_cup_icons(void)
{
    const bool read = custom_page && s_icons_page == custom_page;
    if (read && s_icons_waiting)
    {
        GXDrawDone();  // the previous frame may still be drawing the old ones
        for (int place = 0; place < PAGE_CUPS; ++place)
        {
            char* const icon = s_cup_icons + place * CUP_ICON_SIZE;
            if (s_icons_whole_read >> place & 1 && s_cup_pictures[place])
            {
                __builtin_memcpy(icon, s_picture_work + place * CUP_ICON_SIZE, CUP_ICON_SIZE);
                // With the game's own header, so it is drawn as the game's are
                __builtin_memcpy(icon, s_game_icons[place], BTI_HEADER);
                DCFlushRange(icon, CUP_ICON_SIZE);
            }
        }
        GXInvalidateTexAll();
        s_icons_waiting = 0;
    }
    for (int place = 0; place < CUPS; ++place)
    {
        J2DPicture* const picture = s_cup_pictures[place];
        const CustomCup* const cup = place < PAGE_CUPS ? page_cup(place) : 0;
        if (!picture)
        {
            continue;
        }
        const bool own = read && s_icons_whole_read >> place & 1;
        picture->visible = read || !cup || !cup->icon;
        picture->vtable->change_texture(picture, own ? (const ResTIMG*)(s_cup_icons + place * CUP_ICON_SIZE)
                                                     : s_game_icons[place], 0);
    }
}

// A page's cup icons are read after its preview, all in one go into s_picture_work, and shown with its names
static void icons_start(void)
{
    s_icons_reading = custom_page;
    if (!custom_icons_start((char*)s_picture_work, custom_page - 1, whole_cups()))
    {
        s_icons_page = custom_page;
        s_icons_whole_read = 0;
        s_icons_waiting = 1;
    }
}

// While a preview or the cups' icons are being read the animation holds on its edge, before setTexture would show the
// old picture. Not in LAN play, where the screen takes input only at rest and every console has to take it together.
static void go_on_reading(SceneCourseSelect* const scene)
{
    aim_custom(scene);
    if ((s_reading || (icons_wanted() && scene->scene_state == 1)) && scene->flip == FLIP_MIDDLE && !lan_scene)
    {
        scene->flip = FLIP_MIDDLE - 1;
    }
    if (read_busy())
    {
        return;
    }
    const int course = read_finished();
    if (course == ICONS_READ)
    {
        s_icons_page = s_icons_reading;
        s_icons_whole_read = s_icons_whole;
        s_icons_waiting = 1;
    }
    else if (course >= 0 && course == wanted_read(scene))
    {
        show_cup_read(scene, course);
    }
    if (s_icons_waiting && s_icons_page != custom_page)
    {
        s_icons_waiting = 0;
        s_icons_page = -1;
    }
    // Outside a page turn at once
    if (s_icons_waiting && (scene->flip < FLIP_START || scene->flip > FLIP_MIDDLE))
    {
        show_cup_icons();
    }
    const int wanted = wanted_read(scene);
    if (scene->scene_state != 1)
    {
        return;
    }
    // s_picture_work keeps the icons until they show
    if (wanted >= CUSTOM_READ && !s_icons_waiting)
    {
        custom_preview_start(s_read_preview, wanted - CUSTOM_READ, PREVIEW_WIDTH, PREVIEW_HEIGHT);
    }
    else if (wanted >= 0 && wanted < CUSTOM_READ)
    {
        read_start(COURSE_SELECT_FILE, s_read_preview, wanted, PREVIEW_SIZE, course_preview_at(scene, wanted));
    }
    // Also when the preview's read couldn't start, so the page goes on turning
    if (!s_reading && !s_icons_waiting && icons_wanted())
    {
        icons_start();
    }
}

static void cup_list_arrive(SceneCourseSelect* const scene)
{
    if (list_arrive(&s_courses, s_courses.on || scene->flip > FLIP_MIDDLE || scene->flip == FLIP_REST) && s_courses.on)
    {
        set_frame_look(scene);
    }
}

void course_select_after(SceneCourseSelect* const scene)
{
    go_on_reading(scene);
    cup_list_arrive(scene);
    list_place(scene);
}

// Allocates from the scene's heap. A and B do nothing until a read is done, and no read starts once the screen is
// gone, so no read writes into freed memory.
ENTRY_HOOK(0x80169574, 0x9421FFD0, SceneCourseSelect__SceneCourseSelect, course_select_new_ex)  // stwu r1,-0x30(r1)
SceneCourseSelect* course_select_new_ex(SceneCourseSelect* const scene, void* const archive, void* const heap)
{
    font_load(heap);
    s_read_preview = operator_new(PREVIEW_SIZE, heap, 32);
    s_picture_work = operator_new(PICTURE_MOST, heap, 32);
    s_courses.labels = operator_new((ROW_LABELS + 1) * LABEL_SIZE, heap, 32);
    s_courses.items = operator_new(list_room(&s_courses), heap, 4);
    s_cup_icons = operator_new(PAGE_CUPS * CUP_ICON_SIZE, heap, 32);
    s_icons_page = -1;
    __builtin_memset(s_cup_pictures, 0, sizeof(s_cup_pictures));
    list_build(&s_courses, 0);
    SceneCourseSelect__SceneCourseSelect(scene, archive, heap);
    list_labels_ready(&s_courses, select_picture(scene, SceneCourseSelect__mCourseData[0].name));
    for (int i = 0; i < CUP_COURSES; ++i)
    {
        s_cup_row_panes[i] = pane_search(scene->screen, TAG_COURSE_ROW + i);
    }
    s_window = pane_search(scene->screen, TAG_PANEL);
    s_window_back = pane_search(scene->screen, TAG_FRAME_BACK);
    s_preview_panes = pane_search(scene->screen, TAG_PREVIEW);
    s_cup_header = pane_search(scene->screen, TAG_CUP_HEADER);
    s_cup_header_parts[0] = pane_search(scene->screen, TAG_CUP_HEADER_LEFT);
    s_cup_header_parts[1] = pane_search(scene->screen, TAG_CUP_HEADER_RIGHT);
    s_cup_header_parts[2] = (J2DPane*)scene->cup_name;
    for (int cup = 0; cup < CUPS; ++cup)
    {
        J2DScreen* const screen = scene->cup_screens[cup];
        J2DPicture* const picture = screen ? (J2DPicture*)pane_search(screen, TAG_CUP_PICTURE + cup) : 0;
        const JUTTexture* const texture = picture ? picture->vtable->get_texture(picture, 0) : 0;
        s_game_icons[cup] = texture ? texture->image : 0;
        s_cup_pictures[cup] = s_game_icons[cup] ? picture : 0;
    }
    s_list_grown = 0;
    read_finished();  // an earlier read that finished unseen
    return scene;
}

VTABLE_HOOK(0x8034B7F4, SceneCourseSelect__init, course_select_init_ex)  // its vtable +0xC
void course_select_init_ex(SceneCourseSelect* const scene)
{
    // The custom courses for a race or a Time Trial, in LAN play those on CUSTOM pages (list.c)
    list_build(&s_courses, (gRaceInfo.mode == VERSUS_RACE || gRaceInfo.mode == TIME_ATTACK) && custom_here());
    const bool kept = list_on(scene) && custom_course && custom_chosen()->slot < RACE_COURSES;
    custom_course = kept ? custom_course : 0;
    if (s_page_of_stages || custom_page >= cup_pages())
    {
        set_page(0);
        s_page_of_stages = 0;
    }
    s_icons_page = -1;
    s_icons_waiting = 0;
    SceneCourseSelect__init(scene);
    s_cup_count = scene->cup_count;
    s_course_loads = 0;
    list_reset(&s_courses);
    random_hint_start();
    if (list_on(scene))
    {
        scene->state = 1;
        scene->best_frame = BEST_SHOWN;
    }
}

// Every path to the screen goes through setTexture. A preview not loaded yet means a new archive, while the screen is
// still dark, so it's read on the spot.
ENTRY_HOOK(0x8016BD68, 0x9421FFB0, SceneCourseSelect__setTexture, course_previews_ex)  // stwu r1,-0x50(r1)
void course_previews_ex(SceneCourseSelect* const scene)
{
    if (list_on(scene))
    {
        list_find(&s_courses, screen_course());
        list_to_screen();
    }
    aim_custom(scene);
    // A custom course's preview comes on the lo task, through go_on_reading
    const int wanted = s_reading ? -1 : wanted_read(scene);
    const bool disc = wanted >= 0 && wanted < CUSTOM_READ;
    if (disc && disc_read(COURSE_SELECT_FILE, s_read_preview, PREVIEW_SIZE, course_preview_at(scene, wanted)))
    {
        s_read_to = s_read_preview;
        show_cup_read(scene, wanted);
    }
    if (!list_on(scene))
    {
        print_cup_names(scene);
    }
    SceneCourseSelect__setTexture(scene);
    set_frame_look(scene);
    show_cup_icons();
}

// In SceneCourseSelect::course, a new page starts the move animation, which swaps in its names and preview halfway
CALL_HOOK(0x8016B110, SceneCourseSelect__calcAnm, course_select_anm_ex)
void course_select_anm_ex(SceneCourseSelect* scene)
{
    if (list_on(scene))
    {
        SceneCourseSelect__calcAnm(scene);
        return;
    }
    const int wrapped = went_round(SceneCourseSelect__mCup, scene->roulette);
    const int round = wrapped ? wrapped : lone_cup_round(scene);
    const int step = page_step();

    if (round)
    {
        turn_to(custom_page + round, cup_pages());
    }
    fit_course();
    SceneCourseSelect__calcAnm(scene);
    if (step && !round && list_in(scene) == 0)
    {
        turn_to(custom_page + step, cup_pages());
        scene->flip = FLIP_START;
    }
}
