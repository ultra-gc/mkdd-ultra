// Race hooks shared by several parts: the start (where the Ultra menu's choices are locked in), every frame, the top
// speed, bumps, the pads and what's drawn over the race.

#define INTRO_NAME_TOP 198              // the course name over its intro, the author below it
#define INTRO_NAME_SIZE 24
#define INTRO_AUTHOR_TOP 228
#define INTRO_AUTHOR_SIZE 15
#define INTRO_MODE_TOP 256              // the game mode below them, with a line about it, or centered on its own
#define INTRO_MODE_SIZE 22
#define INTRO_RULE_TOP 282
#define INTRO_RULE_SIZE 15
#define INTRO_FADE 10                   // after the intro the names fade out by this much per frame

// Also for a retry and the replay, which reset the race instead of recreating it
static void reset_race()
{
    reset_modes();
    reset_knockout();
    reset_bobomb_tag();
    reset_countdown();
    reset_team_battle();
    reset_bomb_karts();
    reset_slipstream();
    reset_tricks();
    reset_holding();
    reset_bots();
    reset_item_random();
    reset_roulettes();
    reset_look_back();
    reset_fragile();
    reset_lan_quit();
    for (int i = 0; i < RACE_KARTS; ++i)
    {
        no_box_item(i);
    }
}

// RaceMgr::RaceMgr reads the debug lap count sForceTotalLapNum here (nonzero sets it). The choices are locked in here
// too, each where its menu row applies, so none reach Time Trial or the title screen's race.
LINK_HOOK(0x80187B94, 0xA86DA3CC, race_start_ex)  // lha r3,-23604(r13)
short race_start_ex()
{
    RaceInfo* const info = race_info();
    const int mode = info->mode;
    const bool racing = mode >= GRAND_PRIX && mode <= ESCAPE_BATTLE && !info->demo;
    const bool gp_or_vs = mode == GRAND_PRIX || mode == VERSUS_RACE;
    const bool battle = racing && BATTLE_MODE(mode);
    const int where = info->demo ? 0 : where_now(info);

    close_menu();
    forget_costs();

    // A battle gets here at 50cc since it has no class select. KartBody::InitBodyParam reads the class after this.
    if (battle)
    {
        info->level = applied(&rule_battle_class, where);
    }
    race_200cc = (gp_or_vs || battle) && info->level == LEVEL_200CC;
    // The menu sets RaceInfo::mIsMirror for the mirror class, which is 200cc here
    if (racing)
    {
        info->mirror = applied(&rule_mirror, where);
    }
    set_speeds(race_200cc);
    start_accelerate();

    race_bumper = applied(&rule_bumper, where);
    race_fragile = applied(&rule_fragile, where);
    race_grip = GRIP_FACTORS[applied(&rule_grip, where)];
    race_gravity = GRAVITY_FACTORS[applied(&rule_gravity, where)];
    race_easy_mini_turbos = applied(&rule_easy_mini_turbos, where);
    race_item_boxes = ITEM_KINDS[applied(&rule_item_boxes, where)];
    race_no_blue_shells = applied(&rule_no_blue_shells, where);
    race_double_items = applied(&rule_double_items, where);
    race_box_refill = applied(&rule_box_refill, where);
    race_no_triple_shells = applied(&rule_no_triple_shells, where);
    race_all_specials = applied(&rule_all_specials, where);
    race_game_mode = applied(&rule_game_mode, where);
    // Any faster than 200cc and a kart clips through walls
    if (race_game_mode == MODE_ACCELERATE && race_200cc)
    {
        race_game_mode = 0;
    }
    // These modes are built around their items
    if (race_item_boxes == NO_ITEMS && (race_game_mode == MODE_ITEM_ROULETTE || race_game_mode == MODE_SHELL_SHOCK))
    {
        race_item_boxes = -1;
    }
    reset_race();
    race_balloons = BALLOON_COUNTS[battle ? applied(&rule_balloons, where) : applied(&rule_race_balloons, where)];
    race_underdog = applied(&rule_underdog, where);
    race_cpu_level = battle ? applied(&rule_battle_cpu_level, where) : applied(&rule_cpu_level, where);  // bots.c
    set_cpu_level(gp_or_vs ? race_cpu_level : 0);
    // LAN play has its own copies, the same on every console
    const bool lan = info->lan;
    race_slide_attack = applied(lan ? &lan_slide_attack : &setting_slide_attack, where);
    race_slipstream = applied(lan ? &lan_slipstream : &setting_slipstream, where);
    race_hop = applied(lan ? &lan_hop : &setting_hop, where);
    race_tricks = applied(lan ? &lan_tricks : &setting_tricks, where);
    race_hold_items = applied(lan ? &lan_hold_items : &setting_hold_items, where);
    race_look_back = applied(&setting_look_back, where);
    // LAN play always has them, as in Tournament Edition
    race_results = applies(&setting_race_results, where) && (setting_race_results || lan);
    set_results(race_results, info->screens);
    race_bomb_karts = applied(&rule_bomb_karts, where);
    set_teams(info, applied(&rule_teams, where));
    random_players(info, applied(&rule_random_karts, where));
    set_shell_walls(race_game_mode == MODE_SHELL_SHOCK);

    if (!applies(&rule_laps, where))
    {
        return 0;
    }
    if (race_game_mode == MODE_COUNTDOWN && !rule_laps)
    {
        return COUNTDOWN_LAPS;
    }
    return LAP_COUNTS[(int)rule_laps];
}

