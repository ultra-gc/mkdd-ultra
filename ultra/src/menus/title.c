// Shows NOW LOADING on the title screen until PRESS START works, and opens the Ultra menu there

#define TITLE_LOADING 0     // SceneTitle::fadeIn, see draw_loading
#define TITLE_PRESS_START 1 // SceneTitle::title, after 900 frames the demo
#define TITLE_MENU 4        // SceneTitle::titleMenu: GAME START, LAN PLAY, OPTIONS and RECORDS
#define TITLE_MUSIC 0x01000000    // started by SceneTitle::init
#define TAG_PRESS_START 0x544D32  // "TM2" in title.blo
#define FADE_IN 16          // frames the title picture fades in after loading
#define ROULETTE_SIZE 72    // the item roulette over NOW LOADING
#define ROULETTE_ITEM 44
#define ROULETTE_GAP 12
#define ROULETTE_FAST 3     // frames per item while it spins
#define ROULETTE_SPIN 18
#define ROULETTE_ROUNDS 2   // then it stops on the U of Ultra (menus.py)
#define ROULETTE_HOLD 20    // frames it stays on the U after loading
#define SE_ROULETTE 0x00010033    // JA_SE_TR_ROULETTE_DECIDE1
#define PROMPT_TOP 418      // ULTRA MENU next to the game's Z button
#define PROMPT_Z 39         // fs_btz_s3tc.bti size, which makes the button 26 high
#define PROMPT_Z_TOP 12     // from the picture's top down to the letters' top
#define PROMPT_Z_WIDTH 38   // to the letters, including a 3 pixel gap

#include "title.h"  // dol_patch.py: the artwork, the plate and the roulette picture locations

// No opening movie, since retail.py removes its files. MovieApp::calc ends it at once, MovieApp::doEnding doesn't
// wait for it and SceneTitle::demo never picks it.
WORD_HOOK(0x801B0D58, 0x801F0010, 0x38000003)  // lwz r0,0x10(r31) -> li r0,3
WORD_HOOK(0x801B10AC, 0x4180002C, 0x60000000)  // blt 0x801B10D8 -> nop
WORD_HOOK(0x8012E1EC, 0x38000000, 0x38000001)  // li r0,0 -> li r0,1
// Without the movie the resident data can load once the logo sounds are in (LogoApp::controlLoading)
WORD_HOOK(0x801D02A0, 0x4081003C, 0x60000000)  // ble 0x801D02DC -> nop

static bool s_booted STATE;     // NOW LOADING is over and stays over
static bool s_music_held STATE; // the title music is paused for NOW LOADING
static int s_roulette_stopped STATE;    // frames on the U, up to ROULETTE_HOLD
static unsigned char* s_pictures STATE; // BOOT_DISC, in the title overlay's heap
static void* s_pictures_heap STATE;
static DVDFileInfo s_picture_reads[BOOT_PICTURES] STATE;
static int s_pictures_asked STATE;
static int s_pictures_done STATE;
static bool s_pictures_failed STATE;

static void picture_done(const int result, DVDFileInfo* const read)
{
    (void)read;
    s_pictures_failed |= result < 0;
    ++s_pictures_done;
}

// Game pictures that aren't loaded yet or at all: the roulette slot and items from race2d.arc in MRAM.arc, and the
// Mirror icon and stars used to build the Ultra menu's pictures
static void boot_pictures_read(void)
{
    if (s_pictures_heap || s_booted)
    {
        return;
    }
    s_pictures_heap = overlay_heap(TITLE_OVERLAY);
    // The game stops on a failed allocation
    if (!s_pictures_heap || JKRHeap__getFreeSize(s_pictures_heap) < BOOT_BYTES + 64)
    {
        s_pictures_failed = 1;
        return;
    }
    s_pictures = operator_new(BOOT_BYTES, s_pictures_heap, 32);
    DCInvalidateRange(s_pictures, BOOT_BYTES);
    for (unsigned int i = 0, at = 0; i < BOOT_PICTURES && !s_pictures_failed; at += BOOT_DISC[i++][2])
    {
        DVDFileInfo* const read = &s_picture_reads[i];
        if (DVDOpen(BOOT_FILES[BOOT_DISC[i][0]], read) &&
            DVDReadAsyncPrio(read, s_pictures + at, BOOT_DISC[i][2], BOOT_DISC[i][1], picture_done, 2))
        {
            ++s_pictures_asked;
        }
        else
        {
            s_pictures_failed = 1;
        }
    }
}

