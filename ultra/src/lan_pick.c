// The LAN play character select runs after LAN Entry has faded out and before it fills in the race. Retail picks at
// random (LANPlayInfo::shuffleKart). gpaKartPad i is port 1 of console i and 8 + i its port 2, the same on every
// console. LAN Entry lets a console enter more karts than it has controllers, so a console's first pad also picks for
// its second kart until that kart's pad presses something.
#define PORT_2_PADS 8                   // gpaKartPad 8 + i: port 2 of console i
#define LAN_KARTS 8
#define PICK_DRIVER 0                   // what a kart picks, in turn
#define PICK_PARTNER 1
#define PICK_KART 2
#define PICK_DONE 3
#define PICKING 1                       // lan_picking: the screen is up
#define PICKED 2                        // every kart has picked, the screen fades out
#define PICKS_LEFT 3                    // B on a kart's first pick, the screen fades out to LAN Entry
#define CHOOSING 4                      // every kart has picked, console 1 picks the course
#define PICK_TOP 74                     // the kart cards under the title, in two rows from 5 karts on
#define PICK_BOTTOM 349
#define PICK_ROW_KARTS 4
#define PICK_MARGIN 16
#define PICK_GAP 10
#define PICK_ROWS_GAP 16                // room for the console number on the edge of a second-row card
#define PICK_CARD 184                   // the widest a card gets
#define PICK_TALL 200                   // a taller card stacks its picks
#define PICK_TAG_X 8                    // a card's player on its edge, as on the game's character select
#define PICK_TAG_WIDTH 34
#define PICK_TAG_HEIGHT 18
#define PICK_TAG_SIZE 13
#define PICK_INSET 6                    // the rows' inset from a card's sides and bottom
#define PICK_ROW_GAP 6
#define PICK_ROW_CORNER 12
#define PICK_FRAME 44                   // the frame around a character or kart
#define PICK_FRAME_GAP 4
#define PICK_FRAME_INSET 3
#define PICK_CAPTION_SIZE 9             // DRIVER, PARTNER or KART above the frame
#define PICK_CAPTION_ROOM (PICK_CAPTION_SIZE + 2)
#define PICK_NAME_SIZE 12               // the name under the frame
#define PICK_MIN_SIZE 8                 // a long name gets smaller to fit
#define PICK_SMALL_ARROW 12             // beside the name on a short card
#define PICK_ABOUT "Pick your driver and partner and then your kart."
#define PICK_WAIT_ABOUT "Waiting for the other players."

static const char* const KART_NAMES[] = {
    "red fire", "dk jumbo", "turbo yoshi", "koopa dasher", "heart coach", "goo-goo buggy", "wario car", "koopa king",
    "green fire", "barrel train", "turbo birdo", "para-wing", "bloom coach", "rattle buggy", "waluigi racer",
    "bullet blaster", "toad kart", "toadette kart", "boo pipes", "piranha pipes", "parade kart"};    // EKartID order
static const char* const PICK_CAPTIONS[] = {"DRIVER", "PARTNER", "KART"};
// Each kart's driver (ECharID) before its first pick, with that driver's usual partner
static const unsigned char FIRST_DRIVERS[LAN_KARTS] = {7, 5, 11, 1, 4, 13, 15, 9};

char lan_picking STATE;                 // not static: the LAN tests read it
static char s_pick_karts STATE;
static unsigned char s_pick_pads[LAN_KARTS] STATE;  // the gpaKartPad that picks for each kart
static char s_pick_consoles[LAN_KARTS] STATE;
static char s_pick_steps[LAN_KARTS] STATE;
static char s_pick_left[LAN_KARTS] STATE;       // the previous step, whose gold is fading
static RowMotion s_pick_motions[LAN_KARTS] STATE;
static struct
{
    unsigned char opened, closing;
} s_pick_since STATE;
static bool s_pick_heard[LAN_KARTS] STATE;      // its own pad pressed something
static unsigned char s_picks[LAN_KARTS][3] STATE;  // driver, partner (ECharID) and kart (EKartID), kept per session
static bool s_picks_made STATE;
static bool s_picks_closing STATE;      // fading out

static int weight_of(const int character)
{
    return char_db(character)->weight;
}

