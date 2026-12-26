// Knockout. When the leader starts a new lap, the last karts go out. It also shows the lap's rule, the red rank,
// DANGER! and SAFE! on screen.

#define RULE_AFTER_GO 80            // LAP N TOP K STAY! once the game's START is gone,
#define RULE_FRAMES 180             // for three seconds
#define ZONE_DELAY 24               // DANGER! once a kart has been in the knockout zone this long,
#define DANGER_FRAMES 72            // for this long,
#define DANGER_GAP 180              // and not again on its screen this soon
#define SAFE_FRAMES 48              // SAFE! and the gold rank after a cut, then the next lap's rule
#define PULSE_FROM 0.7f             // the red rank beats in the last part of the leader's lap,
#define PULSE_SLOW 48.0f            // a beat of this many frames at its start,
#define PULSE_FAST 21.0f            // this many at the line, and no faster for players sensitive to flashing
#define PULSE_GROW 0.08f
#define SAFE_GROW 0.12f
#define ZONE_TOP 0xFF5032FF         // a deep red, since the game's own 5th is salmon
#define ZONE_BOTTOM 0xAF0000FF
#define BEAT_TOP 0xFF9628FF
#define BEAT_BOTTOM 0xFF0A00FF
#define SAFE_TOP 0xFFFFDCFF
#define SAFE_BOTTOM 0xFFAA00FF
#define DANGER_TEXT 0.3f            // DANGER! at this fraction of the rank's height
#define DANGER_TOP 0xFFEBC8FF
#define DANGER_BOTTOM 0xE60A00FF
#define LAP_GOLD 0xFFE696FF         // the bottom color of LAP N above the rule
#define SE_LAKITU_SIGNAL 0x20006    // a light of Lakitu's start signal, when the beat starts
#define SE_TIME_UP 0x20027          // Shine Thief's clock hitting zero, at a cut

// Two stay for the final lap, the others go out evenly on the laps before it (8 karts, 3 laps: 5 stay, then 2)
static int knockout_stay(const int karts, const int laps, const int lap)
{
    if (karts <= 2 || lap <= 0 || lap >= laps)
    {
        return karts;
    }
    return 2 + ((karts - 2) * (laps - 1 - lap) + laps - 2) / (laps - 1);
}

static int s_rule_at STATE;
static signed char s_rule_lap STATE;        // the leader's lap it's for, -1 before the start
static int s_cut_at STATE;                  // the frame of the last cut
static signed char s_beat_lap STATE;        // the lap whose beat started
static float s_beats STATE;                 // progress of the beat, in beats
static bool s_beating STATE;                // the leader is in the last part of its lap
static int s_next_stay STATE;               // how many stay at the next cut, all of them on a lap without one
static int s_zone_from[RACE_KARTS] STATE;   // the frame a kart entered the zone, -1 while it's outside
static int s_danger_at[RACE_KARTS] STATE;   // the frame its DANGER! appeared
static bool s_at_risk[RACE_KARTS] STATE;    // while the rank beat: in the zone or on the last place that stays
static bool s_saved[RACE_KARTS] STATE;      // at risk and still in after the cut, so it gets SAFE!

static void reset_knockout()
{
    s_rule_lap = s_beat_lap = -1;
    s_rule_at = 0;
    s_cut_at = -SAFE_FRAMES;
    s_beats = 0.0f;
    s_beating = 0;
    s_next_stay = RACE_KARTS;
    for (int i = 0; i < RACE_KARTS; ++i)
    {
        s_zone_from[i] = -1;
        s_danger_at[i] = -DANGER_GAP;
        s_at_risk[i] = s_saved[i] = 0;
    }
}

// How far along its lap the leader of the karts still in is, 0 to 1
static float leader_part(KartChecker* const* const checkers, const int karts, const int lap)
{
    float furthest = 0.0f;
    for (int i = 0; i < karts; ++i)
    {
        if (!s_is_out[i] && checkers[i]->progress > furthest)
        {
            furthest = checkers[i]->progress;
        }
    }
    const float part = furthest - lap;
    return part < 0.0f ? 0.0f : part > 1.0f ? 1.0f : part;
}

static bool rule_up()
{
    return s_frame < s_rule_at + RULE_FRAMES;
}

