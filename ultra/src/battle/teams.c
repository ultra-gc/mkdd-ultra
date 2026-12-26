// Red and blue teams in Versus and the battles. CPUs fill the smaller team. Items, homing items, lightning and rams
// spare teammates, but a kart's own items still hit it.

static const char* const TEAM_SPLITS[] = {"off", "1+2 vs 3+4", "1+3 vs 2+4", "1+4 vs 2+3"};
#define HALVES 1                        // 1+2 vs 3+4
#define EVERY_OTHER 2                   // 1+3 vs 2+4
#define RED_TEAM 0
#define BLUE_TEAM 1
#define NO_TEAM -1
#define RED_COLOR 0                     // the colors of ports 1 and 2, which the teams have in a battle
#define BLUE_COLOR 1
#define LAST_PLACE 9                    // a rank behind every kart
#define RAMMING (CAR_STAR | CAR_MUSHROOM | CAR_SLIDE_ATTACK)    // a bump of these tumbles the other or shoves it hard

static signed char s_teams[RACE_KARTS] STATE;   // per kart, NO_TEAM without teams

// The player karts come first, then the CPUs
static void set_teams(const RaceInfo* const info, const int split)
{
    int sizes[2] = {0, 0};

    for (int i = 0; i < RACE_KARTS; ++i)
    {
        int team = NO_TEAM;
        if (split && i < info->karts)
        {
            if (i < info->players)
            {
                const bool red = split == HALVES ? 2 * i < info->players
                                 : split == EVERY_OTHER ? i % 2 == 0 : i == 0 || i == 3;
                team = red ? RED_TEAM : BLUE_TEAM;
            }
            else
            {
                team = sizes[BLUE_TEAM] < sizes[RED_TEAM] ? BLUE_TEAM : RED_TEAM;
            }
            ++sizes[team];
        }
        s_teams[i] = team;
    }
}

static bool with_teams()
{
    return s_teams[0] != NO_TEAM;
}

// A kart isn't its own teammate
static bool teammates(const int kart, const int other)
{
    return kart != other && kart >= 0 && kart < RACE_KARTS && other >= 0 && other < RACE_KARTS &&
           s_teams[kart] != NO_TEAM && s_teams[kart] == s_teams[other];
}

static bool rivals(const int kart, const int other)
{
    return kart != other && !teammates(kart, other);
}

// KartChecker::mPlayerKartColor in a team battle, -1 without teams
static int team_color(const int kart)
{
    const int team = kart >= 0 && kart < RACE_KARTS ? s_teams[kart] : NO_TEAM;
    return team == RED_TEAM ? RED_COLOR : team == BLUE_TEAM ? BLUE_COLOR : -1;
}

// ItemObjMgr::calc calls the virtual IsHitKart. The bob-omb has its own, which also covers its blast.
ENTRY_HOOK(0x802162D8, 0x9421FFC0, ItemObj__IsHitKart, item_hits_ex)  // stwu r1,-64(r1)
bool item_hits_ex(ItemObj* const item, const int kart, const float* const position, const float radius)
{
    return !teammates(item->owner, kart) && ItemObj__IsHitKart(item, kart, position, radius);
}

ENTRY_HOOK(0x80223AF0, 0x9421FFE0, ItemBomb__IsHitKart, bomb_hits_ex)  // stwu r1,-32(r1)
bool bomb_hits_ex(ItemObj* const bomb, const int kart, const float* const position, const float radius)
{
    return !teammates(bomb->owner, kart) && ItemBomb__IsHitKart(bomb, kart, position, radius);
}

// ItemRTurtle::searchTarget skips karts placed behind the thrower, or in a battle without balloons, so during the
// search its teammates are placed last with no balloons
CALL_HOOK(0x80211064, ItemRTurtle__searchTarget, search_target_ex)  // in ItemRTurtle::calcVel, in a battle
CALL_HOOK(0x80211094, ItemRTurtle__searchTarget, search_target_ex)  // and in a race
bool search_target_ex(ItemObj* const shell, const float range, const bool battle)
{
    int ranks[RACE_KARTS];
    short balloons[RACE_KARTS];

    for (int i = 0; i < RACE_KARTS; ++i)
    {
        if (teammates(shell->owner, i))
        {
            KartChecker* const checker = kart_checker(i);
            ranks[i] = checker->rank;
            balloons[i] = checker->balloons;
            checker->rank = LAST_PLACE;
            checker->balloons = 0;
        }
    }
    const bool found = ItemRTurtle__searchTarget(shell, range, battle);
    for (int i = 0; i < RACE_KARTS; ++i)
    {
        if (teammates(shell->owner, i))
        {
            kart_checker(i)->rank = ranks[i];
            kart_checker(i)->balloons = balloons[i];
        }
    }
    return found;
}

