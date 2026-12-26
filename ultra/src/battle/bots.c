// Battle bots. The game's CPUs follow a course path, which battle stages don't have, so a bot is a player without
// a screen, on a pad beyond the console's four (gpaKartPad, which only LAN uses). It drives through that pad and finds
// its way with the map from ways.c.

#define BOT_STICK_X 15                  // full stick, as far as KartPadData goes; up is forward
#define BOT_STICK_Y 3
#define BOT_TURN 3.0f                   // full lock once the point is a third of its distance to the side
#define BOT_TURN_BACK 1000.0f           // a point behind it this close it backs up to, on opposite lock,
#define BOT_BACK_ROOM 600.0f            // with ground this far behind it
#define BOT_BRAKE_ROOM 25.0f            // it brakes for an edge this many frames ahead along its speed,
#define BOT_BRAKE_SLOW 30.0f            // down to this speed (as the game shows it), and below it backs away from one
#define BOT_EDGE 200.0f                 // this far ahead of it
#define BOT_STUCK 45                    // frames in which it has to get further than
#define BOT_STUCK_MOVE 150.0f           // this, with A held; else it backs up,
#define BOT_BACK 40                     // for this long
#define BOT_SEARCH 4                    // frames between a bot's checks of its route
#define BOT_PICK 20                     // and of its target
#define BOT_KEEP 1.3f                   // it keeps its target unless another is nearer by this factor
#define BOT_SHARE 1.5f                  // a kart another bot is after counts as this much further
#define BOT_FLEE 60                     // frames between a Shine holder's searches for a place to run to
#define BOT_SHINE_CHASERS 2             // how many bots nearest to a loose Shine go for it
#define BOT_BOXES 32
#define BOT_BOX_REACH 500.0f            // a kart this close to an item box took it,
#define BOT_BOX_AWAY 300                // which the bots leave alone for this long
#define BOT_RANGE 5000.0f               // the farthest it shoots
#define BOT_SHOT_SPEED 200.0f           // green shell speed in a battle (sGameDifParamMiniGreen, plus the kart's speed)
#define BOT_HOMING 0.7f                 // a red shell goes for a kart this far to the side per unit ahead
#define BOT_BEHIND 1500.0f              // a kart this close behind it is after it,
#define BOT_BEHIND_CONE 0.5f            // this far to the side per unit behind
#define BOT_BACK_CONE 0.25f             // and in this cone a shot back hits it
#define BOT_DROP_AHEAD 1800.0f          // a banana it throws ahead at a kart this close
#define BOT_RAM 1500.0f                 // it uses a mushroom on a kart this close,
#define BOT_STAR 2500.0f                // a star on one this close,
#define BOT_DASH 3000.0f                // and a mushroom on a clear way this long ahead,
#define BOT_DASH_CONE 0.1f              // within this far to the side per unit ahead
#define BOT_RELOAD 30                   // frames after it used an item before the next
#define BOT_HOLD 600                    // it uses an item it held this long anyway
#define BOT_SWAP 60                     // frames between two presses of Z
#define BOT_DRIFT_FAST 70.0f            // it drifts faster than this (the speed the game shows),
#define BOT_DRIFT_FAR 1200.0f           // with the point it heads for this far,
#define BOT_DRIFT_SHARP 0.5f            // and this far to the side per unit away
#define BOT_DRIFT_LINED 0.25f           // lined up again within this far to the side per unit ahead
#define BOT_DRIFT_START 30              // frames for the drift to start, counting the hop with the Hop setting on
#define BOT_DRIFT_LONGEST 120
#define BOT_DRIFT_ROOM 25.0f            // frames of route at its speed that must be clear for a drift and shake
#define BOT_DRIFT_IN 6                  // frames of the stick into the drift, then the other way, for the mini-turbo
#define BOT_DRIFT_OUT 8                 // (KartGame::CheckDriftTurbo counts 5 at least, twice)

#define ITEM_BOX 1                      // SObject::objID of a GeoItemBox
#define NO_SHINE -2
#define BOT_PADS 4                      // the first gpaKartPad entry a bot gets

