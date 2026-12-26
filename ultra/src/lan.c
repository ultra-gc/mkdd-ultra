// LAN play, with Tournament Edition's fixes and an identical start on every console. The character select is in
// lan_pick.c and the course select in lan_scene.c.

// DHCP gives up after two tries (13 seconds) instead of three (29 seconds), then AutoIP starts. On a network the
// address has to come from DHCP, since the Wii's and Dolphin's adapters have no other way to get one.
WORD_HOOK(0x80352DD8, 0x00000003, 0x00000002)  // the tries in the game's SOConfig
// No ARP probes before claiming the address (stebler)
WORD_HOOK(0x800C8398, 0x2C000004, 0x2C000000)  // cmpwi r0,4 -> cmpwi r0,0
// LAN also starts with a single console (cristian64)
WORD_HOOK(0x80172D48, 0x418200C0, 0x60000000)  // beq 0x80172E08 -> nop
// Number the consoles in the order they joined (cristian64)
WORD_HOOK(0x801D6DF4, 0x90060C60, 0x91060C60)  // stw r0,0xC60(r6) -> stw r8,0xC60(r6)
// LAN starts on 150cc (cristian64). Where the game zeroes its settings byte by byte, the class at +1 becomes 2.
WORD_HOOK(0x801E66F0, 0x98030001, 0x38000002)  // stb r0,1(r3) -> li r0,2
WORD_HOOK(0x801E66F4, 0x98030002, 0x98030001)  // stb r0,2(r3) -> stb r0,1(r3)
WORD_HOOK(0x801E66F8, 0x98030003, 0x38000000)  // stb r0,3(r3) -> li r0,0
WORD_HOOK(0x801E66FC, 0x98030004, 0x90030002)  // stb r0,4(r3) -> stw r0,2(r3)
// After a LAN race go straight to LAN Entry, not its title (AdolescentSeagull), in NetGateApp::calc
WORD_HOOK(0x801D9F7C, 0x38600004, 0x38600005)  // li r3,4 -> li r3,5
WORD_HOOK(0x801D9F80, 0x38000002, 0x38000003)  // li r0,2 -> li r0,3
WORD_HOOK(0x801D9F8C, 0x807F0024, 0x807F0028)  // lwz r3,0x24(r31) -> lwz r3,0x28(r31): the entry, not the title
WORD_HOOK(0x801D9F90, 0x4800AE15, 0x4800C441)  // bl LANTitle::start -> bl LANEntry::start
// No timer in LAN Entry. Console 1 starts with START (below).
WORD_HOOK(0x801E585C, 0x48000D65, 0x60000000)  // bl LANEntry::startTimer -> nop
// No "KART No. WIN!" after a LAN race (AdolescentSeagull)
WORD_HOOK(0x8019FFFC, 0x4BF8489D, 0x60000000)  // bl J2DManager::startLANResultAnm -> nop
WORD_HOOK(0x801A0004, 0x4BF84871, 0x60000000)  // bl J2DManager::startLANNumResultAnm -> nop
// P1 to P8 in the race as in split screen, instead of a number in a square (Pickpickles)
WORD_HOOK(0x80141874, 0x41820018, 0x48000018)  // beq 0x8014188C -> b 0x8014188C
WORD_HOOK(0x80141AC4, 0x41820028, 0x48000028)  // beq 0x80141AEC -> b 0x80141AEC
// NetGameMgr::callbackNotify and callbackSearch compare the whole SERVER_NAME, so only this version links
WORD_HOOK(0x801D865C, 0x38A00027, 0x38A00040)  // li r5,39 -> li r5,64
WORD_HOOK(0x801D8814, 0x38A00027, 0x38A00040)  // li r5,39 -> li r5,64

// These two read console 1's first pad, which is identical on every console, so all consoles continue together