// Runs for a retry, the replay and the start, before the karts. A retry keeps the karts, so a bomb first gives back
// the buttons it took.
CALL_HOOK(0x80189118, KartCtrl__DynamicsReset, race_reset_ex)  // in RaceMgr::resetRaceCommon
void race_reset_ex(KartCtrl* ctrl)
{
    release_bomb_pads();
    release_tagged_pad();
    karts_back();
    reset_race();
    KartCtrl__DynamicsReset(ctrl);
}

static void game_modes(const RaceMgr* const race, KartChecker* const* const checkers, const int karts, const int frame)
{
    s_frame = frame;
    if (race->info->mode == BALLOON_BATTLE)
    {
        balloons_out(checkers, karts);
    }
    switch (race_game_mode)
    {
    case MODE_KNOCKOUT:
        knockout(checkers, karts);
        vanish_out_karts();
        break;
    case MODE_ACCELERATE:
        accelerate(checkers, karts);
        break;
    case MODE_ITEM_ROULETTE:
        item_roulette(checkers, karts);
        break;
    case MODE_BOBOMB_TAG:
        bobomb_tag(race, checkers);
        break;
    case MODE_COUNTDOWN:
        countdown(checkers, karts);
        vanish_out_karts();
        break;
    case MODE_BALLOON_RACE:
        balloon_race(checkers, karts);
        vanish_out_karts();
        break;
    }
    goal_music(race, checkers, karts);
}

// Runs every frame of a race or battle, after the game has ranked every kart
CALL_HOOK(0x80189B8C, RaceMgr__checkRank, check_rank_ex)  // in RaceMgr::calcRace
void check_rank_ex(RaceMgr* race)
{
    const RaceInfo* const info = race->info;
    const int karts = info->karts;
    KartChecker* const* const checkers = race->checkers;

    RaceMgr__checkRank(race);
    lan_race_calc(race);
    if (karts > RACE_KARTS)
    {
        return;
    }
    const int frame = race_frame(checkers, karts);
    slipstream_frame(frame, karts);
    team_battle(race);
    game_modes(race, checkers, karts, frame);
}

// A kart's top speed for its ground (KartCtrl::GetMaxSpeed)
float max_speed_ex(const KartBody* const body, const float speed)
{
    return slipstream_speed(body, speed, speed * underdog_factor(body) * cpu_speed_factor(body));
}

// All ground types end up here. The function saved LR on entry, so this can be a bl.
LINK_HOOK(0x802B1938, 0xFC20F890, max_speed)  // fmr f1,f31
asm(R"(
    .pushsection .text
    .globl max_speed
max_speed:
    mr      3, 31
    fmr     1, 31                   # the instruction that was here
    b       max_speed_ex
    .popsection
)");

CALL_HOOK(0x8029C94C, KartBody__RigidReflection, rigid_reflection_ex)  // in KartBody::CheckBodyHit
void rigid_reflection_ex(KartBody* body, KartBody* kart, KartBody* enemy, float* contact, float* normal, float a,
                         float b, float depth)
{
    float before[3];
    for (int k = 0; k < 3; ++k)
    {
        before[k] = enemy->force[k];
    }
    KartBody__RigidReflection(body, kart, enemy, contact, normal, a, b, depth);
    pass_tag(kart, enemy);
    bomb_kart_bump(kart, enemy);
    fragile_bump(kart, enemy);
    bumper_bump(body, kart, enemy, normal, before);
}

// A slide attack and the horn are encoded into the stick
CALL_HOOK(0x801DC33C, KartGamePad__compress, pad_compress_ex)
void pad_compress_ex(const PADStatus* const status, unsigned char* const data)
{
    const int port = status - JUTGamePad__mPadStatus;

    KartGamePad__compress(status, data);
    if (port < 0 || port >= 4)
    {
        return;
    }
    slide_attack_code(port, status->buttons, data);
    horn_code(port, status->buttons, data);
}

// Lets a bot drive, decodes a slide attack and the horn, and keeps held items on their button
ENTRY_HOOK(0x801D1410, 0x9421FFC0, KartGamePad__expand, pad_expand_ex)  // stwu r1,-64(r1)
void pad_expand_ex(KartGamePad* const pad, const unsigned char* const data)
{
    unsigned char copy[2] = {data[0], data[1]};

    bot_pad(pad, copy);
    const unsigned int horn = horn_press(copy);     // before the slide attack clears its Y
    const unsigned int side = slide_attack_press(copy);
    copy[1] = hold_buttons(pad, copy[1]);
    KartGamePad__expand(pad, copy);
    pad->trigger |= side | horn;
}

