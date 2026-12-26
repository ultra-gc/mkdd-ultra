// The game's crash screen (JUTException) without the button sequence. It shows a page asking for a photo, then the
// dump in Spleen 8x16 with the version, the race and every Ultra menu row. crash.h is made from ultra/crash.

#include "crash.h"

#define CRASH_CELL 22           // two menu rows per console line, which is 50 characters wide
#define CRASH_LETTER 8          // Spleen 8x16, in XFB pixels
#define CRASH_LETTER_HEIGHT 16
#define CRASH_BLACK 0x108080    // what JUTDirectPrint::erase clears to
#define CRASH_BAND_TOP 12       // the checkered band with the title and a line above and below, as in the Ultra menu
#define CRASH_BAND_BOTTOM 58
#define CRASH_SQUARE 8
#define SERVER_NAME ((const char*)0x80348774)  // dol_patch.py puts Ultra/ and the version after this
#define SERVER_NAME_START "Nintendo-GameCube/1.0 UPnP/1.0 "

static const char* const SCENES[] = {"title", "menu", "options", "cup select", "stage select", "records", "GP next",
                                     "ghosts", "LAN entry", "secret"};

static void crash_rows(JUTConsole* const console, const Row* const rows, const int count)
{
    char left[64];
    left[0] = 0;
    for (int i = 0; i < count; ++i)
    {
        const Row* const row = &rows[i];
        char cell[64];
        const int choice = *row->choice;
        const int length = snprintf_(cell, sizeof(cell), "%s: %s", row->name,
                                     choice < row->count ? row->values[choice] : "?");
        if (length > CRASH_CELL)
        {
            if (left[0])
            {
                JUTConsole__print_f(console, "%s\n", left);
                left[0] = 0;
            }
            JUTConsole__print_f(console, "%s\n", cell);
        }
        else if (left[0])
        {
            JUTConsole__print_f(console, "%-*s  %s\n", CRASH_CELL, left, cell);
            left[0] = 0;
        }
        else
        {
            snprintf_(left, sizeof(left), "%s", cell);
        }
    }
    if (left[0])
    {
        JUTConsole__print_f(console, "%s\n", left);
    }
}

static void crash_settings(unsigned short error, void* context, unsigned int dsisr, unsigned int dar)
{
    (void)error, (void)context, (void)dsisr, (void)dar;
    JUTConsole* const console = JUTException__sConsole;
    if (!console)
    {
        return;
    }
    // RaceApp makes the RaceMgr with gRaceInfo. After a crash that pointer may be the bad one.
    const RaceInfo* const info = race_mgr() ? &gRaceInfo : 0;
    JUTConsole__print_f(console, "%s  page %s  course %02X\n", SERVER_NAME + sizeof(SERVER_NAME_START) - 1,
                        custom_page ? "CUSTOM" : ORIGINAL_PAGE, ResMgr__msCourseID);
    if (info)
    {
        JUTConsole__print_f(console, "race mode %d  karts %d  players %d  frame %d%s\n", info->mode, info->karts,
                            info->players, s_frame, info->lan ? "  LAN" : "");
    }
    else
    {
        const int scene = SequenceApp__msScene;
        JUTConsole__print_f(console, "screen %s\n", scene >= 0 && scene < COUNT(SCENES) ? SCENES[scene] : "?");
    }
    for (int k = 0; k < PAGE_COUNT; ++k)
    {
        crash_rows(console, PAGES_OF_MENU[k].rows, PAGES_OF_MENU[k].count);
    }
    if (s_lan || (info && info->lan))
    {
        crash_rows(console, LAN_RULES, COUNT(LAN_RULES));
    }
    JUTConsole__print_f(console, "--------------------------------\n");
    // With the pads on, the game only redraws the screen after a press
    if (JUTException__sErrorManager->pad == (void*)-1)
    {
        JUTConsole__print_f(console, "Use the D-pad to scroll\n");
        JUTConsoleManager__drawDirect(JUTConsoleManager__sManager, 1);
    }
}

