// boot.dol's program: boots the disc in the drive and patches in our payload, which sits at the end of this DOL, so
// Ultra ships as one file next to an untouched disc. geckokit's loader helpers do the work: the drive and the
// apploader, the cards, Wii mode, the picture and the pads. As in Double Dash Deluxe, it can also boot a disc image
// anywhere on an SD card in the Wii's slot or over SPI, a USB drive or a GC Loader's card, trying this DOL's card
// first. With no disc or the wrong one it shows a page that waits for the disc, and with B, X, Y or Z held at the
// start it shows a menu before the game. Built by ultra/boot_dol.py.

#include "base.c"
#include "screen.h"                     // from boot_dol.py: game ID, our folders, letters, pictures and colors
#include "drive.c"
#include "storage.c"
#include "dol.c"
#include "fat.c"
#include "ini.c"
#include "wii.c"
#include "boot.c"
#include "pad.c"
#include "video.c"
#include "canvas.c"
#include "menu.c"

#define STARS_LEFT 10                   // where the backdrop's tile starts, left of and above the screen
#define STARS_TOP 20
#define BAND_TOP 2                      // the checkered band with the game's name, as in the game's menus
#define BAND_BOTTOM 71
#define BAND_SQUARE 8
#define TITLE_MIDDLE 47                 // the name 32 lines from the top, as the hints end 32 from the bottom
#define HEADING_TOP 99                  // the page's title, under the band
#define PILL_LEFT 40                    // the rows' pills, one every PILL_PITCH
#define PILL_PITCH 36
#define ROW_TEXT 68
#define VALUE_MIDDLE (XFB_WIDTH - 128)  // between its arrows
#define VALUE_ARROW 72                  // from the value's middle to an arrow's
#define PANEL_TOP 370                   // the panel at the foot, higher for more than two lines
#define PANEL_ABOVE 12                  // above its first line
#define VERSION_ABOVE 20                // the version's top, above the panel at its right
#define LINE_LEFT 48
#define LINE_PITCH 20
#define LINES_END 422                   // where the panel's lines end
#define HINT_TOP 434                    // the button hints, or the status in their place
#define HINT_BUTTON 4                   // the button above the text
#define HINT_TEXT 28                    // right of the button
#define HINT_GAP 40
#define INFO_TOP 147                    // the storage page's lines, in a box with a border
#define INFO_PITCH 21
#define INFO_PAD 10                     // around them in their box
#define INFO_BORDER 2
#define INFO_VALUES 260                 // the column of what was found, right of the names
#define PAD_MENU (PAD_B | PAD_X | PAD_Y | PAD_Z)  // held, they open the menu; not A or START, which start the DOL

enum
{
    NO_DISC,
    WRONG_DISC,
    CHANGED_GAME,
    NO_ACCESS,
    NO_CARD,
    READY,
};

static const Size TITLE = {TITLE_LETTERS, TITLE_PIXELS, TITLE_CELL, TITLE_CAP_TOP, TITLE_CAP_HEIGHT, SCREEN_OUTLINE};
static const Size ROW = {ROW_LETTERS, ROW_PIXELS, ROW_CELL, ROW_CAP_TOP, ROW_CAP_HEIGHT, SCREEN_OUTLINE};
static const Size TEXT = {TEXT_LETTERS, TEXT_PIXELS, TEXT_CELL, TEXT_CAP_TOP, TEXT_CAP_HEIGHT, SCREEN_OUTLINE};
static const Size SMALL = {SMALL_LETTERS, SMALL_PIXELS, SMALL_CELL, SMALL_CAP_TOP, SMALL_CAP_HEIGHT, SCREEN_OUTLINE};

