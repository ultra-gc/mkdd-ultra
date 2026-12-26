// Draws the windows of our screens, as full screens on the SELECT MODE backdrop (the Ultra menu, LAN play) or as
// game-style dialogs over the dimmed screen.

#define WINDOW_LEFT 14
#define WINDOW_TOP 12
#define WINDOW_RIGHT 594
#define DIALOG_PICTURE "commonwindow03.bti" // the dialogs' top left corner, in the DOL's window.arc
#define DIALOG_CORNER 20
#define DIALOG_FILL 0x060632EB  // the dialog's navy
#define DIALOG_EDGE 0xC8C8D700  // its lines and the screws in its corners
#define WINDOW_DIM 0x00000080   // over the screen around a dialog
#define ANSWER_WIDTH 136        // a dialog's YES, NO and OK
#define ANSWER_HEIGHT 36
#define ANSWER_SIZE 18
#define SCREEN_NAVY 0x002450FF  // the SELECT MODE backdrop's navy
#define SCREEN_STARS 0x00367CFF // its stars, ultra_stars.bti from our overlay, a 128x64 tile drawn at the size below
#define STARS_WIDTH 77
#define STARS_HEIGHT 38
#define STARS_SLOW 4            // frames per pixel the stars drift up and to the left
#define BAND_BOTTOM 56          // the backdrop's checkered band, from WINDOW_TOP, in squares of BAND_SQUARE
#define BAND_SQUARE 8
#define BAND_DARK 0x373CEBFF
#define BAND_LIGHT 0x5FAAE4FF
#define BAND_EDGE 0xFFFFFF5A
#define SCREEN_TITLE_TOP 0xFFE650FF  // our screen titles in gold
#define SCREEN_TITLE_BOTTOM 0xFFAA14FF
#define TEXT_INSET 32           // a window's text, inset from its sides
#define TEXT_LEFT (WINDOW_LEFT + TEXT_INSET)
#define TEXT_RIGHT (WINDOW_RIGHT - TEXT_INSET)
#define TITLE_GAP 10            // from a window's top to the top of its title letters
#define TITLE_SIZE 28
#define TITLE_PICTURE_WIDTH 560 // a 512x32 titleline.arc picture scaled to match those letters
#define TITLE_PICTURE_HEIGHT 35
#define CHECKER_GAP 48          // two rows of squares under the title
#define CHECKER 4
#define FOOTER_TOP 357          // a dark band from here to the bottom, with the about text and the buttons
#define FOOTER_COLOR 0x000E28C8
#define ABOUT_TOP 368           // what the selected row does
#define ABOUT_SIZE 12
#define ABOUT_LINE 14
#define ABOUT_LINES 2
#define HELP_TOP 414            // the buttons
#define BUTTON_GAP 32

static void draw_dimmed_window(J2DOrthoGraph* const ortho, const int x0, const int y0, const int x1, const int y1)
{
    const float* const box = ortho->box;

    set_port(ortho);
    draw_fill(box[0], 0, box[2], SCREEN_HEIGHT, WINDOW_DIM);
    draw_quarter_window(DIALOG_PICTURE, 32, DIALOG_CORNER, x0, y0, x1, y1, DIALOG_EDGE, DIALOG_FILL);
}

static void draw_title(const int x0, const int y0, const int x1, const char* const title)
{
    draw_middle((x0 + x1) / 2, y0 + TITLE_GAP, TITLE_SIZE, title, LIGHT_GOLD, DARK_GOLD);
}

// In step with the squares from TEXT_LEFT
static void draw_checker(const int x0, const int x1, const int y)
{
    const ResTIMG* const checker = image_named("checker1.bti");
    if (checker)
    {
        const float period = 4.0f * CHECKER;
        draw_part(picture(checker, 0x1E3C96FF, 0x96BEFFFF, WHITE, WHITE), x0, y, x1, y + 2 * CHECKER,
                  (x0 - TEXT_LEFT) / period, 0, (x1 - TEXT_LEFT) / period, 1);
    }
}

static void draw_heading(const int x0, const int y0, const int x1, const char* const title)
{
    draw_title(x0, y0, x1, title);
    draw_checker(x0 + TEXT_INSET, x1 - TEXT_INSET, y0 + CHECKER_GAP);
}

static void draw_answer(const int middle, const int top, const char* const text, const bool on)
{
    const int x = middle - ANSWER_WIDTH / 2;

    draw_choice(x, top, x + ANSWER_WIDTH, top + ANSWER_HEIGHT, on);
    draw_middle(middle, top + (ANSWER_HEIGHT - ANSWER_SIZE) / 2, ANSWER_SIZE, text, on ? LIGHT_GOLD : GRAY,
                on ? DARK_GOLD : DARK_GRAY);
}

// A closes it only after wait frames, so a press meant for the previous screen doesn't close it unread
static bool window_closed(int* const frames, const int wait, const unsigned short pressed)
{
    if (*frames < wait)
    {
        ++*frames;
        return 0;
    }
    if (!(pressed & PAD_A))
    {
        return 0;
    }
    play_sound(SE_DECIDE);
    return 1;
}

