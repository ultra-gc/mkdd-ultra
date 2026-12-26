// The bots.c bots in a Balloon Battle: who they chase, how they steer and when they use an item

#include "test.h"

// gpaKartPad: a bot is a kart whose pad is beyond the console's ports
static KartGamePad s_pads[16];
KartGamePad* gpaKartPad[16];

#include "../src/battle/bots.c"

GeoRabbitMarkSupervisor* GeoRabbitMark__sSupervisor;

// An open stage with a wall in the lower half
static const char* const STAGE[] = {
    "############",
    "#..........#",
    "#..........#",
    "#..........#",
    "#...####...#",
    "#..........#",
    "#..........#",
    "############",
};

// Kart 0 is a player on port 1, the others are bots, on a CPU level where a player's kart counts like any other
static void new_battle(const int karts)
{
    new_race(STAGE, COUNT(STAGE), BALLOON_BATTLE, karts);
    for (int i = 0; i < 16; ++i)
    {
        gpaKartPad[i] = &s_pads[i];
    }
    for (int kart = 0; kart < karts; ++kart)
    {
        s_info.kart_info[kart].drivers[0].pad = gpaKartPad[kart ? BOT_PADS + kart : 0];
    }
    race_cpu_level = 2;
    race_hold_items = 0;
    reset_bots();
}

static float cells(const float n)
{
    return n * STAGE_CELL;
}

static void test_target_by_way()
{
    const Level* const level = &LEVELS[(int)race_cpu_level];

    new_battle(3);
    build_whole_map();
    place_kart(1, cells(6.0f), cells(3.5f), 0.0f);
    place_kart(0, cells(6.0f), cells(5.5f), 0.0f);  // closer in a line, but behind the wall
    place_kart(2, cells(2.0f), cells(2.5f), 0.0f);
    search_from(1);
    CHECK(pick_target(&s_info, 1, &s_bots[1], level) == 2);

    // Another bot chasing a kart makes it count as further away, unless this bot is already chasing it
    new_battle(4);
    build_whole_map();
    place_kart(1, cells(1.5f), cells(1.5f), 0.0f);
    place_kart(2, cells(3.5f), cells(1.5f), 0.0f);
    place_kart(0, cells(1.5f), cells(4.1f), 0.0f);
    place_kart(3, cells(10.5f), cells(6.5f), 0.0f);
    search_from(1);
    CHECK(pick_target(&s_info, 1, &s_bots[1], level) == 2);
    s_bots[3].target = 2;
    CHECK(pick_target(&s_info, 1, &s_bots[1], level) == 0);
    s_bots[1].target = 2;
    CHECK(pick_target(&s_info, 1, &s_bots[1], level) == 2);
}

// The stick X of a pad, from -15 to 15
static int stick_x(const unsigned char* const data)
{
    return (signed char)data[0] >> DATA_STICK_X;
}

static void test_steers_for_its_target()
{
    unsigned char data[2];

    new_battle(2);
    build_whole_map();
    place_kart(1, cells(2.0f), cells(1.5f), 0.0f);
    place_kart(0, cells(4.0f), cells(3.0f), 0.0f);  // ahead of it on its left
    bot_pad(gpaKartPad[BOT_PADS + 1], data);
    CHECK(s_bots[1].target == 0);
    CHECK(stick_x(data) == -BOT_STICK_X);
    CHECK(data[1] & DATA_A);
    place_kart(0, cells(1.0f), cells(3.0f), 0.0f);  // and on its right
    bot_pad(gpaKartPad[BOT_PADS + 1], data);
    CHECK(stick_x(data) == BOT_STICK_X);
    // The player's pad is left unchanged
    data[0] = data[1] = 0x55;
    bot_pad(gpaKartPad[0], data);
    CHECK(data[0] == 0x55 && data[1] == 0x55);
}

static void test_items()
{
    const Level* const level = &LEVELS[(int)race_cpu_level];
    ItemObj item;

    new_battle(3);
    build_whole_map();
    memset(&item, 0, sizeof(item));
    item.state = ITEM_IN_HAND;
    item.kind = GREEN_SHELL;
    s_bots[1].target = 0;
    place_kart(1, cells(2.0f), cells(1.5f), 0.0f);
    place_kart(0, cells(2.0f), cells(3.5f), 0.0f);  // straight ahead
    place_kart(2, cells(10.0f), cells(6.0f), 0.0f);
    CHECK(item_act(&s_info, 1, &item, &s_bots[1], level, 0) == ACT_AHEAD);
    place_kart(1, cells(5.0f), cells(3.0f), 0.0f);
    place_kart(0, cells(5.0f), cells(5.5f), 0.0f);  // ahead, but past the wall
    CHECK(item_act(&s_info, 1, &item, &s_bots[1], level, 0) == ACT_NONE);
    // A banana is dropped behind for a kart chasing it
    item.kind = BANANA;
    place_kart(0, cells(5.0f), cells(2.0f), 0.0f);
    CHECK(item_act(&s_info, 1, &item, &s_bots[1], level, 0) == ACT_BACK);
    // A bob-omb as well, and never ahead
    item.kind = BOB_OMB;
    CHECK(item_act(&s_info, 1, &item, &s_bots[1], level, 0) == ACT_BACK);
    place_kart(1, cells(2.0f), cells(1.5f), 0.0f);
    place_kart(0, cells(2.0f), cells(3.5f), 0.0f);
    CHECK(item_act(&s_info, 1, &item, &s_bots[1], level, 0) == ACT_NONE);
}

int main()
{
    test_target_by_way();
    test_steers_for_its_target();
    test_items();
    return test_end();
}