// The stars, the band with the name, and the title
static void backdrop(const char* const title)
{
    const int width = sizeof(STARS[0]) / 4, height = sizeof(STARS) / sizeof(STARS[0]);
    for (int y = 0; y < XFB_HEIGHT; ++y)
    {
        for (int x = 0; x < XFB_WIDTH; ++x)
        {
            CANVAS[y * XFB_WIDTH + x] = STARS[(y + STARS_TOP) % height][(x + STARS_LEFT) % width] & 0xFFFFFF;
        }
    }
    for (int y = BAND_TOP - 2; y < BAND_BOTTOM + 2; ++y)
    {
        for (int x = 0; x < XFB_WIDTH; ++x)
        {
            const int square = x / BAND_SQUARE + (y - BAND_TOP) / BAND_SQUARE;
            CANVAS[y * XFB_WIDTH + x] = y < BAND_TOP || y >= BAND_BOTTOM ? SCREEN_BAND_EDGE
                                        : square % 2                       ? SCREEN_BAND_LIGHT
                                                                           : SCREEN_BAND_DARK;
        }
    }
    words_middle(&TITLE, NAME, TITLE_MIDDLE - TITLE.cap_height / 2, SCREEN_GOLD_TOP, SCREEN_GOLD_BOTTOM);
    words_middle(&TITLE, title, HEADING_TOP, SCREEN_GOLD_TOP, SCREEN_GOLD_BOTTOM);
}

// A row's pill at top, with its value between arrows if it has one
static void pill(const char* const row, const char* const value, const int top, const bool chosen)
{
    const u32* const pixels = chosen ? &PILL_CHOSEN[0][0] : &PILL[0][0];
    const int width = sizeof(PILL[0]) / 4, height = sizeof(PILL) / sizeof(PILL[0]), cap = width / 2;
    picture(pixels, width, height, 0, cap, PILL_LEFT, top);
    for (int x = PILL_LEFT + cap; x < XFB_WIDTH - PILL_LEFT - cap; ++x)
    {
        picture(pixels, width, height, cap, 1, x, top);
    }
    picture(pixels, width, height, cap + 1, cap, XFB_WIDTH - PILL_LEFT - cap, top);
    const int middle = top + height / 2;
    words(&ROW, row, ROW_TEXT, middle - ROW.cap_height / 2, chosen ? SCREEN_GOLD_TOP : SCREEN_AQUA_TOP,
          chosen ? SCREEN_GOLD_BOTTOM : SCREEN_AQUA_BOTTOM);
    if (value)
    {
        words(&ROW, value, VALUE_MIDDLE - words_width(&ROW, value) / 2, middle - ROW.cap_height / 2, SCREEN_WHITE_TOP,
              SCREEN_WHITE_BOTTOM);
        const int arrow = sizeof(ARROW_LEFT[0]) / 4;
        const int left = VALUE_MIDDLE - VALUE_ARROW - arrow / 2, right = VALUE_MIDDLE + VALUE_ARROW - arrow / 2;
        if (chosen)
        {
            picture(WHOLE(ARROW_LEFT_ON), left, middle - arrow / 2);
            picture(WHOLE(ARROW_RIGHT_ON), right, middle - arrow / 2);
        }
        else
        {
            picture(WHOLE(ARROW_LEFT), left, middle - arrow / 2);
            picture(WHOLE(ARROW_RIGHT), right, middle - arrow / 2);
        }
    }
}

static bool s_memory_card;              // in slot A

// How the pages name each of STORAGES
static const char* const STORAGE_NAMES[] = {"the Wii's SD card",     "the USB drive",         "the SD card in SP2",
                                            "the SD card in slot B", "the SD card in slot A", "the SD card in SP1",
                                            "the GC Loader's SD card"};
_Static_assert(sizeof(STORAGE_NAMES) / sizeof(STORAGE_NAMES[0]) == STORAGE_COUNT, "a name for each storage");

static const char* storage_name(const Storage* const storage)
{
    return STORAGE_NAMES[storage - STORAGES];
}

#define SETTINGS_PATH FILES_FOLDER "/settings.ini"   // in the format of a course pack's ini
#define SETTINGS_EMULATION_ON "[settings]\nmemory_card_emulation = on\n"
#define SETTINGS_EMULATION_OFF "[settings]\nmemory_card_emulation = off\n"
#define SETTINGS_MOST 512

static bool s_emulation_off;            // memory card emulation off: saves go to a real memory card in slot A

