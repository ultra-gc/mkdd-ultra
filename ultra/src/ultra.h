#ifndef ULTRA_H
#define ULTRA_H

// Included by every part of ultra.c. Declares the game, the Ultra menu's choices and the values locked in for a race.

#include "game.h"

// Stops on the crash screen with the file and line, only in a debug build (GECKOKIT_DEBUG=1 ultra.sh build)
#ifdef GECKOKIT_DEBUG
#define ULTRA_ASSERT(check) ((check) ? (void)0 : JUTException__panic_f(__FILE__, __LINE__, "%s", #check))
#else
#define ULTRA_ASSERT(check) ((void)sizeof(check))
#endif

#define MODE_BALLOON_RACE 1      // the game modes, the menu's first row
#define MODE_KNOCKOUT 2
#define MODE_ITEM_ROULETTE 3
#define MODE_COUNTDOWN 4
#define MODE_SHELL_SHOCK 5
#define MODE_BOBOMB_TAG 6
#define MODE_ACCELERATE 7

// Each menu row (menu.c) applies in a set of RaceInfo::mRaceMode values
#define IN(mode) (1 << (mode))
#define RACES (IN(GRAND_PRIX) | IN(VERSUS_RACE))
#define BATTLES (IN(BALLOON_BATTLE) | IN(BOMB_BATTLE) | IN(ESCAPE_BATTLE))
#define BALLOON_RACE (1 << 16)  // our own bit for a race in the balloon race mode
#define ANYWHERE (-1)           // also used when no race is set up yet, as on the title screen

// The menu choices. They're in .data (STATE) and not static, so the asm in the parts can reach them.
char rule_game_mode STATE;
char rule_all_specials STATE;
char rule_no_triple_shells STATE;
char rule_double_items STATE;
char rule_item_boxes STATE;
char rule_box_refill STATE;
char rule_random_karts STATE;
char rule_no_blue_shells STATE;
char rule_bumper STATE;
char rule_fragile STATE;
char rule_grip STATE;
char rule_gravity STATE;
char rule_easy_mini_turbos STATE;
char rule_laps STATE;
static const short LAP_COUNTS[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 15, 20, 25, 30, 50};
char rule_race_balloons STATE;
char rule_mirror STATE;
char rule_balloons STATE;
char rule_vs_cpus STATE;
char rule_battle_cpus STATE;
char rule_battle_cpu_level STATE;
char rule_battle_class STATE;
char rule_cpu_level STATE;
char rule_cpu_characters STATE;
char rule_underdog STATE;
char rule_bomb_karts STATE;
char rule_teams STATE;
// Menu settings with their defaults, saved by save.c
char setting_widescreen STATE;
char setting_kart_stats STATE = 1;
char setting_duplicate_characters STATE = 1;
char setting_slide_attack STATE = 1;
char setting_look_back STATE = 1;
char setting_slipstream STATE = 1;
char setting_hop STATE = 1;
char setting_tricks STATE = 1;
char setting_hold_items STATE = 1;
char setting_race_results STATE = 1;
// LAN play's copy of the race settings. Console 1 sets them (lan.c) and they aren't saved.
char lan_slide_attack STATE;
char lan_slipstream STATE;
char lan_hop STATE;
char lan_tricks STATE;
char lan_hold_items STATE;
char lan_mode STATE;                    // SELECT MODE's choices, which the Ultra menu shows in its place
char lan_class STATE;
char lan_coop STATE;
char lan_screens STATE;
char lan_scene STATE;                   // the game's course or stage select is up in LAN play (lan.c)
char lan_place STATE;                   // where on its page it picked, which every console loads (lan_course_ex)
short lan_custom STATE;                 // the custom course in that place then, or -1
unsigned int lan_random STATE;          // the same on every console, for LAN play's random picks
// The choices race_start_ex locks in for this race. Outside a race the factors are 1.
char race_bumper STATE;
char race_fragile STATE;
float race_grip STATE = 1.0f;
float race_gravity STATE = 1.0f;
bool race_easy_mini_turbos STATE;
bool race_200cc STATE;
char race_game_mode STATE;
char race_balloons STATE = 3;
char race_underdog STATE;
bool race_slide_attack STATE;
bool race_slipstream STATE;
bool race_hop STATE;
bool race_tricks STATE;
bool race_hold_items STATE;
bool race_results STATE;
bool race_bomb_karts STATE;
char race_cpu_level STATE;
signed char race_item_boxes STATE = -1;   // a value of ITEM_KINDS (items.c)
bool race_no_blue_shells STATE;
bool race_double_items STATE;
char race_box_refill STATE;               // an index into REFILLS, 0 for the game's own time (items.c)
bool race_no_triple_shells STATE;
bool race_all_specials STATE;
bool race_look_back STATE;

// From 0 up to count (exclusive)
static int random_below(unsigned int* const random, const int count)
{
    *random = *random * 1103515245 + 12345;
    return (*random >> 16) % count;
}

// A roulette's random on the cup and stage select, the same on every console in LAN play
static unsigned int roulette_random(void)
{
    return lan_scene ? (unsigned int)random_below(&lan_random, 0x10000) : (unsigned int)OSGetTime();
}

// Newton's method, starting from a guess that halves the float's exponent
static float square_root(const float x)
{
    if (x <= 0.0f)
    {
        return 0.0f;
    }
    union
    {
        float f;
        unsigned int i;
    } guess = {x};
    guess.i = 0x1FBD1DF5 + (guess.i >> 1);
    float root = guess.f;
    for (int i = 0; i < 4; ++i)
    {
        root = 0.5f * (root + x / root);
    }
    return root;
}

// Accurate to a few ten-thousandths, which is enough to turn a kart on screen
static float sine(float degrees)
{
    while (degrees > 180.0f)
    {
        degrees -= 360.0f;
    }
    while (degrees < -180.0f)
    {
        degrees += 360.0f;
    }
    if (degrees > 90.0f || degrees < -90.0f)
    {
        degrees = (degrees > 0.0f ? 180.0f : -180.0f) - degrees;
    }
    const float x = degrees * 0.01745329f, x2 = x * x;
    return x * (1.0f - x2 / 6.0f * (1.0f - x2 / 20.0f * (1.0f - x2 / 42.0f)));
}

#endif
