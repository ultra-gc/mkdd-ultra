// The game modes of the Ultra menu's first row, and what they share

#define ROULETTE_FRAMES 720     // every 12 seconds
#define ACCELERATE 0.4f         // the last lap that much faster
#define CLOCK_MARGIN 10         // the bomb and the clock, from the top of a screen
#define CLOCK_LINES 12          // countdown's clock and the faces are a screen's height divided by this
#define CLOCK_COLOR 0xFFB040FF
#define HURRY_COLOR 0xFF3020FF
#define ZONE_TINT 0xFF5050FF        // a face in a draw_faces row, for a kart that isn't out
#define FACES_LEFT 130              // the row of faces on one screen, between the rank (to 118 from the left)
#define FACES_RIGHT 243             // and the TIME (from 235 from the right), also in 16:9

static const char* const MODES[] = {"normal", "balloon race", "knockout", "item roulette", "countdown", "shell shock",
                                    "bob-omb tag", "accelerate"};
// Each entry of MODES has its menu text (the game's font has no comma, apostrophe, parentheses or percent sign), icon
// and colors, the rule shown in the race intro, and where it works. Knockout is orange so it doesn't look selected.
typedef struct
{
    const char* about;
    const char* icon;
    unsigned int top, bottom;
    const char* rule;
    int where;
} GameMode;
static const GameMode GAME_MODES[] = {
    {"A normal race.", "item_kinoko.bti", 0xFFFFFFFF, 0xA0B4D2FF, "", RACES | BATTLES},
    {"Every kart has balloons. Lose them all and you are out!", "cup_pict_balloon.bti", 0xFFB9E1FF, 0xE6287DFF,
     "Lose all your balloons and you are out!", RACES},
    {"Each new lap of the leader puts the last karts out until two are left!",
     "item_thunder.bti", 0xFFD2A0FF, 0xF0641EFF, "At every new lap the last karts are out!", RACES},
    {"Everyone with empty hands gets a new item every 12 seconds!", "item_dummybox.bti", 0xFFF064FF, 0xC850FFFF,
     "A new item every 12 seconds!", RACES | BATTLES},
    {"Two minutes on your clock. At zero you are out! Hit others to win time!", "item_kame_red.bti", 0xFFA08CFF,
     0xD21E1EFF, "Hit others with items to win time!", RACES},
    {"Shells are unstoppable and are everywhere!", "item_kame_green.bti", 0xBEFF8CFF, 0x1EA028FF,
     "Only green shells and they keep bouncing!", RACES | IN(BALLOON_BATTLE) | IN(ESCAPE_BATTLE)},
    {"The leader gets a bob-omb that goes off in 20 seconds. Bump someone to pass it on!", "item_bomb_hei.bti",
     0xD7BEFFFF, 0x6E3CD2FF, "Bump into someone to pass on the bob-omb!", RACES},
    {"Everyone gets faster with every lap!", "item_goldenkinoko.bti", 0xAAF5FFFF, 0x1E82FFFF,
     "Everyone gets faster with every lap!", RACES},
};
SAME_COUNT(MODES, GAME_MODES);
#define KNOCKOUT_OF_TWO "With two karts nobody goes out!"

static int s_frame STATE;               // the race frame (race_frame) at the last check_rank_ex (race.c)

// Takes a kart out of the race with KartChecker::setForceGoal, which fills in the lap times from mLap on (-1 before
// the start line)
static void force_goal(KartChecker* const checker)
{
    if (checker->lap < 0)
    {
        checker->lap = 0;
    }
    const int lap = checker->lap, time = checker->total_time;
    KartChecker__setForceGoal(checker);
    // setForceGoal made up a time for the remaining laps. A Grand Prix keeps it, since the time breaks ties on points.
    if (race_info()->mode != GRAND_PRIX)
    {
        checker->total_time = time;
    }
    for (int i = lap; i < checker->laps; ++i)
    {
        checker->lap_times[i] = checker->lap_splits[i] = RACE_TIME_NONE;
    }
}

// The leader's lap among the karts still in, from 0
static int leader_lap(KartChecker* const* const checkers, const int karts, const signed char* const out)
{
    int lap = 0;
    for (int i = 0; i < karts; ++i)
    {
        if (!(out && out[i]) && checkers[i]->lap > lap)
        {
            lap = checkers[i]->lap;
        }
    }
    return lap;
}

// The karts that are out in the order they went out, and on which lap (not in a battle or countdown)
static signed char s_knocked[RACE_KARTS] STATE;
static signed char s_is_out[RACE_KARTS] STATE;
static signed char s_out_lap[RACE_KARTS] STATE;
static char s_out_count STATE;

