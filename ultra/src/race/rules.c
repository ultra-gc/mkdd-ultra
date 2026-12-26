// The settings of the Ultra menu rules and the hooks behind the kart rules. The item rules are in items.c.

static const char* const OFF_ON[] = {"off", "on"};
static const char* const ON_OFF[] = {"on", "off"};
static const char* const BUMPS[] = {"off", "x2", "x4", "x8"};
static const float BUMP_FACTORS[] = {1.0f, 2.0f, 4.0f, 8.0f};
// Per direction and unit of mass. The game caps it at 300.
static const float BUMP_LIMITS[] = {0.0f, 300.0f, 400.0f, 500.0f};
static const char* const FRAGILES[] = {"off", "spin", "freeze", "blast"};
static const char* const GRIPS[] = {"normal", "wet", "ice", "glass"};
// Ice is 0.4 times the road, offroad 0.7 (the .set per kart)
static const float GRIP_FACTORS[] = {1.0f, 0.7f, 0.4f, 0.2f};
static const char* const GRAVITIES[] = {"normal", "low", "moon", "space"};
static const float GRAVITY_FACTORS[] = {1.0f, 0.6f, 0.35f, 0.2f};
static const char* const LAPS[] = {"normal", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "15", "20", "25", "30",
                                   "50"};
static const char* const UNDERDOGS[] = {"off", "mild", "strong"};
static const float UNDERDOG_FASTER[] = {0.0f, 0.08f, 0.15f};
static const float UNDERDOG_SLOWER[] = {0.0f, 0.03f, 0.05f};
#define UNDERDOG_GAP 0.3f           // laps behind or ahead for the full effect
SAME_COUNT(BUMPS, BUMP_FACTORS);
SAME_COUNT(BUMPS, BUMP_LIMITS);
SAME_COUNT(GRIPS, GRIP_FACTORS);
SAME_COUNT(GRAVITIES, GRAVITY_FACTORS);
SAME_COUNT(LAPS, LAP_COUNTS);
SAME_COUNT(UNDERDOGS, UNDERDOG_FASTER);
SAME_COUNT(UNDERDOGS, UNDERDOG_SLOWER);

// With Underdog a player behind the leader drives faster and a leading player a little slower, scaled by the gap. CPUs
// are left out since they have their own rubber banding.
static float underdog_factor(const KartBody* const body)
{
    const RaceMgr* const race = race_mgr();

    if (!race_underdog || !race)
    {
        return 1.0f;
    }
    const RaceInfo* const info = race->info;
    KartChecker* const* const checkers = race->checkers;
    const int kart = body->kart, karts = info->karts;
    if (kart >= karts || karts > RACE_KARTS || !kart_has_player(kart) || !checkers[kart] || checkers[kart]->goal)
    {
        return 1.0f;
    }
    // Find the one furthest ahead of the others: the leader, or the second when this one leads
    bool others = 0;
    float furthest = 0.0f;
    for (int i = 0; i < karts; ++i)
    {
        if (i != kart && checkers[i] && !checkers[i]->goal && (!others || checkers[i]->progress > furthest))
        {
            furthest = checkers[i]->progress;
            others = 1;
        }
    }
    if (!others)
    {
        return 1.0f;
    }
    float gap = (furthest - checkers[kart]->progress) / UNDERDOG_GAP;
    if (gap > 1.0f)
    {
        gap = 1.0f;
    }
    if (gap < -1.0f)
    {
        gap = -1.0f;
    }
    return 1.0f + gap * (gap > 0.0f ? UNDERDOG_FASTER[(int)race_underdog] : UNDERDOG_SLOWER[(int)race_underdog]);
}

// Bumper karts. The game only lets a heavier kart push (RigidReflection, by 130 times the weight ratio). This
// multiplies that push and lets a lighter kart push as well. The cap stops a kart from shooting through a wall.
static void bumper_bump(const KartBody* const body, const KartBody* const kart, KartBody* const enemy,
                        const float* const normal, const float* const before)
{
    float* const force = enemy->force;

    if (!race_bumper)
    {
        return;
    }
    const float factor = BUMP_FACTORS[(int)race_bumper];
    const float limit = BUMP_LIMITS[(int)race_bumper] * enemy->mass;
    const float weight = kart->weight / enemy->weight;
    float extra[3] = {0.0f, 0.0f, 0.0f};
    if (weight > 1.0f)
    {
        const float scale = factor / square_root(weight);
        for (int k = 0; k < 3; ++k)
        {
            extra[k] = (force[k] - before[k]) * scale;
        }
    }
    else
    {
        const float push = 130.0f * weight * factor * body->mass;
        extra[0] = normal[0] * push;
        extra[1] = normal[1] * push * 0.1f;   // like the game, hardly upward
        extra[2] = normal[2] * push;
        for (int k = 0; k < 3; ++k)
        {
            extra[k] += force[k] - before[k];
        }
    }
    for (int k = 0; k < 3; ++k)
    {
        if (extra[k] > limit)
        {
            extra[k] = limit;
        }
        else if (extra[k] < -limit)
        {
            extra[k] = -limit;
        }
        force[k] = before[k] + extra[k];
    }
}