// How a bot uses an item, by its kind
#define USE_SHOT 1                      // straight ahead, led, or back at a kart behind it
#define USE_HOMING 2                    // a red shell: a kart ahead
#define USE_DROP 3                      // a banana: dropped behind for a kart after it, or thrown at a kart close ahead
#define USE_BOMB 4                      // a bob-omb: dropped behind for a kart after it, never thrown
#define USE_BOOST 5                     // a mushroom: into a kart, or on a long way ahead
#define USE_STAR 6                      // near a kart, or with one after it
#define USE_NOW 7
static const char ITEM_USES[] = {USE_SHOT, USE_SHOT, USE_HOMING, USE_DROP, USE_DROP, USE_BOOST, USE_STAR, USE_STAR,
                                 USE_BOMB, USE_SHOT, USE_NOW, USE_HOMING, USE_BOOST, USE_NOW, USE_NOW, USE_DROP, 0,
                                 USE_SHOT, USE_BOOST, USE_HOMING, USE_BOMB, USE_SHOT};
#define ACT_NONE 0
#define ACT_HOLD 1                      // X down: a banana or shell held behind, with Hold items
#define ACT_AHEAD 2
#define ACT_BACK 3

// How a bot drives at each CPU level of the BATTLE page
typedef struct
{
    short react;                        // frames a shot stays lined up before it fires
    float cone;                         // the most to the side per unit ahead it shoots at
    bool lead;                          // it aims where its target will be when the shot gets there
    bool drift;                         // it drifts through sharp turns and shakes the stick for the mini-turbo
    bool back;                          // it shoots back at a kart behind it
    float players;                      // route length to a player's kart is multiplied by this when picking one
} Level;

static const Level LEVELS[] = {{20, 0.15f, 1, 1, 0, 1.0f}, {45, 0.25f, 0, 0, 0, 1.5f}, {8, 0.12f, 1, 1, 1, 1.0f},
                               {2, 0.1f, 1, 1, 1, 0.7f}};

typedef struct
{
    float to[2];                        // the point it heads for, x and z
    float was[2];                       // where it was BOT_STUCK frames ago
    short target;                       // the kart it's after, -1 for none
    short chase;                        // the kart that is its goal, -1 for a place
    short box;                          // the item box it heads for, -1 for none
    short flee;                         // with the Shine: the map node it runs to
    short moved, back, aimed, held, wait, drift, swap;
    signed char act;                    // what it pressed X for last frame, to release it now
    signed char side;                   // drift direction: -1 left, 1 right
    bool direct, x;                     // it sees its goal and heads straight for it; X down
    bool goal;                          // it has a goal, since the start
} Bot;

static Bot s_bots[BATTLE_KARTS] STATE;
static const float* s_box_at[BOT_BOXES] STATE;
static short s_box_away[BOT_BOXES] STATE;
static int s_boxes STATE;
static int s_last_kart STATE;           // kart of the previous bot pad; a kart at or below it starts a new frame
static int s_frames STATE;
static int s_searching STATE;           // the kart of the last search

static void reset_bots()
{
    for (int i = 0; i < BATTLE_KARTS; ++i)
    {
        Bot* const bot = &s_bots[i];
        bot->target = bot->chase = bot->box = bot->flee = -1;
        bot->moved = bot->back = bot->aimed = bot->held = bot->wait = bot->drift = bot->swap = 0;
        bot->act = ACT_NONE;
        bot->direct = bot->x = bot->goal = 0;
    }
    for (int i = 0; i < BOT_BOXES; ++i)
    {
        s_box_away[i] = 0;
    }
    s_boxes = -1;
    reset_map();
    s_last_kart = 8;
    s_frames = 0;
    s_searching = 0;
}

// In a Bomb karts battle a bomb counts as out here
static bool still_in(const RaceInfo* const info, const int kart)
{
    return info->mode != BALLOON_BATTLE || kart_checker(kart)->balloons;
}

// False while it blinks after a hit, and for a bomb
static bool can_hit(const int kart)
{
    return !kart_body(kart)->crash->matchless;
}

