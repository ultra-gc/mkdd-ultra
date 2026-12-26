// Widescreen, from Ralf and Kester's 16:9 code as Dolphin ships it ("16:9 Widescreen v2" and "16:9 Menu Backgrounds
// Add-On"), ported to C. The design and the numbers are theirs. The 2D gets a box 4/3 as wide so it keeps its shape.
#define WIDE_STRETCH (4.0f / 3.0f)      // 16:9 over 4:3
#define WIDE_BOX_LEFT -102.0f           // the 2D's box: 608 * 4/3 = 811 wide around 304, rounded out
#define WIDE_BOX_RIGHT 710.0f
#define WIDE_MIDDLE (SCREEN_WIDTH / 2)

// The game words that 16:9 changes. The frames are those of the slides Race2D gives each counter.
static const unsigned int WIDE_WORDS[][2] = {
    // SystemData::scAspect and scAspectDiv2, 4/3 wider
    {0x803CBE08, 0x3FE79E79},  // 1.3571428 -> 1.8095237
    {0x803CBE0C, 0x4068A85F},  // 2.7264574 -> 3.6352766
    // Race2D::drawMask: with three players, no mask over the fourth screen
    {0x80145BF8, 0x480000A4},  // bne 0x80145C9C -> b 0x80145C9C
    // Race2D::draw with one screen keeps the speedometer where its slide off at the goal has it on frame 8
    {0x80145F54, 0x38800008},  // lwz r4,0x6C(r1) -> li r4,8
    // The lap counter stays where getGoalLapPos has it on frame 10
    {0x801463B4, 0x3880000A},  // lwzx r4,r3,r27 -> li r4,10
    // The item box moves out, so its scissor spans the width
    {0x801466A8, 0x38600000},  // bl __cvt_fp2unsigned -> li r3,0, the left
    {0x801466B0, 0x38A00260},  // mr r5,r24 -> li r5,608, the width
    {0x8014672C, 0x38600000},  // bl __cvt_fp2unsigned -> li r3,0, the same for a box partly off the screen
    {0x80146734, 0x38A00260},  // mr r5,r24 -> li r5,608
    // With one or two screens the race time sits further right and slides left at once at the goal
    // (getGoalLapTimePos gets the frames since the goal plus 119)
    {0x80146A94, 0x60000000},  // ble 0x80146AAC -> nop
    {0x80146A9C, 0x38930077},  // mr r4,r19 -> addi r4,r19,119
    // Race2D::getStartCharPos keeps the portraits where they are on frame 4 of sliding in
    {0x80150CF0, 0x38600004},  // subf. r3,r0,r4 -> li r3,4
    {0x80150CF4, 0x48000010},  // bge 0x80150D04 -> b 0x80150D04
    // Race2D::getGoalLapTimePos doesn't slide the times off after the goal (results.c writes this word only in 4:3)
    {0x8015186C, 0x60000000},  // bge 0x801518D0 -> nop
    {0x80151878, 0x48000010},  // bge 0x80151888 -> b 0x80151888
    // SceneMenu::SceneMenu makes the character select's boxes wider and fixes three of their x
    {0x803CE38C, 0x44088000},  // 480 -> 546
    {0x803CE390, 0x439B0000},  // 240 -> 310
    {0x803CE394, 0x43CE0000},  // 320 -> 412
    {0x803CE398, 0x43500000},  // 160 -> 208
    {0x803CE39C, 0x43A80000},  // 230 -> 336
    {0x803CE3A0, 0x43150000},  // 115 -> 149
    {0x801581A8, 0x3C00436D},  // fsubs f0,f3,f1 -> lis r0,0x436D (237.0)
    {0x801581B8, 0x901F2090},  // stfs f0,0x2090(r31) -> stw r0,0x2090(r31)
    {0x80158270, 0x3C00433E},  // fsubs f1,f28,f2 -> lis r0,0x433E (190.0)
    {0x80158288, 0x901F20C0},  // fsubs f0,f4,f2 -> stw r0,0x20C0(r31)
    {0x80158298, 0x3C004393},  // stfs f1,0x20C0(r31) -> lis r0,0x4393 (294.0)
    {0x801582A8, 0x901F20D0},  // stfs f0,0x20D0(r31) -> stw r0,0x20D0(r31)
};
static unsigned int s_wide_retail[COUNT(WIDE_WORDS)] STATE;
static float s_box_retail[2] STATE;     // the left and right of the 2D's box
static bool s_wide_saved STATE;
static bool s_wide_on STATE;