static int heavier_of(const unsigned char* const pick)
{
    return weight_of(pick[PICK_PARTNER]) > weight_of(pick[PICK_DRIVER]) ? pick[PICK_PARTNER] : pick[PICK_DRIVER];
}

// As on the game's character select
static bool kart_fits(const unsigned char* const pick, const int kart)
{
    return kart_weighs(kart, weight_of(heavier_of(pick)));
}

static void fit_kart(unsigned char* const pick)
{
    if (!kart_fits(pick, pick[PICK_KART]))
    {
        pick[PICK_KART] = char_db(heavier_of(pick))->kart;
    }
}

// The next character or fitting kart in the step's direction, or a random one for a step of 0
static void change_pick(unsigned char* const pick, const int what, const int step)
{
    if (what != PICK_KART)
    {
        const int now = step ? pick[what] - 1 + step : random_below(&lan_random, CHARACTERS);
        pick[what] = (now + CHARACTERS) % CHARACTERS + 1;
        fit_kart(pick);
        return;
    }
    int kart = pick[PICK_KART];
    int skip = step ? 0 : random_below(&lan_random, KARTS);
    for (int i = 0; i < KARTS * KARTS; ++i)
    {
        kart = (kart + (step < 0 ? KARTS - 1 : 1)) % KARTS;
        if (kart_fits(pick, kart) && skip-- <= 0)
        {
            break;
        }
    }
    pick[PICK_KART] = kart;
}

static bool picks_for(const int pad, const int kart)
{
    return s_pick_pads[kart] == pad || (pad == s_pick_consoles[kart] && !s_pick_heard[kart]);
}

// A pad picks for its first kart that isn't done, else for its last
static int picking_kart(const int pad)
{
    int last = -1;
    for (int kart = 0; kart < s_pick_karts; ++kart)
    {
        if (!picks_for(pad, kart))
        {
            continue;
        }
        if (s_pick_steps[kart] != PICK_DONE)
        {
            return kart;
        }
        last = kart;
    }
    return last;
}

static void start_picking(const LANEntry* const entry)
{
    int karts = 0;
    for (int console = 0; console < entry->consoles; ++console)
    {
        if (!(entry->entered >> console & 1))
        {
            continue;
        }
        const int count = entry->karts[console];
        for (int i = 0; i < count && karts < LAN_KARTS; ++i, ++karts)
        {
            s_pick_pads[karts] = i == 1 && !entry->pairs ? PORT_2_PADS + console : console;
            s_pick_consoles[karts] = console;
            s_pick_steps[karts] = PICK_DRIVER;
            s_pick_left[karts] = -1;
            s_pick_motions[karts] = (RowMotion){LONG_AGO, LONG_AGO, 0, 0};
            s_pick_heard[karts] = 0;
        }
    }
    s_pick_karts = karts;
    for (int kart = 0; kart < LAN_KARTS && !s_picks_made; ++kart)
    {
        s_picks[kart][PICK_DRIVER] = FIRST_DRIVERS[kart];
        s_picks[kart][PICK_PARTNER] = char_db(FIRST_DRIVERS[kart])->partner;
        s_picks[kart][PICK_KART] = PARADE_KART;
        fit_kart(s_picks[kart]);
    }
    s_picks_made = 1;
    lan_random = gLANPlayInfo.random;
    s_pick_since.opened = 0;
    s_pick_since.closing = LONG_AGO;
    s_picks_closing = 0;
    lan_picking = PICKING;
}

static void pick_step(const int kart, const int step)
{
    s_pick_left[kart] = s_pick_steps[kart];
    s_pick_steps[kart] = step;
    motion_moved(&s_pick_motions[kart]);
}