// Reads settings.ini from the open, mounted card: a key = value per line in any case, # for a comment
static void settings_read(void)
{
    static char text[SETTINGS_MOST + 1];
    FIL file;
    UINT size = 0;
    if (f_open(&file, SETTINGS_PATH, FA_READ) != FR_OK)
    {
        return;
    }
    f_read(&file, text, SETTINGS_MOST, &size);
    f_close(&file);
    text[size] = 0;
    for (const char* line = text; *line;)
    {
        const char* end = strchr(line, '\n');
        end = end ? end : strchr(line, 0);
        const char* equals = line;
        while (equals < end && *equals != '=')
        {
            ++equals;
        }
        if (*line != '#' && equals < end)
        {
            const char *key = line, *key_end = equals, *value = equals + 1, *value_end = end;
            trim(&key, &key_end);
            trim(&value, &value_end);
            if (same_word(key, key_end, "memory_card_emulation"))
            {
                s_emulation_off = same_word(value, value_end, "off");
            }
        }
        line = *end ? end + 1 : end;
    }
}

// Writes settings.ini onto this DOL's card, making the game's folder if it isn't there. The image's card, if one is
// open, is opened again afterwards and s_storage restored.
static bool settings_write(void)
{
    const Storage* const was = s_storage;
    FIL file;
    UINT written = 0;
    storage_close();
    const char* const text = s_emulation_off ? SETTINGS_EMULATION_OFF : SETTINGS_EMULATION_ON;
    const u32 size = s_emulation_off ? sizeof(SETTINGS_EMULATION_OFF) - 1 : sizeof(SETTINGS_EMULATION_ON) - 1;
    const bool saved = storage_open(s_dol_storage) && card_mount() &&
                       (f_mkdir(FILES_FOLDER) == FR_OK || f_stat(FILES_FOLDER, 0) == FR_OK) &&
                       f_open(&file, SETTINGS_PATH, FA_WRITE | FA_CREATE_ALWAYS) == FR_OK &&
                       f_write(&file, text, size, &written) == FR_OK && f_close(&file) == FR_OK && written == size;
    storage_close();
    s_storage = was;
    if (s_iso)
    {
        storage_open(was);
    }
    return saved;
}

// The button hints at the foot, each a button letter and what it does
typedef struct
{
    char button;
    const char* text;
} Hint;

// The panel at the foot from top: lines, then the hints or status, and the version above it
static void panel(const int top, const char* const* const lines, const int count, const Hint* const hints,
                  const int hint_count, const char* const status)
{
    fill(0, top, XFB_WIDTH, XFB_HEIGHT, SCREEN_PANEL);
    fill(0, top, XFB_WIDTH, top + 2, SCREEN_PANEL_EDGE);
    for (int i = 0; i < count; ++i)
    {
        if (lines[i])
        {
            words(&TEXT, lines[i], LINE_LEFT, LINES_END - (count - i) * LINE_PITCH, SCREEN_WHITE_TOP,
                  SCREEN_WHITE_BOTTOM);
        }
    }
    if (status && *status)
    {
        words_middle(&TEXT, status, HINT_TOP, SCREEN_GOLD_TOP, SCREEN_GOLD_BOTTOM);
    }
    else
    {
        int width = HINT_GAP * (hint_count - 1);
        for (int i = 0; i < hint_count; ++i)
        {
            width += HINT_TEXT + words_width(&TEXT, hints[i].text);
        }
        for (int i = 0, x = (XFB_WIDTH - width) / 2; i < hint_count; ++i)
        {
            if (hints[i].button == 'A')
            {
                picture(WHOLE(BUTTON_A), x, HINT_TOP - HINT_BUTTON);
            }
            else
            {
                picture(WHOLE(BUTTON_B), x, HINT_TOP - HINT_BUTTON);
            }
            words(&TEXT, hints[i].text, x + HINT_TEXT, HINT_TOP, SCREEN_WHITE_TOP, SCREEN_WHITE_BOTTOM);
            x += HINT_TEXT + words_width(&TEXT, hints[i].text) + HINT_GAP;
        }
    }
    words(&SMALL, VERSION, XFB_WIDTH - LINE_LEFT - words_width(&SMALL, VERSION), top - VERSION_ABOVE,
          SCREEN_VERSION_TOP, SCREEN_VERSION_BOTTOM);
}

