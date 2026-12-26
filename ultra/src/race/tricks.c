// Mario Kart Wii's hop and tricks (two settings). With the hop, R or L on the ground makes the kart jump a little and
// the drift waits until it lands. With tricks, R or L as the kart leaves a ramp, bump or ledge does a trick, and the
// landing gives a mini-turbo boost (KartMove::landTrick). Both are for players only, since CPU karts hold R and L
// without pressing.

#define HOP_SPEED 29.6f                 // mVel.y: 36 high and 16 frames in the air, as in Mario Kart Wii
#define HOP_SLOWEST 60.0f               // below this, R and L keep their retail L, R and A spin turn
#define HOP_SHORTEST 3                  // frames before the drift can start, as in Mario Kart Wii
#define HOP_GROUNDED 8                  // frames a hop that doesn't leave the ground lasts
#define TRICK_BUFFER 18                 // frames a press still counts before the jump, 14 in Mario Kart Wii
#define TRICK_LATEST 15                 // frames in the air during which a press still counts, 10 in Mario Kart Wii
// Off a ledge the ground has to be this far down, a fall of about 20 frames: the stunt is past its top then and ends
// on the ground. A kart falls 4 a frame at first and 1.15 more each frame (measured on the game's courses).
#define TRICK_DROP 300.0f
#define TRICK_BUMP 250.0f               // height above the ground off a bump; the game's own jump needs 150
#define HOP_STEERS 0.3f                 // the stick this far to a side at a hop means a drift, so no stunt
#define TRICK_LIFT 13.0f                // degrees the travel direction tilts up as a trick starts, up to TRICK_STEEPEST
#define TRICK_STEEPEST 36.0f            // degrees above level, as for a middle-weight kart in Mario Kart Wii
#define TRICK_FAST 0.5f                 // share of the top speed a trick needs
#define TRICK_FINISH 30.0f              // degrees per frame to finish the turn after landing, since it's only visual
#define STUNT_TILT 40.0f                // degrees a stunt tips the kart sideways at most
#define STUNT_PITCH 50.0f               // and its nose up or down
#define TRICK_SIDE 0.5f                 // the stick this far to one side rolls, this far back spins the other way
#define TRICK_UP 1                      // trick directions
#define TRICK_DOWN 2
#define TRICK_LEFT 3
#define TRICK_RIGHT 4
#define SE_TRICK 0x40042                // JA_SE_TR_SHINE_GET, a Shine picked up in Shine Thief

struct KartDisp
{
    union
    {
        FIELD(0x00, KartBody*, body);               // mBody
    };
};

// JUMP2, DASH1 and DASH2 (CharacterSoundMgr::setVoice). JUMP1 is the mini-turbo's.
static const char TRICK_VOICES[] = {1, 8, 9};

// A single trick off a jump ramp, a double off a ramp over a gap (KartJump::setupProperties), and a stunt on a bump
// or off a ledge, which tips the kart and back. The step slows by a factor that drops to 0.9, never below 1.5 per
// frame.
typedef struct
{
    float turn;
    float step;
    float slowing;
    short boost;
} Trick;

static const Trick SINGLE_TRICK = {360.0f, 11.0f, 0.0018f, 40};
static const Trick DOUBLE_TRICK = {720.0f, 14.0f, 0.0006f, 70};
static const Trick STUNT = {360.0f, 12.0f, 0.0f, 40};

typedef struct
{
    char hop;                           // frames since the hop started, 0 without one
    bool hop_left;                      // the hop got off the ground
    char air;                           // frames in the air
    char press;                         // frames an R or L press still counts
    char direction;                     // of that press, and of the trick
    bool press_drifts;                  // that press hopped with the stick to a side, so it doesn't do a stunt
    char voice;                         // the last of TRICK_VOICES
    JPABaseEmitter* stars;              // emitter of the stars around the kart
    const Trick* trick;                 // the current trick
    bool landed;
    float angle;                        // turned so far, and the next frame's step and factor
    float step;
    float factor;
} Air;

static Air s_air[RACE_KARTS] STATE;
static bool s_turned STATE;             // the kart being drawn is turned, and these were its original matrices
static float s_pose[3][4] STATE;
static float s_drawn[3][3] STATE;

