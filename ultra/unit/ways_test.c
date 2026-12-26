// The ways.c map: paths around walls, under a bridge, and a map that finds a little ground amid much collision

#include "test.h"

// A wall down the middle with a gap at the top, and lava at the left
static const char* const WALL[] = {
    "############",
    "#..........#",
    "#....#.....#",
    "#.~~.#.....#",
    "#.~~.#.....#",
    "#....#.....#",
    "#....#.....#",
    "############",
};

// The cheapest cost from a cell to every other one, by plain Dijkstra
static void plain_search(unsigned short* const costs, const int start)
{
    static bool done[NAV_NODES];

    for (int i = 0; i < NAV_NODES; ++i)
    {
        costs[i] = NAV_FAR;
        done[i] = 0;
    }
    costs[start] = 0;
    for (;;)
    {
        int node = -1;
        for (int i = 0; i < NAV_NODES; ++i)
        {
            if (!done[i] && costs[i] != NAV_FAR && (node < 0 || costs[i] < costs[node]))
            {
                node = i;
            }
        }
        if (node < 0)
        {
            return;
        }
        done[node] = 1;
        for (int way = 0; way < 8; ++way)
        {
            const int to = bot_map.ways[node] >> way & 1 ? step_to(node, way) : -1;
            if (to >= 0 && costs[node] + bot_map.cost[to] < costs[to])
            {
                costs[to] = costs[node] + bot_map.cost[to];
            }
        }
    }
}

static void test_search_is_cheapest()
{
    static unsigned short plain[NAV_NODES];
    int wrong = 0;

    new_race(WALL, COUNT(WALL), BALLOON_BATTLE, 1);
    place_kart(0, 2.5f * STAGE_CELL, 6.5f * STAGE_CELL, 0.0f);
    build_whole_map();
    search_from(0);
    plain_search(plain, open_node(s_bodies[0].pos[0], 0.0f, s_bodies[0].pos[2]));
    for (int node = 0; node < NAV_NODES; ++node)
    {
        wrong += s_costs[0][node] != plain[node];
    }
    CHECK(wrong == 0);
}

static void test_way_around_a_wall()
{
    const float x = 8.5f * STAGE_CELL, z = 4.5f * STAGE_CELL;  // right across the wall from the kart

    new_race(WALL, COUNT(WALL), BALLOON_BATTLE, 1);
    place_kart(0, 4.5f * STAGE_CELL, 4.5f * STAGE_CELL, 0.0f);
    build_whole_map();
    search_from(0);
    CHECK(reachable(0, x, 0.0f, z));
    CHECK(!straight(s_bodies[0].pos[0], 0.0f, s_bodies[0].pos[2], x, 0.0f, z, 1));
    CHECK(straight(s_bodies[0].pos[0], 0.0f, s_bodies[0].pos[2], s_bodies[0].pos[0], 0.0f, 6.0f * STAGE_CELL, 1));
    CHECK(way_length(0, x, 0.0f, z) > 2.0f * (x - s_bodies[0].pos[0]));
    // The only way there is through the gap
    const int gap = map_cell(5.5f * STAGE_CELL, 1.5f * STAGE_CELL);
    CHECK(gap >= 0 && s_costs[0][gap] < s_costs[0][open_node(x, 0.0f, z)]);
    // No diagonal step cuts the corner of a wall: both cells beside it are open
    int cuts = 0;
    for (int cell = 0; cell < bot_map.width * bot_map.depth; ++cell)
    {
        for (int way = 4; way < 8; ++way)
        {
            const int beside = cell + STEPS[way][0], ahead = cell + STEPS[way][1] * bot_map.width;
            cuts += bot_map.ways[cell] >> way & 1 && (!bot_map.cost[beside] || !bot_map.cost[ahead]);
        }
    }
    CHECK(cuts == 0);
    // Lava costs more to drive past than open ground
    CHECK(bot_map.cost[map_cell(2.0f * STAGE_CELL, 5.5f * STAGE_CELL)] == NAV_DROP);
    CHECK(bot_map.cost[map_cell(8.5f * STAGE_CELL, 4.5f * STAGE_CELL)] == NAV_OPEN);
}

