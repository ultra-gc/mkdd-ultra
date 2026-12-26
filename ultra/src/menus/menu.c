// The Ultra menu behind Z on the title screen and the cup and stage select. LAN play has its own pages (lan.c).

#define STICK_DIRECTION 48  // past this the stick counts as the D-pad
#define REPEAT_DELAY 24     // frames before a held direction repeats
#define REPEAT_EVERY 6
#define MODE_TOP 99         // the game mode card, level with the first pill on the other pages
#define MODE_BOTTOM 171
#define MODE_CORNER 14
#define MODE_MIDDLE 119
#define MODE_ICON 26
#define MODE_SIZE 23
#define MODE_VALUE_WIDTH 150
#define MODE_ABOUT_TOP 135
#define FIRST_ROW 191       // its pill 15 under the card
#define ROW_HEIGHT 30
#define ROW_SIZE 17
#define CHOSEN_SIZE 19
#define ROW_PILL 13         // playerbox01.bti, from the row's middle
#define ROW_PILL_OUT 12     // past the text
#define ROW_ICON 22
#define VALUE_SIZE 15       // between arrows VALUE_WIDTH apart, wider for a long one
#define VALUE_WIDTH 110
#define VALUE_PAD 6
#define ROW_ARROW 21        // beside the chosen value
#define DIM_ARROW 16        // beside the other rows, at their texture's size
#define SCROLL_ARROW 16     // for a list with more rows than fit
#define SCROLL_GAP 2
#define NOT_HERE 0.35f      // a row that doesn't apply in the coming race
#define NOT_HERE_SIZE 10
#define VISIBLE_ROWS ((FOOTER_TOP - FIRST_ROW) / ROW_HEIGHT)  // more rules scroll
#define SUMMARY_LEFT 24
#define SUMMARY_TOP 428
#define SUMMARY_SIZE 13
#define TAB_MIDDLE 74       // the page tabs, under the checkered band
#define TAB_SIZE 16
#define CHOSEN_TAB_SIZE 21
#define TAB_PILL_HALF 15    // with the cursor on the tabs
#define TAB_PILL_OVER 6
#define TABS_ABOUT "Left and right turn the page. L and R do that from any row."
#define HINT_SIZE 13        // L R PAGE
#define HINT_MARGIN 16
#define LIST_LINE 90        // under the tabs
#define LIST_LINE_COLOR 0x3CC8F0A0
#define LIST_FIRST_ROW 104  // the pages without the game mode
#define LIST_ROWS ((FOOTER_TOP - LIST_FIRST_ROW) / ROW_HEIGHT)
#define LONG_FIRST_ROW 120  // below the up arrow
#define LONG_ROWS ((FOOTER_TOP - LONG_FIRST_ROW) / ROW_HEIGHT)
// Menu animation (draw.c)
#define GOLD_FRAMES 6
#define LEFT_FRAMES 5
#define BREATH 6

// As on OPTIONS
static const float VALUE_POPS[] = {1.15f, 1.25f, 1.30f, 1.25f, 1.15f, 1.05f};
static const float ARROW_POPS[] = {1.24f, 1.42f, 1.49f, 1.42f, 1.24f, 1.09f};

// One for the menu, one per kart on the LAN play picks screen
typedef struct
{
    unsigned char moved, changed;   // frames since
    bool changed_right;
    signed char breath;             // below 0 while an arrow pops
} RowMotion;

static void motion_calc(RowMotion* const motion)
{
    count_frames(&motion->moved, 1);
    count_frames(&motion->changed, 1);
    motion->breath = next_breath(motion->breath);
}

static void motion_moved(RowMotion* const motion)
{
    motion->moved = 0;
    motion->changed = LONG_AGO;
    motion->breath = 0;
}

static void motion_changed(RowMotion* const motion, const bool right)
{
    motion->changed = 0;
    motion->changed_right = right;
    motion->breath = -COUNT(ARROW_POPS);
}

typedef struct
{
    const char* name;
    const char* summary;  // at the bottom while the row is on, followed by the value unless it's just on and off
    const char* const* values;
    int count;
    char* choice;
    int where;            // the races it applies in (IN in ultra.h)
    const char* icon;     // from race2d.arc
    unsigned int color;   // tint for the icon's white, 0 for none
    const char* about;
} Row;

// On both the RACE and the BATTLE page, since players look for it on BATTLE in battles. Only the first is in the
// summary.
#define TEAMS_ROW(summary)                                                                                  \
    {"Teams", summary, TEAM_SPLITS, COUNT(TEAM_SPLITS), &rule_teams, IN(VERSUS_RACE) | BATTLES,            \
     "mario_mapicon32.bti", 0,                                                                              \
     "Red against blue! Items spare your own team."}

static const Row RACE_RULES[] = {
    {"Game mode", "", MODES, COUNT(MODES), &rule_game_mode, RACES | BATTLES, "item_kinoko.bti", 0,
     "Left and right pick a game mode. All rules combine with it. Some modes also work in battle."},
    TEAMS_ROW("Teams "),
    {"Laps", "Laps ", LAPS, COUNT(LAPS), &rule_laps, RACES, "cup_pict_lan.bti", 0,
     "How many laps a race has."},
    {"Balloons", "Race balloons ", BALLOONS, COUNT(BALLOONS), &rule_race_balloons, BALLOON_RACE,
     "cup_pict_balloon.bti", 0, "How many balloons every kart starts with."},
    {"Mirror Mode", "Mirror", OFF_ON, COUNT(OFF_ON), &rule_mirror, RACES | BATTLES, "ultra_mirror.bti", 0,
     "Every course mirrored in every class!"},
};

static const Row CPU_RULES[] = {
    {"CPU level", "CPU ", CPU_LEVELS, COUNT(CPU_LEVELS), &rule_cpu_level, RACES, "item_star.bti", 0,
     "Easy CPUs drive slower and hold on to their items. Brutal is the fastest they get."},
    {"CPU characters", "CPU ", CPU_CHARACTERS, COUNT(CPU_CHARACTERS), &rule_cpu_characters, RACES,
     "teresa_mapicon32.bti", 0,
     "One weight class or one character for every CPU!"},
    {"VS CPUs", "VS CPUs ", CPUS, COUNT(CPUS), &rule_vs_cpus, IN(VERSUS_RACE), "kinopio_mapicon32.bti", 0,
     "Up to eight karts total in Versus!"},
};

