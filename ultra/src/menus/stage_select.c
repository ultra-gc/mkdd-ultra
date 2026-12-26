// Adds pages to the battle stage select, and the stage list that X or Y opens (list.c)

#define TAG_STAGES 0x4E536C4D6170ULL    // "NSlMap": the stages and their header in SelectMapLayout.blo
#define STAGES_LABEL_X 418              // the page label right of the stages header
#define STAGES_LABEL_Y 82
#define MAP_OPENING 16
#define STAGE_LIST_ROWS_X 446           // rows right and preview left, unlike the races
#define STAGE_PREVIEW_X 164
#define STAGE_PREVIEW_TOP 163           // its border level with the cursor on the first row
#define STAGE_PREVIEW_WIDTH 244
#define STAGE_PREVIEW_HEIGHT 172
#define STAGE_BOX "selcourse_pict_box1.bti"  // the stage pictures' border (WMap)
#define STAGE_BOX_CORNER 8              // of its texture
#define STAGE_BOX_SIZE 10               // bigger, as the preview is
#define STAGE_BOX_OVER 5                // past the preview
#define STAGE_BOX_COLOR 0x00D9E2FF      // measured on the game's
#define STAGE_PAGE_Y 347
#define STAGE_PAGE_SIZE 14
#define STAGE_TITLE_Y 126               // as on the course list
#define STAGE_TITLE_WIDTH 256
#define STAGE_TITLE_HEIGHT 32
#define STAGE_LINE_Y 139                // level with and as thick as the header line (SubLine)
#define STAGE_LINE_HALF 145
#define STAGE_LINE_HEIGHT 4
#define HEADER_RIGHT 31                 // the header, in line with the title
#define HEADER_DOWN_ON_LIST 46
#define OK_ON_LIST_X (-325)             // the OK? under the preview on the list, as the tabs take its place
#define OK_ON_LIST_Y 306
#define CURSOR_OVER 10                  // the cursor past the ends of a row
#define CURSOR_HALF 18
#define CURSOR_LIGHT 40                 // how far it breathes toward white, out of 255
#define TAG_SUB_LINE 0x5375624C696E65ULL  // "SubLine", "SubM" and "BtlPict", the stages header
#define TAG_SUB_NAME 0x5375624DULL
#define TAG_SUB_PICTURE 0x42746C50696374ULL
#define TAG_OK 0x4F4B5F77623131ULL      // "OK_wb11"

typedef struct
{
    int id;
    const char* preview;
    const char* name;
} MapData;

extern const MapData SceneMapSelect__mMapData[STAGES];

static const ListData STAGE_LIST = {STAGE_TABS, STAGE_TAB_NAMES, STAGE_TAB_TITLES, STAGE_TAB_SIZES,
                                    &STAGE_TAB_COURSES[0][0], sizeof(STAGE_TAB_COURSES[0]), STAGES, RACE_COURSES,
                                    COURSE_LABEL_Y, STAGE_LIST_ROWS_X, "CUSTOM STAGES", "NO STAGES YET", "ADD STAGES"};
static List s_stages STATE = {.data = &STAGE_LIST,
                              .since = {LONG_AGO, LONG_AGO, LONG_AGO, LONG_AGO, LONG_AGO, LONG_AGO}};
#define ROW_TRIED (1 << STAGES)         // in s_stage_pictured: the page's row of previews was read
#define STAGE_ROW ((STAGES - 1) * PREVIEW_SLOT + STAGE_PREVIEW_SIZE)
static char* s_stage_row STATE;         // STAGE_ROW bytes for a row of a page's previews
static char* s_stage_read STATE;        // one preview, at the start of s_stage_row; s_picture_work is at its end
static void* s_stage_archive STATE;     // mapselect.arc, read whole
static int s_preview_shown STATE;       // the last one loaded
#define LIST_MARK 0xFE                  // a picture's PAGE_MARK when the list put a custom stage's there
static int s_list_custom STATE;         // the custom stage whose preview the list put there, plus 1
static int s_stage_pictured STATE;      // a bit for each place of a CUSTOM page whose package was asked for its picture
static bool s_sets_faded STATE;
static J2DPane* s_header_panes[3] STATE;
static J2DPane* s_ok_pane STATE;
static float s_header_homes[3][2] STATE;
static float s_ok_home[2] STATE;