// Runs on the frame after a cut, and as the leader goes around
static void knockout_signs(KartChecker* const* const checkers, const int karts, const int lap, const bool cut)
{
    s_next_stay = knockout_stay(karts, checkers[0]->laps, lap + 1);
    const bool cut_lap = s_next_stay < karts - s_out_count;
    if (s_frame > 0 && lap != s_rule_lap)
    {
        s_rule_at = s_frame + (s_rule_lap < 0 ? RULE_AFTER_GO : cut ? SAFE_FRAMES : 0);
        s_rule_lap = lap;
    }
    const float part = leader_part(checkers, karts, lap);
    const bool beating = cut_lap && part >= PULSE_FROM;
    const bool beat_starts = beating && s_beat_lap != lap;
    s_beating = beating;
    if (beat_starts)
    {
        s_beat_lap = lap;
        s_beats = 0.0f;
        play_sound(SE_LAKITU_SIGNAL);
    }
    if (beating && !race_paused())     // RaceMgr::calcRace gets the ranks while paused too
    {
        s_beats += 1.0f / (PULSE_SLOW + (PULSE_FAST - PULSE_SLOW) * (part - PULSE_FROM) / (1.0f - PULSE_FROM));
    }
    for (int i = 0; i < karts; ++i)
    {
        const bool racing = !s_is_out[i] && !checkers[i]->goal;
        if (!cut_lap || !racing || checkers[i]->rank <= s_next_stay)
        {
            s_zone_from[i] = -1;
        }
        else if (s_zone_from[i] < 0)
        {
            s_zone_from[i] = s_frame;
        }
        s_at_risk[i] |= beating && racing && checkers[i]->rank >= s_next_stay;
        if (s_zone_from[i] >= 0 && (s_frame - s_zone_from[i] == ZONE_DELAY || beat_starts) && !rule_up() &&
            s_frame - s_danger_at[i] >= DANGER_GAP)
        {
            s_danger_at[i] = s_frame;
        }
    }
}

// Runs after RaceMgr::checkRankForRace has ranked the karts
static void knockout(KartChecker* const* const checkers, const int karts)
{
    const int lap = leader_lap(checkers, karts, s_is_out);
    const int stay = knockout_stay(karts, checkers[0]->laps, lap);
    const bool cut = karts - s_out_count > stay;

    while (karts - s_out_count > stay)
    {
        int last = -1;
        for (int i = 0; i < karts; ++i)
        {
            if (!s_is_out[i] && !checkers[i]->goal && (last < 0 || checkers[i]->rank > checkers[last]->rank))
            {
                last = i;
            }
        }
        if (last < 0)
        {
            break;
        }
        knock_out(checkers, last, lap);
    }
    out_ranks(checkers, karts);
    if (cut)
    {
        s_cut_at = s_frame;
        play_sound(SE_TIME_UP);
        for (int i = 0; i < karts; ++i)
        {
            s_saved[i] = s_at_risk[i] && !s_is_out[i];
            s_at_risk[i] = 0;
        }
    }
    knockout_signs(checkers, karts, lap, cut);
}

// The rank's colors and its scale, 1 being the game's size, or 0 to draw it unchanged
static float rank_look(const int kart, unsigned int* const top, unsigned int* const bottom)
{
    if (kart < 0 || s_frame == 0)
    {
        return 0.0f;
    }
    if (s_saved[kart] && s_frame - s_cut_at < SAFE_FRAMES)
    {
        *top = SAFE_TOP;
        *bottom = SAFE_BOTTOM;
        return 1.0f + SAFE_GROW;
    }
    if (s_zone_from[kart] < 0)
    {
        return 0.0f;
    }
    // Up and down in a beat, eased at both ends
    const float swing = 2.0f * (s_beats - (int)s_beats) - 1.0f;
    const float half = s_beating ? 1.0f - (swing < 0.0f ? -swing : swing) : 0.0f;
    const float beat = half * half * (3.0f - 2.0f * half);
    const int step = (int)(beat * 255.0f);
    *top = mixed(ZONE_TOP, BEAT_TOP, step, 255);
    *bottom = mixed(ZONE_BOTTOM, BEAT_BOTTOM, step, 255);
    return 1.0f + PULSE_GROW * beat;
}

typedef struct
{
    float x, y, width, height;
} RankBox;
static RankBox s_rank_boxes[4] STATE;   // where each screen's rank was drawn this frame, for its DANGER!

// Hooked on K2DPicture::drawK2D because widescreen.c already hooks the Race2D::draw calls. The rank gets our corner
// colors for the draw and its own back after, keeping the alpha that fades it.
ENTRY_HOOK(0x8012C798, 0x9421FF80, K2DPicture__drawK2D, draw_k2d_ex)  // stwu r1,-0x80(r1)
void draw_k2d_ex(J2DPicture* const picture, const float x, const float y, const float width, const float height,
                 const bool tev_mode)
{
    const Race2D* const race2d = Race2D__mThis;
    const RaceInfo* const info = race_info();
    if (race_game_mode != MODE_KNOCKOUT || !info || !race2d || !picture->visible)
    {
        K2DPicture__drawK2D(picture, x, y, width, height, tev_mode);
        return;
    }
    int screen = -1;
    bool second = 0;
    for (int i = 0; i < info->screens && i < 4 && screen < 0; ++i)
    {
        for (int k = 0; k < RACE_KARTS; ++k)
        {
            second |= i < 2 && race2d->ranks_two[i][k] == picture;
            if (race2d->ranks[i][k] == picture || (i < 2 && race2d->ranks_two[i][k] == picture))
            {
                screen = i;
            }
        }
    }
    unsigned int top = 0, bottom = 0;
    const float grow = screen >= 0 ? rank_look(screen_kart(info, screen), &top, &bottom) : 0.0f;
    if (grow == 0.0f)
    {
        K2DPicture__drawK2D(picture, x, y, width, height, tev_mode);
        return;
    }
    unsigned int corners[4];
    for (int i = 0; i < 4; ++i)
    {
        corners[i] = picture->corners[i];
        picture->corners[i] = ((i < 2 ? top : bottom) & ~0xFF) | (corners[i] & 0xFF);
    }
    const float wide = width * grow, high = height * grow;
    const RankBox box = {x - (wide - width) / 2, y - (high - height) / 2, wide, high};
    K2DPicture__drawK2D(picture, box.x, box.y, wide, high, tev_mode);
    for (int i = 0; i < 4; ++i)
    {
        picture->corners[i] = corners[i];
    }
    if (!second)
    {
        s_rank_boxes[screen] = box;
    }
}