static const Row ITEM_RULES[] = {
    {"Item boxes", "Boxes ", ITEMS, COUNT(ITEMS), &rule_item_boxes, RACES | BATTLES, "item_dummybox.bti", 0,
     "Every item box gives this item. Frantic gives only strong items."},
    {"Box refill", "Refill ", REFILLS, COUNT(REFILLS), &rule_box_refill, RACES | BATTLES, "item_dummybox.bti", 0,
     "How fast item boxes come back. Never means every box counts!"},
    {"Blue shells", "No blue shells", ON_OFF, COUNT(ON_OFF), &rule_no_blue_shells, RACES, "item_kame_wing.bti", 0,
     "Off means no blue shells from any item box!"},
    {"Double items", "2x items", OFF_ON, COUNT(OFF_ON), &rule_double_items, RACES | BATTLES, "item_kame_green_2.bti",
     0, "Every item box is a double box!"},
    {"Triple shells", "No triple shells", ON_OFF, COUNT(ON_OFF), &rule_no_triple_shells, RACES | BATTLES,
     "item_kame_green_3.bti", 0,
     "Anyone can get three green or red shells from an item box as in Mario Kart Wii!"},
    {"Specials for all", "Specials", OFF_ON, COUNT(OFF_ON), &rule_all_specials, RACES | BATTLES,
     "pakkun_mapicon32.bti", 0,
     "Anyone can roll any special item!"},
};

#define RANDOM_KARTS_ROW(choice)                                                                                   \
    {"Random karts", "Random ", RANDOM_KARTS_VALUES, COUNT(RANDOM_KARTS_VALUES), choice, RACES | BATTLES,          \
     "yoshi_mapicon32.bti", 0, "A new kart or new characters or both in every race!"}

static const Row KART_RULES[] = {
    {"Bumper karts", "Bumper ", BUMPS, COUNT(BUMPS), &rule_bumper, RACES | BATTLES, "indexkartkoopa.bti", 0,
     "Karts push each other harder when they bump and heavy karts push the most."},
    {"Fragile karts", "Fragile ", FRAGILES, COUNT(FRAGILES), &rule_fragile, RACES, "item_bomb_hei.bti", 0,
     "Karts are fragile and will either spin or freeze or blow up on contact!"},
    {"Easy mini-turbos", "Mini-turbos", OFF_ON, COUNT(OFF_ON), &rule_easy_mini_turbos, RACES | BATTLES,
     "item_kinoko.bti", 0, "Drift to charge a mini-turbo. No need to wiggle the stick!"},
    {"Road grip", "Grip ", GRIPS, COUNT(GRIPS), &rule_grip, RACES | BATTLES, "item_banana.bti", 0,
     "Less grip on road and offroad. From wet to ice to glass."},
    {"Gravity", "Gravity ", GRAVITIES, COUNT(GRAVITIES), &rule_gravity, RACES | BATTLES, "patapata_mapicon32.bti", 0,
     "Less gravity for long jumps and slow falls!"},
    {"Underdog", "Underdog ", UNDERDOGS, COUNT(UNDERDOGS), &rule_underdog, RACES, "item_kinoko_3.bti", 0,
     "Players who fall behind drive faster and the leader a little slower."},
    RANDOM_KARTS_ROW(&rule_random_karts),
};

// Kept last because LAN play has no CPUs
#define BATTLE_CPU_ROWS 2
static const Row BATTLE_RULES[] = {
    TEAMS_ROW(0),
    {"Class", "Class ", BATTLE_CLASSES, COUNT(BATTLE_CLASSES), &rule_battle_class, BATTLES, "item_goldenkinoko.bti", 0,
     "How fast everyone drives in a battle!"},
    {"Balloons", "Balloons ", BALLOONS, COUNT(BALLOONS), &rule_balloons, IN(BALLOON_BATTLE),
     "cup_pict_balloon.bti", 0, "How many balloons every kart starts with."},
    {"Bomb karts", "Bomb karts", OFF_ON, COUNT(OFF_ON), &rule_bomb_karts, IN(BALLOON_BATTLE), "item_bomb_hei.bti", 0,
     "Without balloons you drive on as a bob-omb as in Mario Kart 64. Ram a kart to blow it up!"},
    {"CPUs", "Battle CPUs ", BATTLE_CPUS, COUNT(BATTLE_CPUS), &rule_battle_cpus, BATTLES,
     "kinopico_mapicon32.bti", 0,
     "Add CPUs to a battle!"},
    {"CPU level", "Battle CPU ", CPU_LEVELS, COUNT(CPU_LEVELS), &rule_battle_cpu_level, BATTLES,
     "item_star.bti", 0,
     "Easy CPUs wait longer and aim worse. Brutal CPUs drive faster and come after you."},
};

// Used in SETTINGS and LAN_RULES, since LAN play has its own copies
#define SLIDE_ATTACK_ROW(choice)                                                                             \
    {"Slide attack", "", OFF_ON, COUNT(OFF_ON), choice, RACES | BATTLES, "ultra_dpad.bti", 0,                \
     "D-pad left or right bashes the kart beside you!"}
#define SLIPSTREAM_ROW(choice)                                                                              \
    {"Slipstream", "", OFF_ON, COUNT(OFF_ON), choice, RACES | BATTLES, "indexkartmario.bti", 0,            \
     "Drive right behind another kart to charge a boost as in Mario Kart Wii."}
#define HOP_ROW(choice)                                                                                     \
    {"Hop", "", OFF_ON, COUNT(OFF_ON), choice, RACES | BATTLES, "r_trigger.bti", 0,                         \
     "L or R makes the kart hop and the drift starts when it lands as in Mario Kart Wii."}
#define TRICKS_ROW(choice)                                                                                  \
    {"Tricks", "", OFF_ON, COUNT(OFF_ON), choice, RACES | BATTLES, "r_trigger.bti", 0,                      \
     "Press L or R as you jump off a ramp or big bump for a trick and a boost!"}