// The kart that has the Shine, or -1 for none, or NO_SHINE outside Shine Thief
static int shine(const RaceInfo* const info, const float** const at)
{
    const GeoRabbitMarkSupervisor* const marks =
        info->mode == ESCAPE_BATTLE ? GeoRabbitMark__sSupervisor : 0;
    const GeoRabbitMark* const mark = marks ? marks->shine : 0;

    if (!mark)
    {
        return NO_SHINE;
    }
    *at = mark->pos;
    return mark->owner;
}

// Straight there when it can see it, else the farthest cell ahead on its route it can see. Without a route (a kart up
// on a block), toward the nearest node it can reach.
static void head_for(const int kart, Bot* const bot, const float x, const float y, const float z)
{
    const float* const pos = kart_pos(kart);
    short near[NAV_AHEAD];

    bot->to[0] = x;
    bot->to[1] = z;
    bot->direct = !s_searched[kart] || straight(pos[0], pos[1], pos[2], x, y, z, 1);
    int goal = bot->direct ? -1 : open_node(x, y, z);
    if (!bot->direct && (goal < 0 || s_costs[kart][goal] == NAV_FAR))
    {
        goal = nearest_reached(kart, x, y, z);
    }
    if (goal < 0)
    {
        return;
    }
    const int length = way_back(s_costs[kart], goal, near);
    for (int k = length < NAV_AHEAD ? length : NAV_AHEAD; k > 0; --k)
    {
        float point[2];
        const int node = near[(length - k) % NAV_AHEAD];
        node_middle(node, point);
        if (k == 1 || straight(pos[0], pos[1], pos[2], point[0], node_height(node), point[1], 1))
        {
            bot->to[0] = point[0];
            bot->to[1] = point[1];
            return;
        }
    }
}

// How far a point is to the kart's left and ahead of it
static void seen_from(const float(*const m)[4], const float x, const float z, float* const side, float* const ahead)
{
    *side = (x - m[0][3]) * m[0][0] + (z - m[2][3]) * m[2][0];
    *ahead = (x - m[0][3]) * m[0][2] + (z - m[2][3]) * m[2][2];
}

static bool in_cone(const float side, const float ahead, const float cone)
{
    return side < cone * ahead && side > -cone * ahead;
}

static bool kart_has_bot(const RaceInfo* const info, const int kart)
{
    const KartGamePad* const pad = info->kart_info[kart].drivers[0].pad;

    if (!pad || info->lan || !BATTLE_MODE(info->mode) || kart >= BATTLE_KARTS)
    {
        return 0;
    }
    for (int i = 0; i < BOT_PADS; ++i)
    {
        if (gpaKartPad[i] == pad)
        {
            return 0;
        }
    }
    return 1;
}

// Runs once a frame, before the first bot. In Shine Thief every kart gets searches, so a bot with the Shine can run
// from them.
static void bots_frame(const RaceInfo* const info, const float start_height)
{
    const int karts = info->karts;
    const float* at;

    ++s_frames;
    if (!map_done())
    {
        build_map(start_height);
        return;
    }
    if (s_boxes < 0)
    {
        const SOblHeader* const bol = crs_data()->objects;
        const SObject* const objects = (const SObject*)((const char*)bol + bol->objects);
        s_boxes = 0;
        for (int i = 0; i < bol->object_count && s_boxes < BOT_BOXES; ++i)
        {
            if (objects[i].id == ITEM_BOX)
            {
                s_box_at[s_boxes++] = objects[i].pos;
            }
        }
    }
    for (int i = 0; i < s_boxes; ++i)
    {
        if (s_box_away[i])
        {
            --s_box_away[i];
            continue;
        }
        for (int k = 0; k < karts; ++k)
        {
            const float* const pos = kart_pos(k);
            const float dx = pos[0] - s_box_at[i][0], dz = pos[2] - s_box_at[i][2];
            if (dx * dx + dz * dz < BOT_BOX_REACH * BOT_BOX_REACH)
            {
                s_box_away[i] = BOT_BOX_AWAY;
            }
        }
    }
    const bool everyone = shine(info, &at) != NO_SHINE;
    for (int n = 0; n < karts && n < BATTLE_KARTS; ++n)
    {
        const int kart = (s_searching + 1 + n) % (karts < BATTLE_KARTS ? karts : BATTLE_KARTS);
        const int node = open_node(kart_pos(kart)[0], kart_pos(kart)[1], kart_pos(kart)[2]);
        if ((everyone || kart_has_bot(info, kart)) && (still_in(info, kart) || armed_bomb(kart)) && node >= 0 &&
            costs_of(kart))
        {
            search_map(s_costs[kart], node);
            s_searched[kart] = 1;
            s_searching = kart;
            return;
        }
    }
}