// With Fragile karts a bump spins, freezes or blasts both karts. It's off at the start, where the karts are bunched up,
// and works once per FRAGILE_REST frames, since the bodies touch for many frames.
#define FRAGILE_SPIN 1
#define FRAGILE_FREEZE 2
#define FRAGILE_START 180
#define FRAGILE_REST 180

static int s_fragile_hit[RACE_KARTS] STATE;     // race frame the kart last broke on

static void reset_fragile()
{
    for (int i = 0; i < RACE_KARTS; ++i)
    {
        s_fragile_hit[i] = -FRAGILE_REST;
    }
}

static void fragile_break(const KartBody* const body)
{
    const KartChecker* const checker = kart_checker(body->kart);

    if (!checker || checker->goal || checker->frame < FRAGILE_START || body->car_status & CAR_STAR ||
        checker->frame - s_fragile_hit[body->kart] < FRAGILE_REST)
    {
        return;
    }
    s_fragile_hit[body->kart] = checker->frame;
    if (race_fragile == FRAGILE_SPIN)
    {
        KartCrash__MakeSpin(body->crash, 0);
    }
    else if (race_fragile == FRAGILE_FREEZE)
    {
        KartCrash__MakeFreezeCrash(body->crash);
    }
    else
    {
        KartCrash__MakeBombCrash(body->crash, 0);
    }
}

// Called for every pair in both orders. On the second call they're already hit.
static void fragile_bump(const KartBody* const body, const KartBody* const enemy_body)
{
    const int kart = body->kart;
    const int enemy = enemy_body->kart;

    if (!race_fragile || kart >= RACE_KARTS || enemy >= RACE_KARTS || teammates(kart, enemy) || kart_hit(body) ||
        kart_hit(enemy_body))
    {
        return;
    }
    fragile_break(body);
    fragile_break(enemy_body);
}

// The gravity rule hooks KartBody::DoGForce, but not for a kart hit by an item, which otherwise flies too far. Road
// and offroad grip hook KartSus::DoTireAction, and easy mini-turbos skip the shaking in KartGame::CheckDriftTurbo.
BRANCH_HOOK(0x80298DA0, 0xECA000F2, gravity)            // fmuls f5,f0,f3
BRANCH_HOOK(0x802A1E80, 0xC0270530, road_grip)          // lfs f1,0x530(r7)
BRANCH_HOOK(0x802A1E88, 0xC0270534, offroad_grip)       // lfs f1,0x534(r7)
BRANCH_HOOK(0x802AB690, 0x4180007C, easy_mini_turbo_left)   // blt 0x802AB70C, a drift to the left
BRANCH_HOOK(0x802AB7D8, 0x4180007C, easy_mini_turbo_right)  // blt 0x802AB854, to the right
asm(R"(
    .pushsection .text
    .globl gravity
gravity:
    fmuls   5, 0, 3
    lwz     12, 0x574(31)
    andis.  12, 12, 0x10
    bne     1f
    lis     12, race_gravity@ha
    lfs     0, race_gravity@l(12)
    fmuls   5, 5, 0
1:  b       gravity_return

    .globl road_grip
road_grip:
    lfs     1, 0x530(7)
    b       1f

    .globl offroad_grip
offroad_grip:
    lfs     1, 0x534(7)
1:  lis     12, race_grip@ha
    lfs     0, race_grip@l(12)
    fmuls   1, 1, 0
    b       KartSus__DoTireAction_grip

    .globl easy_mini_turbo_left
easy_mini_turbo_left:
    lis     12, race_easy_mini_turbos@ha
    lbz     12, race_easy_mini_turbos@l(12)
    cmpwi   7, 12, 0
    bne     7, 1f
    bge     1f
    b       KartGame__CheckDriftTurbo_leftShort
1:  b       easy_mini_turbo_left_return

    .globl easy_mini_turbo_right
easy_mini_turbo_right:
    lis     12, race_easy_mini_turbos@ha
    lbz     12, race_easy_mini_turbos@l(12)
    cmpwi   7, 12, 0
    bne     7, 1f
    bge     1f
    b       KartGame__CheckDriftTurbo_rightShort
1:  b       easy_mini_turbo_right_return
    .popsection
)");