#define HOLD_ITEMS_ROW(choice)                                                                              \
    {"Hold items", "", OFF_ON, COUNT(OFF_ON), choice, RACES | BATTLES, "item_banana.bti", 0,                \
     "Hold X or Y to keep a banana or shell behind you as a shield and let go to use it!"}

// Kept in the save (save.c), with the defaults in ultra.h
static const Row SETTINGS[] = {
    {"Widescreen", "", OFF_ON, COUNT(OFF_ON), &setting_widescreen, ANYWHERE, "slot2.bti", 0,
     "For a TV that stretches the picture to 16:9."},
    {"Kart stats", "", OFF_ON, COUNT(OFF_ON), &setting_kart_stats, ANYWHERE, "cup_pict_star.bti", 0,
     "See the hidden stats of every kart!"},
    {"Duplicate characters", "", OFF_ON, COUNT(OFF_ON), &setting_duplicate_characters, ANYWHERE, "mario_mapicon32.bti",
     0, "Pick the same character as someone else or twice in your kart!"},
    SLIDE_ATTACK_ROW(&setting_slide_attack),
    {"Look back", "", OFF_ON, COUNT(OFF_ON), &setting_look_back, RACES | BATTLES | IN(TIME_ATTACK), "ultra_dpad.bti", 0,
     "Hold the D-pad down or Y without an item to look behind you."},
    SLIPSTREAM_ROW(&setting_slipstream),
    HOP_ROW(&setting_hop),
    TRICKS_ROW(&setting_tricks),
    HOLD_ITEMS_ROW(&setting_hold_items),
    {"Race results", "", OFF_ON, COUNT(OFF_ON), &setting_race_results, RACES, "mariofont_number_1.bti", 0,
     "At the end of a race the results stay on the screen until P1 presses A as in Mario Kart 64."},
};
SAME_COUNT(SETTINGS, SAVED);

// A row that counts stops at its ends instead of going round
static bool counts(const Row* const row)
{
    return row->values == LAPS || row->values == CPUS || row->values == BATTLE_CPUS;
}

typedef struct
{
    const char* name;
    const Row* rows;
    int count;
    int fixed;            // rows above the list (the game mode)
    int first_row;
    int visible;          // more rows scroll
} Page;

static const Page PAGES_OF_MENU[] = {
    {"RACE", RACE_RULES, COUNT(RACE_RULES), 1, FIRST_ROW, VISIBLE_ROWS},
    {"CPU", CPU_RULES, COUNT(CPU_RULES), 0, LIST_FIRST_ROW, LIST_ROWS},
    {"ITEMS", ITEM_RULES, COUNT(ITEM_RULES), 0, LIST_FIRST_ROW, LIST_ROWS},
    {"KARTS", KART_RULES, COUNT(KART_RULES), 0, LIST_FIRST_ROW, LIST_ROWS},
    {"BATTLE", BATTLE_RULES, COUNT(BATTLE_RULES), 0, LIST_FIRST_ROW, LIST_ROWS},
    {"SETTINGS", SETTINGS, COUNT(SETTINGS), 0, LONG_FIRST_ROW, LONG_ROWS},
};
#define PAGE_COUNT COUNT(PAGES_OF_MENU)
#define RULE_PAGES (PAGE_COUNT - 1)

static const char* const LAN_PLAYS[] = {"race", "balloon battle", "shine thief"};   // SELECT MODE's game mode
static const char* const LAN_CLASSES[] = {"50cc", "100cc", "150cc", "200cc"};
static const char* const LAN_SCREENS[] = {"1", "2", "4"};

// Console 1 sets these for every console. The first four are SELECT MODE's, which lan.c hands to the game.
static const Row LAN_RULES[] = {
    {"Play", "", LAN_PLAYS, COUNT(LAN_PLAYS), &lan_mode, ANYWHERE, "cup_pict_shine.bti", 0,
     "Race or battle for balloons or the Shine!"},
    {"Class", "", LAN_CLASSES, COUNT(LAN_CLASSES), &lan_class, ANYWHERE, "item_goldenkinoko.bti", 0,
     "Race at up to 200cc! Battles have their own class on the BATTLE page."},
    {"Co-op", "", OFF_ON, COUNT(OFF_ON), &lan_coop, ANYWHERE, "luigi_mapicon32.bti", 0,
     "Two players in every kart! One drives and the other throws the items."},
    {"Screens", "", LAN_SCREENS, COUNT(LAN_SCREENS), &lan_screens, ANYWHERE, "cup_pict_lan.bti", 0,
     "How many screens every console splits into. Two at most with co-op."},
    SLIDE_ATTACK_ROW(&lan_slide_attack),
    SLIPSTREAM_ROW(&lan_slipstream),
    HOP_ROW(&lan_hop),
    TRICKS_ROW(&lan_tricks),
    HOLD_ITEMS_ROW(&lan_hold_items),
    RANDOM_KARTS_ROW(&rule_random_karts),
};

static const Page LAN_PAGES[] = {
    {"LAN", LAN_RULES, COUNT(LAN_RULES), 0, LIST_FIRST_ROW, LIST_ROWS},
    {"RACE", RACE_RULES, COUNT(RACE_RULES), 1, FIRST_ROW, VISIBLE_ROWS},
    {"ITEMS", ITEM_RULES, COUNT(ITEM_RULES), 0, LIST_FIRST_ROW, LIST_ROWS},
    {"KARTS", KART_RULES, COUNT(KART_RULES), 0, LIST_FIRST_ROW, LIST_ROWS},
    {"BATTLE", BATTLE_RULES, COUNT(BATTLE_RULES) - BATTLE_CPU_ROWS, 0, LIST_FIRST_ROW, LIST_ROWS},
};

static bool s_lan STATE;                         // the LAN pages, on console 1's pad
static bool s_open STATE;
static char s_page STATE;
static char s_cursor[PAGE_COUNT] STATE;
static bool s_on_tabs STATE;
static char s_top[PAGE_COUNT] STATE;            // the first row in view
static unsigned short s_previous_buttons STATE;  // with the stick as the D-pad
static char s_held STATE;                        // frames since a direction last counted as pressed
static char s_in_front STATE;                    // in front of the menu: CREDITS_SCREEN or COURSES_SCREEN
static const Row* s_home STATE;                  // see open_on
static int s_where STATE = ANYWHERE;             // the race the screen below sets up
static int s_race STATE = -1;                    // its RaceInfo::mRaceMode, -1 when not known yet