// The nearest rival by route length, weighted for players, karts that can't be hit and karts another bot targets
static int pick_target(const RaceInfo* const info, const int kart, const Bot* const bot, const Level* const level)
{
    const int karts = info->karts;
    int best = -1;
    float best_length = 0.0f, kept = -1.0f;

    for (int i = 0; i < karts; ++i)
    {
        const float* const pos = kart_pos(i);
        if (!rivals(kart, i) || !still_in(info, i))
        {
            continue;
        }
        float length = way_length(kart, pos[0], pos[1], pos[2]);
        length *= kart_has_bot(info, i) ? 1.0f : level->players;
        length *= can_hit(i) ? 1.0f : 2.0f;
        for (int j = 0; j < karts && j < BATTLE_KARTS; ++j)
        {
            length *= j != kart && kart_has_bot(info, j) && s_bots[j].target == i ? BOT_SHARE : 1.0f;
        }
        kept = i == bot->target ? length : kept;
        if (best < 0 || length < best_length)
        {
            best = i;
            best_length = length;
        }
    }
    return kept >= 0.0f && kept < best_length * BOT_KEEP ? bot->target : best;
}

// A box another bot heads for counts twice as far
static int pick_box(const RaceInfo* const info, const int kart)
{
    int best = -1;
    float best_length = 0.0f;

    for (int i = 0; i < s_boxes; ++i)
    {
        if (s_box_away[i] || !reachable(kart, s_box_at[i][0], s_box_at[i][1], s_box_at[i][2]))
        {
            continue;
        }
        float length = way_length(kart, s_box_at[i][0], s_box_at[i][1], s_box_at[i][2]);
        for (int j = 0; j < info->karts && j < BATTLE_KARTS; ++j)
        {
            length *= j != kart && kart_has_bot(info, j) && s_bots[j].box == i ? 2.0f : 1.0f;
        }
        if (best < 0 || length < best_length)
        {
            best = i;
            best_length = length;
        }
    }
    return best;
}

// The node a bot with the Shine runs to, where its rivals' route is longest minus half its own
static int flee_node(const RaceInfo* const info, const int kart)
{
    const int karts = info->karts, cells = bot_map.width * bot_map.depth;
    int best = -1, best_score = 0;

    for (int node = 0; node < NAV_NODES; ++node)
    {
        if (node % NAV_CELLS >= cells || !bot_map.cost[node] || s_costs[kart][node] == NAV_FAR)
        {
            continue;
        }
        int danger = NAV_FAR;
        for (int k = 0; k < karts && k < BATTLE_KARTS; ++k)
        {
            danger = rivals(kart, k) && s_searched[k] && s_costs[k][node] < danger ? s_costs[k][node] : danger;
        }
        const int score = danger - s_costs[kart][node] / 2;
        if (best < 0 || score > best_score)
        {
            best = node;
            best_score = score;
        }
    }
    return best;
}

// The nearest rival chasing the bot from behind, or -1
static int chaser(const RaceInfo* const info, const int kart, const float(*const m)[4], float* const side,
                  float* const behind)
{
    int nearest = -1;

    for (int i = 0; i < info->karts; ++i)
    {
        float s, a;
        seen_from(m, kart_pos(i)[0], kart_pos(i)[2], &s, &a);
        const bool after = rivals(kart, i) && (still_in(info, i) || armed_bomb(i)) && -a < BOT_BEHIND &&
                           in_cone(s, -a, BOT_BEHIND_CONE);
        if (after && (nearest < 0 || -a < *behind))
        {
            nearest = i;
            *side = s;
            *behind = -a;
        }
    }
    return nearest;
}

static int item_use(const ItemObj* const item)
{
    const int kind = item ? item->kind : -1;
    return kind >= 0 && kind < COUNT(ITEM_USES) ? ITEM_USES[kind] : USE_NOW;
}