// The spiny
struct ItemFlyTurtle
{
    union
    {
        FIELD(0x000, ItemObj, item);
        FIELD(0x2CC, int, target);                  // mTargetKartNo
        FIELD(0x34C, unsigned char, stays);         // _34c: it keeps its target (find1StKartNo)
    };
};

// The best-ranked kart not at the goal and not on team skip, or -1
static int racing_leader(const int skip)
{
    const int karts = race_info()->karts;
    int leader = -1;
    for (int i = 0; i < karts && i < RACE_KARTS; ++i)
    {
        const KartChecker* const checker = kart_checker(i);
        if (!checker->goal && (skip == NO_TEAM || s_teams[i] != skip) &&
            (leader < 0 || checker->rank < kart_checker(leader)->rank))
        {
            leader = i;
        }
    }
    return leader;
}

// ItemFlyTurtle::find1StKartNo takes rank "karts at the goal + 1", which is only the leader when the karts at the goal
// hold the top ranks. Never a teammate of the thrower or a kart that's gone.
CALL_HOOK(0x8023D1EC, ItemFlyTurtle__find1StKartNo, find_leader_ex)  // in ItemFlyTurtle::initRelease
CALL_HOOK(0x8023D784, ItemFlyTurtle__find1StKartNo, find_leader_ex)  // in ItemFlyTurtle::moveFlying
void find_leader_ex(ItemFlyTurtle* const spiny)
{
    const int owner = spiny->item.owner;

    ItemFlyTurtle__find1StKartNo(spiny);
    if (spiny->stays && !teammates(owner, spiny->target) && !kart_gone(spiny->target))
    {
        return;
    }
    int leader = racing_leader(NO_TEAM);
    if (teammates(owner, leader))
    {
        const int rival = racing_leader(s_teams[owner]);
        leader = rival >= 0 ? rival : leader;
    }
    if (leader >= 0)
    {
        spiny->target = leader;
    }
}

// Teammates and karts that are gone count as struck already. So do Balloon Battle karts without balloons, because once
// they leave KartGame::DoStatus stops and the tiny-kart sound would play for the rest of the battle.
ENTRY_HOOK(0x802C7EA8, 0x9421FFE0, KartThunder__MakeThunder, make_thunder_ex)  // stwu r1,-32(r1)
void make_thunder_ex(KartThunder* const thunder)
{
    const int user = thunder->body->kart;
    const bool battle = race_info()->mode == BALLOON_BATTLE;
    bool spared[RACE_KARTS];

    for (int i = 0; i < RACE_KARTS; ++i)
    {
        const bool spare = i < race_info()->karts && (teammates(user, i) || kart_gone(i) ||
                                                      (battle && kart_checker(i)->balloons <= 0));
        KartThunder* const other = spare ? kart_body(i)->thunder : 0;
        spared[i] = other && !(other->flags & THUNDER_STRUCK);
        if (spared[i])
        {
            other->flags |= THUNDER_STRUCK;
        }
    }
    KartThunder__MakeThunder(thunder);
    for (int i = 0; i < RACE_KARTS; ++i)
    {
        if (spared[i])
        {
            kart_body(i)->thunder->flags &= ~THUNDER_STRUCK;
        }
    }
}