#define EFFECT_VANISH 0xC               // the puff of smoke of a Balloon Battle loser

// A kart that's out is at the goal (force_goal), which would show GOAL! on its screen. While the Goal2D calls run it
// counts as out of a battle instead, so it gets LOSE.
static void goal_banners(void (*const run)(Goal2D*), Goal2D* const goal)
{
    const RaceInfo* const info = race_info();
    const bool banners = race_game_mode == MODE_KNOCKOUT || race_game_mode == MODE_BALLOON_RACE ||
                         race_game_mode == MODE_COUNTDOWN;
    const int karts = banners && info ? info->karts : 0;
    bool at_goal[RACE_KARTS];

    for (int i = 0; i < karts; ++i)
    {
        if (s_is_out[i])
        {
            at_goal[i] = kart_checker(i)->goal;
            kart_checker(i)->goal = 0;
            J2DManager__spManager->retired[i] = 1;
        }
    }
    run(goal);
    for (int i = 0; i < karts; ++i)
    {
        if (s_is_out[i])
        {
            kart_checker(i)->goal = at_goal[i];
        }
    }
}

typedef struct
{
    union
    {
        FIELD(0x00, bool, shows);                   // its GOAL! or LOSE is drawn
        FIELD(0x01, bool, shows_retired);
        FIELD(0x04, int, frame);
        SIZE(0x10);
    };
} GoalBanner;

struct Goal2D
{
    union
    {
        FIELD(0x94, J2DPicture*, lose[4]);          // retire.blo's picture, per screen
        FIELD(0xAC, GoalBanner, banners[4]);        // and per screen how far its banner has run
    };
};

// With teams a kart that's out can still win with its team, so it says OUT! instead of LOSE. A retry keeps the
// pictures, so LOSE is put back.
static void out_banners(Goal2D* const goal)
{
    const RaceInfo* const info = race_info();

    if (!info || !with_teams())
    {
        return;
    }
    for (int i = 0; i < info->screens && i < 4; ++i)
    {
        const int kart = J2DManager__getStatus2Kart(i);
        if (kart < 0 || kart >= RACE_KARTS)
        {
            continue;
        }
        const bool out = s_is_out[kart] && !bomb_still_in(kart);
        if (out || J2DManager__spManager->retired[kart])
        {
            J2DPicture* const picture = goal->lose[i];
            picture->vtable->change_texture(picture, image_named(out ? "ultra_out.bti" : "MiniGame2DLose00.bti"), 0);
        }
    }
}

static signed char s_back_as_winner STATE = -1;     // the kart whose banner back_as_winner starts over

// Removes its LOSE and starts GOAL! from the beginning
static void winner_banner(Goal2D* const goal)
{
    const RaceInfo* const info = race_info();

    for (int i = 0; info && s_back_as_winner >= 0 && i < info->screens && i < 4; ++i)
    {
        if (J2DManager__getStatus2Kart(i) == s_back_as_winner)
        {
            goal->banners[i].shows = goal->banners[i].shows_retired = 0;
            goal->banners[i].frame = 0;
        }
    }
    s_back_as_winner = -1;
}

CALL_HOOK(0x801244F0, Goal2D__calc, goal_calc_ex)  // in J2DManager::calc
void goal_calc_ex(Goal2D* const goal)
{
    out_banners(goal);
    winner_banner(goal);
    goal_banners(Goal2D__calc, goal);
}

CALL_HOOK(0x801243D0, Goal2D__drawGoal, draw_goal_ex)  // in J2DManager::draw
void draw_goal_ex(Goal2D* const goal)
{
    goal_banners(Goal2D__drawGoal, goal);
}

CALL_HOOK(0x801243D8, Goal2D__drawRetire, draw_retire_ex)
void draw_retire_ex(Goal2D* const goal)
{
    goal_banners(Goal2D__drawRetire, goal);
}

static void reset_out_karts()
{
    for (int i = 0; i < RACE_KARTS; ++i)
    {
        s_is_out[i] = 0;
    }
    s_out_count = 0;
}

static void mark_out(const int kart)
{
    s_knocked[(int)s_out_count++] = kart;
    s_is_out[kart] = 1;
}

static void knock_out(KartChecker* const* const checkers, const int kart, const int lap)
{
    mark_out(kart);
    s_out_lap[kart] = lap;
    force_goal(checkers[kart]);
}

static unsigned char s_shadows[RACE_KARTS] STATE;   // what vanish took from a kart's shadow