// Shows the course name and author, the game mode and the teams over the intro (KartGame::DoChapterOne), then fades
// them out
static short s_intro_opacity STATE = -1;

CALL_HOOK(0x802D73C4, KartGame__DoChapterOne, chapter_one_ex)  // in KartGame::DoStartGoalCtl
void chapter_one_ex(KartGame* game)
{
    KartGame__DoChapterOne(game);
    s_intro_opacity = 255;
}

static void draw_intro_line(const int y, const int size, const char* const text, const unsigned int top,
                            const unsigned int bottom)
{
    const unsigned int alpha = s_intro_opacity;
    draw_middle(SCREEN_WIDTH / 2, y, size, text, faded(top, alpha), faded(bottom, alpha));
}

static void draw_intro()
{
    int mode_top = (SCREEN_HEIGHT - (INTRO_RULE_TOP + INTRO_RULE_SIZE - INTRO_MODE_TOP)) / 2;
    int top = 0, bottom = 0;            // of the text over the intro, for the teams below it

    set_race_port();
    const CourseName* const name = custom_course_loads() ? &s_custom_names[custom_course - 1] : 0;
    if (name)
    {
        const char* const author = name->author;
        const unsigned int alpha = s_intro_opacity;
        char line[64];
        snprintf_(line, sizeof(line), "%s%s%s", course_has_pill(name) ? CONSOLE_PILLS[name->console] : "",
                  course_has_pill(name) ? " " : "", name->name);
        draw_intro_line(INTRO_NAME_TOP, INTRO_NAME_SIZE, line, LIGHT_GOLD, DARK_GOLD);
        const int by_x = (SCREEN_WIDTH - line_width("BY ", INTRO_AUTHOR_SIZE) -
                          line_width(author, INTRO_AUTHOR_SIZE)) / 2;
        const int author_x = draw_line(by_x, INTRO_AUTHOR_TOP, INTRO_AUTHOR_SIZE, "BY ", faded(WHITE, alpha),
                                       faded(PALE, alpha));
        draw_line(author_x, INTRO_AUTHOR_TOP, INTRO_AUTHOR_SIZE, author, faded(WHITE, alpha), faded(PALE, alpha));
        mode_top = INTRO_MODE_TOP;
        top = INTRO_NAME_TOP;
        bottom = INTRO_AUTHOR_TOP + INTRO_AUTHOR_SIZE;
    }
#ifdef GECKOKIT_DEBUG
    char load[24];
    snprintf_(load, sizeof(load), "LOADED IN %d.%02d S", (int)s_course_load, (int)(s_course_load * 100) % 100);
    draw_line(24, 24, INTRO_AUTHOR_SIZE, load, faded(WHITE, s_intro_opacity), faded(PALE, s_intro_opacity));
#endif
    if (race_game_mode)
    {
        draw_intro_line(mode_top, INTRO_MODE_SIZE, MODES[(int)race_game_mode], LIGHT_GOLD, DARK_GOLD);
        const char* const rule = race_game_mode == MODE_KNOCKOUT && race_info()->karts <= 2 ?
                                     KNOCKOUT_OF_TWO : GAME_MODES[(int)race_game_mode].rule;
        draw_intro_line(mode_top + INTRO_RULE_TOP - INTRO_MODE_TOP, INTRO_RULE_SIZE, rule, WHITE, PALE);
        top = top ? top : mode_top;
        bottom = mode_top + INTRO_RULE_TOP + INTRO_RULE_SIZE - INTRO_MODE_TOP;
    }
    draw_team_intro(race_info(), top, bottom, s_intro_opacity);
}

// Drawn first in the race's 2D, so its counters and the pause menu cover the marks
CALL_HOOK(0x80124388, Race2D__drawPlayerMark, draw_player_mark_ex)  // in J2DManager::draw
void draw_player_mark_ex(Race2D* const race2d)
{
    const RaceInfo* const info = race_mgr()->info;

    Race2D__drawPlayerMark(race2d);
    if (s_intro_opacity < 0 && info && with_teams())
    {
        set_race_port();
        GXSetZMode(1, GX_LEQUAL, 0);
        draw_team_marks(info);
        set_race_port();
    }
}

CALL_HOOK(0x801CD918, RaceMgr__drawRace, draw_race_ex)  // in RaceApp::draw
void draw_race_ex(RaceMgr* race)
{
    widen_ortho();
    RaceMgr__drawRace(race);
    if (s_intro_opacity >= 0)
    {
        draw_intro();
        s_intro_opacity -= INTRO_FADE;
    }
    else                                // the rest only once the intro is gone
    {
        draw_balloons(race);
        draw_knockout(race);
        draw_balloons_out(race);
        draw_bobomb_tag(race);
        draw_bomb_karts(race);
        draw_countdown(race);
        draw_teams(race);
    }
    draw_lan_quit();
}