// Between teammates neither kart has the RAMMING flags while the bump is weighed
CALL_HOOK(0x80299EB0, KartBody__RigidReflectionPower, bump_power_ex)  // in KartBody::RigidReflection
bool bump_power_ex(KartBody* const body, KartBody* const one, KartBody* const two, float* const power_one,
                   float* const power_two)
{
    if (!teammates(one->kart, two->kart))
    {
        return KartBody__RigidReflectionPower(body, one, two, power_one, power_two);
    }
    const unsigned int ramming_one = one->car_status & RAMMING;
    const unsigned int ramming_two = two->car_status & RAMMING;
    one->car_status &= ~RAMMING;
    two->car_status &= ~RAMMING;
    const bool stays = KartBody__RigidReflectionPower(body, one, two, power_one, power_two);
    one->car_status |= ramming_one;
    two->car_status |= ramming_two;
    return stays;
}

// A ram steals the other's item, balloon or Shine, except from a teammate
CALL_HOOK(0x802BB024, KartItem__FallStealItem, steal_item_ex)  // in KartItem::CheckHitItem
void steal_item_ex(KartItem* const kart_item, const int victim, const int thief)
{
    if (!teammates(victim, thief))
    {
        KartItem__FallStealItem(kart_item, victim, thief);
    }
}

// When a battle ends RaceDirector::doRunning gives LOSE to every kart that isn't first, so from then on the winning
// team's karts rank first
static signed char s_won STATE = NO_TEAM;   // the team that won the battle, NO_TEAM until then and without teams
static signed char s_last_team STATE = NO_TEAM;     // in balloon race the only team still in, which wins on any points

static bool won_battle(const int kart)
{
    return s_won != NO_TEAM && kart >= 0 && kart < RACE_KARTS && s_teams[kart] == s_won;
}

// The winning team's karts that are still in rank first, the others follow in the game's order
static void team_ranks(const RaceMgr* const race)
{
    const RaceInfo* const info = race->info;
    const bool balloons = info->mode == BALLOON_BATTLE;
    const int karts = info->karts < RACE_KARTS ? info->karts : RACE_KARTS;
    bool first[RACE_KARTS];
    int ranks[RACE_KARTS];
    int firsts = 0;

    for (int i = 0; i < karts; ++i)
    {
        const KartChecker* const checker = race->checkers[i];
        first[i] = won_battle(i) && (!balloons || checker->balloons > 0);
        ranks[i] = checker->rank;
        firsts += first[i];
    }
    for (int i = 0; i < karts; ++i)
    {
        int rank = 1;
        if (!first[i])
        {
            rank += firsts;
            for (int other = 0; other < karts; ++other)
            {
                rank += !first[other] && ranks[other] < ranks[i];
            }
        }
        race->checkers[i]->rank = rank;
    }
}

// As RaceMgr::checkRank left it the frame before
static int first_team()
{
    const RaceMgr* const race = race_mgr();

    for (int i = 0; i < race->info->karts && i < RACE_KARTS; ++i)
    {
        if (race->checkers[i]->rank == 1)
        {
            return s_teams[i];
        }
    }
    return NO_TEAM;
}

// Only the first call sets the winner
static void team_won(const int team)
{
    if (s_won == NO_TEAM)
    {
        s_won = team;
    }
    team_ranks(race_mgr());
}

static bool team_battle_over(const bool over)
{
    if (over && with_teams())
    {
        team_won(first_team());
    }
    return over;
}

CALL_HOOK(0x801A0740, RaceDirector__checkRaceEndForBombBattle, bomb_battle_end_ex)  // in checkRaceEnd
bool bomb_battle_end_ex(RaceDirector* const director)
{
    return team_battle_over(RaceDirector__checkRaceEndForBombBattle(director));
}

CALL_HOOK(0x801A074C, RaceDirector__checkRaceEndForEscapeBattle, shine_thief_end_ex)  // in checkRaceEnd
bool shine_thief_end_ex(RaceDirector* const director)
{
    return team_battle_over(RaceDirector__checkRaceEndForEscapeBattle(director));
}

// Goal2D::sequenceMG counts a win for the kart that came first. With teams every player on the winning team gets one
// and WIN!
CALL_HOOK(0x80126048, Goal2D__sequenceMG, battle_wins)  // in Goal2D::calc
void battle_wins(Goal2D* const goal)
{
    if (s_won == NO_TEAM)
    {
        Goal2D__sequenceMG(goal);
        return;
    }
    Goal2D__setVSMGRank(goal);
    for (int i = 0; i < race_mgr()->info->panels; ++i)
    {
        const int kart = J2DManager__getStatus2Kart(i);
        if (kart < 4 && won_battle(kart))
        {
            gSequenceInfo.start[kart] = 0;
            if (gSequenceInfo.wins[kart] < 99)
            {
                ++gSequenceInfo.wins[kart];
            }
        }
    }
}