// Frames since, up to LONG_AGO
static struct
{
    unsigned char opened, closing, scrolled, turned;
} s_since STATE = {LONG_AGO, LONG_AGO, LONG_AGO, LONG_AGO};
static RowMotion s_motion STATE = {LONG_AGO, LONG_AGO, 0, 0};
static const Row* s_left_row STATE;              // the row the cursor left, its gold fading
static signed char s_scroll_by STATE;            // 1 when the list scrolled down a row, -1 up
static signed char s_turn_by STATE;              // 1 when R turned the page, -1 for L
static char s_last_page STATE;

static const Page* menu_page(const int page)
{
    return s_lan ? &LAN_PAGES[page] : &PAGES_OF_MENU[page];
}

static int menu_pages()
{
    return s_lan ? COUNT(LAN_PAGES) : PAGE_COUNT;
}

// Everywhere when no race is known yet
static int where_now(const RaceInfo* const info)
{
    if (!info)
    {
        return ANYWHERE;
    }
    const int where = IN(info->mode);
    return (where & RACES) && rule_game_mode == MODE_BALLOON_RACE ? where | BALLOON_RACE : where;
}

static int row_where(const Row* const row)
{
    return row->choice == &rule_game_mode ? row->where & GAME_MODES[(int)rule_game_mode].where : row->where;
}

static bool applies(const char* const choice, const int where)
{
    for (int k = 0; k < PAGE_COUNT + COUNT(LAN_PAGES); ++k)
    {
        const Page* const page = k < PAGE_COUNT ? &PAGES_OF_MENU[k] : &LAN_PAGES[k - PAGE_COUNT];
        for (int i = 0; i < page->count; ++i)
        {
            if (page->rows[i].choice == choice)
            {
                return (row_where(&page->rows[i]) & where) != 0;    // bool is a char
            }
        }
    }
    ULTRA_ASSERT(!"a choice without a row");
    return 0;
}

static int applied(const char* const choice, const int where)
{
    return applies(choice, where) ? *choice : 0;
}

// From LAN play's start until the first screen of the other menus, also across a reset
static bool lan_menus(void)
{
    return s_lan;
}

// Also runs when switching between LAN play and the other screens, which have other pages
static void reset_menu(const bool lan)
{
    ULTRA_ASSERT(BATTLE_RULES[COUNT(BATTLE_RULES) - BATTLE_CPU_ROWS].choice == &rule_battle_cpus);
    s_lan = lan;
    s_open = 0;
    s_in_front = 0;
    s_since.closing = LONG_AGO;
    s_page = 0;
    s_home = 0;
    s_where = ANYWHERE;
    s_race = -1;
    for (int i = 0; i < PAGE_COUNT; ++i)
    {
        s_cursor[i] = 0;
        s_top[i] = 0;
    }
}

static void open_menu()
{
    s_open = 1;
    s_on_tabs = 0;
    s_since.opened = 0;
    s_since.closing = LONG_AGO;
    s_motion.moved = s_motion.changed = s_since.scrolled = s_since.turned = LONG_AGO;
}

// LAN play's SELECT MODE: its LAN page, the first
static void open_lan_settings()
{
    s_page = 0;
    open_menu();
}

// Opens on the race or battle page to match the screen, unless it last opened on the same kind
static void open_on(const RaceInfo* const info)
{
    const Row* const home = !info ? 0 : BATTLE_MODE(info->mode) ? BATTLE_RULES : RACE_RULES;
    if (home && home != s_home)
    {
        for (int i = 0; i < menu_pages(); ++i)
        {
            if (menu_page(i)->rows == home)
            {
                s_page = i;
            }
        }
    }
    s_home = home;
}

// Held L and R are hidden too, or they'd roll a random cup or turn the page. Other held buttons stay, or the game sees
// them pressed again once the menu closes.
static void hide_buttons()
{
    for (int i = 0; i < 4; ++i)
    {
        KartGamePad* const pad = gpaGamePad[i];
        pad->buttons &= ~(PAD_L | PAD_R);
        pad->trigger = 0;
        pad->release = 0;
        pad->repeat = 0;
    }
    JUTGamePad__mPadStatus[0].buttons &= ~(PAD_L | PAD_R);
}

// The stick counts as the D-pad, and a held direction repeats as in the game's menus
static unsigned short pressed_buttons()
{
    const signed char x = JUTGamePad__mPadStatus[0].stick_x, y = JUTGamePad__mPadStatus[0].stick_y;
    unsigned short buttons = JUTGamePad__mPadStatus[0].buttons;
    buttons |= (x < -STICK_DIRECTION ? PAD_LEFT : 0) | (x > STICK_DIRECTION ? PAD_RIGHT : 0) |
               (y < -STICK_DIRECTION ? PAD_DOWN : 0) | (y > STICK_DIRECTION ? PAD_UP : 0);
    unsigned short pressed = buttons & ~s_previous_buttons;
    if (!(buttons & PAD_DIRECTIONS) || (buttons & PAD_DIRECTIONS) != (s_previous_buttons & PAD_DIRECTIONS) ||
        pressed & PAD_DIRECTIONS)
    {
        s_held = 0;
    }
    else if (++s_held >= REPEAT_DELAY)
    {
        pressed |= buttons & PAD_DIRECTIONS;
        s_held = REPEAT_DELAY - REPEAT_EVERY;
    }
    s_previous_buttons = buttons;
    return pressed;
}

static void reset_rules()
{
    for (int k = 0; k < RULE_PAGES; ++k)
    {
        for (int i = 0; i < PAGES_OF_MENU[k].count; ++i)
        {
            *PAGES_OF_MENU[k].rows[i].choice = 0;
        }
    }
}

// Also called at the start of a race, since Z still opens the menu while the cup select fades out
static void close_menu()
{
    s_open = 0;
    s_in_front = 0;
    s_since.closing = LONG_AGO;
}

static void count_menu_frames()
{
    count_frames((unsigned char*)&s_since, sizeof(s_since));
    motion_calc(&s_motion);
}

