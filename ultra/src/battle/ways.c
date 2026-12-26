// Builds the battle stage map for the bots while the karts wait at the start. It's a grid of ground heights in two
// layers, the top and what a bridge or floor hides. Every frame one kart gets a route search over it, with costs higher
// near walls and edges so routes keep to the middle. See docs/battle.md.

// CrsGround::mAttribute of walls (2, 6 and 0x12) and of ground where Lakitu brings a kart back (5, 10, 14 to 17)
#define WALL_GROUNDS 0x40044
#define DEAD_GROUNDS 0x3C420
#define NAV_SURVEY 40                   // cells along the collision's longer side for the first ground survey,
#define NAV_SIDE 80                     // and map cells along the longer side of the ground found
#define NAV_CELLS (NAV_SIDE * NAV_SIDE)
#define NAV_LAYERS 2                    // the top of a cell, and what lies under it
#define NAV_NODES (NAV_LAYERS * NAV_CELLS)
#define NAV_ABOVE 1500.0f               // it probes for ground from this high above the karts' start
#define NAV_HIGHER 1000.0f              // and this much higher where that finds nothing, for a slope continuing upward
#define NAV_UNDER 300.0f                // and for what's under a top from this far below it (the game accepts ground
                                        // up to 100 above the probe point, Course::sGndThickness)
#define NAV_STEP 160.0f                 // the most the ground may differ between neighboring cells from what the
                                        // slopes of the two predict
#define NAV_CLIMB 0.75f                 // the ground slope over a cell, at most this many cells either way
#define NAV_LEVEL 320.0f                // a point this far above or below a node is on another layer
#define NAV_WALL 0.55f                  // a wall this many cells from a cell's center blocks it,
#define NAV_WALL_UP 60.0f               // at the height of a kart's middle above the ground
#define NAV_NONE -32768                 // a cell without ground,
#define NAV_WALLED -32767               // and one with a wall
#define NAV_HIGHEST 32766.0f
#define NAV_BUILD 96                    // cells it looks at per frame,
#define NAV_LINK 512                    // and nodes it links per frame
#define NAV_OPEN 2                      // the cost of driving into a cell,
#define NAV_EDGE 5                      // into one beside a wall,
#define NAV_DROP 7                      // and into one this close to an edge a kart falls off
#define NAV_DROP_NEAR 450.0f
#define NAV_BUCKETS 8                   // more than the highest cost
#define NAV_FAR 0xFFFF                  // no route there
#define NAV_END 0xFFFF
#define NAV_AHEAD 12                    // cells along the route among which it looks for the farthest visible one
#define NAV_HALF_WIDTH 80.0f            // of a kart, for line of sight
#define NAV_COSTS (NAV_NODES * 2)       // bytes of a kart's route costs
#define NAV_HEAP_KEEP 0x20000           // of the race heap left to the game

// A node is one layer of a cell, numbered layer * NAV_CELLS + cell, so a top layer node equals its cell
typedef struct
{
    float x, z, cell, top;              // map origin, cell size, the height it probes from
    short width, depth, built, linked;
    bool surveyed;
    short ground[4];                    // in the survey: the first column and row with ground, and the last
    int offsets[8];                     // cell index offset of each step in STEPS
    short height[NAV_NODES];            // ground height of the node, NAV_NONE for none
    signed char slope[NAV_NODES][2];    // how the ground rises over a cell in x and in z, in 64ths of a cell
    unsigned char ways[NAV_NODES];      // a bit per step of STEPS a kart can take from the node (step_to)
    unsigned char under[NAV_NODES];     // and a bit per step that goes to the layer under the top
    unsigned char cost[NAV_NODES];      // cost of driving into the node, 0 where a kart can't be
} Map;

Map bot_map STATE;                      // not static, so dolphin_test.py --dump finds it (research/botmap.py)
static unsigned short* s_costs[BATTLE_KARTS] STATE;    // per kart that searches, its route cost to every node
static bool s_searched[BATTLE_KARTS] STATE;
static unsigned short s_next[NAV_NODES] STATE;                 // the next node with the same cost in a search
// A step to each side and diagonal, each followed by its opposite
static const signed char STEPS[8][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {-1, -1}, {1, -1}, {-1, 1}};
static const signed char WAY_OF[3][3] = {{5, 3, 6}, {1, -1, 0}, {7, 2, 4}};   // the step by row and column, + 1