// Shine Thief with teams has a clock per team, which starts over once the other team has the Shine. The game's clock is
// per kart (KartChecker::calcRabbitTime), so a kart that picks it up gets what its team had left.
static short s_team_left[2] STATE;          // frames left on each team's clock, 0 for one that starts over
static signed char s_shine_kart STATE = -1; // the kart that had the Shine the frame before, -1 for none

static void team_clock(KartChecker* const* const checkers)
{
    const GeoRabbitMarkSupervisor* const marks = GeoRabbitMark__sSupervisor;
    const int kart = marks && marks->shine ? marks->shine->owner : -1;

    if (kart < 0 || kart >= RACE_KARTS)
    {
        s_shine_kart = -1;
        return;
    }
    const int team = s_teams[kart];
    KartChecker* const checker = checkers[kart];
    if (kart != s_shine_kart && s_team_left[team])
    {
        const int left = s_team_left[team] - (marks->win_time * 60 - checker->shine_clock);
        if (left < checker->shine_clock)
        {
            checker->shine_clock = left;
        }
    }
    s_team_left[team] = checker->shine_clock;
    s_team_left[team == RED_TEAM ? BLUE_TEAM : RED_TEAM] = 0;
    s_shine_kart = kart;
}

static void reset_team_battle()
{
    s_won = NO_TEAM;
    s_last_team = NO_TEAM;
    s_team_left[RED_TEAM] = 0;
    s_team_left[BLUE_TEAM] = 0;
    s_shine_kart = -1;
}

// After the game ranked the karts
static void team_battle(const RaceMgr* const race)
{
    if (s_won != NO_TEAM)
    {
        team_ranks(race);
    }
    else if (race->info->mode == ESCAPE_BATTLE && with_teams())
    {
        team_clock(race->checkers);
    }
}

#define TEAM_TITLE 22                   // RED TEAM during the intro, as big as the game mode there (race.c), and the
#define TEAM_FACE 20                    // faces under it; smaller on more screens
#define TEAM_TITLE_SPLIT 16
#define TEAM_FACE_SPLIT 14
#define TEAM_GAP 13                     // between it and the course or game mode above it
#define MARK_FACE 22                    // the face above a kart, on one screen and on split screens
#define MARK_FACE_SPLIT 16
#define MARK_NEAR 4000.0f               // up to this distance a face has its full size, further away it gets smaller
#define MARK_SMALLEST 0.45f             // and fainter, down to this fraction of its size
#define MARK_FAINTEST 0x70
#define MARK_TOWARD 200.0f              // how far its depth is pulled toward the camera
#define MARK_DEEPEST 16777215.0f        // SiUtil::getScreenPos depth at the far plane, a Z buffer value
#define MARK_HEIGHT 260.0f              // this far above the kart, above its rider's head, in course units
#define WINS_SIZE 30                    // RED TEAM WINS! and the points under it on either side of the center, down
#define POINTS_SIZE 22                  // to a third of every screen, above the game's GOAL!, WIN! or LOSE,
#define WINS_SIZE_SPLIT 20              // smaller on more screens
#define POINTS_SIZE_SPLIT 15
#define POINTS_GAP 8
#define BATTLE_WINS_TOP 240             // after a battle, between the player panels (to 231) and RETRY (280)
#define FACE_EDGE 0x000000FF