static char* stage_preview(const int stage)
{
    return JKRFileLoader__getGlbResource(SceneMapSelect__mMapData[stage].preview, 0);
}

// Where the game's own preview of a stage is in mapselect.arc
static int stage_preview_at(const int stage)
{
    return archive_offset(s_stage_archive, stage_preview(stage));
}

// The game's own page, then the CUSTOM ones for a battle on its own
static bool custom_stages_on(void)
{
    return BATTLE_MODE(gRaceInfo.mode) && custom_here() && s_custom_ready;
}

static int stage_pages(void)
{
    int pages = 1;
    while (custom_stages_on() && custom_page_stage(pages - 1, 0) >= 0)
    {
        ++pages;
    }
    return pages;
}

// The custom stage in a place of a CUSTOM page, or -1
static int place_stage(const int place)
{
    return custom_page ? custom_page_stage(custom_page - 1, place) : -1;
}

// The CUSTOM page a custom stage is on, or -1
static int stage_page_of(const int custom)
{
    for (int page = 0; custom_page_stage(page, 0) >= 0; ++page)
    {
        for (int place = 0; place < STAGES; ++place)
        {
            if (custom_page_stage(page, place) == custom)
            {
                return page;
            }
        }
    }
    return -1;
}

// To the CUSTOM page a custom stage is on, with the cursor on it
static void stage_to_custom(SceneMapSelect* const scene, const int custom)
{
    for (int page = 0; custom_page_stage(page, 0) >= 0; ++page)
    {
        for (int place = 0; place < STAGES; ++place)
        {
            if (custom_page_stage(page, place) == custom)
            {
                set_page(1 + page);
                custom_course = custom + 1;
                scene->stage = place;
                return;
            }
        }
    }
}

// The game takes a CUSTOM page's stages for its own six, so where it loads one, this loads the custom stage in that
// place, as the stage it replaces. In LAN play it only notes the place, since NetGateApp loads the stage.
CALL_HOOK(0x801746E8, ResMgr__loadCourseData, stage_course_ex)  // in SceneMapSelect::map, the sixth with Z held
CALL_HOOK(0x80174708, ResMgr__loadCourseData, stage_course_ex)  // the picked stage
void stage_course_ex(int id, const int order)
{
    for (int place = 0; (custom_page || lan_scene) && place < STAGES; ++place)
    {
        if (SceneMapSelect__mMapData[place].id == id)
        {
            if (lan_scene)
            {
                lan_place = place;
                // On the game's page the custom stage the list picked, if it plays here
                const bool listed = custom_course && s_custom_courses[custom_course - 1].slot == RACE_COURSES + place;
                lan_custom = custom_page ? place_stage(place) : listed ? custom_course - 1 : -1;
                return;
            }
            const int custom = place_stage(place);
            custom_course = custom + 1;
            id = custom >= 0 ? COURSE_IDS[s_custom_courses[custom].slot] : id;
            break;
        }
    }
    ResMgr__loadCourseData(id, order);
}

static int stage_item(const SceneMapSelect* const scene)
{
    return list_custom_help(&s_stages) ? CUSTOM_HELP
           : custom_course              ? CUSTOM_ITEM + custom_course - 1
                                      : scene->stage;
}

// A custom stage plays in the slot it replaces, from the game's own page. The CUSTOM tab's last row leaves the
// screen on the stage before.
static void stage_list_to_screen(SceneMapSelect* const scene)
{
    const int item = list_item(&s_stages);
    const int custom = item >= CUSTOM_ITEM && item != CUSTOM_HELP ? item - CUSTOM_ITEM : -1;

    if (item == CUSTOM_HELP)
    {
        custom_course = 0;
        return;
    }
    if (custom_page)
    {
        set_page(0);
    }
    custom_course = custom + 1;
    scene->stage = custom >= 0 ? s_custom_courses[custom].slot - RACE_COURSES : item;
}

// How many stages the CUSTOM page has if they are consecutive files of one pak, as a pack's stages from its ini are;
// 0 if they aren't
static int stages_in_row(void)
{
    const CustomCourse* const first = place_stage(0) >= 0 ? &s_custom_courses[place_stage(0)] : 0;
    int count = 0;
    for (; count < STAGES && place_stage(count) >= 0; ++count)
    {
        const CustomCourse* const stage = &s_custom_courses[place_stage(count)];
        if (!first->source || stage->source != first->source || stage->index != first->index + count)
        {
            return 0;
        }
    }
    return count;
}

