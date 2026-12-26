// Gives one player the co-op slide attack (KartGame::DoSlide) on a sideways D-pad press. KartPadData has no room for
// the D-pad, so a press goes in as a stick Y of -4, which compress never produces, with the side in the lowest bit of
// X. DoSlide then treats it as a two-player kart whose second pad presses L or R.
#define SLIDE_ATTACK_Y 4                 // -4
#define SLIDE_ATTACK_RIGHT (1 << DATA_STICK_X)   // the lowest bit of X

static unsigned short s_d_pad[4] STATE;

// Called from pad_compress_ex (race.c)
static void slide_attack_code(const int port, const unsigned short buttons, unsigned char* const data)
{
    const unsigned short d_pad = buttons & (PAD_LEFT | PAD_RIGHT);
    if (race_slide_attack && d_pad & ~s_d_pad[port])
    {
        data[0] = (data[0] & ~(SLIDE_ATTACK_RIGHT | DATA_STICK_Y)) |
                  (d_pad & ~s_d_pad[port] & PAD_RIGHT ? SLIDE_ATTACK_RIGHT : 0) | SLIDE_ATTACK_Y;
    }
    s_d_pad[port] = d_pad;
}

// Called from pad_expand_ex (race.c)
static unsigned int slide_attack_press(unsigned char* const data)
{
    if ((data[0] & DATA_STICK_Y) != SLIDE_ATTACK_Y)
    {
        return 0;
    }
    const unsigned int side = data[0] & SLIDE_ATTACK_RIGHT ? PAD_RIGHT : PAD_LEFT;
    data[0] &= ~DATA_STICK_Y;
    return side;
}

CALL_HOOK(0x802B0330, KartGame__DoSlide, slide_attack_ex)
void slide_attack_ex(KartGame* const game)
{
    KartBody* const body = game->body;
    const int kart = body->kart;
    const RaceInfo* const info = race_info();
    KartGamePad** const pads = &kart_ctrl()->pads[2 * kart];
    unsigned int* const status = &body->game_status;
    const int back = body->driver ? 0 : 1;     // the back rider's pad, with two players

    if (!race_slide_attack || !info || kart >= RACE_KARTS || *status & 1 || !kart_has_player(kart) || !pads[0])
    {
        KartGame__DoSlide(game);
        return;
    }
    KartGamePad* const second = pads[back];
    pads[back] = pads[0];
    unsigned int* const trigger = &pads[0]->trigger;
    const unsigned int pressed = *trigger;
    *trigger = pressed & PAD_LEFT ? PAD_L : pressed & PAD_RIGHT ? PAD_R : 0;
    *status |= 1;
    KartGame__DoSlide(game);
    *status &= ~1;
    *trigger = pressed;
    pads[back] = second;
}