// 0 until all are in
static const ResTIMG* boot_picture(const int picture)
{
    unsigned int at = 0;
    for (int i = 0; i < picture; ++i)
    {
        at += BOOT_DISC[i][2];
    }
    return s_pictures && s_pictures_done == BOOT_PICTURES && !s_pictures_failed ? (const ResTIMG*)(s_pictures + at) : 0;
}

// Once NOW LOADING is over and all reads are done, builds the Ultra menu's pictures and frees the buffer
static void boot_pictures_free(void)
{
    if (!s_pictures || s_pictures_done < s_pictures_asked)
    {
        return;
    }
    shrink_cmpr((ResTIMG*)image_named("ultra_mirror.bti"), boot_picture(BOOT_MIRROR));
    intensity_times_alpha((ResTIMG*)image_named("ultra_stars.bti"), boot_picture(BOOT_STARS));
    JKRHeap__free(s_pictures, s_pictures_heap);
    s_pictures = 0;
}

// Builds the Ultra menu's arrows from the filled menu arrow in race2d.arc (loaded by now). Shrunk ahead of time since
// the GPU scales it down without mipmaps.
static void make_arrows(void)
{
    const ResTIMG* const filled = image_named("coomontriangle00.bti");
    shrink_ia4((ResTIMG*)image_named("ultra_triangle_on.bti"), filled, 1);
    shrink_ia4((ResTIMG*)image_named("ultra_dim_arrow.bti"), filled, 0);
    shrink_ia4((ResTIMG*)image_named("ultra_triangle.bti"), filled, 1);
}

static bool loading_in_background()
{
    const JKRTask* const task = System__mspLoTask;

    if (!task)
    {
        return 0;
    }
    for (int i = 0; i < task->request_count; ++i)
    {
        if (task->requests[i].callback)
        {
            return 1;
        }
    }
    return 0;
}

// The memory card read after PRESS START sits in the background loading queue, so START seems to do nothing for
// seconds until the queue is empty. The course pack scan also counts as loading, so the roulette only stops on the U
// once both are done, even if the queue is briefly empty in between.
static bool game_loading(const SceneTitle* const scene)
{
    return scene->state == TITLE_LOADING || loading_in_background() || (s_custom_started && !s_custom_ready);
}

// Once over it stays over, or the memory card read after START would bring NOW LOADING back
static bool title_loading(const SceneTitle* const scene)
{
    // No reads may be pending into the title overlay's heap, which is freed with the title screen
    if (!s_booted && (game_loading(scene) || s_roulette_stopped < ROULETTE_HOLD || s_pictures_done < s_pictures_asked))
    {
        return 1;
    }
    if (!s_booted)
    {
        make_arrows();
    }
    s_booted = 1;
    boot_pictures_free();
    return 0;
}

// Starting the title music loads the title sounds, so it starts right away and is paused over NOW LOADING
static void hold_title_music(const bool hold)
{
    JAISound* const sound = sJAudio.sequence;

    if (sound && sound->id == TITLE_MUSIC)
    {
        pause_music(sound, hold);
    }
}