// What KartGame::DoChapterBalloon does to a Balloon Battle loser. Without GAME_IN_PLAY no physics run for the kart and
// nothing hits it.
static void vanish(const int kart)
{
    KartBody* const body = kart_body(kart);

    s_shadows[kart] = body->shadow->flags & 0x0F;

    JPEffectPerformer__setEffect(EFFECT_VANISH, kart, body->pos, 2);
    KartItem__ReleseWanWan(body->item);
    KartGame__DoStopItm(body->game);
    KartCrash__ClearMatchlessTimer(body->crash);
    if (body->car_status & CAR_STAR)
    {
        KartSound__DoStarStopSound(kart_ctrl()->sounds[kart]);
    }
    KartThunder__ClearThunder(body->thunder);   // its timer stops with the kart, so everyone would keep the tiny sound
    KartSoundMgr__dispose(kart_ctrl()->sounds[kart]->manager);
    stEffectMgr__setExhaustStop(stEffectMgr__spManager, kart, 1);
    body->game_status &= ~GAME_IN_PLAY;
    body->shadow->flags &= 0xF0;
    race_mgr()->drawer->karts[kart].hidden = 0xFFFF;
}

// A kart that's out won after all, so it reappears where it vanished, with GOAL!
static void back_as_winner(const int kart)
{
    s_is_out[kart] = 0;
    J2DManager__spManager->retired[kart] = 0;
    s_back_as_winner = kart;
    if (kart_gone(kart))
    {
        KartBody* const body = kart_body(kart);

        body->game_status |= GAME_IN_PLAY;
        body->shadow->flags |= s_shadows[kart];
        race_mgr()->drawer->karts[kart].hidden = 0;
        stEffectMgr__setExhaustStop(stEffectMgr__spManager, kart, 0);
        JPEffectPerformer__setEffect(EFFECT_VANISH, kart, body->pos, 2);
    }
}

// Karts that are out vanish as soon as they aren't in a rescue, a cannon or a pipe
static void vanish_out_karts()
{
    for (int kart = 0; kart < race_info()->karts && kart < RACE_KARTS; ++kart)
    {
        if (s_is_out[kart] && !kart_gone(kart) && !KartCheck__CheckSpecialDyn(kart_body(kart)->check))
        {
            vanish(kart);
        }
    }
}

// The game still checks item boxes for a kart without GAME_IN_PLAY, so one standing on a box keeps breaking it
ENTRY_HOOK(0x801F3B7C, 0x9421FFE0, GeographyObjManager__Collide_norm, collide_norm_ex)  // stwu r1,-32(r1)
void collide_norm_ex(void* const manager, void* const object, const int* const kart, void* const pos,
                     void* const size)
{
    if (!kart_gone(*kart))
    {
        GeographyObjManager__Collide_norm(manager, object, kart, pos, size);
    }
}

// The karts that are out get the bottom ranks, the first one out last
static void out_ranks(KartChecker* const* const checkers, const int karts)
{
    int ranks[RACE_KARTS];
    int next = 1;

    if (!s_out_count)
    {
        return;
    }
    for (int i = 0; i < karts; ++i)
    {
        ranks[i] = checkers[i]->rank;     // as the game has them, in case two share one
    }
    for (int rank = 1; rank <= karts; ++rank)
    {
        for (int i = 0; i < karts; ++i)
        {
            if (!s_is_out[i] && checkers[i]->rank == rank)
            {
                ranks[i] = next++;
            }
        }
    }
    for (int i = 0; i < s_out_count; ++i)
    {
        ranks[(int)s_knocked[i]] = karts - i;
    }
    for (int i = 0; i < karts; ++i)
    {
        checkers[i]->rank = ranks[i];
    }
}

// KartCrash::DoDecBalloon only takes a balloon in Balloon Battle, so in balloon race balloon_hit does what
// KartChecker::decBalloon does there. KartGame::DoChapterFive only counts the matchless timer down in a battle, so
// balloon_race does it, or a kart that lost a balloon couldn't be hit again.
#define BALLOON_REST 180                // frames after losing a balloon before the next can go
#define BALLOON_MATCHLESS 200           // KartCrash::mMatchlessTimer after it, as in battle
#define BALLOON_SOUND 0x40052           // what KartCrash::DoDecBalloon plays

static int s_balloon_lost[RACE_KARTS] STATE;    // the frame each kart last lost one

static void reset_balloon_race()
{
    for (int i = 0; i < RACE_KARTS; ++i)
    {
        s_balloon_lost[i] = -BALLOON_REST;
    }
}

