// Gives SELECT MODE for one player four rows where the game has two: GRAND PRIX, TIME TRIALS, VERSUS and BATTLE. The
// race itself is in cpus.c (one_kart_race).

#define ROWS 4
#define ROW_VS 2
#define ROW_BATTLE 3
#define ROW_TOP 100                     // the first row's bar
#define ROW_STEP 88
// Page BckData in selectmode.blo (SceneMenu::mModeBckTag)
#define N_MODE2 0                       // two karts
#define N_MODE1 33                      // one kart
#define N_MODE11 36
#define N_MODE12 48                     // three and four karts
#define CLASS_LABEL 61                  // N_Pw_gp1, the class on the row that's picked
#define PLAYER_ICON 0                   // N_Stok, all of playericon.blo
#define BAND_DIM 10                     // animation frames, from the bck of M4crsr4
#define BAND_LIT 17
#define NAME_DIM 14
#define NAME_LIT 19
#define RING_FIRST 10                   // the ring loops from here to RING_LAST
#define RING_LAST 70
#define PICTURE_SHOWN 250               // gone at PICTURE_GONE once its row is picked
#define PICTURE_GONE 265
#define PICTURE_SCALE 0.8f
#define CLASS_SCALE 0.8f                // or the class runs into BATTLE's items
#define CLASS_MIDDLE_X 481
#define CLASS_MIDDLE_Y 190

// VERSUS and BATTLE are borrowed from the three- and four-kart page and stacked under the one-kart rows. The game
// only has two rows here, so it runs VERSUS as GRAND PRIX and BATTLE as TIME TRIAL, and the real mode is set once
// the mode select is done. We set every row's animation frames ourselves, since the game lights its rows by mode.

// Each row has the mode the game runs it as, its BckData, mode_effects and picture, and the middle of the picture
// relative to its pane's anchor
typedef struct
{
    unsigned char mode, band, name, ring, ring_color, name_color, bar_color, picture;
    signed char middle_x, middle_y;
} ModeRow;
static const ModeRow MODE_ROWS[ROWS] = {{MODE_GP, 34, 44, 45, 42, 43, 46, 37, -37, 54},
                                        {MODE_TT, 35, 46, 47, 44, 45, 47, 38, -36, -9},
                                        {MODE_GP, 1, 57, 58, 49, 50, 26, 49, -88, 13},
                                        {MODE_TT, 2, 59, 60, 51, 52, 27, 52, -76, 15}};
static const unsigned char ROW_OF_MODE[] = {0, ROW_VS, 1, ROW_BATTLE};     // back from the character or battle select
static const unsigned char MODE_OF_ROW[] = {MODE_GP, MODE_TT, MODE_VS, MODE_BATTLE};    // once the rows are done

// What moves in the selected row's picture, held at dim on the other rows
typedef struct
{
    unsigned char row, effect, index, dim, first;
    unsigned short last;
} ModeLoop;
static const ModeLoop MODE_LOOPS[] = {
    {0, 1, 14, 0, 0, 100}, {0, 1, 15, 0, 0, 50},                           // the shine on the trophy
    {1, 1, 61, 10, 10, 70}, {1, 0, 39, 9, 10, 70}, {1, 0, 40, 10, 10, 70}, {1, 0, 41, 10, 10, 70},
    {1, 0, 42, 10, 10, 70}, {1, 0, 43, 10, 10, 70},                        // the stopwatch
    {2, 0, 50, 10, 10, 60}, {2, 0, 51, 10, 10, 60}, {2, 1, 19, 0, 0, 180}, {2, 1, 20, 0, 0, 180},
    {2, 1, 21, 0, 0, 180}, {2, 1, 22, 0, 0, 180}, {2, 1, 23, 0, 0, 120}, {2, 1, 24, 0, 0, 120},  // the VERSUS faces
    {3, 0, 54, 10, 10, 250}, {3, 0, 55, 10, 10, 250}, {3, 0, 56, 10, 10, 250}, {3, 1, 18, 0, 0, 260}};  // the items