// A row's previews come in one read and show together. False once that is done.
static bool row_stage_pictures(const int read)
{
    const int count = s_stage_pictured & ROW_TRIED ? 0 : stages_in_row();
    if (!count)
    {
        return 0;
    }
    if (read != ROW_READ + place_stage(0))
    {
        custom_previews_start(s_stage_row, place_stage(0), count, STAGE_PREVIEW_SIZE);
        return 1;
    }
    s_stage_pictured |= ROW_TRIED;
    for (int i = 0; i < count; ++i)
    {
        char* const picture = stage_preview(i);
        s_read_to = custom_previews_slot(s_stage_row, i, place_stage(i), STAGE_PICTURE_WIDTH, STAGE_PICTURE_HEIGHT);
        if (picture && s_read_to)
        {
            s_stage_pictured |= 1 << i;
            s_read_to[PAGE_MARK] = picture[PAGE_MARK];
            show_read(picture, STAGE_PREVIEW_SIZE);
        }
    }
    return 0;
}

// The CUSTOM page's pictures the row didn't bring are read from the packages one at a time. They stay black until
// then, or for good for a package without one.
static void custom_stage_pictures(const int read)
{
    if (row_stage_pictures(read))
    {
        return;
    }
    for (int i = 0; i < STAGES; ++i)
    {
        const int custom = place_stage(i);
        char* const picture = stage_preview(i);
        if (custom < 0 || !picture || s_stage_pictured & 1 << i)
        {
            continue;
        }
        if (read != CUSTOM_READ + custom)
        {
            custom_preview_start(s_stage_read, custom, STAGE_PICTURE_WIDTH, STAGE_PICTURE_HEIGHT);
            return;
        }
        s_stage_pictured |= 1 << i;
        if (!s_custom_courses[custom].no_image)
        {
            s_read_to[PAGE_MARK] = picture[PAGE_MARK];
            show_read(picture, STAGE_PREVIEW_SIZE);
        }
    }
}

// Reads the preview the list shows. The rest of the page loads when the list closes.
static void stage_go_on_reading(const SceneMapSelect* const scene)
{
    if (read_busy())
    {
        return;
    }
    const int read = read_finished();
    if (custom_page && !s_stages.on)
    {
        custom_stage_pictures(read);
        return;
    }
    // A read still finishes after X closed the list, or A and B would stay blocked on it
    if (!s_stages.on)
    {
        return;
    }
    const int item = stage_item(scene);
    if (item == CUSTOM_HELP)
    {
        return;
    }
    // A custom stage's goes over the picture of the stage it plays as
    if (item >= CUSTOM_ITEM)
    {
        const int custom = item - CUSTOM_ITEM;
        if (read == CUSTOM_READ + custom)
        {
            if (!s_custom_courses[custom].no_image)
            {
                s_read_to[PAGE_MARK] = LIST_MARK;
                show_read(stage_preview(scene->stage), STAGE_PREVIEW_SIZE);
                s_preview_shown = scene->stage;
            }
            s_list_custom = custom + 1;
        }
        else if (s_list_custom != custom + 1)
        {
            custom_preview_start(s_stage_read, custom, STAGE_PICTURE_WIDTH, STAGE_PICTURE_HEIGHT);
        }
        return;
    }
    s_list_custom = 0;
    if (read == item)
    {
        show_read(stage_preview(scene->stage), STAGE_PREVIEW_SIZE);
    }
    if (!stage_preview(scene->stage)[PAGE_MARK])
    {
        s_preview_shown = scene->stage;
    }
    else
    {
        read_start(STAGE_SELECT_FILE, s_stage_read, item, STAGE_PREVIEW_SIZE, stage_preview_at(item));
    }
}

static void print_stage_names(void* const archive)
{
    for (int i = 0; i < COUNT(SceneMapSelect__mMapData); ++i)
    {
        char* const picture = JKRFileLoader__getGlbResource(SceneMapSelect__mMapData[i].name, archive);
        const int custom = place_stage(i);
        if (custom >= 0)
        {
            print_name(picture, CUSTOM_MARK + custom, &s_custom_names[custom]);
        }
        else
        {
            print_course(picture, RACE_COURSES + i);
        }
    }
}