// The cost maps were in the last race's heap
static void forget_costs()
{
    for (int i = 0; i < BATTLE_KARTS; ++i)
    {
        s_costs[i] = 0;
    }
}

// The kart's route costs, allocated in the race heap at its first search, since eight would crowd our section. 0 when
// the heap is too full, and the kart then heads straight for things.
static unsigned short* costs_of(const int kart)
{
    void* const heap = race_mgr()->heap;
    if (!s_costs[kart] && JKRHeap__getFreeSize(heap) > NAV_COSTS + NAV_HEAP_KEEP)
    {
        s_costs[kart] = operator_new(NAV_COSTS, heap, 32);
    }
    return s_costs[kart];
}

static void reset_map()
{
    for (int i = 0; i < BATTLE_KARTS; ++i)
    {
        s_searched[i] = 0;
    }
    bot_map.built = bot_map.linked = 0;
    bot_map.width = 0;
    bot_map.surveyed = 0;
}

struct Course
{
    union
    {
        FIELD(0x4DC, const CrsData*, crs_data);     // mCrsData
    };
};

// The collision grid
struct SColHeader
{
    union
    {
        FIELD(0x04, unsigned short, cells[2]);      // xGridNum and zGridNum
        FIELD(0x08, int, start[2]);                 // xStart and zStart
        FIELD(0x10, unsigned int, cell[2]);         // xSize and zSize, of a cell
    };
};

static const CrsData* crs_data()
{
    return race_mgr()->course->crs_data;
}

static const float* kart_pos(const int kart)
{
    return kart_body(kart)->pos;
}

static signed char slope_of(const float along, const float up)
{
    const float slope = along / (up > 0.01f ? up : 0.01f);
    return (signed char)((slope > NAV_CLIMB ? NAV_CLIMB : slope < -NAV_CLIMB ? -NAV_CLIMB : slope) * 64.0f);
}

// The ground at a cell's center, probed downward. With walls also NAV_WALLED near a wall, which a probe from above
// doesn't see when it has no top. found gets whatever was hit, for the probe below it.
static short ground_height(const float x, const float z, const float from, const bool walls, signed char* const slope,
                           float* const found)
{
    CrsGround ground;
    const float above[3] = {x, from, z};
    CrsGround__CrsGround(&ground, 0);
    CrsGround__search(&ground, above);
    const unsigned int attribute = ground.attribute;
    const float height = ground.height;
    *found = attribute == NO_GROUND ? NAV_NONE : height;
    if (attribute == NO_GROUND || (attribute < 32 && DEAD_GROUNDS >> attribute & 1))
    {
        return NAV_NONE;
    }
    if (attribute < 32 && WALL_GROUNDS >> attribute & 1)
    {
        return NAV_WALLED;
    }
    const float kart[3] = {x, height + NAV_WALL_UP, z};
    if (walls)
    {
        CrsGround__searchWall(&ground, kart, kart, NAV_WALL * bot_map.cell, 0);
    }
    if (walls && ground.depth >= 0.0f)
    {
        return NAV_WALLED;
    }
    // The ground rises against the lean of its normal
    slope[0] = slope_of(-ground.normal[0], ground.normal[1]);
    slope[1] = slope_of(-ground.normal[2], ground.normal[1]);
    return (short)(height > NAV_HIGHEST ? NAV_HIGHEST : height < -NAV_HIGHEST ? -NAV_HIGHEST : height);
}

// How far a node's ground is from where both slopes predict it, so a route goes up a ramp but not onto its side
static float step_off(const int from, const int to, const int way)
{
    const int dx = STEPS[way][0], dz = STEPS[way][1];
    const int rise = bot_map.slope[from][0] * dx + bot_map.slope[from][1] * dz + bot_map.slope[to][0] * dx +
                     bot_map.slope[to][1] * dz;
    const float off = bot_map.height[to] - bot_map.height[from] - rise * bot_map.cell / 128.0f;
    return off < 0.0f ? -off : off;
}

static float node_height(const int node)
{
    return (float)bot_map.height[node];
}

static float height_from(const int node, const float y)
{
    const float apart = node_height(node) - y;
    return apart < 0.0f ? -apart : apart;
}

// The cell's node nearest in height that a kart can be on, or -1
static int node_at(const int cell, const float y)
{
    int best = -1;
    for (int layer = 0; layer < NAV_LAYERS; ++layer)
    {
        const int node = layer * NAV_CELLS + cell;
        if (bot_map.height[node] > NAV_WALLED && (best < 0 || height_from(node, y) < height_from(best, y)))
        {
            best = node;
        }
    }
    return best;
}