// The row panes, by BckData, and the top of the bar the blo places them on
typedef struct
{
    unsigned char bck, row;
    short base;
} RowPane;
static const RowPane ROW_PANES[] = {{34, 0, 180}, {37, 0, 180}, {44, 0, 180},                   // band, picture, name
                                    {35, 1, 321}, {38, 1, 321}, {46, 1, 321}, {70, 1, 321},     // the same and MtaName
                                    {1, 2, 140}, {49, 2, 180}, {57, 2, 180},
                                    {2, 3, 250}, {52, 3, 321}, {59, 3, 321}};
// The bars have no BckData, so they're found by tag
typedef struct
{
    unsigned char page, row;
    short base;
    unsigned long long tag;
} RowBar;
static const RowBar ROW_BARS[] = {{N_MODE1, 0, 180, 0x4D3462617234ULL},     // "M4bar4"
                                  {N_MODE1, 1, 321, 0x4D3462617235ULL},     // "M4bar5"
                                  {N_MODE2, 2, 140, 0x4D3462617231ULL},     // "M4bar1"
                                  {N_MODE2, 3, 250, 0x4D3462617232ULL}};    // "M4bar2"
#define M4BAR3 0x4D3462617233ULL
// Restored once the mode select is done, for a later one with more karts
static const unsigned char ROW_SHOWN[] = {N_MODE2, 1, 2, N_MODE12, 49, 52, 57, 59};
static const unsigned char ROW_HIDDEN[] = {3, 4, 5, 8, 13, 15, 17, 19, 26, 37};     // 37 draws over the title

static int s_row STATE;                 // the cursor's row
static bool s_rows STATE;               // the rows are up, with the panes saved
static bool s_saved_panes[COUNT(ROW_SHOWN) + COUNT(ROW_HIDDEN)] STATE;
static bool s_saved_bars[COUNT(ROW_BARS) + 1] STATE;
static bool s_saved_icon STATE;
static float s_bands[ROWS] STATE, s_names[ROWS] STATE, s_rings[ROWS] STATE;
static float s_loops[COUNT(MODE_LOOPS)] STATE;
static float s_picked_picture STATE;           // the picked row's picture

static bool mode_rows_run(const SceneMenu* const menu)
{
    return !menu->last_box && menu->last_player != 1 && menu->state >= MENU_MODE_INIT && menu->state <= MENU_MODE_END;
}

static float row_y(const int row)
{
    return ROW_TOP + row * ROW_STEP;
}

static J2DPane* bar_pane(const SceneMenu* const menu, const RowBar* const bar)
{
    return pane_search(menu->mode_bcks[bar->page].pane, bar->tag);
}

// Shrinks around a point relative to the pane's anchor
static void shrink(J2DPane* const pane, const float scale, const float x, const float y)
{
    pane->scale[0] *= scale;
    pane->scale[1] *= scale;
    pane_move(pane, x * (1 - scale), y * (1 - scale));
}

static void ramp(float* const frame, const bool up, const float low, const float high)
{
    *frame += up ? 1 : -1;
    if (*frame > high)
    {
        *frame = high;
    }
    if (*frame < low)
    {
        *frame = low;
    }
}

static void turn(float* const frame, const bool on, const float dim, const float first, const float last)
{
    if (!on)
    {
        *frame = dim;
        return;
    }
    if (++*frame > last)
    {
        *frame = first;
    }
}

