// Slipstream as in Mario Kart Wii (KartMove::updateSlipstream). Every 12 frames a kart checks for one ahead to draft,
// and 90 frames of drafting give a boost up to mushroom speed. Wii's distances are scaled by the difference in kart
// speed between the games, so its 1000 is 926 here.

#define SLIP_TURNS 12                   // each kart checks once every this many frames
#define SLIP_CHARGE 90                  // frames charged for the boost
#define SLIP_BOOST 135                  // boost frames after the first
#define SLIP_REACH 926.0f               // radius of the sphere behind the kart ahead, and how far back its center is
#define SLIP_CONE 0.982f                // cosine of the angle off the line behind the kart ahead
#define SLIP_FAST 0.5f                  // share of its top speed both karts need
#define SLIP_RAMP 49.0f                 // frames from the top speed to the boost speed
#define SLIP_EFFECTS 20                 // frames the lines and flames last, so they're restarted this often
#define SLIP_FAINT 0x40                 // streak alpha when the charge starts, up to SLIP_STRONG at its end;
#define SLIP_STRONG 0xA0                // during the boost they're fully opaque
#define EFFECT_MINI_TURBO 26            // JPEffectPerformer::EffectType: mini-turbo flames
#define EFFECT_LINES 35                 // the mushroom's speed lines over the screen (mk_koukasen)
#define SE_DOUBLE_DASH 0x100B3          // JA_SE_TR_DOUBLE_DASH
extern void* JPEffectMgr__mThis;        // the manager the kart effects create their emitters with

typedef struct
{
    union
    {
        FIELD(0x34, float, max_speed);              // mMaxSpeed
    };
} RivalSpeedCtrl;

// A CPU
typedef struct
{
    union
    {
        FIELD(0x44, const RivalSpeedCtrl*, speed);  // mSpeedCtrl
    };
} RivalKart;

static int s_slip_frame STATE;
static short s_slip_frames[RACE_KARTS] STATE;   // frames charged, or frames into the boost
static bool s_slip_charging[RACE_KARTS] STATE;
static bool s_slip_boost[RACE_KARTS] STATE;
static JPABaseEmitter* s_slip_wind[RACE_KARTS] STATE;   // emitter of the streaks along the kart
static float s_slip_target[RACE_KARTS] STATE;   // boost speed on the kart's current ground, and its step per frame
static float s_slip_step[RACE_KARTS] STATE;

static void reset_slipstream()
{
    s_slip_frame = 0;
    for (int i = 0; i < RACE_KARTS; ++i)
    {
        s_slip_frames[i] = 0;
        s_slip_charging[i] = 0;
        s_slip_boost[i] = 0;
        s_slip_target[i] = s_slip_step[i] = 0.0f;
        s_slip_wind[i] = 0;       // the race deleted the emitters
    }
}

static bool slip_fast(const KartBody* const body)
{
    return SPEED_SHOWN * body->speed >= SLIP_FAST * body->top_speed[0];
}

// A mini-turbo or one of the game's dashes, which already reach mushroom speed
static bool slip_dashing(const KartBody* const body)
{
    return body->car_status & CAR_DASH || body->car_status_high & CAR_MINI_TURBO;
}

// Whether the kart is in the slipstream of another
static bool drafts(const int kart, const int karts)
{
    const KartBody* const body = kart_body(kart);
    const float* const here = body->pos;
    const float reach = SLIP_REACH + body->radius;

    for (int i = 0; i < karts; ++i)
    {
        const KartBody* const other = kart_body(i);
        if (i == kart || kart_gone(i) || !slip_fast(other))
        {
            continue;
        }
        const float* const there = other->pos;
        // Behind its direction of travel, since in a drift the nose points well off it
        const float* const vel = other->vel;
        const float speed = square_root(vel[0] * vel[0] + vel[1] * vel[1] + vel[2] * vel[2]);
        if (speed <= 0.0f)
        {
            continue;
        }
        float middle = 0.0f, ahead = 0.0f, along = 0.0f;
        for (int axis = 0; axis < 3; ++axis)
        {
            const float going = vel[axis] / speed;
            const float to_middle = there[axis] - SLIP_REACH * going - here[axis];
            const float to_kart = there[axis] - here[axis];
            middle += to_middle * to_middle;
            ahead += to_kart * to_kart;
            along += going * to_kart;
        }
        if (middle < reach * reach && along > 0.0f && along * along > SLIP_CONE * SLIP_CONE * ahead)
        {
            return 1;
        }
    }
    return 0;
}