// Where the panel starts for count lines
static int panel_top(const int count)
{
    const int top = LINES_END - count * LINE_PITCH - PANEL_ABOVE;
    return top < PANEL_TOP ? top : PANEL_TOP;
}

// A page: its title, rows with their values (0 for none) and the cursor on row, in the middle above the panel, and
// the panel with the lines and hints, or status in the hints' place
static void page_draw(const char* const title, const char* const* const lines, const int count,
                      const char* const* const rows, const char* const* const values, const int row_count,
                      const int row, const Hint* const hints, const int hint_count, const char* const status)
{
    const int top = panel_top(count);
    backdrop(title);
    const int height = sizeof(PILL) / sizeof(PILL[0]), above = HEADING_TOP + TITLE.cap_height;
    const int first = (above + top) / 2 - (row_count * PILL_PITCH - (PILL_PITCH - height)) / 2;
    for (int i = 0; i < row_count; ++i)
    {
        pill(rows[i], values ? values[i] : 0, first + i * PILL_PITCH, i == row);
    }
    panel(top, lines, count, hints, hint_count, status);
    present();
}

enum
{
    ROW_FIRST,
    ROW_SETTINGS,
    ROW_INFO,
    ROW_BACK,
};

// The page's rows, as ROW_ values; without access only the way back
static int page_rows(const int page, int rows[4])
{
    int count = 0;
    if (page != NO_ACCESS)
    {
        rows[count++] = ROW_FIRST;
        rows[count++] = ROW_SETTINGS;
        rows[count++] = ROW_INFO;
    }
    rows[count++] = ROW_BACK;
    return count;
}

// Whether this DOL's card can keep the settings, and the game's saves
static bool settings_writable(void)
{
    return s_dol_storage && s_dol_storage->provider->write &&
           (s_dol_storage->provider != &GC_LOADER || s_runs.dol.writes);
}

// Where the saves go, as the game picks it (memory_card.c): "the ..." or 0 for nowhere
static const char* saves_place(void)
{
    return !s_emulation_off && settings_writable() ? storage_name(s_dol_storage)
           : s_memory_card                         ? "the memory card in slot A"
                                                   : 0;
}

// The page with the cursor on row, and status in place of the hints if there is one
static void screen_draw(const int page, const int row, const char* const status)
{
    static const char* const TITLES[] = {"NO DISC", "WRONG DISC", "CHANGED GAME", "NO ACCESS", "WRONG CARD", "READY!"};
    static char found[] = "The drive has ??????.";
    static char other[] = "The card has ??????.";
    static char ready[64];
    // No disc: the text depends on why no image on a card was used (fat.c)
    static const char* const NO_IMAGE[][2] = {
        {"The disc couldn't be read.", "Put the disc in, or the game on an SD card or USB drive."},
        {"The game's image is compressed.", "Ultra needs it uncompressed."},
        {other, 0},
        {"The game's image was changed by another mod.", "Ultra needs a clean copy."},
        {"The game's image is cut off: files are missing.", "Copy it again."},
        {"The game's image is in too many pieces.", "Copy it to an emptier card or drive."},
    };
    static const char* LINES[][2] = {
        {0, 0},
        {found, 0},
        {"The game on this disc has been changed.", 0},
        {"The Homebrew Channel kept the drive closed.", "Put meta.xml next to boot.dol."},
        {"boot.dol isn't on a card or drive it can read.", "Put it on an SD card or USB drive."},
        {ready, 0},
    };
    for (int i = 0; i < ID_SIZE; ++i)
    {
        const u8 letter = DISC_ID[i], image = s_image_other[i];
        found[14 + i] = letter >= ' ' && letter <= '~' ? letter : '?';
        other[sizeof(other) - 8 + i] = image >= ' ' && image <= '~' ? image : '?';
    }
    put(s_storage ? put(put(ready, "Found the game on "), storage_name(s_storage)) : put(ready, "Found the game disc"),
        "!");
    LINES[NO_DISC][0] = NO_IMAGE[s_image_problem][0];
    LINES[NO_DISC][1] = NO_IMAGE[s_image_problem][1];
    const char* lines[3] = {LINES[page][0], LINES[page][1]};
    int count = LINES[page][1] ? 2 : 1;
    if (page != READY)
    {
        lines[count++] = NEEDED;
    }
    const char* const ROWS[] = {page == READY ? "Start!" : "Try again", "Settings", "Storage info",
                                !stub_there() ? "Restart"
                                : s_wii       ? "Back to the Homebrew Channel"
                                              : "Back to Swiss"};
    int ids[4];
    const char* rows[4];
    const int row_count = page_rows(page, ids);
    for (int i = 0; i < row_count; ++i)
    {
        rows[i] = ROWS[ids[i]];
    }
    static const Hint PICK[] = {{'A', "Pick"}};
    page_draw(TITLES[page], lines, count, rows, 0, row_count, row, PICK, 1, status);
}