void mode_rows_frame(SceneMenu* const menu)
{
    KartGamePad* const pad = gpaGamePad[0];

    if (!mode_rows_run(menu))
    {
        return;
    }
    if (!s_rows)
    {
        for (int i = 0; i < COUNT(ROW_SHOWN); ++i)
        {
            s_saved_panes[i] = menu->mode_bcks[ROW_SHOWN[i]].pane->visible;
        }
        for (int i = 0; i < COUNT(ROW_HIDDEN); ++i)
        {
            s_saved_panes[COUNT(ROW_SHOWN) + i] = menu->mode_bcks[ROW_HIDDEN[i]].pane->visible;
        }
        for (int i = 0; i < COUNT(ROW_BARS); ++i)
        {
            s_saved_bars[i] = bar_pane(menu, &ROW_BARS[i])->visible;
        }
        s_saved_bars[COUNT(ROW_BARS)] = pane_search(menu->mode_bcks[N_MODE2].pane, M4BAR3)->visible;
        s_saved_icon = menu->icon_bcks[PLAYER_ICON].pane->visible;
        for (int row = 0; row < ROWS; ++row)
        {
            s_bands[row] = BAND_DIM;
            s_names[row] = NAME_DIM;
            s_rings[row] = RING_FIRST;
        }
        for (int i = 0; i < COUNT(MODE_LOOPS); ++i)
        {
            s_loops[i] = MODE_LOOPS[i].dim;
        }
        s_picked_picture = PICTURE_SHOWN;
        s_row = ROW_OF_MODE[menu->mode];
        menu->mode = MODE_ROWS[s_row].mode;
        s_rows = 1;
    }
    if (menu->state != MENU_MODE_SELECT || menu->picked)
    {
        return;
    }
    if (pad->trigger & PAD_A)                       // before the stick, in the game's order
    {
        if (s_row == ROW_BATTLE)
        {
            menu->mode = MODE_BATTLE;
            menu->picked = 1;
            play_sound(SE_DECIDE);
        }
        return;
    }
    const unsigned int moved = pad->repeat & (STICK_UP | STICK_DOWN);
    if (moved)
    {
        const int row = s_row + (moved & STICK_DOWN ? 1 : -1);
        pad->repeat &= ~(STICK_UP | STICK_DOWN);    // or the game turns its two rows
        if (row >= 0 && row < ROWS)
        {
            s_row = row;
            menu->mode = MODE_ROWS[s_row].mode;
            play_sound(SE_CURSOR);
        }
    }
}

// After the game sets its rows' frames, before they reach the animations
static void mode_rows_sync(SceneMenu* const menu)
{
    BckData* const bcks = menu->mode_bcks;
    BckData* const effects = menu->mode_effects;

    if (!s_rows || !mode_rows_run(menu))
    {
        return;
    }
    bcks[N_MODE2].frame = bcks[N_MODE1].frame;
    bcks[N_MODE12].frame = bcks[N_MODE11].frame;
    ramp(&s_picked_picture, menu->picked, PICTURE_SHOWN, PICTURE_GONE);
    for (int row = 0; row < ROWS; ++row)
    {
        const ModeRow* const r = &MODE_ROWS[row];
        const bool lit = row == s_row;
        ramp(&s_bands[row], lit, BAND_DIM, BAND_LIT);
        ramp(&s_names[row], lit, NAME_DIM, NAME_LIT);
        turn(&s_rings[row], lit, RING_FIRST, RING_FIRST, RING_LAST);
        bcks[r->band].frame = s_bands[row];
        bcks[r->name].frame = s_names[row];
        bcks[r->ring].frame = s_rings[row];
        bcks[r->picture].frame = lit ? s_picked_picture : PICTURE_SHOWN;
        effects[r->ring_color].frame = lit;
        effects[r->name_color].frame = lit;
        effects[r->bar_color].frame = lit;
    }
    for (int i = 0; i < COUNT(MODE_LOOPS); ++i)
    {
        const ModeLoop* const loop = &MODE_LOOPS[i];
        turn(&s_loops[i], loop->row == s_row, loop->dim, loop->first, loop->last);
        (loop->effect ? effects : bcks)[loop->index].frame = s_loops[i];
    }
}

CALL_HOOK(0x80159954, SceneMenu__mode_init, mode_init_ex)  // in SceneMenu::calc
void mode_init_ex(SceneMenu* const menu)
{
    as_two_karts(menu, SceneMenu__mode_init);
    mode_rows_sync(menu);
}