// Above the rank on four screens, where LAP is beside it
static void draw_danger(const Screen* const screen, const RankBox* const rank)
{
    const int size = (int)(rank->height * DANGER_TEXT);
    const int width = line_width("DANGER!", size);
    int x, y;
    if (race_info()->screens > 2)
    {
        x = (int)(rank->x + rank->width / 2) - width / 2;
        y = (int)rank->y - size;
    }
    else
    {
        const bool left = rank->x + rank->width / 2 < screen->left + screen->width / 2;
        x = left ? (int)(rank->x + rank->width) : (int)rank->x - width;
        y = (int)(rank->y + (rank->height - size) / 2);
    }
    const int margin = screen->width / 40;
    x = x < screen->left + margin ? screen->left + margin : x;
    x = x + width > screen->left + screen->width - margin ? screen->left + screen->width - margin - width : x;
    draw_line(x, y, size, "DANGER!", DANGER_TOP, DANGER_BOTTOM);
}

static void draw_rule(const Screen* const screen)
{
    char line[16];
    const int middle = screen->left + screen->width / 2;
    snprintf_(line, sizeof(line), "TOP %d STAY!", s_next_stay);
    int size = screen->height / 9;
    if (line_width(line, size) > screen->width * 9 / 10)
    {
        size = size * screen->width * 9 / 10 / line_width(line, size);
    }
    const int lap = size * 6 / 10;
    const int y = screen->top + screen->height * 3 / 10 - (lap + size) / 2;
    char number[8];
    snprintf_(number, sizeof(number), "LAP %d", s_rule_lap + 1);
    draw_middle(middle, y, lap, number, WHITE, LAP_GOLD);
    draw_middle(middle, y + lap, size, line, LIGHT_GOLD, DARK_GOLD);
}

// The ranks are drawn in draw_k2d_ex
static void draw_knockout(const RaceMgr* const race)
{
    const RaceInfo* const info = race->info;

    if (race_game_mode != MODE_KNOCKOUT || !info || s_frame == 0)
    {
        return;
    }
    const int karts = info->karts;
    KartChecker* const* const checkers = race->checkers;
    const bool cut_lap = s_next_stay < karts - s_out_count;
    int last_cut = 0;
    bool racing = 0;
    for (int i = 0; i < karts; ++i)
    {
        if (s_is_out[i] && s_out_lap[i] > last_cut)
        {
            last_cut = s_out_lap[i];
        }
        racing |= !checkers[i]->goal;
    }
    if (!racing)
    {
        return;
    }

    set_race_port();
    for (int i = 0; i < info->screens && i < 4; ++i)
    {
        const int kart = screen_kart(info, i);
        if (kart < 0 || s_is_out[kart] || checkers[kart]->goal)
        {
            continue;
        }
        const Screen screen = race_screen(info, i);
        if (s_saved[kart] && s_frame - s_cut_at < SAFE_FRAMES)
        {
            const int size = screen.height / 6;
            draw_middle(screen.left + screen.width / 2, screen.top + screen.height * 3 / 10 - size / 2, size, "SAFE!",
                        LIGHT_GOLD, DARK_GOLD);
        }
        else if (cut_lap && s_frame >= s_rule_at && rule_up())
        {
            draw_rule(&screen);
        }
        if (s_zone_from[kart] >= 0 && s_danger_at[kart] > s_cut_at && s_frame - s_danger_at[kart] < DANGER_FRAMES &&
            s_rank_boxes[i].height > 0.0f)
        {
            draw_danger(&screen, &s_rank_boxes[i]);
        }
        s_rank_boxes[i].height = 0.0f;
    }
    int order[RACE_KARTS];
    int count = 0;
    for (int rank = 1; rank <= karts; ++rank)
    {
        for (int i = 0; i < karts; ++i)
        {
            if (checkers[i]->rank == rank && s_is_out[i] && s_out_lap[i] == last_cut)
            {
                order[count++] = i;
            }
        }
    }
    if (count)
    {
        draw_faces(info, order, count);
    }
}