// 0 for an item it doesn't lead with
static float item_speed(const int kart, const ItemObj* const item, const Level* const level)
{
    const int use = item_use(item);
    if (!item || !level->lead)
    {
        return 0.0f;
    }
    return use == USE_SHOT ? BOT_SHOT_SPEED + kart_body(kart)->speed : 0.0f;
}

// Where the target will be when the item reaches it
static void lead(const int kart, const int target, const float speed, float* const point)
{
    const float* const from = kart_pos(kart);
    const float* const pos = kart_pos(target);
    const float* const vel = kart_body(target)->vel;
    const float dx = pos[0] - from[0], dz = pos[2] - from[2];
    const float frames = speed > 0.0f ? square_root(dx * dx + dz * dz) / speed : 0.0f;
    point[0] = pos[0] + vel[0] * frames;
    point[1] = pos[2] + vel[2] * frames;
}

static int item_act(const RaceInfo* const info, const int kart, const ItemObj* const item, const Bot* const bot,
                    const Level* const level, const bool fleeing)
{
    const KartBody* const body = kart_body(kart);
    const float(*const m)[4] = body->mtx;
    const int kind = item->kind;
    const int use = item_use(item);
    const bool shell = kind == GREEN_SHELL || kind == RED_SHELL || kind == TRIPLE_GREEN_SHELLS ||
                       kind == TRIPLE_RED_SHELLS;
    const int target = bot->target;
    float side = 0.0f, ahead = 0.0f, distance = 0.0f, chased_side = 0.0f, behind = 0.0f;
    bool seen = 0;

    if (bot->held > BOT_HOLD)
    {
        return use == USE_DROP || use == USE_BOMB ? ACT_BACK : ACT_AHEAD;
    }
    const int after = chaser(info, kart, m, &chased_side, &behind);
    if (target >= 0)
    {
        const float* const pos = kart_pos(target);
        float point[2];
        seen_from(m, pos[0], pos[2], &side, &ahead);
        distance = square_root(side * side + ahead * ahead);
        lead(kart, target, item_speed(kart, item, level), point);
        seen_from(m, point[0], point[1], &side, &ahead);
        seen = can_hit(target) && straight(m[0][3], m[1][3], m[2][3], pos[0], pos[1], pos[2], 0);
    }
    const bool lined_up = seen && in_cone(side, ahead, level->cone);
    const bool shot_back = after >= 0 && can_hit(after) && in_cone(chased_side, behind, BOT_BACK_CONE);
    switch (use)
    {
    case USE_SHOT:
        if (lined_up && distance < BOT_RANGE)
        {
            return ACT_AHEAD;
        }
        if (level->back && shell && shot_back)
        {
            return ACT_BACK;
        }
        break;
    case USE_HOMING:
        if (seen && distance < BOT_RANGE && in_cone(side, ahead, BOT_HOMING))
        {
            return ACT_AHEAD;
        }
        if (level->back && shot_back)
        {
            return ACT_BACK;
        }
        break;
    case USE_DROP:
        if (after >= 0)
        {
            return ACT_BACK;
        }
        if (lined_up && distance < BOT_DROP_AHEAD)
        {
            return ACT_AHEAD;
        }
        break;
    case USE_BOMB:
        // Only dropped, since a thrown one flies over a nearby kart and lands far past it
        if (after >= 0)
        {
            return ACT_BACK;
        }
        break;
    case USE_BOOST:
    {
        float to_side, to_ahead;
        seen_from(m, bot->to[0], bot->to[1], &to_side, &to_ahead);
        const bool straight_on = bot->direct && in_cone(to_side, to_ahead, BOT_DASH_CONE);
        if ((lined_up && distance < BOT_RAM) || (fleeing && after >= 0) || (straight_on && to_ahead > BOT_DASH))
        {
            return ACT_AHEAD;
        }
        break;
    }
    case USE_STAR:
        if ((seen && distance < BOT_STAR && ahead > 0.0f) || after >= 0)
        {
            return ACT_AHEAD;
        }
        break;
    default:
        return ACT_AHEAD;
    }
    // A banana or shell it doesn't use yet is held behind it, where it blocks a hit
    return race_hold_items && holdable(item) ? ACT_HOLD : ACT_NONE;
}