// The stage previews are small enough to read on the spot. A custom stage's comes later (custom_stage_pictures).
static void load_previews()
{
    const int page = custom_page;
    char* previews[STAGES];
    bool stale = 0;

    for (int i = 0; i < STAGES; ++i)
    {
        previews[i] = stage_preview(i);
        // DVD reads need 32-byte aligned addresses
        if (!previews[i] || (int)previews[i] & 31)
        {
            return;
        }
        stale |= previews[i][PAGE_MARK] != page;
    }
    if (!stale)
    {
        return;
    }

    GXDrawDone();  // the previous frame may still be drawing the old ones
    for (int i = 0; i < STAGES; ++i)
    {
        if (custom_page)
        {
            __builtin_memset(previews[i] + BTI_HEADER, 0, STAGE_PREVIEW_SIZE - BTI_HEADER);
            previews[i][PAGE_MARK] = page;
            DCFlushRange(previews[i], STAGE_PREVIEW_SIZE);
            s_stage_pictured = 0;
        }
        else if (!disc_read(STAGE_SELECT_FILE, previews[i], STAGE_PREVIEW_SIZE, stage_preview_at(i)))
        {
            previews[i][PAGE_MARK] = -1;  // read it again next time
        }
    }
    GXInvalidateTexAll();
}

ENTRY_HOOK(0x8017398C, 0x9421FFD0, SceneMapSelect__reset, stage_previews_ex)  // stwu r1,-0x30(r1)
void stage_previews_ex(SceneMapSelect* const scene)
{
    load_previews();
    print_stage_names(0);
    SceneMapSelect__reset(scene);
}

static void stage_page_comes(SceneMapSelect* const scene)
{
    stage_previews_ex(scene);
    for (int i = 0; i < MAP_OPENING; ++i)
    {
        scene->frame = i;
        SceneMapSelect__map_init(scene);
    }
}

// The game handles A and B, and gets the random stage as an A. L and R never reach it.
static void stage_list_input(SceneMapSelect* const scene)
{
    KartGamePad* const pad = gpaGamePad[0];
    const int step = page_step();
    const unsigned int repeat = pad->repeat;

    pad->repeat = 0;
    if (scene->scene_state == 1 && !scene->picked && s_stages.since.viewed >= OPEN_FRAMES &&
        list_input(&s_stages, pad, step, repeat, 1, 1))
    {
        stage_list_to_screen(scene);
    }
    pad->buttons &= ~(PAD_L | PAD_R);
    // Nothing to battle on the CUSTOM tab's last row
    if (list_custom_help(&s_stages))
    {
        pad->trigger &= ~PAD_A;
    }
}

void stage_select_frame(SceneMapSelect* const scene)
{
    KartGamePad* const pad = gpaGamePad[0];

    page_step_frame();
    // On a CUSTOM page custom_course follows the cursor, as on the list
    if (custom_page && !s_stages.on)
    {
        custom_course = place_stage(scene->stage) + 1;
    }
    s_select_cursor = scene->stage;
    random_hint_frame(!scene->picked && !scene->roulette && !s_stages.roll);
    list_hold_pad(&s_stages, pad);
    if (pad->trigger & (PAD_X | PAD_Y) && scene->scene_state == 1 && !scene->picked && !scene->ok_frame &&
        !scene->roulette && !s_stages.roll)
    {
        list_switch(&s_stages, stage_item(scene));
        random_hint_start();
        pad->buttons &= ~(PAD_L | PAD_R);   // the game would start its roulette under the list
        s_preview_shown = scene->stage;
        if (!s_stages.on)
        {
            const int custom = custom_course - 1;
            custom_course = 0;
            if (custom >= 0)
            {
                stage_to_custom(scene, custom);
            }
            stage_page_comes(scene);
        }
    }
    else if (s_stages.on)
    {
        stage_list_input(scene);
    }
}

static void pane_from_home(J2DPane* const pane, const float* const home, const float x, const float y)
{
    pane->offset[0] = home[0] + x;
    pane->offset[1] = home[1] + y;
    pane->vtable->calc_mtx(pane);
}