// The mushroom speed lines over the player's screen (KartGame::MakeMashDash)
static void slip_lines(const int kart, const bool on)
{
    KartCtrl* const ctrl = kart_ctrl();

    if (!KartCtrl__CheckCamera(ctrl, kart))
    {
        return;
    }
    const int screen = KartCtrl__GetCameraNum(ctrl, kart);
    if (!on)
    {
        JPEffectPerformer__deleteKartEfctKoukasen(kart, screen);
    }
    else if (!ctrl->cams[screen]->mode)
    {
        JPEffectPerformer__setEffectEachCam(EFFECT_LINES, kart, screen, 0);
    }
}

// A game effect that follows the kart while it's on, like a star kart's stars (JPStarEmitterCallBack). We delete it
// ourselves once its last particles are gone, so the game doesn't delete it under us.
static void kart_effect(JPABaseEmitter** const slot, const char* const name, const KartBody* const body, const bool on)
{
    void* const effects = JPEffectMgr__mThis;

    if (*slot && !on && (*slot)->particles + (*slot)->children == 0)
    {
        JPEffectMgr__deleteEmt(effects, *slot);
        *slot = 0;
    }
    if (!*slot && on)
    {
        *slot = JPEffectMgr__createEmt(effects, name, body->pos);
    }
    if (!*slot)
    {
        return;
    }
    JPABaseEmitter* const emitter = *slot;
    emitter->flags |= 0x200;
    if (on && emitter->flags & 8)
    {
        emitter->frame = 0;
    }
    emitter->flags = on ? emitter->flags & ~9 : emitter->flags | 1;
    const float(*const m)[4] = body->mtx;
    const float length = square_root(m[0][0] * m[0][0] + m[1][0] * m[1][0] + m[2][0] * m[2][0]);
    const float size = body->thunder->size;
    for (int row = 0; row < 3; ++row)
    {
        for (int column = 0; column < 3; ++column)
        {
            emitter->rot[row][column] = m[row][column] / length;
        }
        emitter->rot[row][3] = 0.0f;
        emitter->pos[row] = body->pos[row];
        emitter->scale[row] = size;
    }
    emitter->particle_scale[0] = size;
    emitter->particle_scale[1] = size;
}

// The orange mini-turbo flames and the speed lines with them
static void boost_flames(const int kart, const KartBody* const body)
{
    slip_lines(kart, 1);
    JPEffectPerformer__setEffect(EFFECT_MINI_TURBO, kart, body->pos, 0);
}

static void slipstream_kart(const int kart, const int karts, const bool turn)
{
    KartBody* const body = kart_body(kart);
    const unsigned int high = body->car_status_high;

    if (kart_gone(kart))
    {
        if (s_slip_boost[kart])
        {
            slip_lines(kart, 0);
        }
        s_slip_charging[kart] = s_slip_boost[kart] = 0;
        s_slip_frames[kart] = 0;
        kart_effect(&s_slip_wind[kart], "mk_2pDash_a", body, 0);
        return;
    }
    if (turn && !s_slip_boost[kart])
    {
        const bool charging = !kart_hit(body) && slip_fast(body) && drafts(kart, karts);
        if (!charging)
        {
            s_slip_frames[kart] = 0;
        }
        s_slip_charging[kart] = charging;
    }
    const bool wind = (s_slip_charging[kart] || s_slip_boost[kart]) && !kart_hit(body);
    kart_effect(&s_slip_wind[kart], "mk_2pDash_a", body, wind);
    if (wind && s_slip_wind[kart])
    {
        s_slip_wind[kart]->alpha = s_slip_boost[kart] ? 0xFF :
            SLIP_FAINT + (SLIP_STRONG - SLIP_FAINT) * s_slip_frames[kart] / SLIP_CHARGE;
    }
    if (s_slip_charging[kart])
    {
        if (++s_slip_frames[kart] < SLIP_CHARGE || kart_hit(body) ||
            body->car_status & CAR_RESCUE || high & (CAR_CANNON | CAR_PIPE))
        {
            return;
        }
        s_slip_charging[kart] = 0;
        s_slip_boost[kart] = 1;
        s_slip_frames[kart] = 0;
        s_slip_target[kart] = s_slip_step[kart] = 0.0f;     // until slipstream_speed computes them for this boost
        boost_flames(kart, body);
        KartSound__DoKartsetSeSound(kart_sound(kart), SE_DOUBLE_DASH);
        KartStrat__DoMotor(body->strat, MOTOR_MINI_TURBO);
    }
    else if (s_slip_boost[kart] && (++s_slip_frames[kart] > SLIP_BOOST || !slip_fast(body) || kart_hit(body)))
    {
        s_slip_boost[kart] = 0;
        s_slip_frames[kart] = 0;
        slip_lines(kart, 0);
    }
    else if (s_slip_boost[kart] && s_slip_frames[kart] % SLIP_EFFECTS == 0)
    {
        boost_flames(kart, body);
    }
}