static void reset_tricks()
{
    for (int i = 0; i < RACE_KARTS; ++i)
    {
        s_air[i].hop = 0;
        s_air[i].press = 0;
        s_air[i].trick = 0;
        s_air[i].stars = 0;       // the race deleted the emitters
    }
}

// Returns the driver's pad on a new R or L press, else 0
static const KartGamePad* r_l_press(const int kart)
{
    KartCtrl* const ctrl = kart_ctrl();
    const KartGamePad* const pad = KartCtrl__GetDriveCont(ctrl, kart);
    const KartPad* const kart_pad = ctrl->kart_pads[kart];
    const unsigned int r_l = kart_pad->l | kart_pad->r;

    return pad && pad->trigger & r_l ? pad : 0;
}

static int trick_direction(const KartGamePad* const pad)
{
    const float x = pad->stick_x, y = pad->stick_y;
    if (x < -TRICK_SIDE || x > TRICK_SIDE)
    {
        return x < 0.0f ? TRICK_LEFT : TRICK_RIGHT;
    }
    return y < -TRICK_SIDE ? TRICK_DOWN : TRICK_UP;
}

// The cheer steps by one or two with the direction, so it never repeats without using the game's random numbers
static void start_trick(const int kart, Air* const air)
{
    KartSound* const sound = kart_sound(kart);

    air->voice = (air->voice + 1 + (air->direction & 1)) % sizeof(TRICK_VOICES);
    KartSound__DoTandemVoice(sound, TRICK_VOICES[(int)air->voice]);
    KartSound__DoKartsetSeSound(sound, SE_TRICK);
}

// Tilts the travel direction up at the same speed as KartJump::setAngle, up to TRICK_STEEPEST
static void lift_trick(KartBody* const body)
{
    float* const vel = body->vel;
    const float level = square_root(vel[0] * vel[0] + vel[2] * vel[2]);
    const float s = sine(TRICK_LIFT), c = sine(90.0f - TRICK_LIFT);
    const float steepest_s = sine(TRICK_STEEPEST), steepest_c = sine(90.0f - TRICK_STEEPEST);

    if (level <= 0.0f || vel[1] * steepest_c >= level * steepest_s)
    {
        return;
    }
    float lifted_level = level * c - vel[1] * s;
    float up = level * s + vel[1] * c;
    if (up * steepest_c > lifted_level * steepest_s)
    {
        const float speed = square_root(level * level + vel[1] * vel[1]);
        lifted_level = speed * steepest_c;
        up = speed * steepest_s;
    }
    vel[0] *= lifted_level / level;
    vel[2] *= lifted_level / level;
    vel[1] = up;
}

// Gives a mini-turbo boost with the flames and sound of a fired one
static void land_trick(const int kart, KartBody* const body, const Trick* const trick)
{
    body->car_status_high |= CAR_MINI_TURBO;
    body->mini_turbo = trick->boost;
    boost_flames(kart, body);
    KartSound__DoKartMiniTuroboSound(kart_sound(kart));
    KartStrat__DoMotor(body->strat, MOTOR_MINI_TURBO);
}