CALL_HOOK(0x802A4CD8, KartCrash__DoDecBalloon, balloon_hit)  // in KartStrat::MovingSpinClear
CALL_HOOK(0x802A4D4C, KartCrash__DoDecBalloon, balloon_hit)  // in KartStrat::MovingHalfSpinClear
CALL_HOOK(0x802A4EEC, KartCrash__DoDecBalloon, balloon_hit)  // in KartStrat::RollCrashClear
CALL_HOOK(0x802BF5BC, KartCrash__DoDecBalloon, balloon_hit)  // in KartRescue::DoCheckEnd
void balloon_hit(KartCrash* const crash)
{
    KartCrash__DoDecBalloon(crash);
    if (race_game_mode != MODE_BALLOON_RACE)
    {
        return;
    }
    const int kart = crash->body->kart;
    if (kart >= RACE_KARTS)
    {
        return;
    }
    KartChecker* const checker = kart_checker(kart);
    if (checker->goal || race_mgr()->director->race_end || checker->balloons <= 0 ||
        s_frame - s_balloon_lost[kart] < BALLOON_REST)
    {
        return;
    }
    checker->balloons--;
    s_balloon_lost[kart] = s_frame;
    KartSound__DoKartsetSeSound(kart_sound(kart), BALLOON_SOUND);
    crash->matchless = BALLOON_MATCHLESS;
}

static void balloon_race(KartChecker* const* const checkers, const int karts)
{
    int left = -1;
    int racing = 0;

    for (int i = 0; i < karts; ++i)
    {
        KartCrash__DoMatchlessTimer(kart_body(i)->crash);
        if (!s_is_out[i] && !checkers[i]->goal && checkers[i]->balloons <= 0)
        {
            knock_out(checkers, i, leader_lap(checkers, karts, s_is_out));
        }
        if (!s_is_out[i])
        {
            ++racing;
            left = i;
        }
    }
    // The last kart left wins, and so does a team once nobody outside it is left to fight
    bool over = karts > 1 && racing == 1;
    if (karts > 1 && racing > 1 && with_teams())
    {
        over = 1;
        for (int i = 0; i < karts; ++i)
        {
            over &= s_is_out[i] || i == left || teammates(i, left);
        }
    }
    if (over && with_teams())
    {
        s_last_team = s_teams[left];
    }
    for (int i = 0; over && i < karts; ++i)
    {
        if (!s_is_out[i] && !checkers[i]->goal)
        {
            force_goal(checkers[i]);
        }
    }
    out_ranks(checkers, karts);
}

// Accelerate. The top speeds from KartBody::InitBodySetting also drive mushrooms, mini-turbos and CPU speed, so scaling
// them speeds all of that up. They're scaled every frame from what the game set, in case it sets them again.
static float s_speed_cap STATE;                     // of the class, as set_speeds left it at the start of the race
static float s_top_speeds[RACE_KARTS][4] STATE;     // of every kart as the game set them,
static float s_top_written[RACE_KARTS][4] STATE;    // and as accelerate made them
static bool s_top_saved STATE;

// Runs at the start of a race (race_start_ex)
static void start_accelerate()
{
    s_speed_cap = *SPEED_CAP;
    s_top_saved = 0;
}

static void accelerate(KartChecker* const* const checkers, const int karts)
{
    const int laps = checkers[0]->laps;
    const int lap = leader_lap(checkers, karts, 0);
    const float factor = laps < 2 ? 1.0f : 1.0f + ACCELERATE * (lap < laps - 1 ? lap : laps - 1) / (laps - 1);

    *SPEED_CAP = s_speed_cap * factor;
    for (int i = 0; i < karts; ++i)
    {
        float* const speeds = kart_body(i)->top_speed;
        for (int k = 0; k < 4; ++k)
        {
            if (!s_top_saved || speeds[k] != s_top_written[i][k])
            {
                s_top_speeds[i][k] = speeds[k];
            }
            speeds[k] = s_top_written[i][k] = s_top_speeds[i][k] * factor;
        }
    }
    s_top_saved = 1;
}