// row is the previous one on the same page, or 0
static void moved_from(const Row* const row)
{
    s_left_row = row;
    motion_moved(&s_motion);
}

static bool rule_page(const Page* const page)
{
    return page->rows != SETTINGS && page->rows != LAN_RULES;
}

// In LAN play the buttons stay as they are, since its screen skips its calc while the menu is open
static void menu_calc(const unsigned short pressed, const bool shown, const RaceInfo* const info)
{
    s_where = where_now(info);
    s_race = info ? info->mode : -1;
    if (!shown)
    {
        close_menu();
        save_settings();
        return;
    }
    if (s_open)
    {
        count_menu_frames();
    }
    if (s_open && s_since.closing < CLOSE_FRAMES)
    {
        if (s_since.closing == CLOSE_FRAMES - 1)
        {
            close_menu();
        }
        else if (!s_lan)
        {
            hide_buttons();
        }
        return;
    }
    if (pressed & PAD_Z || (s_open && !s_in_front && pressed & PAD_B))
    {
        play_sound(SE_DECIDE);
        if (!s_lan)
        {
            hide_buttons();
        }
        save_settings();
        if (s_open)
        {
            s_since.closing = 0;
            return;
        }
        open_menu();
        open_on(info);
    }
    if (!s_open)
    {
        return;
    }
    if (!s_lan)
    {
        hide_buttons();
    }
    const Page* const page = menu_page(s_page);
    if (pressed & (s_in_front ? PAD_B : rule_page(page) ? PAD_Y : PAD_Y | PAD_X))
    {
        s_in_front = s_in_front ? 0 : pressed & PAD_Y ? CREDITS_SCREEN : COURSES_SCREEN;
        start_credits(s_in_front == COURSES_SCREEN);
        s_course_lines_done = 0;
        play_sound(s_in_front ? SE_DECIDE : SE_CANCEL);
        return;
    }
    if (s_in_front == COURSES_SCREEN && !s_course_lines_done)
    {
        make_course_lines();
    }
    if (s_in_front)
    {
        roll_credits(s_previous_buttons, s_in_front == CREDITS_SCREEN ? CREDITS : s_course_lines,
                     s_in_front == CREDITS_SCREEN ? COUNT(CREDITS) : s_course_line_count);
        return;
    }
    if (pressed & (PAD_L | PAD_R) || (s_on_tabs && pressed & (PAD_LEFT | PAD_RIGHT)))
    {
        const bool on = pressed & (PAD_R | PAD_RIGHT);
        s_last_page = s_page;
        s_turn_by = on ? 1 : -1;
        s_page = (s_page + (on ? 1 : menu_pages() - 1)) % menu_pages();
        s_since.turned = 0;
        s_since.scrolled = LONG_AGO;
        moved_from(0);
        play_sound(SE_CHANGE);
        return;
    }
    char* const cursor = &s_cursor[(int)s_page];
    char* const top = &s_top[(int)s_page];
    if (pressed & PAD_X && rule_page(page))
    {
        reset_rules();
        play_sound(SE_DECIDE);
    }
    // The tabs are a row over the first
    if (!s_on_tabs && pressed & PAD_UP && *cursor == 0)
    {
        moved_from(&page->rows[(int)*cursor]);
        s_on_tabs = 1;
        play_sound(SE_CURSOR);
        return;
    }
    const bool at_end = s_on_tabs ? (pressed & PAD_UP) != 0 : pressed & PAD_DOWN && *cursor == page->count - 1;
    if (pressed & (PAD_UP | PAD_DOWN) && !at_end)
    {
        const int was_top = *top;
        moved_from(s_on_tabs ? 0 : &page->rows[(int)*cursor]);
        if (s_on_tabs)
        {
            *cursor = 0;
            s_on_tabs = 0;
        }
        else
        {
            *cursor += pressed & PAD_DOWN ? 1 : -1;
        }
        if (*cursor >= page->fixed && *cursor < page->fixed + *top)
        {
            *top = *cursor - page->fixed;
        }
        if (*cursor >= page->fixed + *top + page->visible)
        {
            *top = *cursor - page->fixed - page->visible + 1;
        }
        // A one row move scrolls smoothly, a jump from the tabs to the first row doesn't
        if (*top != was_top)
        {
            s_scroll_by = *top - was_top;
            s_since.scrolled = s_scroll_by == 1 || s_scroll_by == -1 ? 0 : LONG_AGO;
        }
        play_sound(SE_CURSOR);
    }
    if (pressed & (PAD_LEFT | PAD_RIGHT))
    {
        const Row* const row = &page->rows[(int)*cursor];
        const int next = *row->choice + (pressed & PAD_RIGHT ? 1 : -1);
        if (counts(row) && (next < 0 || next >= row->count))
        {
            return;
        }
        *row->choice = (next + row->count) % row->count;
        motion_changed(&s_motion, (pressed & PAD_RIGHT) != 0);
        if (page->rows == SETTINGS)
        {
            s_settings_changed = 1;
        }
        play_sound(SE_CHANGE);
    }
}

// Draws the active rules at the bottom of the screen while the menu is closed
static void draw_summary(J2DOrthoGraph* const ortho, const int right, const unsigned int alpha)
{
    const int dots = line_width("...", SUMMARY_SIZE);
    int x = SUMMARY_LEFT;

    set_port(ortho);
    for (int k = 0; k < RULE_PAGES; ++k)
    {
        for (int i = 0; i < PAGES_OF_MENU[k].count; ++i)
        {
            const Row* const rule = &PAGES_OF_MENU[k].rows[i];
            if (!rule->summary || !*rule->choice || !(row_where(rule) & s_where))
            {
                continue;
            }
            const char* const value =
                rule->values != OFF_ON && rule->values != ON_OFF ? rule->values[(int)*rule->choice] : "";
            const int width = line_width(rule->summary, SUMMARY_SIZE) + line_width(value, SUMMARY_SIZE);
            if (x + width + dots > right)
            {
                draw_line(x, SUMMARY_TOP, SUMMARY_SIZE, "...", faded(LIGHT_GOLD, alpha), faded(DARK_GOLD, alpha));
                return;
            }
            const bool mode = rule->choice == &rule_game_mode;
            x = draw_line(x, SUMMARY_TOP, SUMMARY_SIZE, rule->summary, faded(LIGHT_GOLD, alpha),
                          faded(DARK_GOLD, alpha));
            x = draw_line(x, SUMMARY_TOP, SUMMARY_SIZE, value, faded(mode ? LIGHT_CYAN : LIGHT_GOLD, alpha),
                          faded(mode ? DARK_CYAN : DARK_GOLD, alpha));
            x += SUMMARY_SIZE;
        }
    }
}