// What usb.h's last open found
static void usb_line(char* at)
{
    if (s_usb.state >= USB_NO_ANSWER)
    {
        at = put(put_hex(put(put_hex(at, s_usb.vendor), ":"), s_usb.product), s_usb.state == USB_READY ? ", " : " ");
    }
    switch (s_usb.state)
    {
    case USB_UNTRIED:
        put(at, "not looked at");
        break;
    case USB_NO_IOS:
        put_number(put(at, "no USB in this IOS, error "), s_usb.error);
        break;
    case USB_NO_DRIVE:
        at = put(put_number(at, s_usb.devices), s_usb.devices == 1 ? " device, not a drive (" : " devices, no drive (");
        put(put_hex(put(put_hex(at, s_usb.vendor), ":"), s_usb.product), ")");
        break;
    case USB_NO_ANSWER:
        put_number(put(put_number(put(at, "didn't answer, error "), s_usb.error), ", sense "), s_usb.sense);
        break;
    case USB_BIG_SECTORS:
        put(put_number(at, s_usb.block_size), "-byte sectors, needs 512");
        break;
    default:
    {
        const u32 tenths = s_usb.blocks / 195313;   // of 10^9 bytes, in 512-byte sectors
        put(put_number(put(put_number(at, tenths / 10), "."), tenths % 10), " GB");
    }
    }
}