// Works as in the Ultra menu. B also goes back to the pad's previous kart, and on a first pick back to LAN Entry for
// every console. X picks at random.
static void pick_calc()
{
    bool all_done = 1;
    for (int kart = 0; kart < s_pick_karts; ++kart)
    {
        s_pick_heard[kart] |= gpaKartPad[s_pick_pads[kart]]->trigger != 0;
        motion_calc(&s_pick_motions[kart]);
    }
    for (int pad = 0; pad < 2 * LAN_KARTS; ++pad)
    {
        const int kart = picking_kart(pad);
        if (kart < 0)
        {
            continue;
        }
        const unsigned int pressed = gpaKartPad[pad]->trigger, repeat = gpaKartPad[pad]->repeat;
        char* const step = &s_pick_steps[kart];
        const int row = *step + (repeat & STICK_DOWN ? 1 : repeat & STICK_UP ? -1 : 0);
        if (*step != PICK_DONE && repeat & (STICK_LEFT | STICK_RIGHT))
        {
            change_pick(s_picks[kart], *step, repeat & STICK_LEFT ? -1 : 1);
            motion_changed(&s_pick_motions[kart], (repeat & STICK_RIGHT) != 0);
            play_sound(SE_CHANGE);
        }
        else if (*step != PICK_DONE && row != *step && row >= PICK_DRIVER && row < PICK_DONE)
        {
            pick_step(kart, row);
            play_sound(SE_CURSOR);
        }
        else if (*step != PICK_DONE && pressed & PAD_X)
        {
            change_pick(s_picks[kart], *step, 0);
            motion_changed(&s_pick_motions[kart], 1);
            play_sound(SE_CHANGE);
        }
        else if (*step != PICK_DONE && pressed & PAD_A)
        {
            pick_step(kart, *step + 1);
            play_sound(SE_DECIDE);
        }
        else if (pressed & PAD_B)
        {
            int back = kart;
            for (int k = 0; k < kart && *step == PICK_DRIVER; ++k)
            {
                back = picks_for(pad, k) ? k : back;
            }
            if (back == kart && *step == PICK_DRIVER)
            {
                lan_picking = PICKS_LEFT;
                play_sound(SE_CANCEL);
                return;
            }
            pick_step(back, back != kart ? PICK_KART : *step - 1);
            play_sound(SE_CANCEL);
        }
    }
    for (int kart = 0; kart < s_pick_karts; ++kart)
    {
        all_done &= s_pick_steps[kart] == PICK_DONE;
    }
    if (all_done)
    {
        lan_picking = CHOOSING;
    }
}

static bool picking_now(const int kart, const int what)
{
    return what == s_pick_steps[kart] &&
           (picking_kart(s_pick_pads[kart]) == kart || picking_kart(s_pick_consoles[kart]) == kart);
}

static const char* pick_name(const int kart, const int what)
{
    const int value = s_picks[kart][what];
    return what == PICK_KART ? KART_NAMES[value] : CPU_CHARACTERS[CPU_CLASSES + value - 1];
}

// Shrinks the name to fit the width, then scales it up by pop
static void draw_pick_name(const int x, const int y, const int width, const int kart, const int what, const float pop)
{
    const char* const name = pick_name(kart, what);
    const bool now = picking_now(kart, what), picked = what < s_pick_steps[kart];
    int fit = PICK_NAME_SIZE;
    while (fit > PICK_MIN_SIZE && line_width(name, fit) > width)
    {
        --fit;
    }
    const float size = fit * pop;
    draw_middle(x, y + (PICK_NAME_SIZE - size) / 2, size, name, now ? LIGHT_GOLD : picked ? WHITE : GRAY,
                now ? DARK_GOLD : picked ? PALE : DARK_GRAY);
}

static void draw_pick_caption(const int x, const int y, const int kart, const int what)
{
    const bool now = picking_now(kart, what), picked = what < s_pick_steps[kart];
    draw_middle(x, y, PICK_CAPTION_SIZE, PICK_CAPTIONS[what], now ? LIGHT_GOLD : picked ? AQUA : GRAY,
                now ? DARK_GOLD : picked ? DARK_AQUA : DARK_GRAY);
}

// Draws a card's player in a pill of its color, and on a one-row card whether it's ready
static void draw_player_tag(const int kart, const int x, const int y, const bool ready)
{
    char word[] = "P1 READY";
    word[1] = '1' + kart;
    word[ready ? sizeof(word) - 1 : 2] = 0;
    const int width = ready ? line_width(word, PICK_TAG_SIZE) + PICK_TAG_WIDTH - line_width("P1", PICK_TAG_SIZE)
                            : PICK_TAG_WIDTH;
    draw_colored_pill(x, y, x + width, y + PICK_TAG_HEIGHT, Race2D__mPlayerNumberColor[kart] & ~0xFF, WHITE);
    draw_middle(x + width / 2, y + (PICK_TAG_HEIGHT - PICK_TAG_SIZE) / 2, PICK_TAG_SIZE, word, WHITE, PALE);
}