static void draw_tabs(void)
{
    int width = 0;
    for (int i = 0; i < menu_pages(); ++i)
    {
        width += line_width(menu_page(i)->name, i == s_page ? CHOSEN_TAB_SIZE : TAB_SIZE);
    }
    const float gap = (float)(TEXT_RIGHT - TEXT_LEFT - width) / (menu_pages() - 1);
    float x = TEXT_LEFT;
    float line[2][2] = {{0}};   // around the previous page and this one
    for (int i = 0; i < menu_pages(); ++i)
    {
        const int end = line_end(x, i == s_page ? CHOSEN_TAB_SIZE : TAB_SIZE, menu_page(i)->name);
        for (int k = 0; k < 2; ++k)
        {
            if (i == (k ? s_page : s_last_page))
            {
                line[k][0] = x - 4;
                line[k][1] = end + 4;
            }
        }
        x = end + gap;
    }
    const float glided = eased(s_since.turned, TURN_FRAMES);
    const int x0 = line[0][0] + (line[1][0] - line[0][0]) * glided;
    const int x1 = line[0][1] + (line[1][1] - line[0][1]) * glided;
    draw_fill(TEXT_LEFT, LIST_LINE, TEXT_RIGHT, LIST_LINE + 1, LIST_LINE_COLOR);
    if (s_on_tabs)
    {
        draw_colored_pill(x0 - TAB_PILL_OVER, TAB_MIDDLE - TAB_PILL_HALF, x1 + TAB_PILL_OVER,
                          TAB_MIDDLE + TAB_PILL_HALF, PILL_GOLD_FILL, FRAME_GOLD);
    }
    x = TEXT_LEFT;
    for (int i = 0; i < menu_pages(); ++i)
    {
        const int size = i == s_page ? CHOSEN_TAB_SIZE : TAB_SIZE;
        const int end = draw_line(x, TAB_MIDDLE - size / 2, size, menu_page(i)->name, i == s_page ? LIGHT_GOLD : GRAY,
                                  i == s_page ? DARK_GOLD : DARK_GRAY);
        x = end + gap;
    }
}

// By RaceInfo::mRaceMode, empty for the battle the game left out
static const char* const RACE_NAMES[] = {"", "TIME TRIALS", "GRAND PRIX", "VERSUS", "BALLOON BATTLE", "",
                                         "BOB-OMB BLAST", "SHINE THIEF"};

// Shows the race the menu is set up for, which explains why some rows are faint
static void draw_race_hint()
{
    if (s_race < 0 || s_race >= COUNT(RACE_NAMES))
    {
        return;
    }
    const int middle = (WINDOW_TOP + BAND_BOTTOM) / 2;
    draw_line(HINT_MARGIN, middle - HINT_SIZE / 2, HINT_SIZE, RACE_NAMES[s_race], WHITE, WHITE);
}

static const char* row_icon(const Row* const row)
{
    if (row->choice == &rule_game_mode)
    {
        return GAME_MODES[(int)rule_game_mode].icon;
    }
    if (row->choice == &rule_item_boxes && ITEM_KINDS[(int)rule_item_boxes] >= 0)
    {
        return Race2D__mItemName[(int)ITEM_KINDS[(int)rule_item_boxes]];
    }
    if (row->choice == &rule_cpu_characters && rule_cpu_characters >= CPU_CLASSES)
    {
        return Race2D__mDriverName[rule_cpu_characters - CPU_CLASSES];
    }
    return row->icon;
}

static unsigned int moving_edge(const RowMotion* const motion, const bool chosen, const bool left,
                                const unsigned int alpha)
{
    unsigned int edge = ROW_PILL_EDGE;
    if (chosen)
    {
        edge = motion->moved < GOLD_FRAMES ? mixed(ROW_PILL_EDGE, FRAME_GOLD, motion->moved + 1, GOLD_FRAMES)
                                           : FRAME_GOLD;
    }
    else if (left && motion->moved < LEFT_FRAMES)
    {
        edge = mixed(FRAME_GOLD, ROW_PILL_EDGE, motion->moved + 1, LEFT_FRAMES);
    }
    return faded(edge, alpha);
}

static unsigned int row_edge(const Row* const row, const bool chosen, const unsigned int alpha)
{
    return moving_edge(&s_motion, chosen, row == s_left_row, alpha);
}

// The arrow that changed the value pops out from its base
static void draw_lit_arrow(const RowMotion* const motion, const int x0, const int x1, const int y, const int arrow,
                           const bool right, const unsigned int alpha)
{
    const float out = BREATH * arrow / ROW_ARROW * breath(motion->breath);
    const bool changed = right == motion->changed_right && motion->changed < COUNT(ARROW_POPS);
    const float size = changed ? arrow * ARROW_POPS[motion->changed] : arrow;
    draw_arrow("coomontriangle00.bti", FILLED_ARROW, FILLED_ARROW_RING, right ? x1 + out : x0 - out - size,
               y - size / 2, size, right, alpha);
}

static void draw_lit_arrows(const RowMotion* const motion, const int x0, const int x1, const int y, const int arrow,
                            const unsigned int alpha)
{
    draw_lit_arrow(motion, x0, x1, y, arrow, 0, alpha);
    draw_lit_arrow(motion, x0, x1, y, arrow, 1, alpha);
}

