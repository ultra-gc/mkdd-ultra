// Shows a private beta notice at startup when BETA_NOTICE is 1. The repo keeps it at 0.
#define BETA_NOTICE 0

#define NOTICE_LEFT 72
#define NOTICE_TOP 82
#define NOTICE_RIGHT 536
#define NOTICE_BOTTOM 366
#define NOTICE_TEXT 76          // the first line, from the top of the window
#define NOTICE_SIZE 16
#define NOTICE_LINE 24
#define NOTICE_WAIT 120         // frames before A can close it, two seconds
#define NOTICE_OK_TOP 306

static int s_notice_frames STATE;   // frames shown, up to NOTICE_WAIT; -1 once A closed it

// A macro, so the compiler drops all of it at 0
#define notice_shows() (BETA_NOTICE && s_notice_frames >= 0)

static void notice_calc(const unsigned short pressed)
{
    if (window_closed(&s_notice_frames, NOTICE_WAIT, pressed))
    {
        s_notice_frames = -1;
    }
}

// No commas, since the game's font draws a comma as a period
static void draw_notice(const SceneTitle* const scene)
{
    static const char* const lines[] = {
        "Thank you for testing Ultra!!", "This is a private beta. Please do", "not share or reupload it.", "",
        "Ultra is not affiliated with", "or endorsed by Nintendo."};
    const int middle = SCREEN_WIDTH / 2;
    int y = NOTICE_TOP + NOTICE_TEXT;

    draw_dimmed_window(scene->ortho, NOTICE_LEFT, NOTICE_TOP, NOTICE_RIGHT, NOTICE_BOTTOM);
    draw_heading(NOTICE_LEFT, NOTICE_TOP, NOTICE_RIGHT, "HELLO!");
    for (int i = 0; i < COUNT(lines); ++i)
    {
        draw_middle(middle, y, NOTICE_SIZE, lines[i], WHITE, PALE);
        y += *lines[i] ? NOTICE_LINE : NOTICE_LINE / 2;
    }
    draw_ok(NOTICE_OK_TOP, s_notice_frames, NOTICE_WAIT);
}