// Draws a character or the kart in a frame, dimmed until the kart's player gets to that step
static void draw_frame(const int kart, const int what, const int x, const int y, const int size)
{
    const int value = s_picks[kart][what];
    const bool now = picking_now(kart, what), picked = what < s_pick_steps[kart];
    const int shown = (size - 2 * PICK_FRAME_INSET) * (now ? value_pop(&s_pick_motions[kart]) : 1);
    draw_choice(x, y, x + size, y + size, now);
    const Kart2DCommon* const common = kart_2d();
    const int left = x + (size - shown) / 2, top = y + (size - shown) / 2;
    if (common)
    {
        draw_faded_image(what == PICK_KART ? common->karts[value] : common->faces[value - 1], left, top, left + shown,
                         top + shown, now || picked ? WHITE : 0x8C8C9BFF, 0xFF);
    }
}

// Draws one of a kart's picks like an Ultra menu row, with its caption above and its name below
static void draw_pick_row(const int kart, const int what, const int x0, const int y0, const int x1, const int y1)
{
    const RowMotion* const motion = &s_pick_motions[kart];
    const bool now = picking_now(kart, what), left = s_pick_left[kart] == what && motion->moved < LEFT_FRAMES;
    const int middle = (x0 + x1) / 2, x = middle - PICK_FRAME / 2;
    const int top = (y0 + y1 - PICK_CAPTION_ROOM - PICK_FRAME - 2 - PICK_NAME_SIZE) / 2;
    const int frame_y = top + PICK_CAPTION_ROOM;

    if (now || left)
    {
        draw_window("playerbox01.bti", 22, PICK_ROW_CORNER, x0, y0, x1, y1, ROW_PILL_FILL,
                    moving_edge(motion, now, left, 0xFF));
    }
    draw_pick_caption(middle, top, kart, what);
    draw_frame(kart, what, x, frame_y, PICK_FRAME);
    if (now)
    {
        draw_lit_arrows(motion, x - PICK_FRAME_GAP, x + PICK_FRAME + PICK_FRAME_GAP, frame_y + PICK_FRAME / 2,
                        ROW_ARROW, 0xFF);
    }
    draw_pick_name(middle, frame_y + PICK_FRAME + 2, x1 - x0 - 2 * PICK_FRAME_GAP, kart, what,
                   now ? chosen_pop(motion) * value_pop(motion) : 1);
}

