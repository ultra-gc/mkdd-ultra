// Video as in Double Dash Deluxe: a component cable gets 480p without the question at boot, and every mode uses the
// movies' filter.

#define VI_NTSC 0
#define VI_PROGRESSIVE 2                // the low bits of viTVmode, with the format above them
#define XFB_SINGLE_FIELD 0
#define XFB_DOUBLE_FIELD 1
// The game's own filter blends lines two apart, which hides flicker on a CRT but blurs
static const unsigned char VFILTER[7] = {0, 0, 21, 22, 21, 0, 0};
GXRenderModeObj render_mode STATE;      // the mode the game runs in; JUTVideo keeps a pointer to it

ENTRY_HOOK(0x80023E24, 0x9421FFF0, JUTVideo__setRenderMode, render_mode_ex)  // stwu r1,-16(r1)
void render_mode_ex(JUTVideo* const video, const GXRenderModeObj* const mode)
{
    const bool progressive = VIGetTvFormat() == VI_NTSC && VIGetDTVStatus();

    render_mode = *mode;
    render_mode.tv_mode = progressive ? VI_PROGRESSIVE : VIGetTvFormat() << 2;
    render_mode.xfb_mode = progressive ? XFB_SINGLE_FIELD : XFB_DOUBLE_FIELD;
    for (int i = 0; i < COUNT(VFILTER); ++i)
    {
        render_mode.vfilter[i] = VFILTER[i];
    }
    JUTVideo__setRenderMode(video, &render_mode);
}

// Skip the progressive scan question by sending LogoApp to its end (state 10) instead of the question (8)
WORD_HOOK(0x801CFE50, 0x38600008, 0x3860000A)  // li r3,8 -> li r3,10
