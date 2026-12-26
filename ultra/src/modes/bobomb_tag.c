// Bob-omb tag. The leader gets a bob-omb that goes off, and bumping someone passes it on.

#define BOBOMB_TAG_FIRST 300        // frames after the start before the first bomb
#define BOBOMB_TAG_FUSE 1200        // a bomb goes off 20 seconds after it's given
#define BOBOMB_TAG_REST 300         // the next one comes 5 seconds later
#define BOBOMB_TAG_BACK 120         // who passed it on can't get it back for 2 seconds
#define BOBOMB_TAG_NEAR 4500.0f     // the bomb shows on the others' screens this close to it, a second's drive in 150cc

// The bomb goes off as KartCrash::MakeBombCrash. The holder's Z mask in its KartPad is 0 so nobody swaps the bob-omb
// to the back and throws it. CPUs press Z through the same mask.
static signed char s_tagged STATE = -1; // the kart with the bomb
static signed char s_giver STATE = -1;  // and the one that passed it on, at frame s_passed
static int s_passed STATE;
static int s_fuse_end STATE;            // the frame it goes off
static int s_next_bomb STATE;           // the frame the next bomb comes, 0 for none
static ItemObj* s_tag_bomb STATE;       // the bob-omb in its driver's hand
static unsigned int s_tagged_z STATE;   // the Z mask of its KartPad

static void reset_bobomb_tag()
{
    s_tagged = -1;
    s_giver = -1;
    s_next_bomb = BOBOMB_TAG_FIRST;
    s_tag_bomb = 0;
}

// -1 gives it to nobody
static void tag_kart(const int kart)
{
    if (s_tag_bomb)
    {
        ItemObj__setStateDisappear(s_tag_bomb, 1);
        s_tag_bomb = 0;
    }
    if (s_tagged >= 0)
    {
        pad_masks(s_tagged)[0] = s_tagged_z;
    }
    s_tagged = kart;
    if (kart >= 0)
    {
        s_tagged_z = pad_masks(kart)[0];
        pad_masks(kart)[0] = 0;
    }
}

// A retry keeps the karts, so the one with the bomb gets Z back
static void release_tagged_pad()
{
    if (s_tagged >= 0)
    {
        pad_masks(s_tagged)[0] = s_tagged_z;
    }
}

// Puts a bob-omb in the driver's hand, dropping what it held. Clearing CAR_CHANGE stops the game swapping riders on
// its own (KartCtrl::MakeChangePossible), so the bob-omb stays in front.
static void hold_tag_bomb()
{
    if (s_tagged < 0)
    {
        return;
    }
    KartBody* const body = kart_body(s_tagged);
    ItemObj** const held = held_items(s_tagged);
    const int driver = body->driver ? 1 : 0;
    body->car_status_high &= ~CAR_CHANGE;
    if (s_tag_bomb && held[driver] != s_tag_bomb)
    {
        if (s_tag_bomb->state != ITEM_END)
        {
            ItemObj__setStateDisappear(s_tag_bomb, 1);
        }
        s_tag_bomb = 0;
    }
    // While Lakitu brings it back every bob-omb in hand goes off, until BombEffectObj::startEfct runs out and crashes
    if (s_tag_bomb || KartCheck__CheckSpecialDyn(body->check))
    {
        return;
    }
    if (held[driver])
    {
        KartItem__FallAllItem(body->item);
    }
    else
    {
        s_tag_bomb = bob_omb_in_hand(s_tagged, driver);
    }
}

static void bobomb_tag(const RaceMgr* const race, KartChecker* const* const checkers)
{
    // A race with only players is over while the last one still drives
    if (race->director->race_end)
    {
        tag_kart(-1);
        s_next_bomb = 0;
        return;
    }
    if (s_tagged >= 0 && checkers[(int)s_tagged]->goal)
    {
        tag_kart(racing_leader(NO_TEAM));
        s_giver = -1;
    }
    if (s_tagged < 0 && s_next_bomb && s_frame >= s_next_bomb)
    {
        tag_kart(racing_leader(NO_TEAM));
        s_giver = -1;
        s_fuse_end = s_frame + BOBOMB_TAG_FUSE;
        s_next_bomb = 0;
    }
    if (s_tagged >= 0 && s_frame >= s_fuse_end)
    {
        const int kart = s_tagged;
        tag_kart(-1);        // the bob-omb first, or the crash would drop it
        KartCrash__MakeBombCrash(kart_body(kart)->crash, 0);
        s_next_bomb = s_frame + BOBOMB_TAG_REST;
    }
    hold_tag_bomb();
}

// Runs for every pair of karts that bump, both ways round. The one with the bomb passes it on, but not to a teammate.
static void pass_tag(const KartBody* const body, const KartBody* const enemy_body)
{
    const int kart = body->kart;
    const int enemy = enemy_body->kart;

    if (race_game_mode != MODE_BOBOMB_TAG || kart != s_tagged || enemy >= RACE_KARTS || teammates(kart, enemy) ||
        (enemy == s_giver && s_frame - s_passed < BOBOMB_TAG_BACK))
    {
        return;
    }
    const KartChecker* const checker = kart_checker(enemy);
    if (!checker || checker->goal)
    {
        return;
    }
    s_giver = kart;
    s_passed = s_frame;
    tag_kart(enemy);
}

static bool near_tagged(const int kart)
{
    const float* const here = kart_body(kart)->pos;
    const float* const there = kart_body(s_tagged)->pos;
    float distance = 0.0f;
    for (int axis = 0; axis < 3; ++axis)
    {
        distance += (there[axis] - here[axis]) * (there[axis] - here[axis]);
    }
    return distance < BOBOMB_TAG_NEAR * BOBOMB_TAG_NEAR;
}

// On the others' screens the bomb shows only while it's near, smaller and with the holder's face
static void draw_bobomb_tag(const RaceMgr* const race)
{
    const RaceInfo* const info = race->info;

    if (race_game_mode != MODE_BOBOMB_TAG || s_tagged < 0 || !info)
    {
        return;
    }
    const int screens = info->screens;
    const int left = s_fuse_end - s_frame;
    const int seconds = left > 0 ? (left + 59) / 60 : 0;
    const bool hurry = seconds <= 5;
    char clock[4];
    snprintf_(clock, sizeof(clock), "%d", seconds);
    const char* const face = kart_face(info, s_tagged);

    set_race_port();
    for (int i = 0; i < screens && i < 4; ++i)
    {
        const int kart = screen_kart(info, i);
        if (kart < 0 || (kart != s_tagged && !near_tagged(kart)))
        {
            continue;
        }
        const Screen screen = race_screen(info, i);
        const bool own = kart == s_tagged;
        const int size = own ? screen.height / 6 + (hurry && s_frame % 30 < 15 ? screen.height / 40 : 0)
                             : screen.height / 12;
        const int text = own ? screen.height / 9 : size;
        const bool faced = !own && face;
        const int width = size * (faced ? 2 : 1) + 4 + line_width(clock, text);
        const int x = screen.left + (screen.width - width) / 2, y = screen.top + CLOCK_MARGIN;
        draw_icon("item_bomb_hei.bti", x, y, size);
        if (faced)
        {
            draw_icon(face, x + size, y, size);
        }
        draw_line(x + size * (faced ? 2 : 1) + 4, y + (size - text) / 2, text, clock, WHITE,
                  hurry ? HURRY_COLOR : CLOCK_COLOR);
    }
}