static void place_stage_header(const float in)
{
    const bool on_list = in > 0.5f;
    for (int i = 0; i < COUNT(s_header_panes); ++i)
    {
        J2DPane* const pane = s_header_panes[i];
        pane->vtable->set_alpha(pane, 0xFF * (on_list ? 2 * in - 1 : 1 - 2 * in));
        pane_from_home(pane, s_header_homes[i], on_list && i ? HEADER_RIGHT : 0, on_list ? HEADER_DOWN_ON_LIST : 0);
    }
    pane_from_home(s_ok_pane, s_ok_home, on_list ? OK_ON_LIST_X : 0, on_list ? OK_ON_LIST_Y : 0);
}

void stage_select_after(SceneMapSelect* const scene)
{
    const float in = list_shown(&s_stages, s_stages.on);

    stage_go_on_reading(scene);
    list_arrive(&s_stages, 1);
    list_frame_done(&s_stages);
    // A CUSTOM page shows the stages it has
    if (in > 0 || s_sets_faded || custom_page)
    {
        for (int i = 0; i < scene->set_count; ++i)
        {
            J2DScreen* const set = scene->sets[i];
            const bool there = !custom_page || place_stage(i) >= 0;
            set->scale[0] = set->scale[1] = there && in < 0.5f ? 1 - 2 * in : 0;
            set->vtable->calc_mtx(set);
        }
        place_stage_header(in);
        s_sets_faded = in > 0 || custom_page;
    }
}

void draw_stage_screen(SceneMapSelect* const scene)
{
    const int sets = scene->set_count;

    scene->set_count = list_shown(&s_stages, s_stages.on) < 0.5f ? sets : 0;
    SceneMapSelect__draw(scene);
    scene->set_count = sets;
}

// The list doesn't belong to a page
void stage_background(const SceneMapSelect* const scene)
{
    const J2DPane* const stages = scene->screen ? pane_search(scene->screen, TAG_STAGES) : 0;
    set_page_background(s_stages.on ? 0 : custom_page, stages && pane_shows(stages) ? stages->color_alpha : 0);
}

// This screen has no cursor of its own, so the list's is the stage pictures' border
static void draw_list_cursor(const List* const list, const unsigned int alpha)
{
    if (!list->on_tabs && (!list->waiting || list->since.tabbed != LONG_AGO))
    {
        const int x = list->data->rows_x, y = list_cursor_y(list);
        const unsigned int color = mixed(STAGE_BOX_COLOR, WHITE, breath(list->breath) * CURSOR_LIGHT, 0xFF);
        draw_quarter_window(STAGE_BOX, STAGE_BOX_CORNER, STAGE_BOX_SIZE, x - COURSE_ROW_WIDTH / 2 - CURSOR_OVER,
                            y - CURSOR_HALF, x + COURSE_ROW_WIDTH / 2 + CURSOR_OVER, y + CURSOR_HALF, CLEAR,
                            faded(color, alpha));
    }
}

static void draw_title_line(const unsigned int alpha)
{
    const ResTIMG* const white = image_named("white.bti");
    if (white)
    {
        const int middle = STAGE_LIST_ROWS_X, y = STAGE_LINE_Y;
        J2DPicture* const line = picture(white, CLEAR, WHITE, WHITE, WHITE);
        const unsigned int gone = faded(WHITE, 0), full = faded(WHITE, alpha);
        line->corners[0] = line->corners[2] = gone;
        line->corners[1] = line->corners[3] = full;
        draw_part(line, middle - STAGE_LINE_HALF, y, middle, y + STAGE_LINE_HEIGHT, 0, 0, 1, 1);
        line->corners[0] = line->corners[2] = full;
        line->corners[1] = line->corners[3] = gone;
        draw_part(line, middle, y, middle + STAGE_LINE_HALF, y + STAGE_LINE_HEIGHT, 0, 0, 1, 1);
    }
}