// At the end of a row that counts, the arrow on that side stays dim
static void draw_arrows(const int x0, const int x1, const int y, const bool chosen, const bool left, const bool right,
                        const unsigned int alpha)
{
    for (int side = 0; side < 2; ++side)
    {
        if (chosen && (side ? right : left))
        {
            draw_lit_arrow(&s_motion, x0, x1, y, ROW_ARROW, side, alpha);
            continue;
        }
        const int x = side ? x1 + (ROW_ARROW - DIM_ARROW) / 2 : x0 - DIM_ARROW - (ROW_ARROW - DIM_ARROW) / 2;
        draw_arrow("ultra_dim_arrow.bti", DIM_ARROW_FILL, DIM_ARROW_RING, x, y - DIM_ARROW / 2, DIM_ARROW, side, alpha);
    }
}

static float value_pop(const RowMotion* const motion)
{
    return motion->changed < COUNT(VALUE_POPS) ? VALUE_POPS[motion->changed] : 1;
}

static int value_room(const char* const value, const int size, const int least)
{
    const int width = line_width(value, size) + 2 * VALUE_PAD;
    return width > least ? width : least;
}

static void draw_value(const Row* const row, const int middle, const bool chosen, const int size, const float shown,
                       const int least, const unsigned int top, const unsigned int bottom, const unsigned int alpha)
{
    const char* const value = row->values[(int)*row->choice];
    const int right = TEXT_RIGHT - ROW_ARROW - 6;
    const int value_left = right - value_room(value, size, least);
    const float value_size = chosen && s_motion.changed < COUNT(VALUE_POPS) ? size * value_pop(&s_motion) : shown;
    draw_line((value_left + right - line_width(value, value_size)) / 2, middle - value_size / 2, value_size, value,
              faded(top, alpha), faded(bottom, alpha));
    draw_arrows(value_left - 4, right + 4, middle, chosen, !counts(row) || *row->choice > 0,
                !counts(row) || *row->choice < row->count - 1, alpha);
}

static float chosen_pop(const RowMotion* const motion)
{
    return motion->moved < COUNT(CHOSEN_POPS) ? CHOSEN_POPS[motion->moved] : 1;
}

static float name_size(const bool chosen)
{
    return chosen ? CHOSEN_SIZE * chosen_pop(&s_motion) : ROW_SIZE;
}

static void draw_row_name(const Row* const row, const int x, const int middle, const bool chosen, const bool here,
                          const unsigned int alpha)
{
    const float size = name_size(chosen);
    draw_line(x, middle - size / 2, size, row->name, faded(!here ? GRAY : chosen ? LIGHT_GOLD : AQUA, alpha),
              faded(!here ? DARK_GRAY : chosen ? DARK_GOLD : DARK_AQUA, alpha));
}

// A chosen row keeps its gold pill even where it doesn't apply
static void draw_row(const Row* const row, const int y, const bool chosen, const unsigned int alpha)
{
    const int middle = y + ROW_SIZE / 2;
    const bool here = (row_where(row) & s_where) != 0;
    const unsigned int faint = here ? alpha : alpha * NOT_HERE;
    draw_colored_pill(TEXT_LEFT - ROW_PILL_OUT, middle - ROW_PILL, TEXT_RIGHT + ROW_PILL_OUT, middle + ROW_PILL,
                      ROW_PILL_FILL, row_edge(row, chosen, chosen ? alpha : faint));
    const char* const icon = row_icon(row);
    draw_colored_icon(icon, TEXT_LEFT, middle - ROW_ICON / 2, ROW_ICON,
                      faded(row->color && icon == row->icon ? row->color : WHITE, faint));
    draw_row_name(row, TEXT_LEFT + ROW_ICON + 8, middle, chosen, here, faint);

    // Gray for off and for the first value of other rows
    const bool on = here && (row->values == ON_OFF ? !*row->choice : *row->choice != 0);
    draw_value(row, middle, chosen, chosen ? CHOSEN_SIZE : VALUE_SIZE, chosen ? name_size(1) : VALUE_SIZE, VALUE_WIDTH,
               chosen && here ? LIGHT_GOLD : on ? AQUA : GRAY, chosen && here ? DARK_GOLD : on ? DARK_AQUA : DARK_GRAY,
               faint);
}

// Draws the game mode with its description in its own card above the list
static void draw_mode(const Row* const row, const bool chosen, const unsigned int alpha)
{
    const bool here = (row_where(row) & s_where) != 0;
    const unsigned int faint = here ? alpha : alpha * NOT_HERE;
    const GameMode* const mode = &GAME_MODES[(int)rule_game_mode];
    draw_window("playerbox01.bti", 22, MODE_CORNER, TEXT_LEFT - ROW_PILL_OUT, MODE_TOP, TEXT_RIGHT + ROW_PILL_OUT,
                MODE_BOTTOM, ROW_PILL_FILL, row_edge(row, chosen, chosen ? alpha : faint));
    draw_colored_icon(row_icon(row), TEXT_LEFT, MODE_MIDDLE - MODE_ICON / 2, MODE_ICON, faded(WHITE, faint));
    draw_row_name(row, TEXT_LEFT + MODE_ICON + 8, MODE_MIDDLE, chosen, here, faint);
    draw_value(row, MODE_MIDDLE, chosen, MODE_SIZE, MODE_SIZE, MODE_VALUE_WIDTH, here ? mode->top : GRAY,
               here ? mode->bottom : DARK_GRAY, faint);
    draw_about(MODE_ABOUT_TOP, mode->about, faded(WHITE, faint), faded(LIGHT_CYAN, faint));
}

static void draw_list(const Page* const page, const int cursor, const int top, const unsigned int alpha)
{
    const int arrow_x = TEXT_RIGHT - 2 - ROW_ARROW;
    if (page->count - page->fixed > page->visible)
    {
        const bool up = top > 0, down = page->fixed + top + page->visible < page->count;
        const float bob = BOB * breath(s_motion.breath);
        const int up_top = page->first_row + ROW_SIZE / 2 - ROW_PILL - SCROLL_GAP - SCROLL_ARROW;
        const int down_top = page->first_row + (page->visible - 1) * ROW_HEIGHT + ROW_SIZE / 2 + ROW_PILL + SCROLL_GAP;
        draw_vertical_arrow(arrow_x, up_top - (up ? bob : 0), ROW_ARROW, SCROLL_ARROW, 0, up, alpha);
        draw_vertical_arrow(arrow_x, down_top + (down ? bob : 0), ROW_ARROW, SCROLL_ARROW, 1, down, alpha);
    }
    const float scrolled = s_scroll_by * (1 - eased(s_since.scrolled, SCROLL_FRAMES));
    for (int i = page->fixed + top - 1; i < page->count && i <= page->fixed + top + page->visible; ++i)
    {
        const float slot = i - page->fixed - top + scrolled;
        const float out = slot < 0 ? -slot : slot > page->visible - 1 ? slot - (page->visible - 1) : 0;
        if (i >= page->fixed && out < 1)
        {
            draw_row(&page->rows[i], page->first_row + slot * ROW_HEIGHT, i == cursor, (1 - out) * alpha);
        }
    }
}