// Draws the title artwork (ARTWORK in menus.py) rotated so more of the karts fit. The rotation goes through the
// position matrix, which J2DPicture::drawOut leaves alone.
#define TILT_SCALE 0.43584f     // 4:3: screen pixels per artwork pixel, 608 over 1395
#define TILT_DOWN 34.9f         // 4:3: below the middle of the screen
#define TILT_COS 0.97815f       // 12 degrees
#define TILT_SIN 0.20791f
#define WIDE_SCALE 0.53033f     // 16:9: 812 pixels over 1531, the most that fits at this angle
#define WIDE_RIGHT 3.4f         // 16:9: from the middle of the screen
#define WIDE_DOWN 32.2f
#define WIDE_COS 0.99452f       // 6 degrees
#define WIDE_SIN 0.10453f

static unsigned char s_title_fade STATE;

static void draw_title_plate(const SceneTitle* const scene)
{
    const ResTIMG* const timg = image_named("titlemariokartdd.bti");

    if (!timg)
    {
        return;
    }
    const float scale = s_wide_on ? WIDE_SCALE : TILT_SCALE;
    const float cosine = s_wide_on ? WIDE_COS : TILT_COS, sine = s_wide_on ? WIDE_SIN : TILT_SIN;
    float turned[3][4] = {{cosine, sine, 0.0f, SCREEN_WIDTH / 2 + (s_wide_on ? WIDE_RIGHT : 0.0f)},
                          {-sine, cosine, 0.0f, SCREEN_HEIGHT / 2 + (s_wide_on ? WIDE_DOWN : TILT_DOWN)},
                          {0.0f, 0.0f, 1.0f, 0.0f}};
    const unsigned int fade = faded(WHITE, s_title_fade);
    GXLoadPosMtxImm(turned, 0);
    draw_part(picture(timg, CLEAR, WHITE, fade, fade), -ART_WIDTH / 2 * scale, (PLATE_TOP - ART_HEIGHT / 2) * scale,
              ART_WIDTH / 2 * scale, (PLATE_BOTTOM - ART_HEIGHT / 2) * scale, 0, 0, 1, 1);
    set_port(scene->ortho);
}

static void draw_title_part(const char* const name, const int x, const int y)
{
    const ResTIMG* const timg = image_named(name);
    if (timg)
    {
        draw_faded_picture(name, x, y, x + timg->width, y + timg->height, WHITE, s_title_fade);
    }
}

static void draw_title_letters(const SceneTitle* const scene)
{
    const ResTIMG* const logo = image_named("ultra_title_logo.bti");
    const ResTIMG* const prompt = image_named("ultra_title_prompt.bti");
    const ResTIMG* const copyright = image_named("ultra_title_copyright.bti");
    const float* const box = scene->ortho->box;

    if (!logo || !prompt || !copyright)
    {
        return;
    }
    draw_title_part("ultra_title_logo.bti", (SCREEN_WIDTH - logo->width) / 2, 12);
    draw_title_part("ultra_title_version.bti", (int)box[0] + 14, 418);
    draw_title_part("ultra_title_copyright.bti", (SCREEN_WIDTH - copyright->width) / 2, 417);
    const int prompt_x = (int)box[2] - 14 - prompt->width;
    draw_title_part("ultra_title_prompt.bti", prompt_x, PROMPT_TOP);
    draw_faded_picture("fs_btz_s3tc.bti", prompt_x - PROMPT_Z_WIDTH - 3, PROMPT_TOP - PROMPT_Z_TOP,
                       prompt_x - PROMPT_Z_WIDTH - 3 + PROMPT_Z, PROMPT_TOP - PROMPT_Z_TOP + PROMPT_Z, WHITE,
                       s_title_fade);
}

// The first time, the title and PRESS START stay hidden under NOW LOADING until loading is done, then fade in.
// Returns true while the title is held back.
static bool boot_title(const SceneTitle* const scene)
{
    static int frames STATE;
    J2DScreen* const screen = scene->screen;
    const bool loading = title_loading(scene);

    if (frames >= FADE_IN || !screen)
    {
        s_title_fade = 255;
        return 0;
    }
    J2DPane* const press_start = pane_search(screen, TAG_PRESS_START);
    if (!press_start)
    {
        s_title_fade = 255;
        return 0;
    }
    press_start->visible = !loading;
    if (loading)
    {
        frames = 0;
        return 1;
    }
    ++frames;
    s_title_fade = frames >= FADE_IN ? 255 : 255 * frames / FADE_IN;
    return 0;
}