static void draw_stage_preview(const unsigned int alpha)
{
    const int x0 = STAGE_PREVIEW_X - STAGE_PREVIEW_WIDTH / 2, x1 = x0 + STAGE_PREVIEW_WIDTH;
    const int y0 = STAGE_PREVIEW_TOP, y1 = y0 + STAGE_PREVIEW_HEIGHT;
    const float turned = list_turned(&s_stages);
    const unsigned int color = faded(WHITE, alpha);
    float bounds[4];

    draw_part(picture((const ResTIMG*)stage_preview(s_preview_shown), CLEAR, WHITE, color, color), x0, y0, x1, y1,
              0, 0, 1, 1);
    draw_quarter_window(STAGE_BOX, STAGE_BOX_CORNER, STAGE_BOX_SIZE, x0 - STAGE_BOX_OVER, y0 - STAGE_BOX_OVER,
                        x1 + STAGE_BOX_OVER, y1 + STAGE_BOX_OVER, CLEAR, faded(STAGE_BOX_COLOR, alpha));
    const float box[] = {x0, y0, x1, y1};
    const int item = list_item(&s_stages);
    const CustomCourse* const course = item >= CUSTOM_ITEM && item != CUSTOM_HELP
                                           ? &s_custom_courses[item - CUSTOM_ITEM] : 0;
    static int named STATE;
    static char numbered[PAGE_NAME] STATE;
    static const char* page STATE;
    if (course && named != item)
    {
        const int on = stage_page_of(item - CUSTOM_ITEM);
        named = item;
        page = on >= 0 ? custom_page_name(on, 1, 0, numbered) : "CUSTOM";
    }
    draw_custom_box(&s_stages, box, alpha, 1, course && !course->no_image);
    if (item == CUSTOM_HELP)
    {
        draw_middle(STAGE_PREVIEW_X, STAGE_PAGE_Y, STAGE_PAGE_SIZE, STAGE_LIST.custom_title,
                    faded(LIGHT_GOLD, alpha * turned), faded(DARK_GOLD, alpha * turned));
    }
    else
    {
        draw_page_chip(STAGE_PREVIEW_X, STAGE_PAGE_Y + (STAGE_PAGE_SIZE - PAGE_CHIP_HEIGHT) / 2,
                       course ? page : ORIGINAL_PAGE, alpha * turned);
    }
    if (s_stages.title_printed >= 0 || !s_stages.waiting)
    {
        draw_row_label(list_title(&s_stages), STAGE_LIST_ROWS_X, STAGE_TITLE_Y, STAGE_TITLE_WIDTH, STAGE_TITLE_HEIGHT,
                       WHITE, alpha * turned, bounds);
    }
    draw_title_line(alpha);
}

void draw_stage_page(SceneMapSelect* const scene)
{
    J2DScreen* const screen = scene->screen;
    const J2DPane* const stages = screen ? pane_search(screen, TAG_STAGES) : 0;
    if (stages && pane_shows(stages))
    {
        const float* const bounds = stages->global_bounds;
        const unsigned int alpha = stages->color_alpha;
        const float in = list_shown(&s_stages, s_stages.on);
        set_port(scene->ortho);
        ++s_rainbow_frame;
        if (in > 0.5f)
        {
            const unsigned int shown = alpha * (2 * in - 1);
            draw_list_tabs(&s_stages, shown);
            draw_list_cursor(&s_stages, shown);
            draw_stage_preview(shown);
            draw_list_arrows(&s_stages, shown);
        }
        else if (!scene->picked)
        {
            char numbered[PAGE_NAME];
            const char* const name = custom_page ? custom_page_name(custom_page - 1, 1, 0, numbered)
                                                 : ORIGINAL_PAGE;
            draw_page_label(bounds[0] + STAGES_LABEL_X, bounds[1] + STAGES_LABEL_Y, alpha * (1 - 2 * in),
                            stage_pages(), name);
        }
        if (list_rows_show(&s_stages, s_stages.on))
        {
            draw_list_rows(&s_stages, bounds[0], bounds[1], alpha);
        }
        if (!scene->picked)
        {
            draw_view_hint(in > 0.5f ? "PICTURES" : "LIST", alpha);
        }
    }
}