// A menu closed while still opening goes back from where it got to
static float screen_in(const int since_opened, const int since_closing)
{
    const float opened = eased(since_opened, OPEN_FRAMES);
    if (since_closing < CLOSE_FRAMES)
    {
        const float out = (float)(since_closing + 1) / CLOSE_FRAMES, in = 1 - out * out;
        return in < opened ? in : opened;
    }
    return opened;
}

static J2DOrthoGraph s_moved_port STATE __attribute__((aligned(8)));

// Uses a copy, since the widescreen code writes the box of the screen's own port every frame
static void set_moved_port(const J2DOrthoGraph* const ortho, const float x, const float y)
{
    s_moved_port = *ortho;
    s_moved_port.box[0] -= x;
    s_moved_port.box[2] -= x;
    s_moved_port.box[1] -= y;
    s_moved_port.box[3] -= y;
    set_port(&s_moved_port);
}

// Drawn from race2d.arc and our overlay (ultra.arc)
static void draw_menu(J2DOrthoGraph* const ortho)
{
    const Page* const page = menu_page(s_page);
    const int cursor = s_on_tabs ? -1 : s_cursor[(int)s_page];
    const float in = screen_in(s_since.opened, s_since.closing), away = (1 - in) * (ortho->box[2] - ortho->box[0]);

    draw_stars(ortho, in * 0xFF);
    if (!s_in_front)
    {
        draw_footer_band(ortho, in * 0xFF);
    }
    set_moved_port(ortho, 0, (in - 1) * BAND_BOTTOM);
    draw_band(&s_moved_port);
    draw_screen_title(s_in_front == CREDITS_SCREEN ? "CREDITS" : s_in_front ? "COURSES" : "ULTRA MENU");
    if (!s_in_front)
    {
        draw_lr_hint(SCREEN_WIDTH - HINT_MARGIN - lr_hint_width("PAGE", HINT_SIZE), (WINDOW_TOP + BAND_BOTTOM) / 2,
                     "PAGE", HINT_SIZE);
        draw_race_hint();
    }
    set_moved_port(ortho, away, 0);
    if (s_in_front)
    {
        draw_credits(s_in_front == CREDITS_SCREEN ? CREDITS : s_course_lines,
                     s_in_front == CREDITS_SCREEN ? COUNT(CREDITS) : s_course_line_count);
        draw_buttons(0, 0, 0, 0, "fs_btb_s3tc.bti", "BACK");
        return;
    }
    draw_buttons("fs_bty_ia4.bti", "CREDITS", "fs_btx_ia4.bti", rule_page(page) ? "RESET" : "COURSES",
                 "fs_btb_s3tc.bti", "CLOSE");
    draw_tabs();
    const float turned = eased(s_since.turned, TURN_FRAMES);
    const unsigned int alpha = turned * 0xFF;
    set_moved_port(ortho, away + s_turn_by * TURN_SHIFT * (1 - turned), 0);
    if (page->fixed)
    {
        draw_mode(&page->rows[0], cursor == 0, alpha);
    }
    draw_list(page, cursor, s_top[(int)s_page], alpha);
    const int lines = draw_about(ABOUT_TOP, s_on_tabs ? TABS_ABOUT : page->rows[cursor].about, faded(WHITE, alpha),
                                 faded(PALE, alpha));
    const int where = s_on_tabs ? ANYWHERE : row_where(&page->rows[cursor]);
    if (!(where & s_where) && s_race >= 0 && s_race < COUNT(RACE_NAMES))
    {
        char note[32];
        snprintf_(note, sizeof(note), where & BALLOON_RACE && s_where & RACES ? "ONLY IN BALLOON RACE." : "NOT IN %s.",
                  RACE_NAMES[s_race]);
        draw_line(TEXT_LEFT, ABOUT_TOP + lines * ABOUT_LINE, NOT_HERE_SIZE, note, faded(LIGHT_ORANGE, alpha),
                  faded(DARK_GOLD, alpha));
    }
}

// The screen's pages, for L R PAGE before the summary
static void rules_draw(J2DOrthoGraph* const ortho, const int pages)
{
    const bool hinted = s_random_works || pages > 1;
    if (s_open)
    {
        draw_menu(ortho);
    }
    else if (s_random_hint > RANDOM_HINT_FADE && hinted)
    {
        set_port(ortho);
        if (pages > 1)
        {
            draw_page_hint(SUMMARY_LEFT, SUMMARY_TOP + SUMMARY_SIZE / 2, SUMMARY_SIZE);
        }
        if (s_random_works)
        {
            draw_random_hint(SCREEN_WIDTH - SUMMARY_LEFT, SUMMARY_TOP + SUMMARY_SIZE / 2, SUMMARY_SIZE);
        }
    }
    else
    {
        draw_summary(ortho, SCREEN_WIDTH - SUMMARY_LEFT,
                     hinted ? 0xFF * (RANDOM_HINT_FADE - s_random_hint) / RANDOM_HINT_FADE : 0xFF);
    }
}

// Runs before the calc of every screen with the menu. info is the race it sets up, or 0.
static unsigned short menus_calc(const bool shown, const RaceInfo* const info)
{
    const unsigned short pressed = pressed_buttons();

    // Back from LAN play, where console 1 set the rules and the page
    if (s_lan)
    {
        reset_menu(0);
        reset_rules();
        set_page(0);
    }
    unlock_everything();
    set_widescreen();
    widen_ortho();
    menu_calc(pressed, shown, info);
    credits_music(s_in_front == CREDITS_SCREEN);
    return pressed;
}