// The race frame stands still before the start and while paused
static void slipstream_frame(const int frame, const int karts)
{
    if (!race_slipstream || frame == s_slip_frame)
    {
        return;
    }
    s_slip_frame = frame;
    for (int kart = 0; kart < karts; ++kart)
    {
        slipstream_kart(kart, karts, frame % SLIP_TURNS == kart);
    }
}

// Raises a boosting kart's speed limit one step at a time, up to mushroom speed
static float slipstream_speed(const KartBody* const body, const float ground, const float normal)
{
    const int kart = body->kart;

    if (!race_slipstream || kart >= RACE_KARTS || !s_slip_boost[kart] || slip_dashing(body))
    {
        return normal;
    }
    const float boost = ground * (body->engine_class ? 1.3f : 1.2f), cap = *SPEED_CAP;
    const float target = boost < cap ? boost : cap;
    s_slip_target[kart] = target;
    s_slip_step[kart] = (target - ground) / SLIP_RAMP;
    const float next = SPEED_SHOWN * body->speed + s_slip_step[kart];
    const float speed = next < target ? next : target;
    return speed > normal ? speed : normal;
}

// Pushes a boosting kart on the ground one step faster. A mushroom goes through KartStrat::DashSpeedCtrl instead,
// which adds the whole velocity again.
void slipstream_push_ex(KartBody* const body)
{
    const int kart = body->kart;

    if (!race_slipstream || kart >= RACE_KARTS || !s_slip_boost[kart] || slip_dashing(body) || kart_hit(body) ||
        !body->touch || s_slip_step[kart] <= 0.0f)
    {
        return;
    }
    float* const velocity = body->vel;
    const float flat[3] = {velocity[0], 0.0f, velocity[2]};
    const float speed = SPEED_SHOWN * body->speed_scale * PSVECMag(flat);
    const float next = speed + s_slip_step[kart];
    const float want = next < s_slip_target[kart] ? next : s_slip_target[kart];
    if (speed <= 0.0f || speed >= want)
    {
        return;
    }
    velocity[0] *= want / speed;
    velocity[2] *= want / speed;
    float* const limit = &body->limit;
    if (*limit < want)
    {
        *limit = want;
    }
}

// CPU karts are also capped by RivalKart::getMaxSpeed, so lift that during the boost
float rival_max_speed_ex(const RivalKart* const rival, const KartBody* const body)
{
    const float max = rival->speed->max_speed;
    const int kart = body->kart;

    if (!race_slipstream || kart >= RACE_KARTS || !s_slip_boost[kart] || slip_dashing(body) ||
        max >= s_slip_target[kart])
    {
        return max;
    }
    return s_slip_target[kart];
}

// After the speed limit in KartStrat::DoSpeedCrl and DoComSpeedCrl, with the KartBody in r31
BRANCH_HOOK(0x802A8168, 0x801F05A4, slipstream_push)      // lwz r0,0x5A4(r31)
BRANCH_HOOK(0x802A89DC, 0x801F05A4, slipstream_push_com)  // lwz r0,0x5A4(r31)
CALL_HOOK(0x802A85E8, RivalKart__getMaxSpeed, rival_max_speed)
asm(R"(
    .pushsection .text
    .globl slipstream_push
slipstream_push:
    mr      3, 31
    bl      slipstream_push_ex
    lwz     0, 0x5A4(31)            # the instruction that was here
    b       slipstream_push_return

    .globl slipstream_push_com
slipstream_push_com:
    mr      3, 31
    bl      slipstream_push_ex
    lwz     0, 0x5A4(31)
    b       slipstream_push_com_return

    .globl rival_max_speed
rival_max_speed:
    mr      4, 31
    b       rival_max_speed_ex
    .popsection
)");