// The neighboring node on the layer that fits the step best, or -1
static int step_to(const int node, const int way)
{
    const int cell = node % NAV_CELLS;
    const int column = cell % bot_map.width + STEPS[way][0], row = cell / bot_map.width + STEPS[way][1];
    int best = -1;
    float best_off = NAV_STEP;
    if (column < 0 || row < 0 || column >= bot_map.width || row >= bot_map.depth)
    {
        return -1;
    }
    for (int layer = 0; layer < NAV_LAYERS; ++layer)
    {
        const int to = layer * NAV_CELLS + cell + bot_map.offsets[way];
        const float off = bot_map.height[to] > NAV_WALLED ? step_off(node, to, way) : NAV_STEP;
        if (off < best_off)
        {
            best = to;
            best_off = off;
        }
    }
    return best;
}

// A diagonal may not cut a corner
static bool can_step(const int node, const int way)
{
    if (way >= 4 && (step_to(node, STEPS[way][0] > 0 ? 0 : 1) < 0 || step_to(node, STEPS[way][1] > 0 ? 2 : 3) < 0))
    {
        return 0;
    }
    return step_to(node, way) >= 0;
}

// step_to as stored in the map, for the searches every frame
static int step(const int node, const int way)
{
    if (!(bot_map.ways[node] >> way & 1))
    {
        return -1;
    }
    return node % NAV_CELLS + bot_map.offsets[way] + (bot_map.under[node] >> way & 1) * NAV_CELLS;
}

// Further down than any ramp goes in a cell
static float ledge()
{
    return NAV_STEP + NAV_CLIMB * bot_map.cell;
}

// Whether the map has ground under the cell's top. Without it, a kart far below the top (under a bridge over a pit) is
// on ground the map doesn't have.
static bool under_known(const int cell)
{
    return bot_map.height[NAV_CELLS + cell] != NAV_NONE;
}

// A drop is a cell without ground, the map's edge, or ground a ledge below (the pit beside N64 Block Fort's ring)
static bool near_drop(const int node)
{
    const int near = (int)(NAV_DROP_NEAR / bot_map.cell + 0.5f);
    const int column = node % NAV_CELLS % bot_map.width, row = node % NAV_CELLS / bot_map.width;
    for (int z = row - near; z <= row + near; ++z)
    {
        for (int x = column - near; x <= column + near; ++x)
        {
            if (x < 0 || z < 0 || x >= bot_map.width || z >= bot_map.depth ||
                bot_map.height[z * bot_map.width + x] == NAV_NONE)
            {
                return 1;
            }
            const int at = node_at(z * bot_map.width + x, node_height(node));
            const float apart = at < 0 ? 0.0f : height_from(at, node_height(node));
            if (apart > ledge() && (bot_map.height[at] < bot_map.height[node] || !under_known(at % NAV_CELLS)))
            {
                return 1;
            }
        }
    }
    return 0;
}

static void place_map(const float x, const float z, const float width, const float depth, const int side)
{
    bot_map.x = x;
    bot_map.z = z;
    bot_map.cell = (width > depth ? width : depth) / side;
    bot_map.width = (short)(width / bot_map.cell + 0.999f);
    bot_map.depth = (short)(depth / bot_map.cell + 0.999f);
    for (int way = 0; way < 8; ++way)
    {
        bot_map.offsets[way] = STEPS[way][0] + STEPS[way][1] * bot_map.width;
    }
}