// A press shortly before the jump or in its first frames starts a trick, which finishes its turn after the landing
static void trick_calc(KartGame* const game, KartBody* const body, const int kart)
{
    Air* const air = &s_air[kart];
    const bool ground = body->touch > 0;
    const bool rising = body->vel[1] > 0.0f;
    const unsigned int low = body->car_status;
    const unsigned int high = body->car_status_high;
    const KartGamePad* const press = r_l_press(kart);
    const char* const stars = race_info()->screens >= 2 ? "mk_star_b" : "mk_star_a";

    kart_effect(&air->stars, stars, body, air->trick && !air->landed && !kart_hit(body));
    if (!race_tricks || kart_hit(body))
    {
        air->trick = 0;
        air->press = 0;
        return;
    }
    air->air = ground ? 0 : air->air < TRICK_LATEST + 1 ? air->air + 1 : TRICK_LATEST + 1;
    if (press && air->air <= TRICK_LATEST)
    {
        air->press = TRICK_BUFFER;
        air->direction = trick_direction(press);
        air->press_drifts = 0;
    }
    if (air->trick)
    {
        if (ground && !air->landed)
        {
            air->landed = 1;
            air->step = air->step > TRICK_FINISH ? air->step : TRICK_FINISH;
            land_trick(kart, body, air->trick);
        }
        air->angle = air->angle + air->step < air->trick->turn ? air->angle + air->step : air->trick->turn;
        if (!air->landed)
        {
            air->factor = air->factor - air->trick->slowing > 0.9f ? air->factor - air->trick->slowing : 0.9f;
            air->step = air->step * air->factor > 1.5f ? air->step * air->factor : 1.5f;
        }
        else if (air->angle >= air->trick->turn)
        {
            air->trick = 0;         // a full turn in the air still gets its boost only at the landing
        }
        return;
    }
    const float height = body->air_y - CrsGround__getHeight(&body->ground);
    const bool bump = game->flags & REAL_JUMP && height > TRICK_BUMP;
    const bool jump = bump || low & CAR_RAMP || high & CAR_SPECIAL_RAMP;
    const bool drop = !rising && height > TRICK_DROP;
    const bool trickable = (jump || drop) && !(high & (CAR_CANNON | CAR_PIPE));    // which move the kart themselves
    const bool fast = SPEED_SHOWN * body->speed > TRICK_FAST * body->top_speed[0];
    const Trick* const trick = high & CAR_SPECIAL_RAMP ? &DOUBLE_TRICK : low & CAR_RAMP ? &SINGLE_TRICK : &STUNT;
    if (air->press && !ground && trickable && fast && !(trick == &STUNT && air->press_drifts))
    {
        air->trick = trick;
        air->landed = 0;
        air->angle = 0.0f;
        air->step = air->trick->step;
        air->factor = 1.0f;
        air->press = 0;
        if (jump && !(high & CAR_SPECIAL_RAMP))
        {
            lift_trick(body);       // over a gap the ramp controls the velocity itself (KartStrat::CompulsionDash)
        }
        start_trick(kart, air);
        return;
    }
    if (air->press && ground)
    {
        --air->press;
    }
    else if (air->air > TRICK_LATEST && !rising)
    {
        air->press = 0;             // DoAirCheck only flags a jump while it rises
    }
}

// The drift waits until the hop lands, and none starts in the air, as in Mario Kart Wii
static float hop_calc(KartGame* const game, KartBody* const body, const int kart)
{
    Air* const air = &s_air[kart];
    const bool ground = body->touch > 0;
    const unsigned int low = body->car_status;
    const unsigned int high = body->car_status_high;

    if (air->hop)
    {
        air->hop_left |= !ground;
        ++air->hop;
        if (air->hop_left ? !ground || air->hop <= HOP_SHORTEST : air->hop < HOP_GROUNDED)
        {
            return 0.0f;
        }
        air->hop = 0;
        return KartGame__DoWarmUpRoll(game);
    }
    if (low & CAR_DRIFT)
    {
        return KartGame__DoWarmUpRoll(game);
    }
    if (!ground)
    {
        return 0.0f;
    }
    const bool fast = SPEED_SHOWN * body->speed >= HOP_SLOWEST;
    const KartGamePad* const press = r_l_press(kart);
    if (press && fast && !(low & (CAR_HIT | CAR_RESCUE | CAR_CHOMP | CAR_RAMP)) &&
        !(high & (CAR_CANNON | CAR_PIPE | CAR_SPECIAL_RAMP)))
    {
        float* const vel = body->vel;
        vel[1] = vel[1] > HOP_SPEED ? vel[1] : HOP_SPEED;   // faster up the lip of a bump, where R also tricks
        air->hop = 1;
        air->hop_left = 0;
        air->press_drifts = press->stick_x < -HOP_STEERS || press->stick_x > HOP_STEERS;    // after trick_calc's 0
        return 0.0f;
    }
    return KartGame__DoWarmUpRoll(game);
}

// In KartGame::DoRoll
CALL_HOOK(0x802AC044, KartGame__DoWarmUpRoll, drift_hop_ex)
float drift_hop_ex(KartGame* const game)
{
    KartBody* const body = game->body;
    const int kart = body->kart;

    if (kart >= RACE_KARTS || !kart_has_player(kart))
    {
        return KartGame__DoWarmUpRoll(game);
    }
    trick_calc(game, body, kart);
    return race_hop ? hop_calc(game, body, kart) : KartGame__DoWarmUpRoll(game);
}