// A bot kart's pad this frame, replacing what its port gave
static void bot_pad(const KartGamePad* const pad, unsigned char* const data)
{
    const RaceInfo* const info = race_info();
    int kart = 0;

    if (!info || !kart_ctrl() || !item_mgr() || race_paused())
    {
        return;
    }
    while (kart < info->karts && info->kart_info[kart].drivers[0].pad != pad)
    {
        ++kart;
    }
    if (kart == info->karts || !kart_has_bot(info, kart))
    {
        return;
    }
    KartBody* const body = kart_body(kart);
    const float(*const m)[4] = body->mtx;
    const float* const pos = kart_pos(kart);
    Bot* const bot = &s_bots[kart];
    const Level* const level = &LEVELS[(int)race_cpu_level];
    const float* shine_at = 0;

    if (kart <= s_last_kart)
    {
        bots_frame(info, m[1][3]);
    }
    s_last_kart = kart;
    data[0] = 0;
    data[1] = 0;
    // It does nothing before the start or once it's out of the battle
    if (!kart_checker(kart)->frame || (!still_in(info, kart) && !armed_bomb(kart)))
    {
        bot->goal = 0;
        return;
    }
    const int owner = shine(info, &shine_at);
    const ItemObj* const item = ItemObjMgr__getKartEquipItem(item_mgr(), kart);
    const bool fleeing = owner == kart;
    if ((s_frames + kart) % BOT_PICK == 0 || bot->target < 0 || !still_in(info, bot->target))
    {
        const bool hunted = owner >= 0 && rivals(kart, owner) &&
                            reachable(kart, kart_pos(owner)[0], kart_pos(owner)[1], kart_pos(owner)[2]);
        bot->target = hunted ? owner : pick_target(info, kart, bot, level);
    }

    // With the Shine the goal is a place far from the others. The nearest bots go for a loose Shine, a bot without an
    // item goes for an item box, and the rest go for their target.
    if ((s_frames + kart) % BOT_SEARCH == 0 || !bot->goal)
    {
        int chasers = 0;
        bot->goal = 1;
        if (owner == -1)
        {
            const float to_shine = way_length(kart, shine_at[0], shine_at[1], shine_at[2]);
            for (int i = 0; i < info->karts; ++i)
            {
                chasers += i != kart && kart_has_bot(info, i) && (!with_teams() || teammates(kart, i)) &&
                           way_length(i, shine_at[0], shine_at[1], shine_at[2]) < to_shine;
            }
        }
        bot->box = !item && !armed_bomb(kart) ? pick_box(info, kart) : -1;
        bot->chase = -1;
        if (fleeing && s_searched[kart])
        {
            if (bot->flee < 0 || (s_frames + kart) % BOT_FLEE < BOT_SEARCH)
            {
                bot->flee = (short)flee_node(info, kart);
            }
            const int node = bot->flee >= 0 ? bot->flee : open_node(pos[0], pos[1], pos[2]);
            if (node >= 0)
            {
                float point[2];
                node_middle(node, point);
                head_for(kart, bot, point[0], node_height(node), point[1]);
            }
        }
        else if (owner == -1 && chasers < BOT_SHINE_CHASERS &&
                 reachable(kart, shine_at[0], shine_at[1], shine_at[2]))
        {
            head_for(kart, bot, shine_at[0], shine_at[1], shine_at[2]);
        }
        else if (bot->box >= 0)
        {
            head_for(kart, bot, s_box_at[bot->box][0], s_box_at[bot->box][1], s_box_at[bot->box][2]);
        }
        else if (bot->target >= 0)
        {
            bot->chase = bot->target;
            head_for(kart, bot, kart_pos(bot->target)[0], kart_pos(bot->target)[1], kart_pos(bot->target)[2]);
        }
    }
    if (!fleeing)
    {
        bot->flee = -1;
    }
    // With its target in sight it heads for where the target will be
    if (bot->direct && bot->chase >= 0)
    {
        lead(kart, bot->chase, item_speed(kart, item, level), bot->to);
    }

    float side, ahead;
    seen_from(m, bot->to[0], bot->to[1], &side, &ahead);
    const float far = square_root(side * side + ahead * ahead);
    const float speed = SPEED_SHOWN * body->speed;
    int steer = 0;
    if (far > 0.0f)
    {
        const float turn = ahead > 0.0f ? -BOT_TURN * side / far : side > 0.0f ? -1.0f : 1.0f;
        steer = (int)(BOT_STICK_X * (turn > 1.0f ? 1.0f : turn < -1.0f ? -1.0f : turn));
    }
    unsigned char buttons = DATA_A;
    const bool back_room = on_ground(pos[0], pos[1], pos[2], pos[0] - m[0][2] * BOT_BACK_ROOM,
                                     pos[2] - m[2][2] * BOT_BACK_ROOM);
    // Also brakes where the swing of a sharp turn takes it, halfway between its velocity and its point (the corner of
    // N64 Block Fort's ring where the route turns onto a bridge)
    const float* const vel = body->vel;
    const float going = square_root(vel[0] * vel[0] + vel[2] * vel[2]);
    float swing[2] = {vel[0], vel[2]};
    if (going > 0.0f && far > 0.0f)
    {
        swing[0] = (vel[0] / going + (bot->to[0] - pos[0]) / far) * going;
        swing[1] = (vel[2] / going + (bot->to[1] - pos[2]) / far) * going;
    }
    const bool soon = !room(kart, BOT_BRAKE_ROOM, 0) ||
                      !on_ground(pos[0], pos[1], pos[2], pos[0] + swing[0] * BOT_BRAKE_ROOM,
                                 pos[2] + swing[1] * BOT_BRAKE_ROOM);
    const bool edge = !on_ground(pos[0], pos[1], pos[2], pos[0] + m[0][2] * BOT_EDGE, pos[2] + m[2][2] * BOT_EDGE);
    bot->back = back_room ? bot->back : 0;
    if (bot->back)
    {
        --bot->back;
        buttons = DATA_B;
        steer = -steer;
    }
    else if (((ahead < 0.0f && (far < BOT_TURN_BACK || soon) && !bot->drift) || (edge && speed <= BOT_BRAKE_SLOW)) &&
             back_room)
    {
        // A point close behind, or one it has no room to swing around to
        buttons = DATA_B;
        steer = side > 0.0f ? BOT_STICK_X : -BOT_STICK_X;
    }
    else if ((edge || soon || (ahead < 0.0f && !bot->drift)) && speed > BOT_BRAKE_SLOW)
    {
        // A turn that sharp at speed swings it wide. Slow, it turns on the spot.
        buttons = DATA_B;
    }
    else if (edge)
    {
        buttons = 0;
    }
    // Checks whether it's stuck. A hit doesn't count.
    if (buttons != DATA_A || kart_hit(body))
    {
        bot->moved = 0;
    }
    if (bot->moved++ == 0)
    {
        bot->was[0] = pos[0];
        bot->was[1] = pos[2];
    }
    else if (bot->moved > BOT_STUCK)
    {
        const float dx = pos[0] - bot->was[0], dz = pos[2] - bot->was[1];
        bot->back = dx * dx + dz * dz < BOT_STUCK_MOVE * BOT_STUCK_MOVE ? BOT_BACK : 0;
        bot->moved = 0;
    }

    // Drifts through a sharp turn and shakes the stick for the mini-turbo while it has room, then lets go once lined up
    const unsigned int status = body->car_status;
    if (bot->drift)
    {
        const bool drifting = (status & CAR_DRIFT) != 0;
        const bool charged = race_easy_mini_turbos || body->mini_turbo_level >= 2;
        const bool lined_up = in_cone(side, ahead, BOT_DRIFT_LINED);
        const bool past = (bot->side < 0 ? -side : side) > 0.4f * far;
        ++bot->drift;
        if (buttons != DATA_A || bot->drift > BOT_DRIFT_LONGEST || (!drifting && bot->drift > BOT_DRIFT_START) ||
            (drifting && ((lined_up && charged) || past)))
        {
            bot->drift = 0;
        }
        else
        {
            buttons |= DATA_R;
            const bool out = drifting && !charged && bot->drift % (BOT_DRIFT_IN + BOT_DRIFT_OUT) >= BOT_DRIFT_IN &&
                             room(kart, BOT_DRIFT_ROOM, 1);
            steer = (out ? -bot->side : bot->side) * BOT_STICK_X;
        }
    }
    else if (level->drift && buttons == DATA_A && speed > BOT_DRIFT_FAST && far > BOT_DRIFT_FAR &&
             body->touch && !kart_hit(body) && ahead > -0.2f * far &&
             (side > BOT_DRIFT_SHARP * far || side < -BOT_DRIFT_SHARP * far) && room(kart, BOT_DRIFT_ROOM, 1))
    {
        bot->drift = 1;
        bot->side = side > 0.0f ? -1 : 1;
        buttons |= DATA_R;
        steer = bot->side * BOT_STICK_X;
    }

    // Z brings the other rider's item to the back
    int act = ACT_NONE;
    if (item && !armed_bomb(kart))
    {
        ++bot->held;
        act = item_act(info, kart, item, bot, level, fleeing);
        bot->aimed = act == ACT_AHEAD || act == ACT_BACK ? bot->aimed + 1 : 0;
        if (bot->wait || (bot->aimed < level->react && bot->held <= BOT_HOLD))
        {
            act = race_hold_items && holdable(item) ? ACT_HOLD : ACT_NONE;
        }
    }
    else
    {
        const ItemObj* const front = held_items(kart)[body->driver ? 1 : 0];
        bot->held = bot->aimed = 0;
        if (!armed_bomb(kart) && front && front->state == ITEM_IN_HAND && !bot->swap)
        {
            buttons |= DATA_Z;
            bot->swap = BOT_SWAP;
        }
    }
    bot->swap -= bot->swap > 0;
    bot->wait -= bot->wait > 0;
    // X down and up the next frame, which also throws a held one
    if (bot->act)
    {
        act = bot->act;
        bot->act = ACT_NONE;
        bot->x = 0;
        bot->wait = BOT_RELOAD;
        bot->held = 0;
    }
    else if (act == ACT_AHEAD || act == ACT_BACK)
    {
        bot->act = bot->x ? ACT_NONE : act;
        bot->x = !bot->x;
        bot->wait = bot->x ? 0 : BOT_RELOAD;
        bot->held = bot->x ? bot->held : 0;
    }
    else
    {
        bot->x = act == ACT_HOLD;
    }
    buttons |= bot->x ? DATA_X : 0;
    int stick_y = 0;
    if (item && (act == ACT_AHEAD || act == ACT_BACK))
    {
        const int use = item_use(item);
        stick_y = act == ACT_AHEAD ? (use == USE_DROP ? BOT_STICK_Y : 0) : (use == USE_DROP ? 0 : -BOT_STICK_Y);
    }
    // KartCtrl::DoContCtl reverses the stick in a mirrored race, while the world coordinates stay unmirrored
    if (info->mirror)
    {
        steer = -steer;
    }
    data[0] = (unsigned char)((steer & 0x1F) << DATA_STICK_X | (stick_y & DATA_STICK_Y));
    data[1] = buttons;
}

// Team colors, and a color for bots: a bot's pad has no port to give it one, and its balloon pops then read past the
// table (TBalloonString::die)
CALL_HOOK(0x80185848, KartChecker__setPlayerKartColor, kart_color_ex)
void kart_color_ex(KartChecker* const checker, KartInfo* const kart_info)
{
    const RaceInfo* const info = race_info();
    const int kart = checker->kart;

    KartChecker__setPlayerKartColor(checker, kart_info);
    if ((BATTLE_MODE(info->mode) || race_game_mode == MODE_BALLOON_RACE) && team_color(kart) >= 0)
    {
        checker->color = team_color(kart);
    }
    else if (kart_has_bot(info, kart))
    {
        checker->color = cpu_color(info, kart);
    }
}

// Every CPU in a battle is a bot
static void bot_pads(RaceInfo* const info)
{
    const int mode = info->mode;

    if (!BATTLE_MODE(mode))
    {
        return;
    }
    for (int kart = 0; kart < info->karts; ++kart)
    {
        KartGamePad** const pad = &info->kart_info[kart].drivers[0].pad;
        if (!*pad)
        {
            *pad = gpaKartPad[BOT_PADS + kart];
        }
    }
}