// No timer for LAN mode (AdolescentSeagull). Console 1's START begins once one console has entered. In
// LANEntry::waitEntry r3 is the consoles entered and r0 those present.
BRANCH_HOOK(0x801E5748, 0x7C030000, lan_entry_start)  // cmpw r3,r0
LINK_HOOK(0x8019FF04, 0x38800001, lan_results_wait)   // li r4,1
_Static_assert(offsetof(KartGamePad, repeat) == 0x30, "lan_entry_start and lan_results_wait read it at 0x30");
asm(R"(
    .pushsection .text
    .globl lan_entry_start
lan_entry_start:
    cmpw    3, 0                    # the instruction that was here
    beq     1f
    lis     4, gpaKartPad@ha
    lwz     4, gpaKartPad@l(4)      # gKartPad1P
    lwz     4, 0x30(4)              # repeat
    rlwinm  4, 4, 0, 19, 19         # START
    cmpwi   4, 0x1000
    bne     1f
    cmpwi   3, 1
    blt     1f
    cmpw    3, 3                    # as if all had entered
1:  b       lan_entry_start_return

# Wait at end of LAN race (AdolescentSeagull): RaceDirector::doEnding waits for console 1's A. r0 and r3 are in use.
    .globl lan_results_wait
lan_results_wait:
    lis     4, gpaKartPad@ha
    lwz     4, gpaKartPad@l(4)
    lwz     4, 0x30(4)              # repeat
    rlwinm  4, 4, 24, 31, 31        # A
    blr
    .popsection
)");

#define LAN_MUSIC 0x01000001            // LANEntry::start's, which LAN Entry fades out once every console has entered
#define ENTRY_WAITING 1                 // LANEntry: while the consoles enter,
#define ENTRY_DONE 2                    // once every console has entered, during the fade out and after
#define SELECT_MODE_READY 2             // LANSelectMode: while it takes input, after fading in
#define TITLE_READY 1                   // the same for LANTitle

// LANSelectMode::SelectableItem1, a SELECT MODE row with a picture for each value
typedef struct
{
    union
    {
        FIELD(0x18, int, value);                    // mIdx
        FIELD(0x50, J2DPicture*, picture);          // mPicture, the name it shows
        FIELD(0x54, const ResTIMG**, names);        // mTimg, the names it picks from
    };
} SelectableItem;

struct LANSelectMode
{
    union
    {
        FIELD(0x000, int, state);                   // mState
        FIELD(0x258, SelectableItem*, items[7]);    // mModeItem, mPowerItem, mLapItem, mOrderItem, mCourseSelectItem,
                                                    // mTagItem and mDisplayItem
    };
};

struct LANTitle
{
    union
    {
        FIELD(0x00, int, state);
    };
};
#define ITEM_MODE 0                     // LANSelectMode's items
#define ITEM_LEVEL 1
#define ITEM_LAPS 2
#define ITEM_PAIRS 5
#define ITEM_SCREENS 6

// The LAN play Ultra menu reads console 1's first pad, which is identical on every console, so they all race by the
// same rules. That pad has no D-pad (KartGamePad::compress), so the stick is used instead.
static unsigned short stick_as_pad(const unsigned int buttons)
{
    return (buttons & STICK_LEFT ? PAD_LEFT : 0) | (buttons & STICK_RIGHT ? PAD_RIGHT : 0) |
           (buttons & STICK_DOWN ? PAD_DOWN : 0) | (buttons & STICK_UP ? PAD_UP : 0);
}

// Returns whether the screen under the menu should run its calc, so buttons the menu used don't reach it. The shared
// pad's D-pad only carries the slide attack, so the menu ignores it.
static bool lan_menu_calc(const bool ready)
{
    const bool was_open = s_open;

    if (!ready)
    {
        return 1;
    }
    const KartGamePad* const pad = gpaKartPad[0];
    s_previous_buttons = (unsigned short)pad->buttons | stick_as_pad(pad->buttons);
    menu_calc((unsigned short)(pad->trigger & ~PAD_DIRECTIONS) | stick_as_pad(pad->repeat), 1, 0);
    credits_music(s_in_front == CREDITS_SCREEN);
    return !was_open && !s_open;
}