static const char* const TEAM_NAMES[] = {"RED TEAM", "BLUE TEAM"};
static const char* const TEAM_WINS[] = {"RED TEAM WINS!", "BLUE TEAM WINS!"};
static const char* const TEAM_SHORT[] = {"RED", "BLUE"};
static const unsigned int TEAM_LIGHT[] = {0xFFA08CFF, 0xAAF5FFFF};      // the top of its letters,
static const unsigned int TEAM_DARK[] = {0xD21E1EFF, 0x1E82FFFF};       // their bottom and its face discs
#define MUSIC_GOAL_WON 0x2000020        // what RaceBGMPlayer::getGoalBGMLabel picks: first, up to third, the rest
#define MUSIC_GOAL_MIDDLE 0x2000021
#define MUSIC_GOAL_LOW 0x2000022
#define MUSIC_GOAL_LAN_WON 0x200002F    // and in LAN play: first, not last, last
#define MUSIC_GOAL_LAN_MIDDLE 0x2000030
#define MUSIC_GOAL_LAN_LOW 0x2000031
static const unsigned char PLACE_POINTS[] = {10, 8, 6, 4, 3, 2, 1, 0};  // as in a Grand Prix

// Returns the team ahead on points, the winner's team in a tie
static int team_points(const RaceMgr* const race, int* const points)
{
    int first = RED_TEAM;

    points[RED_TEAM] = points[BLUE_TEAM] = 0;
    for (int i = 0; i < race->info->karts && i < RACE_KARTS; ++i)
    {
        const int rank = race->checkers[i]->rank;
        if (rank >= 1 && rank <= COUNT(PLACE_POINTS))
        {
            points[(int)s_teams[i]] += PLACE_POINTS[rank - 1];
        }
        if (rank == 1)
        {
            first = s_teams[i];
        }
    }
    if (s_last_team != NO_TEAM)
    {
        return s_last_team;
    }
    return points[RED_TEAM] > points[BLUE_TEAM] ? RED_TEAM : points[BLUE_TEAM] > points[RED_TEAM] ? BLUE_TEAM : first;
}

// Goal2D::sequenceVS counts places without a bounds check, so with CPUs a fifth place counts as a win in the next
// kart's row. With teams the winning team is first and a first place on the other team becomes second.
CALL_HOOK(0x8012603C, Goal2D__sequenceVS, versus_places)  // in Goal2D::calc
void versus_places(Goal2D* const goal)
{
    const RaceMgr* const race = race_mgr();
    int points[2];
    const int won = with_teams() ? team_points(race, points) : NO_TEAM;

    Goal2D__setVSMGRank(goal);
    for (int i = 0; i < race->info->panels; ++i)
    {
        const int kart = J2DManager__getStatus2Kart(i);
        int place = race->checkers[kart]->rank - 1;
        if (kart < 4 && won != NO_TEAM)
        {
            place = s_teams[kart] == won ? 0 : place ? place : 1;
            gSequenceInfo.start[kart] = place;
        }
        if (kart < 4 && place >= 0 && place < 4 && gSequenceInfo.places[kart][place] < 99)
        {
            ++gSequenceInfo.places[kart][place];
        }
    }
}

// With teams a kart whose team is ahead gets the winning music
ENTRY_HOOK(0x8019F2E0, 0x9421FFF0, RaceBGMPlayer__getGoalBGMLabel, goal_music_ex)  // stwu r1,-0x10(r1)
unsigned int goal_music_ex(RaceBGMPlayer* const player)
{
    const unsigned int music = RaceBGMPlayer__getGoalBGMLabel(player);
    const int kart = player->goal_kart;
    int points[2];

    if (with_teams() && kart >= 0 && team_points(race_mgr(), points) == s_teams[kart])
    {
        return music == MUSIC_GOAL_MIDDLE || music == MUSIC_GOAL_LOW       ? MUSIC_GOAL_WON
               : music == MUSIC_GOAL_LAN_MIDDLE || music == MUSIC_GOAL_LAN_LOW ? MUSIC_GOAL_LAN_WON
                                                                               : music;
    }
    return music;
}

static void draw_team_face(const RaceInfo* const info, const int kart, const int x, const int y, const int size,
                           const unsigned int alpha)
{
    const char* const face = kart_face(info, kart);

    draw_disc(x, y, size, FACE_EDGE, alpha);
    draw_disc(x + 1, y + 1, size - 2, TEAM_DARK[(int)s_teams[kart]], alpha);
    if (face)
    {
        draw_faded_picture(face, x + 2, y + 2, x + size - 2, y + size - 2, WHITE, alpha);
    }
}