// Runs once the game's J2DOrthoGraph exists. All scenes and the race share it.
static void set_widescreen()
{
    J2DOrthoGraph* const ortho = System__mspJ2DOrtho;

    if (!s_wide_saved && ortho)
    {
        for (int i = 0; i < COUNT(WIDE_WORDS); ++i)
        {
            s_wide_retail[i] = *(const unsigned int*)WIDE_WORDS[i][0];
        }
        s_box_retail[0] = ortho->box[0];
        s_box_retail[1] = ortho->box[2];
        s_wide_saved = 1;
    }
    if (!s_wide_saved || s_wide_on == setting_widescreen)
    {
        return;
    }
    for (int i = 0; i < COUNT(WIDE_WORDS); ++i)
    {
        write_code((unsigned int*)WIDE_WORDS[i][0], setting_widescreen ? WIDE_WORDS[i][1] : s_wide_retail[i]);
    }
    if (!setting_widescreen)
    {
        ortho->box[0] = s_box_retail[0];
        ortho->box[2] = s_box_retail[1];
    }
    s_wide_on = setting_widescreen;
}

static void widen_ortho()
{
    J2DOrthoGraph* const ortho = System__mspJ2DOrtho;

    if (s_wide_on && ortho)
    {
        ortho->box[0] = WIDE_BOX_LEFT;
        ortho->box[2] = WIDE_BOX_RIGHT;
    }
}

// Race2D::draw's counters move out from the middle
#define HUD_OUT 100.0f
CALL_HOOK(0x801460D8, K2DPicture__drawK2D, hud_picture_ex)  // the course logo
CALL_HOOK(0x80146298, K2DPicture__drawK2D, hud_picture_ex)  // the place
CALL_HOOK(0x80146368, K2DPicture__drawK2D, hud_picture_ex)  // the place with two screens
CALL_HOOK(0x80146648, K2DPicture__drawK2D, hud_picture_ex)  // the item box, its six pictures
CALL_HOOK(0x80146790, K2DPicture__drawK2D, hud_picture_ex)
CALL_HOOK(0x801467E0, K2DPicture__drawK2D, hud_picture_ex)
CALL_HOOK(0x80146858, K2DPicture__drawK2D, hud_picture_ex)
CALL_HOOK(0x801468EC, K2DPicture__drawK2D, hud_picture_ex)
CALL_HOOK(0x80146A10, K2DPicture__drawK2D, hud_picture_ex)
void hud_picture_ex(J2DPicture* const picture, float x, const float y, const float width, const float height,
                    const bool tev_mode)
{
    if (s_wide_on)
    {
        x = x > WIDE_MIDDLE ? x + HUD_OUT : x - HUD_OUT;
    }
    draw_k2d_ex(picture, x, y, width, height, tev_mode);        // as the game's call would, through knockout.c's hook
}

// Race2D::drawPlayerMark places its marks on the 4:3 picture
CALL_HOOK(0x80145A4C, K2DPicture__drawK2D, player_mark_ex)  // the mark
CALL_HOOK(0x80145B04, K2DPicture__drawK2D, player_mark_ex)  // the bombs of a Bob-omb Blast winner
void player_mark_ex(J2DPicture* const picture, float x, const float y, const float width, const float height,
                    const bool tev_mode)
{
    if (s_wide_on)
    {
        x = WIDE_MIDDLE - (WIDE_MIDDLE - x) * WIDE_STRETCH;
    }
    draw_k2d_ex(picture, x, y, width, height, tev_mode);
}

// The minimap of one or two screens stays where its slide in has it on frame 9
#define MINIMAP_FRAME 9
CALL_HOOK(0x80148D88, Race2D__getStartLapTimePos, minimap_slide_ex)  // in Race2D::drawCourse
void minimap_slide_ex(Race2D* const race2d, int frame, const int index, float* const x)
{
    if (s_wide_on && race_info()->screens < 3)
    {
        frame = MINIMAP_FRAME;
    }
    Race2D__getStartLapTimePos(race2d, frame, index, x);
}

// In J2DPane::draw the menu backgrounds get as wide as the 2D's box, and overscreen.blo's backdrop behind the
// results (left edge at -314 or -320) gets 816 wide
BRANCH_HOOK(0x80028EB8, 0xC03B0028, pane_bounds)    // lfs f1,0x28(r27), before it reads mBounds
BRANCH_HOOK(0x80029324, 0x837B00DC, pane_children)  // lwz r27,0xDC(r27), after drawSelf and before the children
asm(R"(
    .pushsection .text
    .globl pane_bounds
pane_bounds:
    mr      3, 27                   # the pane
    bl      widen_backdrop
    lfs     1, 0x28(27)             # the instruction that was here
    b       pane_bounds_return

    .globl pane_children
pane_children:
    mr      3, 27
    bl      widen_backgrounds
    lwz     27, 0xDC(27)            # the instruction that was here
    b       pane_children_return
    .popsection
)");
#define BACKDROP_WIDTH 408.0f           // to the left and right
void widen_backdrop(J2DPane* const pane)
{
    float* const bounds = pane->bounds;
    const float left = bounds[0];

    if (s_wide_on && ((left <= -314.0f && left > -316.0f) || (left <= -320.0f && left > -322.0f)))
    {
        bounds[0] = -BACKDROP_WIDTH;
        bounds[2] = BACKDROP_WIDTH;
    }
}