// Builds a few cells per frame. First it surveys the area with ground, since a stage can have far more collision around
// it (N64 Big Donut, lava). Then it probes both layers over that area, then links the steps from each node and sets
// their cost.
static void build_map(const float start_height)
{
    if (!bot_map.width)
    {
        const SColHeader* const col = crs_data()->collision;
        place_map((float)col->start[0], (float)col->start[1], (float)col->cells[0] * col->cell[0],
                  (float)col->cells[1] * col->cell[1], NAV_SURVEY);
        bot_map.top = start_height + NAV_ABOVE;
        bot_map.ground[0] = bot_map.width;
        bot_map.ground[1] = bot_map.depth;
        bot_map.ground[2] = bot_map.ground[3] = -1;
    }
    const int cells = bot_map.width * bot_map.depth;
    const int looks = bot_map.surveyed ? NAV_LAYERS * cells : cells;
    for (int n = 0; n < NAV_BUILD && bot_map.built < looks; ++n, ++bot_map.built)
    {
        const int cell = bot_map.built % cells, column = cell % bot_map.width, row = cell / bot_map.width;
        const int node = bot_map.built < cells ? cell : NAV_CELLS + cell;
        const float x = bot_map.x + (column + 0.5f) * bot_map.cell, z = bot_map.z + (row + 0.5f) * bot_map.cell;
        signed char slope[2] = {0, 0};
        float found;
        if (node >= NAV_CELLS && bot_map.height[node] == NAV_NONE)
        {
            bot_map.slope[node][0] = bot_map.slope[node][1] = 0;
            continue;
        }
        const float from = node < NAV_CELLS ? bot_map.top : bot_map.height[node] - NAV_UNDER;
        short height = ground_height(x, z, from, bot_map.surveyed, slope, &found);
        if (node < NAV_CELLS && found == NAV_NONE)
        {
            height = ground_height(x, z, from + NAV_HIGHER, bot_map.surveyed, slope, &found);
        }
        if (bot_map.surveyed)
        {
            bot_map.height[node] = height;
            bot_map.slope[node][0] = slope[0];
            bot_map.slope[node][1] = slope[1];
            if (node < NAV_CELLS)
            {
                const float kept = found > NAV_HIGHEST ? NAV_HIGHEST : found < -NAV_HIGHEST ? NAV_NONE : found;
                bot_map.height[NAV_CELLS + cell] = (short)kept;
            }
        }
        else if (height != NAV_NONE)
        {
            bot_map.ground[0] = column < bot_map.ground[0] ? column : bot_map.ground[0];
            bot_map.ground[1] = row < bot_map.ground[1] ? row : bot_map.ground[1];
            bot_map.ground[2] = column > bot_map.ground[2] ? column : bot_map.ground[2];
            bot_map.ground[3] = row > bot_map.ground[3] ? row : bot_map.ground[3];
        }
    }
    if (!bot_map.surveyed && bot_map.built == cells)
    {
        if (bot_map.ground[2] < 0)
        {
            bot_map.ground[0] = bot_map.ground[1] = 0;
            bot_map.ground[2] = bot_map.width - 1;
            bot_map.ground[3] = bot_map.depth - 1;
        }
        const int x0 = bot_map.ground[0] > 0 ? bot_map.ground[0] - 1 : 0;
        const int z0 = bot_map.ground[1] > 0 ? bot_map.ground[1] - 1 : 0;
        const int x1 = bot_map.ground[2] + 1 < bot_map.width ? bot_map.ground[2] + 2 : bot_map.width;
        const int z1 = bot_map.ground[3] + 1 < bot_map.depth ? bot_map.ground[3] + 2 : bot_map.depth;
        place_map(bot_map.x + x0 * bot_map.cell, bot_map.z + z0 * bot_map.cell, (x1 - x0) * bot_map.cell,
                  (z1 - z0) * bot_map.cell, NAV_SIDE);
        bot_map.surveyed = 1;
        bot_map.built = 0;
        return;
    }
    const int nodes = NAV_LAYERS * cells;
    for (int n = 0; n < NAV_LINK && bot_map.built == looks && bot_map.linked < nodes; ++n, ++bot_map.linked)
    {
        const int cell = bot_map.linked % cells, node = bot_map.linked / cells * NAV_CELLS + cell;
        unsigned char ways = 0, under = 0;
        for (int way = 0; way < 8; ++way)
        {
            const bool can = can_step(node, way);
            ways |= can << way;
            under |= (can && step_to(node, way) >= NAV_CELLS) << way;
        }
        bot_map.ways[node] = ways;
        bot_map.under[node] = under;
        const bool open = bot_map.height[node] > NAV_WALLED;
        bot_map.cost[node] = !open ? 0 : near_drop(node) ? NAV_DROP : ways == 0xFF ? NAV_OPEN : NAV_EDGE;
    }
}

static bool map_done()
{
    return bot_map.width && bot_map.linked == NAV_LAYERS * bot_map.width * bot_map.depth;
}

static int map_cell(const float x, const float z)
{
    const int column = (int)((x - bot_map.x) / bot_map.cell), row = (int)((z - bot_map.z) / bot_map.cell);
    const bool off = x < bot_map.x || z < bot_map.z || column >= bot_map.width || row >= bot_map.depth;
    return off ? -1 : row * bot_map.width + column;
}