// Rotates the pose from axis b to axis a about m's center, so the wheels (KartDisp::MakeSusMatrix) turn with the body
static void turn_pose(float(*const pose)[4], float(*const m)[4], const int b, const int a, const float s, const float c)
{
    const float length = m[0][0] * m[0][0] + m[1][0] * m[1][0] + m[2][0] * m[2][0];     // squared, same for every axis

    for (int column = 0; column < 4; ++column)
    {
        float v[3], along = 0.0f, across = 0.0f;
        for (int row = 0; row < 3; ++row)
        {
            v[row] = column == 3 ? pose[row][3] - m[row][3] : pose[row][column];
            along += v[row] * m[row][b] / length;
            across += v[row] * m[row][a] / length;
        }
        for (int row = 0; row < 3; ++row)
        {
            pose[row][column] = v[row] + (c - 1.0f) * (along * m[row][b] + across * m[row][a]) +
                                s * (across * m[row][b] - along * m[row][a]) + (column == 3 ? m[row][3] : 0.0f);
        }
    }
}

// In KartDisp::MakeKartDisp. Turns a tricking kart's matrix and pose before the models copy them. The physics also use
// both, so kart_disp_ex restores them.
CALL_HOOK(0x802D3D8C, KartDisp__MakeDispBodyPos, trick_disp_ex)
void trick_disp_ex(KartDisp* const disp)
{
    KartBody* const body = disp->body;
    const int kart = body->kart;

    KartDisp__MakeDispBodyPos(disp);
    if (kart >= RACE_KARTS || !s_air[kart].trick)
    {
        return;
    }
    Air* const air = &s_air[kart];
    if (kart_hit(body))             // DoRoll and trick_calc don't run while it's crashing
    {
        air->trick = 0;
        if (air->stars)
        {
            air->stars->flags |= 1;
        }
        return;
    }
    float(*const m)[4] = body->mtx;
    float(*const pose)[4] = body->pose;
    const bool side = air->direction == TRICK_LEFT || air->direction == TRICK_RIGHT;
    const bool stunt = air->trick == &STUNT;
    const float shown = stunt ? (side ? STUNT_TILT : STUNT_PITCH) * sine(air->angle / 2.0f) : air->angle;
    const float angle = air->direction == TRICK_LEFT || air->direction == TRICK_UP ? shown : -shown;
    const float s = sine(angle), c = sine(angle + 90.0f);
    const int b = side || !stunt ? 0 : 1;   // the axes to rotate: left (0), up (1) and front (2)
    const int a = side ? 1 : 2;

    for (int row = 0; row < 3; ++row)
    {
        for (int column = 0; column < 4; ++column)
        {
            s_pose[row][column] = pose[row][column];
        }
    }
    turn_pose(pose, m, b, a, s, c);
    for (int row = 0; row < 3; ++row)
    {
        for (int column = 0; column < 3; ++column)
        {
            s_drawn[row][column] = m[row][column];
        }
        const float from = m[row][b], other = m[row][a];
        m[row][b] = c * from - s * other;
        m[row][a] = s * from + c * other;
    }
    s_turned = 1;
}

// In KartCtrl::DynamicsStage2, with MakeScaleMatrix's scale
CALL_HOOK(0x802A02B0, KartDisp__MakeKartDisp, kart_disp_ex)
void kart_disp_ex(KartDisp* const disp)
{
    KartBody* const body = disp->body;

    KartDisp__MakeKartDisp(disp);
    if (!s_turned)
    {
        return;
    }
    float(*const m)[4] = body->mtx;
    float(*const pose)[4] = body->pose;
    const float scale = body->scale;
    for (int row = 0; row < 3; ++row)
    {
        for (int column = 0; column < 4; ++column)
        {
            pose[row][column] = s_pose[row][column];
        }
        for (int column = 0; column < 3; ++column)
        {
            m[row][column] = scale != 1.0f ? s_drawn[row][column] * scale : s_drawn[row][column];
        }
    }
    s_turned = 0;
}