// While the consoles enter, shows a code for what is on the CUSTOM pages; consoles with the same paks show the same
#define PACKS_CODE_TOP 396              // above the rules and the Z hint
static void draw_packs_code(const LANEntry* const entry)
{
    if (entry->state != ENTRY_WAITING || (!custom_page_cup(0, 0, 0) && custom_page_stage(0, 0) < 0))
    {
        return;
    }
    char code[16];
    snprintf_(code, sizeof(code), "PACKS %06X", custom_pages_code());
    set_screen_port();
    draw_middle(SCREEN_WIDTH / 2, PACKS_CODE_TOP, SUMMARY_SIZE, code, LIGHT_CYAN, DARK_CYAN);
}

// Draws the menu, or else the active rules and the Z hint as on the title screen
static void lan_menu_draw()
{
    const int hint = SCREEN_WIDTH - SUMMARY_LEFT - button_width("ULTRA MENU");

    set_screen_port();
    if (s_open)
    {
        draw_menu(&s_screen);
        return;
    }
    draw_summary(&s_screen, hint - SUMMARY_SIZE, 0xFF);
    draw_button("fs_btz_s3tc.bti", "ULTRA MENU", hint, SUMMARY_TOP);
}

// In NetGateApp::calc. LAN Entry fills in the race once the screen is black, so the picks fade in and out before that.
// Going back to LAN Entry restarts it before it sees the black screen, with the kart counts the consoles entered.
CALL_HOOK(0x801DA088, LANEntry__calc, lan_entry_calc_ex)
int lan_entry_calc_ex(LANEntry* const entry)
{
    scene_heap_free();
    if (!lan_menu_calc(entry->state == ENTRY_WAITING))
    {
        return 0;
    }
    if (entry->state != ENTRY_DONE)
    {
        lan_picking = 0;
    }
    else if (!lan_picking && !entry->left && faded_out())
    {
        start_picking(entry);
        fade(1);
        GameAudio_Main_startSequenceBgm(&sJAudio, LAN_MUSIC);
    }
    else if (lan_picking)
    {
        count_frames((unsigned char*)&s_pick_since, sizeof(s_pick_since));
        if (lan_picking == PICKING)
        {
            pick_calc();
        }
        else if (lan_picking == CHOOSING)
        {
            scene_go_on();
            return 0;                   // LAN Entry would fill in the race once the screen is black
        }
        if ((lan_picking == PICKED || lan_picking == PICKS_LEFT) && !s_picks_closing)
        {
            fade(0);
            GameAudio_Main_fadeOutAll(&sJAudio, FADE_FRAMES);
            s_pick_since.closing = 0;
            s_picks_closing = 1;
        }
        else if (lan_picking == PICKS_LEFT && faded_out())
        {
            for (int console = 0; console < LAN_KARTS; ++console)
            {
                gLANPlayInfo.karts[console] = entry->karts[console];
            }
            entry->waved = 0;
            LANEntry__start(entry);
            lan_picking = 0;
        }
    }
    return LANEntry__calc(entry);
}

// In LANEntry::calc. The picks replace the random ones and keep the pads.
CALL_HOOK(0x801E5DA4, LANEntry__setRaceInfo, lan_race_info_ex)  // its only call
void lan_race_info_ex(LANEntry* const entry)
{
    RaceInfo* const info = &gRaceInfo;

    LANEntry__setRaceInfo(entry);
    for (int kart = 0; lan_picking == PICKED && kart < s_pick_karts && kart < info->karts; ++kart)
    {
        const KartInfo* const kart_info = &info->kart_info[kart];
        RaceInfo__setKart(info, kart, s_picks[kart][PICK_KART], s_picks[kart][PICK_DRIVER], kart_info->drivers[0].pad,
                          s_picks[kart][PICK_PARTNER], kart_info->drivers[1].pad);
    }
}

// Console 1 holding START ends a LAN race for every console. The pad is shared, so every console counts the same
// frames. The race ends as a finished LAN race does, back to LAN Entry. While START is held the hint lights up letter
// by letter in the HUD's colors, and goes dark again once released.
#define QUIT_FRAMES 60
#define QUIT_DRAIN 3                    // held frames taken off per released frame
#define QUIT_TEXT "HOLD START TO QUIT"
#define QUIT_SIZE 18
#define QUIT_BOTTOM 72                  // from the screen's bottom
#define HUD_YELLOW 0xFFFE80FF           // the TIME label's colors, measured
#define HUD_ORANGE 0xFD9030FF
#define HUD_GRAY_TOP 0x787878FF         // an unlit segment of the speedometer
#define HUD_GRAY 0x6F6F6FFF