// The node of a point, or near a wall the neighboring node nearest in height, so a kart in N64 Block Fort's pit isn't
// placed on the ring above it
static int open_node(const float x, const float y, const float z)
{
    const int cell = map_cell(x, z);
    if (cell < 0)
    {
        return -1;
    }
    const int node = node_at(cell, y);
    int best = -1;
    for (int way = 0; way < 8 && node < 0; ++way)
    {
        const int column = cell % bot_map.width + STEPS[way][0], row = cell / bot_map.width + STEPS[way][1];
        if (column >= 0 && row >= 0 && column < bot_map.width && row < bot_map.depth)
        {
            const int beside = node_at(cell + bot_map.offsets[way], y);
            best = beside >= 0 && (best < 0 || height_from(beside, y) < height_from(best, y)) ? beside : best;
        }
    }
    return node >= 0 ? node : best;
}

static void node_middle(const int node, float* const point)
{
    const int cell = node % NAV_CELLS;
    point[0] = bot_map.x + (cell % bot_map.width + 0.5f) * bot_map.cell;
    point[1] = bot_map.z + (cell / bot_map.width + 0.5f) * bot_map.cell;
}

// The route cost from a node to every other node (Dial's algorithm)
static void search_map(unsigned short* const costs, const int start)
{
    unsigned short first[NAV_BUCKETS];
    int left = 1;

    for (int i = 0; i < NAV_NODES; ++i)
    {
        costs[i] = NAV_FAR;
    }
    for (int i = 0; i < NAV_BUCKETS; ++i)
    {
        first[i] = NAV_END;
    }
    ULTRA_ASSERT(start >= 0 && start < NAV_NODES && start % NAV_CELLS < bot_map.width * bot_map.depth);
    costs[start] = 0;
    s_next[start] = NAV_END;
    first[0] = start;
    for (int cost = 0; left; ++cost)
    {
        unsigned short* const bucket = &first[cost % NAV_BUCKETS];
        while (*bucket != NAV_END)
        {
            const int node = *bucket;
            *bucket = s_next[node];
            --left;
            for (int way = 0; way < 8; ++way)
            {
                const int to = step(node, way);
                const int at = cost + (to >= 0 ? bot_map.cost[to] : 0);
                // A route longer than the costs can hold (over 9000 nodes of 7) stays unreachable
                if (to >= 0 && costs[to] == NAV_FAR && at < NAV_FAR)
                {
                    ULTRA_ASSERT(bot_map.cost[to] > 0 && bot_map.cost[to] < NAV_BUCKETS);  // or buckets would mix
                    costs[to] = at;
                    s_next[to] = first[at % NAV_BUCKETS];
                    first[at % NAV_BUCKETS] = to;
                    ++left;
                }
            }
        }
    }
}

// The route back to the search's start, its last NAV_AHEAD nodes in near as a ring buffer. Returns its length.
static int way_back(const unsigned short* const costs, int node, short* const near)
{
    const int cells = bot_map.width * bot_map.depth;
    int length = 0;

    while (costs[node] && length < NAV_LAYERS * cells)
    {
        int from = -1;
        near[length++ % NAV_AHEAD] = (short)node;
        for (int way = 0; way < 8; ++way)
        {
            const int cell = node % NAV_CELLS - bot_map.offsets[way];
            for (int layer = 0; cell >= 0 && cell < cells && layer < NAV_LAYERS; ++layer)
            {
                const int back = layer * NAV_CELLS + cell;
                if (step(back, way) == node && costs[back] < costs[node] && (from < 0 || costs[back] < costs[from]))
                {
                    from = back;
                }
            }
        }
        if (from < 0)
        {
            break;
        }
        node = from;
    }
    return length;
}