// A row of faces at the top of every screen. On one screen it fits between the rank and the TIME.
static void draw_faces(const RaceInfo* const info, const int* const order, const int count)
{
    const bool between = info->screens == 1 && info->mode != BALLOON_BATTLE;

    set_race_port();
    for (int i = 0; i < info->screens && i < 4; ++i)
    {
        const int kart = screen_kart(info, i);
        if (kart < 0 || armed_bomb(kart))
        {
            continue;
        }
        const Screen screen = race_screen(info, i);
        const int left = screen.left + (between ? FACES_LEFT : 0);
        const int width = screen.width - (between ? FACES_LEFT + FACES_RIGHT : 0);
        int size = screen.height / CLOCK_LINES;
        if (count * (size + 2) - 2 > width)
        {
            size = (width + 2) / count - 2;
        }
        const int y = screen.top + CLOCK_MARGIN;
        int x = left + (width - (count * (size + 2) - 2)) / 2;
        for (int k = 0; k < count; ++k)
        {
            const int who = order[k];
            const char* const face = kart_face(info, who);
            const bool out = s_is_out[who];
            if (face)
            {
                draw_colored_icon(face, x, y, size, out ? WHITE : ZONE_TINT);
            }
            if (out && armed_bomb(who))
            {
                draw_icon("item_bomb_hei.bti", x + size / 2, y + size / 2, size / 2);
            }
            else if (out)
            {
                draw_middle(x + size * 3 / 4, y + size / 2, size / 2, "X", WHITE, HURRY_COLOR);
            }
            x += size + 2;
        }
    }
}

static void balloons_out(KartChecker* const* const checkers, const int karts)
{
    for (int i = 0; i < karts; ++i)
    {
        if (!s_is_out[i] && checkers[i]->balloons <= 0)
        {
            mark_out(i);
        }
    }
}

// Also in balloon race, where a kart that's out vanishes and nobody would see who it was
static void draw_balloons_out(const RaceMgr* const race)
{
    const RaceInfo* const info = race->info;
    int order[RACE_KARTS];

    if (!info || (info->mode != BALLOON_BATTLE && race_game_mode != MODE_BALLOON_RACE) || !s_out_count ||
        race->director->race_end)
    {
        return;
    }
    for (int i = 0; i < s_out_count; ++i)
    {
        order[i] = s_knocked[i];
    }
    draw_faces(info, order, s_out_count);
}

// Item roulette gives every kart with an empty hand what a double item box gives
static void item_roulette(KartChecker* const* const checkers, const int karts)
{
    ItemObjMgr* const items = item_mgr();

    if (no_items())
    {
        return;
    }
    for (int i = 0; i < karts; ++i)
    {
        const int frame = checkers[i]->frame;
        if (frame > 0 && frame % ROULETTE_FRAMES == 0 && !checkers[i]->goal && !armed_bomb(i) &&
            ItemObjMgr__IsAvailableRollingSlot(items, i, DOUBLE_BOX))
        {
            no_box_item(i);
            ItemObjMgr__startItemShuffleDouble(items, i);
        }
    }
}

// A retry restores what a kart lost when it vanished, except its exhaust (stEffectMgr::reset leaves that flag)
static void karts_back()
{
    for (int kart = 0; kart < RACE_KARTS; ++kart)
    {
        if (s_is_out[kart])
        {
            stEffectMgr__setExhaustStop(stEffectMgr__spManager, kart, 0);
        }
    }
}

static void reset_modes()
{
    s_frame = 0;
    s_back_as_winner = -1;
    reset_out_karts();
    reset_balloon_race();
}

// RaceBGMPlayer::calc only checks for the goal from the final lap on, which a player out before it never reaches
#define BGM_TRACK 4
#define BGM_GOAL 5
static void goal_music(const RaceMgr* const race, KartChecker* const* const checkers, const int karts)
{
    bool players = 0;

    if (race->bgm->state != BGM_TRACK)
    {
        return;
    }
    for (int i = 0; i < karts; ++i)
    {
        if (kart_has_player(i))
        {
            if (!checkers[i]->goal)
            {
                return;
            }
            players = 1;
        }
    }
    if (players)
    {
        race->bgm->state = BGM_GOAL;
    }
}

// How many walls a green or giant shell may hit before it breaks (ItemGTurtle::sMaxColWallNum), in a race and in a
// battle. Shell shock sets them to 255.
static unsigned char* const SHELL_WALLS[] = {(unsigned char*)0x803C9E7C, (unsigned char*)0x803C9E7D,
                                             (unsigned char*)0x803C9EA0, (unsigned char*)0x803C9EA1};
static unsigned char s_shell_walls[COUNT(SHELL_WALLS)] STATE;
static bool s_shell_walls_saved STATE;

static void set_shell_walls(const bool endless)
{
    if (!s_shell_walls_saved)
    {
        for (int i = 0; i < COUNT(SHELL_WALLS); ++i)
        {
            s_shell_walls[i] = *SHELL_WALLS[i];
        }
        s_shell_walls_saved = 1;
    }
    for (int i = 0; i < COUNT(SHELL_WALLS); ++i)
    {
        *SHELL_WALLS[i] = endless ? 255 : s_shell_walls[i];
    }
}