// Allocates from the scene's heap, which lives as long as the scene
ENTRY_HOOK(0x80173524, 0x9421FFB0, SceneMapSelect__SceneMapSelect, stage_select_new_ex)  // stwu r1,-0x50(r1)
SceneMapSelect* stage_select_new_ex(SceneMapSelect* const scene, void* const archive, void* const heap)
{
    font_load(heap);
    s_stage_archive = archive;
    s_stage_read = s_stage_row = operator_new(STAGE_ROW, heap, 32);
    s_picture_work = (unsigned char*)s_stage_row + STAGE_ROW - PICTURE_MOST;
    s_list_custom = 0;                  // the new scene has the game's own pictures again
    s_stages.labels = operator_new((ROW_LABELS + 1) * LABEL_SIZE, heap, 32);
    s_stages.items = operator_new(list_room(&s_stages), heap, 4);
    list_build(&s_stages, 0);
    SceneMapSelect__SceneMapSelect(scene, archive, heap);
    static const unsigned long long HEADER_TAGS[] = {TAG_SUB_LINE, TAG_SUB_NAME, TAG_SUB_PICTURE};
    for (int i = 0; i < COUNT(s_header_panes); ++i)
    {
        s_header_panes[i] = pane_search(scene->screen, HEADER_TAGS[i]);
        s_header_homes[i][0] = s_header_panes[i]->offset[0];
        s_header_homes[i][1] = s_header_panes[i]->offset[1];
    }
    s_ok_pane = pane_search(scene->screen, TAG_OK);
    s_ok_home[0] = s_ok_pane->offset[0];
    s_ok_home[1] = s_ok_pane->offset[1];
    list_labels_ready(&s_stages, JKRFileLoader__getGlbResource(SceneMapSelect__mMapData[0].name, archive));
    read_finished();  // an earlier read that finished unseen
    return scene;
}

VTABLE_HOOK(0x8034B9EC, SceneMapSelect__init, stage_select_init_ex)  // its vtable +0xC
void stage_select_init_ex(SceneMapSelect* const scene)
{
    // The custom stages for a battle, in LAN play those on CUSTOM pages (list.c). A custom course kept from a race
    // doesn't count.
    list_build(&s_stages, BATTLE_MODE(gRaceInfo.mode) && custom_here());
    const bool kept = custom_stages_on() && custom_course && custom_chosen()->slot >= RACE_COURSES;
    const int custom = kept ? custom_course - 1 : -1;
    // Off the cup select's CUSTOM page. A custom stage a battle was on stays picked on the list, and is on its page
    // again without the list.
    set_page(0);
    s_page_of_stages = 1;
    SceneMapSelect__init(scene);
    custom_course = custom + 1;
    if (custom >= 0 && !s_stages.on)
    {
        stage_to_custom(scene, custom);
    }
    list_reset(&s_stages);
    // Only here, because back from a race the game has just moved the cursor to the last stage
    if (s_stages.on)
    {
        list_find(&s_stages, stage_item(scene));
        s_preview_shown = scene->stage;
    }
    random_hint_start();
}

// In SceneMapSelect::map, as course_select_anm_ex does for the cups. Not once a stage is picked, or the new page's
// opening animation takes the OK? with it.
CALL_HOOK(0x80174614, SceneMapSelect__calcAnm, stage_select_anm_ex)
void stage_select_anm_ex(SceneMapSelect* scene)
{
    if (s_stages.on)
    {
        SceneMapSelect__calcAnm(scene);
        return;
    }
    int round = went_round(scene->stage, scene->roulette);
    const int step = scene->picked ? 0 : page_step();

    SceneMapSelect__calcAnm(scene);
    // Past a CUSTOM page's last stage: the random pick stays on the page, the stick to the right turns it, and
    // up or down leaves the cursor where it was
    if (custom_page && !round && !step && place_stage(scene->stage) < 0)
    {
        if (scene->roulette)
        {
            int stages = 1;
            while (place_stage(stages) >= 0)
            {
                ++stages;
            }
            scene->stage %= stages;
        }
        else if (gpaGamePad[0]->repeat & STICK_RIGHT)
        {
            round = 1;
        }
        else
        {
            scene->stage = s_select_cursor;
        }
    }
    if (round || step)
    {
        turn_to(custom_page + (round ? round : step), stage_pages());
        // The cursor keeps its row on a page with fewer stages
        while (custom_page && scene->stage >= 2 && place_stage(scene->stage) < 0)
        {
            scene->stage -= 2;
        }
        scene->stage = custom_page && place_stage(scene->stage) < 0 ? 0 : scene->stage;
        stage_page_comes(scene);
    }
}