// top and bottom are those of the intro's course and game mode text, or 0
static void draw_team_intro(const RaceInfo* const info, const int top, const int bottom, const unsigned int alpha)
{
    const bool split = info->screens > 1;
    const int title = split ? TEAM_TITLE_SPLIT : TEAM_TITLE;
    const int face = split ? TEAM_FACE_SPLIT : TEAM_FACE;

    for (int i = 0; i < info->screens && i < 4; ++i)
    {
        const int kart = screen_kart(info, i);
        if (kart < 0 || s_teams[kart] == NO_TEAM)
        {
            continue;
        }
        int count = 0;
        for (int k = 0; k < info->karts && k < RACE_KARTS; ++k)
        {
            count += teammates(kart, k);
        }
        const int team = s_teams[kart];
        const Screen screen = race_screen(info, i);
        const int height = title + (count ? face + face / 4 : 0);
        int y = split ? screen.top + screen.height * 3 / 10 : screen.top + (screen.height - height) / 2;
        if (bottom && (!split || (y < bottom && y + height > top)))
        {
            y = bottom + TEAM_GAP;
        }
        const int middle = screen.left + screen.width / 2;
        draw_middle(middle, y, title, TEAM_NAMES[team], faded(TEAM_LIGHT[team], alpha), faded(TEAM_DARK[team], alpha));
        int x = middle - (count * (face + 2) - 2) / 2;
        for (int k = 0; k < info->karts && k < RACE_KARTS; ++k)
        {
            if (teammates(kart, k))
            {
                draw_team_face(info, k, x, y + height - face, face, alpha);
                x += face + 2;
            }
        }
    }
}

// 1 up close, down to MARK_SMALLEST far away
static float mark_nearness(const int from, const int kart)
{
    const float* const a = kart_body(from)->pos;
    const float* const b = kart_body(kart)->pos;
    const float apart[] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
    const float away = PSVECMag(apart);
    const float nearness = away > MARK_NEAR ? MARK_NEAR / away : 1;
    return nearness < MARK_SMALLEST ? MARK_SMALLEST : nearness;
}

// Returns the depth, or -1 when it's behind the camera or not fully on screen
static int mark_place(const int screen_index, const Screen* const screen, const int kart, const int size, int* const x,
                      int* const y)
{
    const KartCam* const cam = kart_ctrl()->cams[screen_index];
    const float* const pos = kart_body(kart)->pos;
    const float top[] = {pos[0], pos[1] + MARK_HEIGHT, pos[2]};
    float place[2];

    if (SiUtil__getScreenPosCheckMirror(screen_index, top, place) < 0)
    {
        return -1;
    }
    *x = screen->left + (int)((place[0] - cam->viewport_left) / cam->viewport_width * screen->width) - size / 2;
    *y = screen->top + (int)((place[1] - cam->viewport_top) / cam->viewport_height * screen->height) - size;
    if (*x < screen->left || *y < screen->top || *x + size > screen->left + screen->width ||
        *y + size > screen->top + screen->height)
    {
        return -1;
    }
    // Pulls the depth a bit toward the camera, or the kart's own balloons would hide it. A closer kart is in front.
    const float to_eye[] = {cam->place[0] - top[0], cam->place[1] - top[1], cam->place[2] - top[2]};
    const float toward = MARK_TOWARD / PSVECMag(to_eye);
    const float front[] = {top[0] + to_eye[0] * toward, top[1] + to_eye[1] * toward, top[2] + to_eye[2] * toward};
    const int depth = SiUtil__getScreenPosCheckMirror(screen_index, front, place);
    return depth < 0 ? 0 : depth;
}

