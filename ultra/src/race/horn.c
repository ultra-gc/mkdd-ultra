// Puts the horn on X and D-pad up, since Y is for looking back (look_back.c). The horn's gesture holds back the drift,
// so LAN play and replays need it too. D-pad up goes into the KartPadData as a stick X of -16, which compress never
// produces.
#define HORN_X (0x10 << DATA_STICK_X)   // -16

static bool s_horn_up[4] STATE;         // D-pad up per port on the previous frame
static bool s_horn_waiting[4] STATE;    // a press waiting for a frame without a slide attack

// Called from pad_compress_ex (race.c)
static void horn_code(const int port, const unsigned short buttons, unsigned char* const data)
{
    const bool up = (buttons & PAD_UP) != 0;

    if (up && !s_horn_up[port] && race_mgr())
    {
        s_horn_waiting[port] = 1;
    }
    s_horn_up[port] = up;
    if (s_horn_waiting[port] && (data[0] & DATA_STICK_Y) != SLIDE_ATTACK_Y)
    {
        data[0] = (data[0] & DATA_STICK_Y) | HORN_X;
        s_horn_waiting[port] = 0;
    }
}

// Called from pad_expand_ex (race.c). A slide attack can turn an X of -15 into -16, so those are skipped.
static unsigned int horn_press(unsigned char* const data)
{
    if ((data[0] & ~DATA_STICK_Y) != HORN_X || (data[0] & DATA_STICK_Y) == SLIDE_ATTACK_Y)
    {
        return 0;
    }
    data[0] &= DATA_STICK_Y;
    return PAD_UP;
}

// DoHorn checks the back rider's pad. This fakes its buttons for D-pad up and hides Y.
CALL_HOOK(0x802B00F0, KartSound__DoHorn, horn_ex)  // its only call
void horn_ex(KartSound* const sound)
{
    KartCtrl* const ctrl = kart_ctrl();
    int kart = 0;

    while (kart < RACE_KARTS && ctrl->sounds[kart] != sound)
    {
        ++kart;
    }
    if (kart == RACE_KARTS)
    {
        return;
    }
    KartGamePad* const* const pads = &ctrl->pads[2 * kart];
    KartGamePad* const pad = KartCtrl__GetCoDriveCont(ctrl, kart);
    const unsigned int trigger = pad->trigger;
    if ((pads[0] && pads[0]->trigger & PAD_UP) || (pads[1] && pads[1]->trigger & PAD_UP))
    {
        const unsigned int* const masks = pad_masks(kart);
        pad->trigger = masks[1] | masks[2];     // mItemMask, and mFaceBtnsMask in a kart of two
    }
    else
    {
        pad->trigger &= ~PAD_Y;
    }
    KartSound__DoHorn(sound);
    pad->trigger = trigger;
}