// The frames per item as it slows down
static const char ROULETTE_SLOWING[] = {5, 7, 9, 12, 54};

// Spins like an item box roulette and stops on the U of Ultra in the last round, which keeps spinning until loading
// is done. If loading finishes in the first round, it stops on the U right away.
static void draw_roulette(const int bottom, const bool loaded)
{
    static int item STATE, step STATE = -1, left STATE;
    static unsigned int random STATE;
    const int steps = ROULETTE_SPIN + COUNT(ROULETTE_SLOWING);

    boot_pictures_read();
    // Starts once its pictures are loaded; if they fail it doesn't hold up the title
    if (!boot_picture(0))
    {
        s_roulette_stopped = s_pictures_failed || loaded ? ROULETTE_HOLD : 0;
        return;
    }
    if (s_roulette_stopped)
    {
        s_roulette_stopped += s_roulette_stopped < ROULETTE_HOLD;
    }
    else if ((loaded && step < steps) || (!left && step == ROULETTE_ROUNDS * steps - 2))
    {
        s_roulette_stopped = 1;
        play_sound(SE_ROULETTE);
    }
    else if (!left)
    {
        if (!random)
        {
            random = time_base() | 1;
        }
        const int next = random_below(&random, ROULETTE_PARTS - 2);    // an item other than the last
        item = next >= item ? next + 1 : next;     // never the same one twice
        if (loaded || step + 1 < (ROULETTE_ROUNDS - 1) * steps || (step + 1) % steps != ROULETTE_SPIN)
        {
            ++step;
        }
        left = step % steps < ROULETTE_SPIN ? ROULETTE_FAST : ROULETTE_SLOWING[step % steps - ROULETTE_SPIN];
    }
    if (left)
    {
        --left;
    }
    const int x = (SCREEN_WIDTH - ROULETTE_SIZE) / 2, y = bottom - ROULETTE_SIZE;
    const int item_x = (SCREEN_WIDTH - ROULETTE_ITEM) / 2, item_y = y + (ROULETTE_SIZE - ROULETTE_ITEM) / 2;
    draw_faded_image(boot_picture(0), x, y, x + ROULETTE_SIZE, y + ROULETTE_SIZE, WHITE, 255);
    if (s_roulette_stopped)
    {
        draw_picture("ultra_item_ultra.bti", item_x, item_y, item_x + ROULETTE_ITEM, item_y + ROULETTE_ITEM, WHITE);
    }
    else
    {
        draw_faded_image(boot_picture(1 + item), item_x, item_y, item_x + ROULETTE_ITEM, item_y + ROULETTE_ITEM,
                         WHITE, 255);
    }
}

// Drawn as a picture, since the race2d.arc font isn't loaded yet
static void draw_loading(const SceneTitle* const scene)
{
    static int frames STATE;
    const ResTIMG* const timg = image_named("ultra_loading.bti");

    if (!timg)
    {
        return;
    }
    const int width = timg->width, height = timg->height;
    const unsigned int alpha = 160 + (++frames % 60 < 30 ? frames % 30 : 30 - frames % 30) * 95 / 30;
    const int x = (SCREEN_WIDTH - width) / 2, y = (SCREEN_HEIGHT - height + ROULETTE_SIZE + ROULETTE_GAP) / 2;
    set_port(scene->ortho);
    draw_part(picture(timg, CLEAR, WHITE, faded(WHITE, alpha), faded(PALE, alpha)), x, y, x + width,
              y + height, 0, 0, 1, 1);
    draw_roulette(y - ROULETTE_GAP, !game_loading(scene));
}