// A face above every other kart, nearest drawn last. They test against the 3D pass's Z buffer: in the 2D projection
// (near -1, far 1) a z of 1 - 2 * depth lands on mark_place's depth.
static void draw_team_marks(const RaceInfo* const info)
{
    const int whole = info->screens > 1 ? MARK_FACE_SPLIT : MARK_FACE;

    for (int i = 0; i < info->screens && i < 4; ++i)
    {
        const int kart = screen_kart(info, i);
        if (kart < 0 || kart_ctrl()->cams[i]->mode)
        {
            continue;
        }
        const Screen screen = race_screen(info, i);
        int depths[RACE_KARTS], xs[RACE_KARTS], ys[RACE_KARTS], sizes[RACE_KARTS];
        unsigned int alphas[RACE_KARTS];
        for (int k = 0; k < RACE_KARTS; ++k)
        {
            depths[k] = -1;
            if (k < info->karts && k != kart && !kart_gone(k))
            {
                const float nearness = mark_nearness(kart, k);
                const float faint = (nearness - MARK_SMALLEST) / (1 - MARK_SMALLEST);
                sizes[k] = whole * nearness;
                alphas[k] = MARK_FAINTEST + (0xFF - MARK_FAINTEST) * faint;
                depths[k] = mark_place(i, &screen, k, sizes[k], &xs[k], &ys[k]);
            }
        }
        for (;;)
        {
            int far = -1;
            for (int k = 0; k < RACE_KARTS; ++k)
            {
                if (depths[k] >= 0 && (far < 0 || depths[k] > depths[far]))
                {
                    far = k;
                }
            }
            if (far < 0)
            {
                break;
            }
            float at_depth[3][4] = {{1.0f, 0.0f, 0.0f, 0.0f},
                                    {0.0f, 1.0f, 0.0f, 0.0f},
                                    {0.0f, 0.0f, 1.0f, 1.0f - 2.0f * depths[far] / MARK_DEEPEST}};
            GXLoadPosMtxImm(at_depth, 0);
            draw_team_face(info, far, xs[far], ys[far], sizes[far], alphas[far]);
            depths[far] = -1;
        }
    }
}

// Until J2DManager::hideRace2D
static void draw_team_wins(const RaceMgr* const race)
{
    const RaceInfo* const info = race->info;
    const bool battle = BATTLE_MODE(info->mode);
    const bool split = info->screens > 1;
    const int title = split ? WINS_SIZE_SPLIT : WINS_SIZE;
    const int size = split ? POINTS_SIZE_SPLIT : POINTS_SIZE;
    int points[2];
    const int ahead = team_points(race, points);
    const int won = battle ? s_won : ahead;
    if (won == NO_TEAM)
    {
        return;
    }
    char texts[2][8];                   // BLUE 28
    for (int team = RED_TEAM; team <= BLUE_TEAM; ++team)
    {
        snprintf_(texts[team], sizeof(texts[team]), "%s %d", TEAM_SHORT[team], points[team]);
    }
    for (int i = 0; i < info->screens && i < 4; ++i)
    {
        if (screen_kart(info, i) < 0)
        {
            continue;
        }
        const Screen screen = race_screen(info, i);
        const int middle = screen.left + screen.width / 2;
        const int points_y = screen.top + screen.height / 3 - size;
        draw_middle(middle, points_y - title * 7 / 5, title, TEAM_WINS[won], TEAM_LIGHT[won], TEAM_DARK[won]);
        if (!battle && s_last_team == NO_TEAM)
        {
            draw_line(middle - POINTS_GAP - line_width(texts[RED_TEAM], size), points_y, size, texts[RED_TEAM],
                      TEAM_LIGHT[RED_TEAM], TEAM_DARK[RED_TEAM]);
            draw_line(middle + POINTS_GAP, points_y, size, texts[BLUE_TEAM], TEAM_LIGHT[BLUE_TEAM],
                      TEAM_DARK[BLUE_TEAM]);
        }
    }
}

// On the results, between the player panels and their menu
static void draw_result_wins(const int won)
{
    if (won != NO_TEAM)
    {
        draw_middle(SCREEN_WIDTH / 2, BATTLE_WINS_TOP, WINS_SIZE, TEAM_WINS[won], TEAM_LIGHT[won], TEAM_DARK[won]);
    }
}

static void draw_teams(const RaceMgr* const race)
{
    const RaceInfo* const info = race->info;

    if (!info || !with_teams())
    {
        return;
    }
    if (!race->director->race_end)
    {
        return;
    }
    set_race_port();
    if (PauseManager__mspPauseManager->result_started)
    {
        if (!info->lan)  // LAN play has no results picture and fades to its own screens
        {
            int points[2];
            draw_result_wins(BATTLE_MODE(info->mode) ? s_won : team_points(race, points));
        }
    }
    else if (!J2DManager__isHideRace2D(J2DManager__spManager))
    {
        draw_team_wins(race);
    }
}