// The add-on finds the screens by a texture name right after the J2DScreen in the heap, and widens the panes after ROOT
#define BACKGROUND_LEFT -102.0f
#define BACKGROUND_RIGHT 712.0f
#define FIRST_BACKGROUND 0x110          // past ROOT, a J2DPane, and the heap's header of the next block
#define SECOND_BACKGROUND 0x2C8         // and past that one, a J2DPictureEx
static const struct
{
    short at;                           // from the screen
    unsigned int name;
    bool both;                          // both backgrounds, else only the first
} BACKGROUND_SCREENS[] = {
    {0x144, 0x09537461, 1},             // "\tSta", Star1.bti: menu_back.blo, and optionback.blo of the options
    {0x13C, 0x10526563, 0},             // "\x10Rec", RecordTrophy.bti: recordback.blo of the records
    {0x160, 0x65617231, 1},             // "ear1": option.blo
    {0x15C, 0x1750726F, 1},             // "\x17Pro", ProgressiveCursor00.bti: the progressive scan question
};
void widen_backgrounds(J2DPane* const screen)
{
    const JSUPtrLink* const first = screen->tree.children.head;

    if (!s_wide_on || !first)
    {
        return;
    }
    for (int i = 0; i < COUNT(BACKGROUND_SCREENS); ++i)
    {
        if (*(const unsigned int*)((const char*)screen + BACKGROUND_SCREENS[i].at) == BACKGROUND_SCREENS[i].name)
        {
            char* const root = first->value;
            const int backgrounds[] = {FIRST_BACKGROUND, SECOND_BACKGROUND};
            for (int k = 0; k < (BACKGROUND_SCREENS[i].both ? 2 : 1); ++k)
            {
                J2DPane* const background = (J2DPane*)(root + backgrounds[k]);
                background->bounds[0] = BACKGROUND_LEFT;
                background->bounds[2] = BACKGROUND_RIGHT;
            }
            return;
        }
    }
}

// The menus park elements outside the 4:3 picture before sliding them in, and in 16:9 those become visible, so the
// menu background is drawn over the sides again after a screen. On SceneMenu only the right side is covered, since its
// bars extend to the left.
#define LEFT_SIDE 1
#define RIGHT_SIDE 2

static J2DOrthoGraph s_side STATE __attribute__((aligned(8)));

static void cover_sides(J2DOrthoGraph* const ortho, const int sides)
{
    J2DScreen* const background = MenuBackground__mspMenuBackground;

    if (!s_wide_on || !background || !ortho)
    {
        return;
    }
    s_side = *ortho;
    const float* const view = ortho->viewport;
    const float* const box = ortho->box;
    const float scale = (view[2] - view[0]) / (box[2] - box[0]);
    float* const scissor = s_side.scissor;
    // The left side up to x 0 of the picture, then the right side from x SCREEN_WIDTH
    const float edges[2][2] = {{view[0], view[0] - box[0] * scale},
                               {view[0] + (SCREEN_WIDTH - box[0]) * scale, view[2]}};
    for (int side = 0; side < 2; ++side)
    {
        scissor[0] = edges[side][0];
        scissor[1] = view[1];
        scissor[2] = edges[side][1];
        scissor[3] = view[3];
        if (sides & 1 << side && scissor[2] > scissor[0])
        {
            set_port(&s_side);          // with the scissor
            J2DScreen__draw(background, 0.0f, 0.0f, &s_side);
        }
    }
    set_port(ortho);
}

// We draw the title picture ourselves (title.c), so its Back pane stays hidden. In 16:9 ROOT spans the whole width,
// since 4:3 bounds could clip things.
#define TAG_ROOT 0x524F4F54             // "ROOT"

static void stretch_title(SceneTitle* const scene)
{
    J2DScreen* const screen = scene->screen;
    const J2DOrthoGraph* const ortho = scene->ortho;

    if (!screen || !ortho)
    {
        return;
    }
    J2DPane* const back = pane_search(screen, TAG_BACK);
    if (back)
    {
        back->visible = 0;
    }
    J2DPane* const panes[] = {screen, pane_search(screen, TAG_ROOT)};
    const float* const box = ortho->box;
    for (int i = 0; i < COUNT(panes); ++i)
    {
        if (panes[i])
        {
            float* const bounds = panes[i]->bounds;
            bounds[0] = s_wide_on ? box[0] : 0.0f;
            bounds[2] = s_wide_on ? box[2] : SCREEN_WIDTH;
        }
    }
}