// The storage page: what the last search found on each card, for a tester's photo. A, B or START goes back.
static void screen_info(void)
{
    static char lines[STORAGE_COUNT + 2][80];
    int count = 0;
    for (int i = 0; i < STORAGE_COUNT; ++i)
    {
        const Provider* const provider = STORAGES[i].provider;
        if (s_wii ? provider == &GC_LOADER : provider == &WII_SLOT || provider == &USB)
        {
            continue;
        }
        const u8 found = s_found[i];
        put(put(put(lines[count], STORAGE_NAMES[i] + 4), ": "),
            !(found & FOUND_CARD)                     ? "none"
            : !(found & FOUND_FAT)                    ? "found, not FAT or exFAT"
            : (found & FOUND_DOL) && found & FOUND_GAME ? "found, boot.dol and game here"
            : found & FOUND_DOL                       ? "found, boot.dol here"
            : found & FOUND_GAME                      ? "found, game here"
                                                      : "found");
        ++count;
        if (provider == &USB && s_usb.state != USB_NOTHING)
        {
            usb_line(lines[count++]);
        }
    }
    put(put(lines[count++], "Saves: "), saves_place() ? saves_place() + 4 : "nowhere");
    if (s_wii)
    {
        const u32 ios = *(volatile u32*)0x80003140;
        u32 cpu;
        __asm__ volatile("mfpvr %0" : "=r"(cpu));
        char* const at = put_number(put(put_number(put(lines[count++], "IOS: "), ios >> 16), " v"), ios & 0xFFFF);
        put(put(at, cpu >> 16 == ESPRESSO ? " (Wii U)" : ""), s_ios_lost ? ", stopped answering" : "");
    }
    static const char* const BACK[] = {"Back"};
    static const Hint HINTS[] = {{'A', "Back"}};
    backdrop("STORAGE INFO");
    const int box_top = INFO_TOP - INFO_PAD, box_bottom = INFO_TOP + count * INFO_PITCH - (INFO_PITCH - TEXT.cap_height) +
                                                       INFO_PAD;
    fill(PILL_LEFT, box_top, XFB_WIDTH - PILL_LEFT, box_bottom, SCREEN_PILL_EDGE);
    fill(PILL_LEFT + INFO_BORDER, box_top + INFO_BORDER, XFB_WIDTH - PILL_LEFT - INFO_BORDER, box_bottom - INFO_BORDER,
         SCREEN_PANEL);
    for (int i = 0; i < count; ++i)
    {
        // The name in aqua and what was found in its column; a line without a name only has the latter
        char* colon = lines[i];
        while (*colon && (colon[0] != ':' || colon[1] != ' '))
        {
            ++colon;
        }
        colon = *colon ? colon : 0;
        const int y = INFO_TOP + i * INFO_PITCH;
        if (colon)
        {
            *colon = 0;
            words(&TEXT, lines[i], LINE_LEFT, y, SCREEN_AQUA_TOP, SCREEN_AQUA_BOTTOM);
        }
        words(&TEXT, colon ? colon + 2 : lines[i], INFO_VALUES, y, SCREEN_WHITE_TOP, SCREEN_WHITE_BOTTOM);
    }
    pill(BACK[0], 0, box_bottom + PILL_PITCH - sizeof(PILL) / sizeof(PILL[0]), 1);
    panel(LINES_END - PANEL_ABOVE, 0, 0, HINTS, 1, 0);    // only the hints, so room for nine lines
    present();
    Menu menu;
    for (menu_start(&menu, 0);;)
    {
        menu_tick(&menu);
        if (menu.pressed & (PAD_A | PAD_B | PAD_START))
        {
            return;
        }
    }
}

// The settings page, kept in settings.ini in the game's folder on this DOL's card: memory card emulation, on to save
// on that card, off to save on a real memory card in slot A. Back with B or its last row.
static void screen_settings(void)
{
    static const Hint HINTS[] = {{'A', "Change"}, {'B', "Back"}};
    const bool writable = settings_writable();
    const char* status = 0;
    int row = 0;
    Menu menu;
    menu_start(&menu, 0);
    for (bool drawn = 0;;)
    {
        if (!drawn)
        {
            const char* const lines[] = {!writable                          ? "This card can't keep settings."
                                         : s_emulation_off && !s_memory_card ? "There's no memory card in slot A."
                                                                             : 0};
            const char* const rows[] = {"Memory card emulation", "Back"};
            const char* const values[] = {s_emulation_off ? "Off" : "On", 0};
            page_draw("SETTINGS", lines, 1, rows, values, 2, row, HINTS + !writable, 2 - !writable, status);
            drawn = 1;
        }
        menu_tick(&menu);
        const u32 pressed = menu.pressed;
        if (pressed & PAD_B || (row && pressed & (PAD_A | PAD_START)))
        {
            return;
        }
        if (pressed & (PAD_UP | PAD_DOWN))
        {
            row = pressed & PAD_DOWN ? 1 : 0;
            drawn = 0;
        }
        else if (!row && writable && pressed & (PAD_A | PAD_LEFT | PAD_RIGHT))
        {
            s_emulation_off = !s_emulation_off;
            status = settings_write() ? "Saved!" : "Couldn't save";
            drawn = 0;
        }
    }
}