static int s_quit_held STATE;

// A LAN race shows nothing until every console has built it (RaceApp waits for NetGameMgr), which takes seconds with a
// course from a card. The game starts the course demo's music and the fade-in while building, so in LAN play they wait
// for the first frame (lan_race_calc) instead of running out over the black screen.
static GameAudio_Main* s_demo_audio STATE;
static unsigned int s_demo_music STATE;
static bool s_demo_fade STATE;

CALL_HOOK(0x8019EF54, GameAudio_Main_startSequenceBgm, demo_music_ex)  // in RaceBGMPlayer::reset
void demo_music_ex(GameAudio_Main* const audio, const unsigned int sound)
{
    if (!gRaceInfo.lan)
    {
        GameAudio_Main_startSequenceBgm(audio, sound);
        return;
    }
    s_demo_audio = audio;
    s_demo_music = sound;
}

// SYSTEM_StartFadeIn(15), a bctrl, in RaceDirector::RaceDirector
LINK_HOOK(0x8019F648, 0x4E800421, demo_fade_in)
void demo_fade_in(JUTFader* const fader, const int frames)
{
    if (gRaceInfo.lan)
    {
        s_demo_fade = 1;
        return;
    }
    fader->vtable->start_fade_in(fader, frames);
}

static void reset_lan_quit(void)
{
    s_quit_held = 0;
}

// Every frame of a race
static void lan_race_calc(RaceMgr* const race)
{
    if (s_demo_music)
    {
        GameAudio_Main_startSequenceBgm(s_demo_audio, s_demo_music);
        s_demo_music = 0;
    }
    if (s_demo_fade)
    {
        fade(1);
        s_demo_fade = 0;
    }
    if (!race->info->lan || s_quit_held >= QUIT_FRAMES)
    {
        return;
    }
    const bool held = (gpaKartPad[0]->buttons & PAD_START) != 0;
    s_quit_held = held ? s_quit_held + 1 : s_quit_held > QUIT_DRAIN ? s_quit_held - QUIT_DRAIN : 0;
    if (s_quit_held == QUIT_FRAMES && race->director->phase != PHASE_WAIT)
    {
        RaceDirector__setPhaseWait(race->director, PHASE_TO_LAN, 1, 1, RaceDirector__cFadeOutTime);
    }
}

static void draw_lan_quit(void)
{
    if (!s_quit_held || !race_info()->lan)
    {
        return;
    }
    const int lit = (sizeof(QUIT_TEXT) - 1) * s_quit_held / QUIT_FRAMES, y = SCREEN_HEIGHT - QUIT_BOTTOM;
    set_race_port();
    const int x = draw_text((SCREEN_WIDTH - line_width(QUIT_TEXT, QUIT_SIZE)) / 2, y, QUIT_SIZE, QUIT_TEXT, lit,
                            HUD_YELLOW, HUD_ORANGE);
    draw_line(x, y, QUIT_SIZE, QUIT_TEXT + lit, HUD_GRAY_TOP, HUD_GRAY);
}

// In LAN play a kart on this console's screens gets its player's color in the standings instead of P1's or P2's
CALL_HOOK(0x80148928, Race2D__getCharacterClr, character_color_ex)
void character_color_ex(Race2D* const race2d, const int kart, const int side, const int alpha,
                        unsigned char* const fill, unsigned char* const light, unsigned char* const fade)
{
    Race2D__getCharacterClr(race2d, kart, side, alpha, fill, light, fade);
    if (race_info()->lan && (kart == J2DManager__getStatus2Kart(0) || kart == J2DManager__getStatus2Kart(1)))
    {
        const unsigned int color = Race2D__mPlayerNumberColor[kart];
        const int most = fill[0] > fill[1] ? fill[0] : fill[1], pulse = most > fill[2] ? most : fill[2];
        fill[0] = (color >> 24) * pulse / 255;
        fill[1] = (color >> 16 & 0xFF) * pulse / 255;
        fill[2] = (color >> 8 & 0xFF) * pulse / 255;
    }
}