static bool title_has_menu(const SceneTitle* const scene)
{
    const int state = scene->state;
    return state == TITLE_PRESS_START || state == TITLE_MENU;
}

VTABLE_HOOK(0x8034ABA4, SceneTitle__calc, title_calc_ex)  // its vtable +0x14
void title_calc_ex(SceneTitle* scene)
{
    custom_start();
    const bool loading = title_loading(scene);
    const bool asking = !loading && notice_shows();

    const unsigned short pressed = menus_calc(!loading && !asking && title_has_menu(scene), 0);
    if (asking)
    {
        notice_calc(pressed);
    }
    if (s_open || loading || asking)
    {
        scene->timer = 0;   // no demo
    }
    if (loading || asking)
    {
        hide_buttons();     // START is held back until the title shows, the title menu until the notice is gone
    }
    SceneTitle__calc(scene);
    // The credits handle the music themselves
    if (s_in_front != CREDITS_SCREEN && (loading || s_music_held))
    {
        hold_title_music(loading);
        s_music_held = loading;
    }
}

VTABLE_HOOK(0x8034ABA0, SceneTitle__draw, title_draw_ex)  // its vtable +0x10
void title_draw_ex(SceneTitle* scene)
{
    const bool loading = boot_title(scene);

    stretch_title(scene);
    if (!loading)
    {
        set_port(scene->ortho);
        draw_title_plate(scene);
    }
    // The memory card or LAN setup message has to stay above our text
    const bool card = scene->card_shows;
    scene->card_shows = 0;
    SceneTitle__draw(scene);
    scene->card_shows = card;
    set_port(scene->ortho);
    if (!loading)
    {
        draw_title_letters(scene);
    }
    if (card)
    {
        PrintMemoryCard__draw(scene->card);
    }
    if (loading)
    {
        draw_loading(scene);
        return;
    }
    set_port(scene->ortho);
    if (s_open && title_has_menu(scene))
    {
        draw_menu(scene->ortho);
    }
    else if (notice_shows())
    {
        draw_notice(scene);
    }
#ifdef GECKOKIT_DEBUG
    // On a dark band at the top, a line every 48 letters
    char line[49];
    const int lines = 3 + (__builtin_strlen(disk_report) + 47) / 48;
    draw_fill(0, 0, SCREEN_WIDTH, 28 + lines * 16, FRAME_FILL);
    // Custom course count, disc image read speed so far in KB/s and the image's card speed
    const int rate = s_iso_ticks ? (int)(s_iso_bytes * (OS_TICKS / 1024) / s_iso_ticks) : 0;
    snprintf_(line, sizeof(line), "CUSTOM %d COURSES, IMAGE %d KB/S %d MHZ", custom_count, rate,
              iso_port() ? 1 << sd_card(iso_port())->speed : 0);
    draw_line(24, 20, 12, line, WHITE, PALE);
    // Lo task requests done and asked, whether slot A has our virtual card and it's mounted, whether the SD card is
    // writable and its FAT mounted, and the SD card's speed
    const SpiCard* const sd = s_disk.port ? sd_card(s_disk.port) : 0;
    snprintf_(line, sizeof(line), "LO %d OF %d, CARD %d %d %d, FAT %d, SD %d MHZ", s_lo_done, s_lo_asked, s_card_ours,
              s_card_mounted, !s_disk_unwritable, s_disk_mounted, sd ? 1 << sd->speed : 0);
    draw_line(24, 36, 12, line, WHITE, PALE);
    // The step where the SD card's last start or write failed, with the card's response
    snprintf_(line, sizeof(line), "SD FAILED %s %X", sd && sd->failed ? sd->failed : "NOT", sd ? sd->answer : 0);
    draw_line(24, 52, 12, line, WHITE, PALE);
    for (int i = 3; i < lines; ++i)
    {
        snprintf_(line, sizeof(line), "%s", disk_report + (i - 3) * 48);
        draw_line(24, 20 + i * 16, 12, line, WHITE, PALE);
    }
#endif
}
