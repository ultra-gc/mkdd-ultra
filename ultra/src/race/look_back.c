// D-pad down, or Y without an item, looks back by moving the camera to the other side of its look-at point. Its own
// position is restored the next frame, since the game may compute the next one from it.

static float s_camera_place[4][6] STATE;
static bool s_looking_back[4] STATE;
static bool s_look_y[4] STATE;                  // Y on the previous frame, per port
static bool s_looks_with[4] STATE;              // whether the current Y press looks back

static void reset_look_back()
{
    for (int i = 0; i < 4; ++i)
    {
        s_looking_back[i] = 0;
        s_look_y[i] = 1;                    // still held from before isn't a press
        s_looks_with[i] = 0;
    }
}

// Y looks back while held, unless the press was for an item (one in hand or the roulette turning), so the camera
// doesn't turn around after a throw with Y still held
static bool looks_back_with_y(const int kart, const KartGamePad* const pad, const int port)
{
    const bool down = (JUTGamePad__mPadStatus[port].buttons & PAD_Y) != 0;

    if (down && !s_look_y[port])
    {
        KartCtrl* const ctrl = kart_ctrl();
        const bool item = KartCtrl__CheckTandemItmGet(ctrl, kart) || KartCtrl__CheckTandemItmRollingGet(ctrl, kart);
        s_looks_with[port] = KartCtrl__GetCoDriveCont(ctrl, kart) != pad || !item;
    }
    s_look_y[port] = down;
    return down && s_looks_with[port];
}

// Called every frame to catch a press of Y. In LAN play only this console's pads have a port.
static bool looks_back(const int kart)
{
    const RaceInfo* const info = race_info();

    if (!info || kart >= info->karts || kart >= RACE_KARTS)
    {
        return 0;
    }
    bool back = 0;
    for (int seat = 0; seat < 2; ++seat)
    {
        const KartGamePad* const pad = info->kart_info[kart].drivers[seat].pad;
        const int port = pad && pad->type <= PAD_TYPE_LAN ? pad->port : -1;
        if (port < 0 || port >= 4)
        {
            continue;
        }
        if (looks_back_with_y(kart, pad, port) || JUTGamePad__mPadStatus[port].buttons & PAD_DOWN)
        {
            back = 1;
        }
    }
    return back;
}

// In KartCam::DoRaceCtrl
CALL_HOOK(0x8029F1A0, KartCam__DoCameraMode, camera_mode_ex)  // at its end, for every screen
void camera_mode_ex(KartCam* cam)
{
    static const float up[3] = {0.0f, 1.0f, 0.0f};
    const int screen = cam->screen;
    float* const place = cam->place;

    for (int i = 0; i < 6 && screen < 4 && s_looking_back[screen]; ++i)
    {
        place[i] = s_camera_place[screen][i];
    }
    KartCam__DoCameraMode(cam);
    const KartBody* const body = cam->body;
    const bool back = screen < 4 && body && looks_back(body->kart);
    if (screen >= 4 || cam->mode || !race_look_back || !back)
    {
        if (screen < 4)
        {
            s_looking_back[screen] = 0;
        }
        return;
    }
    for (int i = 0; i < 6; ++i)
    {
        s_camera_place[screen][i] = place[i];
    }
    s_looking_back[screen] = 1;
    place[0] = 2.0f * place[3] - place[0];
    place[2] = 2.0f * place[5] - place[2];
    C_MTXLookAt(cam->mtx, place, up, place + 3);
}