static void test_closed_room()
{
    static const char* const ROOM[] = {
        "##########",
        "#........#",
        "#.######.#",
        "#.#....#.#",
        "#.######.#",
        "#........#",
        "##########",
    };
    const float x = 5.0f * STAGE_CELL, z = 3.5f * STAGE_CELL;

    new_race(ROOM, COUNT(ROOM), BALLOON_BATTLE, 1);
    place_kart(0, 1.5f * STAGE_CELL, 1.5f * STAGE_CELL, 0.0f);
    build_whole_map();
    search_from(0);
    CHECK(!reachable(0, x, 0.0f, z));
    CHECK(reachable(0, 8.5f * STAGE_CELL, 0.0f, 5.5f * STAGE_CELL));
}

// A bridge without a ramp: a kart passes under it but can't get on it
static void test_under_a_bridge()
{
    static const char* const BRIDGE[] = {
        "##########",
        "#........#",
        "#BBBBBBBB#",
        "#........#",
        "##########",
    };
    const float x = 5.55f * STAGE_CELL, z = 2.55f * STAGE_CELL;  // off the corner of the map cells

    new_race(BRIDGE, COUNT(BRIDGE), BALLOON_BATTLE, 1);
    place_kart(0, 1.5f * STAGE_CELL, 1.5f * STAGE_CELL, 0.0f);
    build_whole_map();
    search_from(0);
    CHECK(bot_map.height[map_cell(x, z)] == (short)STAGE_BRIDGE);
    CHECK(bot_map.height[NAV_CELLS + map_cell(x, z)] == 0);
    CHECK(reachable(0, x, 0.0f, 3.5f * STAGE_CELL));
    CHECK(reachable(0, x, 0.0f, z));
    CHECK(!reachable(0, x, STAGE_BRIDGE, z));
    CHECK(straight(1.5f * STAGE_CELL, 0.0f, 1.5f * STAGE_CELL, 1.5f * STAGE_CELL, 0.0f, 3.5f * STAGE_CELL, 1));
    CHECK(!straight(1.5f * STAGE_CELL, 0.0f, 1.5f * STAGE_CELL, x, STAGE_BRIDGE, z, 1));
    // The nearest reachable point to a kart on the bridge: under it
    const int near = nearest_reached(0, x, STAGE_BRIDGE, z);
    CHECK(near >= NAV_CELLS && near % NAV_CELLS == map_cell(x, z));
    // Under the bridge the ground continues; off the bridge is an edge
    CHECK(on_ground(x, 0.0f, 1.5f * STAGE_CELL, x, 3.5f * STAGE_CELL));
    CHECK(!on_ground(x, STAGE_BRIDGE, z, x, 3.5f * STAGE_CELL));
}

// Ground only in a corner of the collision, as on a stage with much more around it: the map covers just that ground
static void test_map_over_the_ground()
{
    static const char* const ISLAND[] = {
        "                              ",
        "                              ",
        "                              ",
        "                              ",
        "                    ......    ",
        "                    ......    ",
        "                    ......    ",
        "                    ......    ",
    };

    const float survey = 30.0f * STAGE_CELL / NAV_SURVEY;   // one survey cell, the most margin the map keeps around it

    new_race(ISLAND, COUNT(ISLAND), BALLOON_BATTLE, 1);
    build_whole_map();
    CHECK(bot_map.x >= 20.0f * STAGE_CELL - 2.0f * survey && bot_map.x <= 20.0f * STAGE_CELL);
    CHECK(bot_map.x + bot_map.width * bot_map.cell >= 26.0f * STAGE_CELL);
    CHECK(bot_map.x + bot_map.width * bot_map.cell <= 26.0f * STAGE_CELL + 2.0f * survey);
    CHECK(bot_map.cell < STAGE_CELL / 10.0f);
}

int main()
{
    test_search_is_cheapest();
    test_way_around_a_wall();
    test_closed_room();
    test_map_over_the_ground();
    test_under_a_bridge();
    return test_end();
}