// In NetGateApp::draw
CALL_HOOK(0x801D9DEC, LANEntry__draw, lan_entry_draw_ex)
void lan_entry_draw_ex(LANEntry* const entry, const J2DOrthoGraph* const graf)
{
    if (s_scene.step == SCENE_UP)
    {
        s_scene.scene->vtable->draw(s_scene.scene);
        return;
    }
    LANEntry__draw(entry, graf);
    if (lan_picking)
    {
        draw_picks(entry);
    }
    else
    {
        draw_packs_code(entry);
        lan_menu_draw();
    }
}

static bool s_settings_open STATE;      // SELECT MODE's choices are on the Ultra menu

// SELECT MODE shows the Ultra menu instead, open on its LAN page with SELECT MODE's choices, so every rule is in one
// place. Closing it hands them to the game as SELECT MODE's OK does; the laps come from the menu's Laps row. In
// NetGateApp::calc, where 0 stays on the screen and 1 goes to the LAN title.
CALL_HOOK(0x801D9FBC, LANSelectMode__calc, lan_select_mode_calc_ex)
int lan_select_mode_calc_ex(LANSelectMode* const mode)
{
    if (mode->state != SELECT_MODE_READY)
    {
        s_settings_open = 0;
        return LANSelectMode__calc(mode);
    }
    if (!s_settings_open)
    {
        lan_mode = gLANPlayInfo.mode;
        lan_class = gLANPlayInfo.level;
        lan_coop = gLANPlayInfo.pairs;
        lan_screens = gLANPlayInfo.screens;
        open_lan_settings();
        s_settings_open = 1;
    }
    lan_menu_calc(1);
    lan_screens = lan_coop && lan_screens > 1 ? 1 : lan_screens;   // as SELECT MODE's setDisplayMax
    if (s_open)
    {
        return 0;
    }
    mode->items[ITEM_MODE]->value = lan_mode;
    mode->items[ITEM_LEVEL]->value = lan_class;
    mode->items[ITEM_LAPS]->value = 0;
    mode->items[ITEM_PAIRS]->value = lan_coop;
    mode->items[ITEM_SCREENS]->value = lan_screens;
    LANPlayInfo__saveInfo(&gLANPlayInfo, mode);
    s_settings_open = 0;
    return 1;
}

CALL_HOOK(0x801D9FF4, LANTitle__calc, lan_title_calc_ex)  // START GAME, SELECT MODE, QUIT
int lan_title_calc_ex(LANTitle* const title)
{
    return lan_menu_calc(title->state == TITLE_READY) ? LANTitle__calc(title) : 0;
}

// In NetGateApp::draw
CALL_HOOK(0x801D9DCC, LANSelectMode__draw, lan_select_mode_draw_ex)
void lan_select_mode_draw_ex(LANSelectMode* const mode, const J2DOrthoGraph* const graf)
{
    (void)mode;
    (void)graf;
    if (s_open)
    {
        lan_menu_draw();
    }
}

CALL_HOOK(0x801D9DDC, LANTitle__draw, lan_title_draw_ex)
void lan_title_draw_ex(LANTitle* const title, const J2DOrthoGraph* const graf)
{
    LANTitle__draw(title, graf);
    lan_menu_draw();
}

// Every console has to race by the same rules, or their races drift apart, so they all start from the defaults and
// console 1 changes them for all (SceneLanEntry::start)
CALL_HOOK(0x801729F0, NetGameMgr__start, lan_start_ex)  // its only call
void lan_start_ex(void* const net)
{
    NetGameMgr__start(net);
    reset_rules();
    set_page(0);
    lan_slide_attack = 1;
    lan_slipstream = 1;
    lan_hop = 1;
    lan_tricks = 1;
    lan_hold_items = 1;
    reset_menu(1);
    original_skins();
    s_picks_made = 0;
    s_scene.freeing = 0;                // a heap left from the last session was freed with its NetGateApp
}