// Draws a kart's card in its player's color. With one row of cards the picks are stacked, with two side by side.
static void draw_card(const int kart, const int x0, const int y0, const int x1, const int y1)
{
    const RowMotion* const motion = &s_pick_motions[kart];
    const int step = s_pick_steps[kart], middle = (x0 + x1) / 2, first = y0 + PICK_TAG_HEIGHT / 2 + 3;
    const bool done = step == PICK_DONE, tall = y1 - y0 > PICK_TALL;

    draw_window("playerbox01.bti", 22, MODE_CORNER, x0, y0, x1, y1, ROW_PILL_FILL, Race2D__mPlayerNumberColor[kart]);
    draw_player_tag(kart, x0 + PICK_TAG_X, y0 - PICK_TAG_HEIGHT / 2, done && tall);
    if (tall)
    {
        const int slot = (y1 - PICK_INSET - first + PICK_ROW_GAP) / PICK_DONE;
        for (int what = PICK_DRIVER; what < PICK_DONE; ++what)
        {
            const int y = first + what * slot;
            draw_pick_row(kart, what, x0 + PICK_INSET, y, x1 - PICK_INSET, y + slot - PICK_ROW_GAP);
        }
        return;
    }
    const int frames = (x1 - x0 - 2 * PICK_INSET - (PICK_DONE - 1) * PICK_FRAME_GAP) / PICK_DONE;
    const int frame = frames < PICK_FRAME ? frames : PICK_FRAME;
    const int row_height = 2 * PICK_FRAME_GAP + PICK_CAPTION_ROOM + PICK_NAME_SIZE;
    const int top = (first + y1 - PICK_INSET - frame - PICK_ROW_GAP - row_height) / 2;
    const int row_y = top + frame + PICK_ROW_GAP, row_middle = row_y + row_height / 2;
    const int row_x0 = x0 + PICK_INSET, row_x1 = x1 - PICK_INSET;
    const int name_y = row_y + PICK_FRAME_GAP + PICK_CAPTION_ROOM;
    for (int what = PICK_DRIVER; what < PICK_DONE; ++what)
    {
        draw_frame(kart, what, middle + (what - 1) * (frame + PICK_FRAME_GAP) - frame / 2, top, frame);
    }
    if (done)
    {
        draw_middle(middle, row_middle - PICK_NAME_SIZE / 2, PICK_NAME_SIZE, "READY", WHITE, GREEN);
        return;
    }
    const bool now = picking_now(kart, step);
    if (now)
    {
        draw_window("playerbox01.bti", 22, PICK_ROW_CORNER, row_x0, row_y, row_x1, row_y + row_height, ROW_PILL_FILL,
                    moving_edge(motion, 1, 0, 0xFF));
        draw_lit_arrows(motion, row_x0 + PICK_INSET + PICK_SMALL_ARROW, row_x1 - PICK_INSET - PICK_SMALL_ARROW,
                        row_middle, PICK_SMALL_ARROW, 0xFF);
    }
    draw_pick_caption(middle, row_y + PICK_FRAME_GAP, kart, step);
    draw_pick_name(middle, name_y, row_x1 - row_x0 - 2 * (PICK_INSET + PICK_SMALL_ARROW + 2), kart, step,
                   now ? chosen_pop(motion) * value_pop(motion) : 1);
}

static bool user_picked(const LANEntry* const entry)
{
    for (int kart = 0; kart < s_pick_karts; ++kart)
    {
        if (s_pick_consoles[kart] == entry->own && s_pick_steps[kart] != PICK_DONE)
        {
            return 0;
        }
    }
    return 1;
}

// Draws the picks on the Ultra menu's backdrop with the game's title, sliding in as the menu does
static void draw_picks(const LANEntry* const entry)
{
    const int rows = s_pick_karts > PICK_ROW_KARTS ? 2 : 1, per_row = (s_pick_karts + rows - 1) / rows;
    const int gap = rows > 1 ? PICK_ROWS_GAP : 0;
    const int height = (PICK_BOTTOM - PICK_TOP - gap) / rows;
    const int fits = (WINDOW_RIGHT - WINDOW_LEFT - 2 * PICK_MARGIN - (per_row - 1) * PICK_GAP) / per_row;
    const int width = fits < PICK_CARD ? fits : PICK_CARD;
    const float in = screen_in(s_pick_since.opened, s_pick_since.closing);

    set_screen_port();
    draw_stars(&s_screen, 0xFF);
    draw_footer_band(&s_screen, 0xFF);
    set_moved_port(&s_screen, 0, (in - 1) * BAND_BOTTOM);
    draw_band(&s_moved_port);
    draw_screen_title_picture("selectcharacter.bti");
    set_moved_port(&s_screen, (1 - in) * (s_screen.box[2] - s_screen.box[0]), 0);
    for (int kart = 0; kart < s_pick_karts; ++kart)
    {
        const int row = kart / per_row, in_row = row < rows - 1 ? per_row : s_pick_karts - row * per_row;
        const int left = (SCREEN_WIDTH - in_row * width - (in_row - 1) * PICK_GAP) / 2;
        const int x = left + kart % per_row * (width + PICK_GAP);
        const int y = PICK_TOP + row * (height + gap);
        draw_card(kart, x, y, x + width, y + height);
    }
    draw_about(ABOUT_TOP, user_picked(entry) ? PICK_WAIT_ABOUT : PICK_ABOUT, WHITE, PALE);
    draw_buttons("fs_bta_s3tc.bti", "OK", "fs_btx_ia4.bti", "RANDOM", "fs_btb_s3tc.bti", "BACK");
}