static const char* const CRASH_TOP[] = {"The game crashed. If all went right you should be able to see",
                                        "a picture of my kitties and you can help improve the game with",
                                        "a crash report!"};
static const char* const CRASH_BOTTOM[] = {"Please include these in your crash report so the devs",
                                           "know how to fix it."};

static JUTErrorHandler s_game_crash STATE;  // System::callbackException

// An XFB pixel has its own Y and, alternating, the Cb or the Cr of the pair it's in
static void crash_pixel(const JUTDirectPrint* const print, const int x, const int y, const unsigned int color)
{
    if (x >= 0 && y >= 0 && x < print->width && y < print->height)
    {
        print->pixels[y * print->stride + x] = (color >> 8 & 0xFF00) | ((x & 1 ? color : color >> 8) & 0xFF);
    }
}

static void crash_fill(const JUTDirectPrint* const print, const unsigned int color)
{
    for (int y = 0; y < print->height; ++y)
    {
        for (int x = 0; x < print->width; ++x)
        {
            crash_pixel(print, x, y, color);
        }
    }
}

// Rows of bits, with the left pixel in the high bit of the first byte
static void crash_bits(const JUTDirectPrint* const print, const int x, const int y, const unsigned char* bits,
                       const int width, const int height, const unsigned int color)
{
    for (int row = 0; row < height; ++row)
    {
        for (int column = 0; column < width; ++column)
        {
            if (bits[row * (width / 8) + column / 8] & 0x80 >> column % 8)
            {
                crash_pixel(print, x + column, y + row, color);
            }
        }
    }
}

// A tab moves to the next multiple of eight characters, like JUTDirectPrint
static void crash_text(const JUTDirectPrint* const print, const int x, const int y, const char* text,
                       const unsigned int color)
{
    for (int column = 0; *text; ++text)
    {
        if (*text == '\t')
        {
            column = (column + 8) & ~7;
            continue;
        }
        if (*text > ' ' && *text <= '~')
        {
            crash_bits(print, x + column * CRASH_LETTER, y, CRASH_FONT[*text - ' '], CRASH_LETTER,
                       CRASH_LETTER_HEIGHT, color);
        }
        ++column;
    }
}

// Draws two pixels at a time so the two XFB pixels that share a Cb and Cr get the same color
static void crash_picture(const JUTDirectPrint* const print, const int x, const int y, const unsigned char* pixels,
                          const int width, const int height, const int scale)
{
    for (int row = 0; row < scale * height; ++row)
    {
        for (int column = 0; column < scale * width; ++column)
        {
            const int color = pixels[row / scale * width + column / scale];
            if (color)
            {
                crash_pixel(print, x + column, y + row, CRASH_COLORS[color]);
            }
        }
    }
}

static void crash_page(const JUTDirectPrint* const print)
{
    crash_fill(print, CRASH_BACKGROUND);
    for (int y = CRASH_BAND_TOP - 2; y < CRASH_BAND_BOTTOM + 2; ++y)
    {
        for (int x = 0; x < print->width; ++x)
        {
            const int square = x / CRASH_SQUARE + (y - CRASH_BAND_TOP) / CRASH_SQUARE;
            crash_pixel(print, x, y, y < CRASH_BAND_TOP || y >= CRASH_BAND_BOTTOM ? CRASH_BAND_EDGE
                                     : square % 2 ? CRASH_BAND_LIGHT : CRASH_BAND_DARK);
        }
    }
    const int title_width = COUNT(CRASH_TITLE[0]), title_height = COUNT(CRASH_TITLE);
    crash_picture(print, (print->width - title_width) / 2 & ~1, (CRASH_BAND_TOP + CRASH_BAND_BOTTOM - title_height) / 2,
                  CRASH_TITLE[0], title_width, title_height, 1);
    for (int i = 0; i < COUNT(CRASH_TOP); ++i)
    {
        crash_text(print, 48, 74 + 20 * i, CRASH_TOP[i], CRASH_WHITE);
    }
    crash_picture(print, 48, 146, CRASH_KITTIES[0], COUNT(CRASH_KITTIES[0]), COUNT(CRASH_KITTIES), 2);
    crash_picture(print, 48, 280, CRASH_BUTTON[0], COUNT(CRASH_BUTTON[0]), COUNT(CRASH_BUTTON), 2);
    crash_text(print, 88, 286, "Press A to show the details.", CRASH_WHITE);
    for (int i = 0; i < COUNT(CRASH_BOTTOM); ++i)
    {
        crash_text(print, 88, 312 + 20 * i, CRASH_BOTTOM[i], CRASH_WHITE);
    }
    char version[64];
    snprintf_(version, sizeof(version), "Mario Kart Double Dash Ultra %s",
              SERVER_NAME + sizeof(SERVER_NAME_START "Ultra/") - 1);
    crash_text(print, 48, 408, version, CRASH_DIM);
    DCStoreRange(print->pixels, print->size);
}