// Whether a kart can drive straight there, node to node, ending on the point's layer. With sides it also checks its
// width.
static bool straight(const float x0, const float y0, const float z0, const float x1, const float y1, const float z1,
                     const bool sides)
{
    if (!map_done())
    {
        return 1;
    }
    const float dx = (x1 - x0) / bot_map.cell, dz = (z1 - z0) / bot_map.cell;
    const float length = square_root(dx * dx + dz * dz);
    const int steps = (int)(2.0f * length) + 1;
    const float half = NAV_HALF_WIDTH / bot_map.cell / (length > 0.01f ? length : 1.0f);

    for (int line = sides ? -1 : 0; line <= (sides ? 1 : 0); ++line)
    {
        const float x = (x0 - bot_map.x) / bot_map.cell - dz * half * line;
        const float z = (z0 - bot_map.z) / bot_map.cell + dx * half * line;
        int last = -1;
        for (int i = line ? 1 : 0; i <= (line ? steps - 1 : steps); ++i)
        {
            const float cx = x + dx * i / steps, cz = z + dz * i / steps;
            if (cx < 0.0f || cz < 0.0f || cx >= bot_map.width || cz >= bot_map.depth)
            {
                return 0;
            }
            const int column = (int)cx, row = (int)cz, cell = row * bot_map.width + column;
            if (last < 0)
            {
                last = node_at(cell, y0);
            }
            else if (cell != last % NAV_CELLS)
            {
                const int from = last % NAV_CELLS;
                const int way = WAY_OF[row - from / bot_map.width + 1][column - from % bot_map.width + 1];
                last = way >= 0 ? step(last, way) : -1;
            }
            if (last < 0)
            {
                return 0;
            }
        }
        const float level = last < 0 ? 0.0f : node_height(last) - y1;  // a side line of a short route has no sample
        if (level > NAV_LEVEL || level < -NAV_LEVEL)
        {
            return 0;
        }
    }
    return 1;
}

// No edge to fall off on the way, ignoring walls
static bool on_ground(const float x0, const float y0, const float z0, const float x1, const float z1)
{
    if (!map_done())
    {
        return 1;
    }
    const float dx = x1 - x0, dz = z1 - z0;
    const int steps = (int)(2.0f * square_root(dx * dx + dz * dz) / bot_map.cell) + 1;
    float y = y0;
    for (int i = 1; i <= steps; ++i)
    {
        const int cell = map_cell(x0 + dx * i / steps, z0 + dz * i / steps);
        if (cell < 0 || bot_map.height[cell] == NAV_NONE)
        {
            return 0;
        }
        const int node = node_at(cell, y);
        const float apart = node < 0 ? 0.0f : height_from(node, y);
        if (apart > ledge() && (node_height(node) < y || !under_known(cell)))
        {
            return 0;
        }
        y = node >= 0 ? node_height(node) : y;
    }
    return 1;
}

// Every point counts as reachable before the kart's first search
static bool reachable(const int kart, const float x, const float y, const float z)
{
    const int node = open_node(x, y, z);
    return !s_searched[kart] || (node >= 0 && s_costs[kart][node] != NAV_FAR);
}

// The nearest node the kart's last search reached, height counting one and a half times
static int nearest_reached(const int kart, const float x, const float y, const float z)
{
    const int cells = bot_map.width * bot_map.depth;
    int best = -1;
    float best_away = 0.0f;

    for (int node = 0; node < NAV_NODES; ++node)
    {
        float point[2];
        if (node % NAV_CELLS >= cells || s_costs[kart][node] == NAV_FAR)
        {
            continue;
        }
        node_middle(node, point);
        const float dx = point[0] - x, dz = point[1] - z, dy = node_height(node) - y;
        const float away = dx * dx + dz * dz + 1.5f * dy * dy;
        if (best < 0 || away < best_away)
        {
            best = node;
            best_away = away;
        }
    }
    return best;
}

// Room ahead along the kart's velocity for this many frames
static bool room(const int kart, const float frames, const bool walls)
{
    const float* const pos = kart_pos(kart);
    const float* const vel = kart_body(kart)->vel;
    const float x = pos[0] + vel[0] * frames, z = pos[2] + vel[2] * frames;
    return walls ? straight(pos[0], pos[1], pos[2], x, pos[1], z, 1) : on_ground(pos[0], pos[1], pos[2], x, z);
}

// Route length by the kart's last search, or four times the straight line where it found no route
static float way_length(const int kart, const float x, const float y, const float z)
{
    const float* const pos = kart_pos(kart);
    const float dx = x - pos[0], dz = z - pos[2];
    const float line = square_root(dx * dx + dz * dz);

    if (!s_searched[kart])
    {
        return line;
    }
    const int node = open_node(x, y, z);
    const unsigned int cost = node < 0 ? NAV_FAR : s_costs[kart][node];
    return cost == NAV_FAR ? 4.0f * line : (float)cost / NAV_OPEN * bot_map.cell;
}