CALL_HOOK(0x8015995C, SceneMenu__mode, mode_ex)
void mode_ex(SceneMenu* const menu)
{
    as_two_karts(menu, SceneMenu__mode);
    mode_rows_sync(menu);
}

CALL_HOOK(0x80159964, SceneMenu__mode_end, mode_end_ex)
void mode_end_ex(SceneMenu* const menu)
{
    as_two_karts(menu, SceneMenu__mode_end);
    mode_rows_sync(menu);
}

// After SceneMenu::calc, once the animation has placed the panes
void mode_rows_done(SceneMenu* const menu)
{
    BckData* const bcks = menu->mode_bcks;

    if (!s_rows)
    {
        return;
    }
    if (!mode_rows_run(menu))
    {
        for (int i = 0; i < COUNT(ROW_SHOWN); ++i)
        {
            bcks[ROW_SHOWN[i]].pane->visible = s_saved_panes[i];
        }
        for (int i = 0; i < COUNT(ROW_HIDDEN); ++i)
        {
            bcks[ROW_HIDDEN[i]].pane->visible = s_saved_panes[COUNT(ROW_SHOWN) + i];
        }
        for (int i = 0; i < COUNT(ROW_BARS); ++i)
        {
            bar_pane(menu, &ROW_BARS[i])->visible = s_saved_bars[i];
        }
        pane_search(bcks[N_MODE2].pane, M4BAR3)->visible = s_saved_bars[COUNT(ROW_BARS)];
        menu->icon_bcks[PLAYER_ICON].pane->visible = s_saved_icon;
        menu->mode = MODE_OF_ROW[s_row];
        s_rows = 0;
        return;
    }
    for (int i = 0; i < COUNT(ROW_SHOWN); ++i)
    {
        bcks[ROW_SHOWN[i]].pane->visible = 1;
    }
    for (int i = 0; i < COUNT(ROW_HIDDEN); ++i)
    {
        bcks[ROW_HIDDEN[i]].pane->visible = 0;
    }
    pane_search(bcks[N_MODE2].pane, M4BAR3)->visible = 0;
    menu->icon_bcks[PLAYER_ICON].pane->visible = 0;     // mode_init shows it every frame it runs
    for (int i = 0; i < COUNT(ROW_PANES); ++i)
    {
        const RowPane* const p = &ROW_PANES[i];
        pane_move(bcks[p->bck].pane, 0, row_y(p->row) - p->base);
    }
    for (int row = 0; row < ROWS; ++row)
    {
        const ModeRow* const r = &MODE_ROWS[row];
        shrink(bcks[r->picture].pane, PICTURE_SCALE, r->middle_x, r->middle_y);
    }
    for (int i = 0; i < COUNT(ROW_BARS); ++i)
    {
        J2DPane* const bar = bar_pane(menu, &ROW_BARS[i]);
        bar->visible = 1;
        pane_move(bar, 0, row_y(ROW_BARS[i].row) - ROW_BARS[i].base);
    }
    pane_move(bcks[CLASS_LABEL].pane, 0, row_y(s_row) - ROW_BARS[0].base);
    shrink(bcks[CLASS_LABEL].pane, CLASS_SCALE, CLASS_MIDDLE_X, CLASS_MIDDLE_Y);
}

// The trophy reaches into the title, which the game draws after it, so it's hidden there and drawn here on top
void mode_rows_draw(SceneMenu* const menu)
{
    J2DPane* const picture = menu->mode_bcks[MODE_ROWS[0].picture].pane;

    if (!s_rows || !mode_rows_run(menu))
    {
        return;
    }
    set_port(menu->ortho);      // the effects drawn after the title leave their own projection
    picture->visible = 1;
    J2DPane__draw(picture, 0, 0, menu->ortho, 0, 1);
    picture->visible = 0;
}
