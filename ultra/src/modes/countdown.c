// Countdown. Each kart has a clock that runs down in the race and gets more time for a hit. At zero the kart is out.

#define COUNTDOWN_START 7200    // frames on every clock at the start, two minutes
#define COUNTDOWN_HIT 300       // for every hit on someone else with an item, five seconds
#define COUNTDOWN_MOST 35940    // 9:59
#define COUNTDOWN_LAPS 9        // with Laps on normal, so the clocks end the race and a kart that finishes got furthest
#define LOW_COLOR 0xFFE040FF
#define BONUS_COLOR 0x60FF60FF

// Based on CTGP-R's countdown. The last kart still in wins once it's past all the others. If it never gets there, the
// one that got furthest wins.
static int s_clocks[RACE_KARTS] STATE;      // frames left
static int s_hits[RACE_KARTS] STATE;        // the frame of the last hit that gave time, which shows as +5
static float s_reached[RACE_KARTS] STATE;   // how far a kart got when it was out or at the goal
static bool s_done[RACE_KARTS] STATE;
static int s_clock_frame STATE;         // the race frame the clocks last ran up to

static void reset_countdown()
{
    for (int i = 0; i < RACE_KARTS; ++i)
    {
        s_clocks[i] = COUNTDOWN_START;
        s_hits[i] = -COUNTDOWN_HIT;
        s_done[i] = 0;
    }
    s_clock_frame = 0;
}

static void countdown(KartChecker* const* const checkers, const int karts)
{
    const int elapsed = s_frame - s_clock_frame;
    s_clock_frame = s_frame;
    int racing = 0, last = 0;
    for (int i = 0; i < karts; ++i)
    {
        if (!s_done[i] && !checkers[i]->goal)
        {
            s_clocks[i] -= elapsed;
            if (s_clocks[i] <= 0)
            {
                s_clocks[i] = 0;
                force_goal(checkers[i]);
                mark_out(i);
            }
        }
        if (!s_done[i] && checkers[i]->goal)
        {
            s_done[i] = 1;
            s_reached[i] = checkers[i]->progress;
        }
        if (!s_done[i])
        {
            ++racing;
            last = i;
        }
    }
    if (racing == 1 && karts > 1)
    {
        bool ahead = 1;
        for (int i = 0; i < karts; ++i)
        {
            ahead &= i == last || s_reached[i] < checkers[last]->progress;
        }
        if (ahead)
        {
            force_goal(checkers[last]);
        }
    }
    if (s_frame == 0)
    {
        return;
    }
    // Rank by how far they got, the karts that are done by where they stopped
    for (int i = 0; i < karts; ++i)
    {
        const float reached = s_done[i] ? s_reached[i] : checkers[i]->progress;
        int rank = 1;
        for (int j = 0; j < karts; ++j)
        {
            const float other = s_done[j] ? s_reached[j] : checkers[j]->progress;
            rank += other > reached || (other == reached && j < i);
        }
        checkers[i]->rank = rank;
        // Once nobody is driving, the one that got furthest has won, even if its clock ran out first
        if (rank == 1 && !racing && karts > 1 && s_is_out[i] && !with_teams())
        {
            back_as_winner(i);
        }
    }
}

// A hit on another kart gives time, from an item or a star
static void countdown_hit(const int owner, const int hit)
{
    if (race_game_mode != MODE_COUNTDOWN || owner < 0 || owner >= RACE_KARTS || hit >= RACE_KARTS || owner == hit ||
        s_done[owner] || s_done[hit])
    {
        return;
    }
    s_clocks[owner] += COUNTDOWN_HIT;
    if (s_clocks[owner] > COUNTDOWN_MOST)
    {
        s_clocks[owner] = COUNTDOWN_MOST;
    }
    s_hits[owner] = s_frame;
}