// Shows the page until the player picks the first row, or a disc or USB drive goes in on a page about a missing
// game. The last row and RESET leave; RESET only on a GameCube, since on a Wii it goes to IOS.
static void screen_menu(const int page)
{
    const bool drive = page == NO_DISC || page == WRONG_DISC, waits = drive || page == NO_CARD;
    int ids[4];
    const int last = page_rows(page, ids) - 1;
    int row = 0;
    Menu menu;
    menu_start(&menu, drive);
    screen_draw(page, row, 0);
    for (;;)
    {
        menu_tick(&menu);
        if (menu_reset(&menu))
        {
            leave();
        }
        const int moved = menu_row(&menu, row, last);
        if (moved != row)
        {
            row = moved;
            screen_draw(page, row, 0);
        }
        if (menu.pressed & (PAD_A | PAD_START))
        {
            if (ids[row] == ROW_BACK)
            {
                leave();
            }
            if (ids[row] == ROW_FIRST)
            {
                break;
            }
            if (ids[row] == ROW_SETTINGS)
            {
                screen_settings();
            }
            else
            {
                screen_info();
            }
            menu.held = pad_buttons();
            screen_draw(page, row, 0);
        }
        if (waits && menu_game_in(&menu, drive))
        {
            break;
        }
    }
    screen_draw(page, row, page == READY ? "Here we go!" : "Looking for the game...");
}

// Finds this DOL's card and the game, on a card or in the drive; READY with the game's first 32 bytes at DISC_ID, or
// the page for what's wrong
static int boot_find(void)
{
    storage_close();
    usb_close();
    s_storage = s_dol_storage = 0;
    memset(&s_runs, 0, sizeof(s_runs));
    memset(s_found, 0, sizeof(s_found));
    s_image_problem = IMAGE_NONE;
    s_emulation_off = 0;
    // Only for games that read their disc from a card and their files from next to this DOL. Without this DOL's card
    // the game finds neither and starts without its own files, as from Dolphin without an SD card.
    if (payload.handoff)
    {
        dol_find();
        if (!s_dol_storage)
        {
            return NO_CARD;
        }
        settings_read();
        storage_close();
    }
    s_memory_card = memory_card_there();
    // Try an image on a card first, like Deluxe, so the drive is left alone when there is one
    s_iso = iso_find();
    // A GC Loader serves an image on its own card as the disc
    const bool mapped = s_iso && s_storage->provider == &GC_LOADER;
    if (mapped && !gc_loader_map())
    {
        problem(IMAGE_PIECES);
        return NO_DISC;
    }
    s_iso = s_iso && !mapped;
    s_runs.count = s_iso ? s_runs.count : 0;
    if (s_iso ? !disc_read(DISC_ID, 32, 0) : !drive_start(mapped))
    {
        return NO_DISC;
    }
    // Check before running the apploader, as another game's may load over anything
    return same_id() ? READY : WRONG_DISC;
}

// Loads the game found and starts it with the payload; returns the page for what went wrong
static int boot_start(void)
{
    void* const entry = game_load();
    if (!entry)
    {
        return NO_DISC;
    }
    if (!payload_apply())
    {
        return CHANGED_GAME;
    }
    s_runs.emulation_off = s_emulation_off;
    handoff_give();
    if (s_iso)
    {
        storage_close();
    }
    if (s_wii)
    {
        usb_close();
        usb_hand_over();
    }
    screen_hide();
    game_start(entry);
    return NO_DISC;
}

void boot(void)
{
    s_wii = wii_mode();
    if (s_wii && !wii_open())
    {
        s_si = SI_WII;
        screen_menu(NO_ACCESS);
    }
    if (s_wii)
    {
        wii_start();
        usb_forget();
    }
    AI_CONTROL = 0;                     // resets the DSP, which a libogc program (Swiss, the HBC) leaves half set up
    // Held at the start or while looking for the game, PAD_MENU opens the menu
    bool asked = pad_buttons() & PAD_MENU;
    for (int page = boot_find();; asked = 0)
    {
        asked = asked || pad_buttons() & PAD_MENU;
        if (asked || page != READY)
        {
            screen_menu(page);
            page = page == READY ? READY : boot_find();
        }
        if (page == READY)
        {
            page = boot_start();
        }
    }
}