static char seconds_left(const int frames, const int wait)
{
    return '0' + (wait - frames + 59) / 60;
}

static void draw_ok(const int top, const int frames, const int wait)
{
    const char seconds[] = {seconds_left(frames, wait), 0};

    draw_answer(SCREEN_WIDTH / 2, top, frames < wait ? seconds : "OK", frames >= wait);
}

// Returns the number of lines used
static int draw_about(const int y, const char* text, const unsigned int top, const unsigned int bottom)
{
    int line = 0;
    for (; line < ABOUT_LINES && *text; ++line)
    {
        int length = strlen_(text);
        while (length > 0 && text_width(text, length, ABOUT_SIZE) > TEXT_RIGHT - TEXT_LEFT)
        {
            --length;
            while (length > 0 && text[length] != ' ')
            {
                --length;
            }
        }
        draw_text(TEXT_LEFT, y + line * ABOUT_LINE, ABOUT_SIZE, text, length, top, bottom);
        text += length;
        while (*text == ' ')
        {
            ++text;
        }
    }
    return line;
}

// Draws the SELECT MODE backdrop with its stars drifting slowly
static void draw_stars(J2DOrthoGraph* const ortho, const unsigned int alpha)
{
    static unsigned int frames STATE;
    const float* const box = ortho->box;
    const ResTIMG* const stars = image_named("ultra_stars.bti");

    set_port(ortho);
    ++frames;
    if (stars)
    {
        const float x = (float)(frames % (STARS_SLOW * STARS_WIDTH)) / STARS_SLOW;
        const float y = (float)(frames % (STARS_SLOW * STARS_HEIGHT)) / STARS_SLOW;
        draw_part(picture(stars, SCREEN_NAVY, SCREEN_STARS, faded(WHITE, alpha), faded(WHITE, alpha)), box[0], box[1],
                  box[2], box[3], (box[0] + x) / STARS_WIDTH, (box[1] + y) / STARS_HEIGHT, (box[2] + x) / STARS_WIDTH,
                  (box[3] + y) / STARS_HEIGHT);
    }
}

static void draw_band(J2DOrthoGraph* const ortho)
{
    const float* const box = ortho->box;
    const ResTIMG* const checker = image_named("checker1.bti");

    set_port(ortho);
    if (checker)
    {
        const float period = 2.0f * BAND_SQUARE;
        draw_part(picture(checker, BAND_DARK, BAND_LIGHT, WHITE, WHITE), box[0], WINDOW_TOP, box[2], BAND_BOTTOM,
                  (box[0] - SCREEN_WIDTH / 2) / period, 0, (box[2] - SCREEN_WIDTH / 2) / period,
                  (float)(BAND_BOTTOM - WINDOW_TOP) / period);
    }
    draw_fill(box[0], WINDOW_TOP, box[2], WINDOW_TOP + 1, BAND_EDGE);
    draw_fill(box[0], BAND_BOTTOM - 1, box[2], BAND_BOTTOM, BAND_EDGE);
}

static void draw_screen_title(const char* const title)
{
    draw_middle(SCREEN_WIDTH / 2, (WINDOW_TOP + BAND_BOTTOM - TITLE_SIZE) / 2, TITLE_SIZE, title, SCREEN_TITLE_TOP,
                SCREEN_TITLE_BOTTOM);
}

static void draw_screen_title_picture(const char* const name)
{
    const ResTIMG* const title = image_named(name);
    if (title)
    {
        const int x = (SCREEN_WIDTH - TITLE_PICTURE_WIDTH) / 2;
        const int y = (WINDOW_TOP + BAND_BOTTOM - TITLE_PICTURE_HEIGHT) / 2;
        draw_picture(name, x, y, x + TITLE_PICTURE_WIDTH, y + TITLE_PICTURE_HEIGHT, WHITE);
    }
}

static void draw_footer_band(J2DOrthoGraph* const ortho, const unsigned int alpha)
{
    draw_fill(ortho->box[0], FOOTER_TOP, ortho->box[2], ortho->box[3], faded(FOOTER_COLOR, alpha));
}

// A button without an icon is left out
static void draw_buttons(const char* const first, const char* const first_word, const char* const second,
                         const char* const second_word, const char* const third, const char* const third_word)
{
    const char* const icons[] = {first, second, third};
    const char* const words[] = {first_word, second_word, third_word};
    int width = -BUTTON_GAP;
    for (int i = 0; i < 3; ++i)
    {
        width += icons[i] ? button_width(words[i]) + BUTTON_GAP : 0;
    }
    int x = (SCREEN_WIDTH - width) / 2;
    for (int i = 0; i < 3; ++i)
    {
        if (icons[i])
        {
            draw_button(icons[i], words[i], x, HELP_TOP);
            x += button_width(words[i]) + BUTTON_GAP;
        }
    }
}