// Runs in place of KartGame::ItemWatchMan, which the game calls on every kart an item hits
ENTRY_HOOK(0x802AEC2C, 0x9421FFE0, KartGame__ItemWatchMan, item_watch_ex)  // stwu r1,-32(r1)
void item_watch_ex(KartGame* const game, ItemObj* const item)
{
    if (item)
    {
        countdown_hit(item->owner, game->body->kart);
    }
    KartGame__ItemWatchMan(game, item);
}

// A star bump tumbles the kart here without ItemWatchMan. The kart with the star is in rammer.
ENTRY_HOOK(0x802C4140, 0x9421FF50, KartTumble__MakeStarTumble, star_tumble_ex)  // stwu r1,-0xb0(r1)
void star_tumble_ex(KartTumble* const tumble)
{
    KartBody* const body = tumble->body;
    const bool hit = body->car_status & CAR_HIT;
    KartTumble__MakeStarTumble(tumble);
    if (!hit && (body->car_status & CAR_HIT) && body->rammer)
    {
        countdown_hit(body->rammer->kart, body->kart);
    }
}

// One row down, since the row above shows the faces of the karts that are out, as in knockout
static void draw_countdown(const RaceMgr* const race)
{
    const RaceInfo* const info = race->info;

    if (race_game_mode != MODE_COUNTDOWN || !info)
    {
        return;
    }
    const int screens = info->screens;
    int shown[4];
    bool racing = 0;
    for (int i = 0; i < screens && i < 4; ++i)
    {
        shown[i] = screen_kart(info, i);
        racing |= shown[i] >= 0 && !s_done[shown[i]];
    }
    if (!racing)
    {
        return;     // the race is over
    }

    set_race_port();
    for (int i = 0; i < screens && i < 4; ++i)
    {
        const int kart = shown[i];
        if (kart < 0)
        {
            continue;
        }
        const Screen screen = race_screen(info, i);
        const int size = screen.height / CLOCK_LINES, middle = screen.left + screen.width / 2;
        const int y = screen.top + CLOCK_MARGIN + size + 4;
        if (s_clocks[kart] == 0)
        {
            draw_middle(middle, y, size, "TIME UP", WHITE, HURRY_COLOR);
            continue;
        }
        const int seconds = (s_clocks[kart] + 59) / 60;
        char clock[8];
        snprintf_(clock, sizeof(clock), "%d:%02d", seconds / 60, seconds % 60);
        const bool hurry = seconds <= 10;
        const int text = size + (hurry && s_frame % 30 < 15 ? size / 6 : 0);
        const int end = draw_middle(middle, y - (text - size) / 2, text, clock, WHITE,
                                    hurry ? HURRY_COLOR : seconds <= 30 ? LOW_COLOR : PALE);
        if (s_frame - s_hits[kart] < 60)
        {
            draw_line(end + size / 3, y, size, "+5", WHITE, BONUS_COLOR);
        }
    }
    int order[RACE_KARTS];
    for (int i = 0; i < s_out_count; ++i)
    {
        order[i] = s_knocked[i];
    }
    if (s_out_count)
    {
        draw_faces(info, order, s_out_count);
    }
}

// The game ends a race with only players when all but one are at the goal. Here the last one may drive on to get past
// the others, so the race ends when every player is at the goal.
CALL_HOOK(0x801A0770, RaceDirector__checkRaceEndForRace, race_end_ex)
bool race_end_ex(RaceDirector* director)
{
    const RaceMgr* const race = race_mgr();

    if (race_game_mode != MODE_COUNTDOWN)
    {
        return RaceDirector__checkRaceEndForRace(director);
    }
    const RaceInfo* const info = race->info;
    const int karts = info->karts;
    KartChecker* const* const checkers = race->checkers;
    for (int i = 0; i < karts && i < RACE_KARTS; ++i)
    {
        if (kart_has_player(i) && !checkers[i]->goal)
        {
            return 0;
        }
    }
    return 1;
}