// Shows the page, runs the game's callback and then waits for a new press of A. The callback's two seconds give the
// player time to release the A held while driving. The pads stay on, so the dump scrolls with the D-pad and not on
// its own.
#define AI_DMA_CONTROL (*(volatile unsigned short*)0xCC005036)   // the audio DMA from the DSP
#define AI_DMA_PLAYING 0x8000
#define AI_STREAM (*(volatile unsigned int*)0xCC006C00)            // the disc's audio stream
#define AI_STREAM_PLAYING 1

static void crash_first(unsigned short error, void* context, unsigned int dsisr, unsigned int dar)
{
    s_crashed = 1;
    // Stop audio, or the DMA keeps looping its last buffer
    AI_DMA_CONTROL &= ~AI_DMA_PLAYING;
    AI_STREAM &= ~AI_STREAM_PLAYING;
    JUTException* const exception = JUTException__sErrorManager;
    const JUTDirectPrint* const print = exception->print;
    if (print->pixels)
    {
        // The game may have queued its other XFB next, and blacked out the screen while loading
        crash_page(print);
        VISetNextFrameBuffer(print->pixels);
        VISetBlack(0);
        VIFlush();
    }
    s_game_crash(error, context, dsisr, dar);
    if (print->pixels)
    {
        exception->pad = (void*)-1;
        unsigned int held = PAD_A;
        while (1)
        {
            unsigned int trigger, buttons;
            JUTException__readPad(exception, &trigger, &buttons);
            if (buttons & ~held & PAD_A)
            {
                break;
            }
            held = buttons;
        }
        crash_fill(print, CRASH_BLACK);
        DCStoreRange(print->pixels, print->size);
    }
    JUTConsole* const console = JUTException__sConsole;
    if (console)
    {
        console->line_height = 7.0f;    // 18 pixels from line to line
        console->lines = 21;
    }
}

// Draws the console's lines at the position JUTDirectPrint gives them (in half XFB pixels)
BRANCH_HOOK(0x8001A4CC, 0x9421FFF0, crash_line)  // stwu r1,-16(r1) at JUTDirectPrint::drawString
void crash_line(const JUTDirectPrint* const print, const unsigned short x, const unsigned short y,
                const char* const text)
{
    if (print->pixels)
    {
        crash_text(print, print->width < 400 ? x : 2 * x, print->height < 300 ? y : 2 * y, text, CRASH_WHITE);
        DCStoreRange(print->pixels, print->size);
    }
}

// Our callback runs before System::callbackException, and crash_settings prints after the dump
CALL_HOOK(0x801D0548, JUTException__setPreUserCallback, crash_callbacks_ex)
JUTErrorHandler crash_callbacks_ex(const JUTErrorHandler callback)
{
    JUTException__sPostUserCallback = crash_settings;
    s_game_crash = callback;
    return JUTException__setPreUserCallback(crash_first);
}

// callbackException goes on after its two seconds instead of waiting for A B X Y L R Z
WORD_HOOK(0x801D0A90, 0x4082FFBC, 0x60000000)  // bne next button in the sequence -> nop
