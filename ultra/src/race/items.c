// The item rules: what the item boxes give and how soon they come back, double items and specials for all.

static const char* const ITEMS[] = {"normal", "frantic", "shells only", "none", "bananas", "green shells",
                                    "red shells", "blue shells", "mushrooms", "stars", "lightning", "bob-ombs",
                                    "golden mushrooms", "bowser shells", "chain chomps", "eggs", "hearts",
                                    "giant bananas", "fake item boxes"};
#define FRANTIC -2                      // a strong item at random
#define SHELLS -3                       // a green or a red shell at random
#define NO_ITEMS -4                     // no roulette at all (no_items)
#define BOX_SPECIAL 20                  // the item that stands for the character's special
static const signed char ITEM_KINDS[] = {-1, FRANTIC, SHELLS, NO_ITEMS, BANANA, GREEN_SHELL, RED_SHELL, SPINY,
                                         MUSHROOM, STAR, LIGHTNING, BOB_OMB, GOLDEN_MUSHROOM, BOWSER_SHELL,
                                         CHAIN_CHOMP, EGG, HEART, GIANT_BANANA, FAKE_ITEM_BOX};
static const signed char FRANTIC_KINDS[] = {STAR, GOLDEN_MUSHROOM, BOWSER_SHELL, CHAIN_CHOMP, LIGHTNING, SPINY,
                                            BOB_OMB, GIANT_BANANA, RED_SHELL};
static const signed char SHELL_KINDS[] = {GREEN_SHELL, RED_SHELL};
static const char* const REFILLS[] = {"normal", "instant", "slow", "never"};
// Frames until a used item box is back, for instant, slow and never; normal keeps the game's sUseInactiveTime. Not
// static, as box_refill reads it.
const int BOX_FRAMES[] = {0, 240, 0x7FFFFFFF};
SAME_COUNT(ITEMS, ITEM_KINDS);
_Static_assert(COUNT(BOX_FRAMES) == COUNT(REFILLS) - 1, "BOX_FRAMES doesn't fit REFILLS");

// In ItemObjMgr::createShuffleMgr. With specials for all, every kart gets Petey and King Boo's roulette.
CALL_HOOK(0x80208164, ItemObjMgr__IsSpecialCharacter, all_specials_ex)
bool all_specials_ex(int character)
{
    return race_all_specials || ItemObjMgr__IsSpecialCharacter(character);
}

// Free objects of a kind minus the roulette picks still waiting in ItemObjMgr::mStockItem
static int spare_objects(const int kind)
{
    const ItemObjMgr* const items = item_mgr();
    const RaceInfo* const info = race_info();
    const int karts = info ? info->karts : 0;
    int spare = items->free[kind].count;

    for (int kart = 0; kart < karts; ++kart)
    {
        for (int rider = 0; rider < 2; ++rider)
        {
            spare -= items->stock[kart][rider].kind == kind;
        }
    }
    return spare;
}

// Seeded from the race seed like the game's own randoms, so LAN play and the replay draw the same
static unsigned int s_random STATE = 1;

static void reset_item_random()
{
    const RaceInfo* const info = race_info();
    s_random = info ? info->random : 1;
}

// Blue shells and chain chomps follow the course path, which battle stages lack, so there they crash the game
static bool not_allowed(const int kind)
{
    const RaceInfo* const info = race_info();
    const bool battle = BATTLE_MODE(info ? info->mode : 0);
    return (kind == SPINY && (race_no_blue_shells || battle)) || (kind == CHAIN_CHOMP && battle);
}

// Tries a few random kinds for one with a free object, else returns the asked one
static int random_kind(const signed char* const kinds, const int count, const int asked)
{
    int kind = asked;
    for (int i = 0; i < 8; ++i)
    {
        const int pick = kinds[random_below(&s_random, count)];
        if (spare_objects(pick) > 0 && !not_allowed(pick))
        {
            kind = pick;
        }
    }
    return kind;
}

// Mario Kart Wii's odds of one green shell, three green, one red and three red, out of 200 per place (ItemSlot.bin).
// The rows are the 12 places of a Grand Prix, then Balloon Battle's leaders, middle and last.
static const unsigned char WII_RACE_SHELLS[4][12] = {
    {50, 35, 20, 10, 5, 0, 0, 0, 0, 0, 0, 0},
    {0, 10, 25, 20, 10, 0, 0, 0, 0, 0, 0, 0},
    {15, 50, 40, 30, 20, 15, 10, 5, 0, 0, 0, 0},
    {0, 0, 0, 15, 25, 20, 15, 10, 0, 0, 0, 0},
};
static const unsigned char WII_BATTLE_SHELLS[4][3] = {{50, 15, 0}, {15, 15, 15}, {50, 60, 60}, {0, 15, 30}};
// For 1 to 8 karts, the Wii place each race place gets its odds from (ItemSlotData::scaleTableForPlayerCount)
static const unsigned char WII_PLACES[RACE_KARTS][RACE_KARTS] = {
    {0}, {0, 3}, {0, 2, 5}, {0, 2, 5, 8}, {0, 2, 4, 6, 9}, {0, 2, 4, 6, 8, 10}, {0, 2, 4, 6, 8, 9, 11},
    {0, 1, 3, 5, 6, 8, 9, 11},
};

// Triple odds in percent when every box gives shells, since the Wii table has none for the back of the field
#define ALL_SHELLS_FIRST 10
#define ALL_SHELLS_LAST 60

// Turns a green or red shell into three as often as Mario Kart Wii gives triples at the kart's place
static int three_shells(const int kind, const KartSlotRankDataSet* const rank_data, const bool all_shells)
{
    const RaceInfo* const info = race_info();
    const int mode = info ? info->mode : 0;
    const int karts = info ? info->karts : 0;
    const int place = rank_data->kart_rank;
    const int color = kind == RED_SHELL ? 2 : 0;
    const int triple = kind == RED_SHELL ? TRIPLE_RED_SHELLS : TRIPLE_GREEN_SHELLS;
    int one = 0, three = 0;

    if (race_no_triple_shells || (kind != GREEN_SHELL && kind != RED_SHELL) || spare_objects(triple) == 0 ||
        spare_objects(kind) < 3)
    {
        return kind;
    }
    if (all_shells)
    {
        const int last = BATTLE_MODE(mode) ? 2 : karts - 1;
        const int at = place < last ? place : last;
        const int chance = ALL_SHELLS_FIRST + (last > 0 ? (ALL_SHELLS_LAST - ALL_SHELLS_FIRST) * at / last : 0);
        return random_below(&s_random, 100) < chance ? triple : kind;
    }
    if (BATTLE_MODE(mode))
    {
        one = WII_BATTLE_SHELLS[color][place < 2 ? place : 2];
        three = WII_BATTLE_SHELLS[color + 1][place < 2 ? place : 2];
    }
    else if (karts >= 1 && karts <= RACE_KARTS)
    {
        const int p = WII_PLACES[karts - 1][place < karts ? place : karts - 1];
        one = WII_RACE_SHELLS[color][p];
        three = WII_RACE_SHELLS[color + 1][p];
    }
    return three && random_below(&s_random, one + three) < three ? triple : kind;
}

typedef struct
{
    union
    {
        FIELD(0xE8, const SObject*, object);        // GeographyObj::mObjData, in the .bol
    };
} GeoItemBox;

// For the Extender's type-specific item boxes, what the box a kart hit gives, or -1 for the roulette
static signed char s_box_items[RACE_KARTS] STATE = {-1, -1, -1, -1, -1, -1, -1, -1};

static void no_box_item(const int kart)
{
    s_box_items[kart] = -1;
}

// When a kart hits a GeoItemBox (asm rolling_slot)
bool rolling_slot_ex(ItemObjMgr* const items, const int kart, const unsigned int kind, const GeoItemBox* const box)
{
    const bool rolls = ItemObjMgr__IsAvailableRollingSlot(items, kart, kind);
    if (rolls)
    {
        s_box_items[kart] = box->object->box_item - 1;
    }
    return rolls;
}

CALL_HOOK(0x801FBE84, ItemObjMgr__IsAvailableRollingSlot, rolling_slot)
asm(R"(
    .pushsection .text
    .globl rolling_slot
rolling_slot:
    mr      6, 29                   # the GeoItemBox
    b       rolling_slot_ex
    .popsection
)");

// What the roulette lands on (ItemShuffleMgr::calcSlot), or what the box it hit gives
int box_slot(void* const shuffle, const KartSlotRankDataSet* const rank_data, const int special, const int normal,
             const bool combi)
{
    const SlotItemStack* const stack =
        (const SlotItemStack*)((const char*)rank_data - offsetof(SlotItemStack, rank_data));
    const int kart = stack->kart;
    const int item = s_box_items[kart];

    if (item < 0)
    {
        return three_shells(ItemShuffleMgr__calcSlot(shuffle, rank_data, special, normal, combi), rank_data, 0);
    }
    if (item == BOX_SPECIAL)
    {
        const char character = stack->character;
        return ItemObj__getSpecialKind(&kart, &character);
    }
    return item;
}

// In ItemShuffleMgr::SlotItem. Gives the item rule's kind while a spare object exists, else what the roulette lands on,
// rerolled when that isn't allowed. Shell shock gives red shells while all green ones are out.
CALL_HOOK(0x8020CBC4, ItemShuffleMgr__calcSlot, calc_slot_ex)
int calc_slot_ex(void* shuffle, const KartSlotRankDataSet* rank_data, int special, int normal, bool combi)
{
    const int rule = race_item_boxes;
    const bool shells = race_game_mode == MODE_SHELL_SHOCK || rule == SHELLS || rule == GREEN_SHELL ||
                        rule == RED_SHELL;
    int kind = race_game_mode != MODE_SHELL_SHOCK ? rule : spare_objects(GREEN_SHELL) > 0 ? GREEN_SHELL : RED_SHELL;

    if (kind == FRANTIC)
    {
        kind = random_kind(FRANTIC_KINDS, COUNT(FRANTIC_KINDS), kind);
    }
    if (kind == SHELLS)
    {
        kind = random_kind(SHELL_KINDS, COUNT(SHELL_KINDS), kind);
    }
    if (kind >= 0 && spare_objects(kind) > 0 && !not_allowed(kind))
    {
        return shells ? three_shells(kind, rank_data, 1) : kind;
    }
    for (int i = 0; i < 8; ++i)
    {
        kind = box_slot(shuffle, rank_data, special, normal, combi);
        if (!not_allowed(kind))
        {
            return kind;
        }
    }
    return RED_SHELL;
}

// ItemShuffleMgr::calcRndSpecialSlot asks whether the kart has a heart by a kart index it never set, which reads
// anywhere in memory. This reads the roulette's own kart instead.
WORD_HOOK(0x8020D0E0, 0x81010034, 0x81030008)  // lwz r8,0x34(r1) -> lwz r8,8(r3)
// A course's custom item box (Param3 in the .bol) draws from its own list unless an item rule applies; -1 sends it
// to the roulette
CALL_HOOK(0x8020CB90, ItemShuffleMgr__calcRndSpecialSlot, special_slot_ex)
int special_slot_ex(ItemShuffleMgr* const roulette, const int rank, const void* const slots, const bool combi)
{
    if (race_item_boxes != -1 || race_game_mode == MODE_SHELL_SHOCK || s_box_items[roulette->kart] >= 0)
    {
        return -1;
    }
    return ItemShuffleMgr__calcRndSpecialSlot(roulette, rank, slots, combi);
}

// With item boxes set to one kind the race gets enough of it for every rider to hold one, plus as many as the course
// allows (ItemObjMgr::sMaxMoveItemNum) and a few on their way out. The worst case, 18 extra bob-ombs, takes 82 KB of
// race memory and leaves 350 KB free with four screens.
static const signed char MORE_KINDS[] = {GREEN_SHELL, BOWSER_SHELL, RED_SHELL, BANANA, GIANT_BANANA, MUSHROOM, STAR,
                                         BOB_OMB, EGG, GOLDEN_MUSHROOM, FAKE_ITEM_BOX};
#define ITEM_HANDS 16                   // two riders in each of eight karts
#define ITEMS_GOING 5                   // breaking or fading (ITEM_FADING, ITEM_BREAKING, ITEM_END)
// The kind whose count was raised and the game's count for it, restored at the next race
static int s_more_kind STATE = -1;
static int s_game_made STATE;

// In the ItemObjMgr constructor. Not in Bob-omb Blast, which sets its own count, or the attract race and the ceremony.
CALL_HOOK(0x80207D60, ItemObjMgr__initItemMaxNums, item_max_nums_ex)
void item_max_nums_ex(ItemObjMgr* const items)
{
    const RaceInfo* const info = race_info();
    const int kind = race_game_mode == MODE_SHELL_SHOCK ? GREEN_SHELL : race_item_boxes;

    if (s_more_kind >= 0)
    {
        ItemObjMgr__sMaxCreateItemNum[s_more_kind] = s_game_made;
        s_more_kind = -1;
    }
    ItemObjMgr__initItemMaxNums(items);
    if (!info || info->mode < GRAND_PRIX || info->mode > ESCAPE_BATTLE || info->mode == BOMB_BATTLE || info->demo)
    {
        return;
    }
    for (int i = 0; i < COUNT(MORE_KINDS); ++i)
    {
        if (MORE_KINDS[i] == kind)
        {
            const int made = ITEM_HANDS + ItemObjMgr__sMaxMoveItemNum[kind] + ITEMS_GOING;
            if (ItemObjMgr__sMaxCreateItemNum[kind] < made)
            {
                s_more_kind = kind;
                s_game_made = ItemObjMgr__sMaxCreateItemNum[kind];
                ItemObjMgr__sMaxCreateItemNum[kind] = made;
            }
        }
    }
}

// Per rider, the frames its roulette waited for a free object (shuffle_ex), and how it stopped
static unsigned short s_roulette_waits[RACE_KARTS][2] STATE;
static unsigned char s_roulette_stops[RACE_KARTS][2] STATE;
#define ROULETTE_WAIT_MOST 300          // frames, then it gives nothing

static void reset_roulettes()
{
    for (int kart = 0; kart < RACE_KARTS; ++kart)
    {
        s_roulette_waits[kart][0] = s_roulette_waits[kart][1] = 0;
    }
}

// A waiting roulette has the frames waited as its count, which ItemShuffleMgr::reset sets to 0
static bool roulette_waits(const int kart, const int rider)
{
    const unsigned short waits = s_roulette_waits[kart][rider];
    const ItemShuffleMgr* const roulette = item_mgr()->roulettes[kart][rider];
    return waits && roulette->rolling == ROULETTE_TURNS && roulette->count == waits;
}

// Removes the oldest on the course for waiting roulettes that no disappearing object will free up for
static void make_room(const int kind)
{
    ItemObjMgr* const items = item_mgr();
    const RaceInfo* const info = race_info();
    const int karts = info ? info->karts : 0;
    int short_of = 0;

    for (int kart = 0; kart < karts; ++kart)
    {
        short_of += roulette_waits(kart, 0) + roulette_waits(kart, 1);
    }
    for (const JSUPtrLink* link = items->used[kind].head; link; link = link->next)
    {
        const int state = ((const ItemObj*)link->value)->state;
        short_of -= state == ITEM_FADING || state == ITEM_BREAKING || state == ITEM_END;
    }
    if (short_of > 0)
    {
        ItemObjMgr__deleteMaxOverItem(items, &items->released[kind]);
    }
}

// When item boxes give one kind, a roulette that stops while every object of it is out keeps turning until one is
// free, or gives nothing after ROULETTE_WAIT_MOST frames
CALL_HOOK(0x8020B03C, ItemShuffleMgr__doShuffle, shuffle_ex)  // in ItemObjMgr::checkItemByShuffle
bool shuffle_ex(ItemShuffleMgr* const roulette)
{
    const int kart = roulette->kart;
    const int rider = item_mgr()->roulettes[kart][1] == roulette;
    unsigned short* const waits = &s_roulette_waits[kart][rider];
    const int kind =
        s_more_kind == race_item_boxes && race_game_mode != MODE_SHELL_SHOCK ? s_more_kind : -1;

    if (*waits && !roulette_waits(kart, rider))
    {
        *waits = 0;
    }
    if (!*waits)
    {
        if (!ItemShuffleMgr__doShuffle(roulette))
        {
            return 0;
        }
        if (kind < 0 || spare_objects(kind) > 0)
        {
            return 1;
        }
        s_roulette_stops[kart][rider] = roulette->rolling;
    }
    else if (kind < 0 || spare_objects(kind) > 0)
    {
        roulette->rolling = s_roulette_stops[kart][rider];
        roulette->count = 0;
        *waits = 0;
        return 1;
    }
    else if (*waits == ROULETTE_WAIT_MOST)
    {
        roulette->rolling = 0;
        roulette->count = 0;
        *waits = 0;
        return 0;
    }
    roulette->rolling = ROULETTE_TURNS;
    roulette->count = ++*waits;
    make_room(kind);
    return 0;
}

// Item boxes set to no items give no roulette at all, except in Bob-omb Blast, where they give the bob-ombs
static bool no_items()
{
    const RaceInfo* const info = race_info();
    return race_item_boxes == NO_ITEMS && info && info->mode != BOMB_BATTLE;
}

// Runs when a kart hits an item box. Returning true gives it no roulette.
CALL_HOOK(0x801FBE6C, KartCtrl__CheckItem, check_item_ex)
bool check_item_ex(KartCtrl* const ctrl, const int kart)
{
    return KartCtrl__CheckItem(ctrl, kart) || no_items() || armed_bomb(kart);
}

// How long a used item box stays away, from BOX_FRAMES by race_box_refill
BRANCH_HOOK(0x801FBB14, 0x880D8949, box_refill)  // lbz r0,sUseInactiveTime(r13) in GeoItemBox::doInactive
asm(R"(
    .pushsection .text
    .globl box_refill
box_refill:
    lbz     0, -0x76b7(13)          # the instruction that was here
    lis     12, race_box_refill@ha
    lbz     12, race_box_refill@l(12)
    cmpwi   12, 0
    beq     1f
    slwi    12, 12, 2
    addis   12, 12, (BOX_FRAMES - 4)@ha
    lwz     0, (BOX_FRAMES - 4)@l(12)
1:  b       box_refill_return
    .popsection
)");

// Double items makes every item box a double box (kind 0xC). The GeoItemBox is in r29 and its kind is loaded twice.
LINK_HOOK(0x801FBE80, 0x80BD010C, item_box_kind_r5)  // lwz r5,0x10C(r29), for IsAvailableRollingSlot
LINK_HOOK(0x801FBE90, 0x801D010C, item_box_kind_r0)  // lwz r0,0x10C(r29), to choose between single and double
LINK_HOOK(0x8019A7B4, 0x38A00001, item_car_kind)     // li r5,1 in GeoItemCar::hitItemBoxProc
asm(R"(
    .macro double_kind reg          # with the rule reg gets the double box, kind 0xC
    lis     12, race_double_items@ha
    lbz     12, race_double_items@l(12)
    cmpwi   12, 0
    beqlr
    li      \reg, 0xC
    blr
    .endm

    .pushsection .text
    .globl item_box_kind_r5
item_box_kind_r5:
    lwz     5, 0x10C(29)
    double_kind 5

    .globl item_box_kind_r0
item_box_kind_r0:
    lwz     0, 0x10C(29)
    double_kind 0

    .globl item_car_kind
item_car_kind:
    li      5, 1
    double_kind 5
    .popsection
)");

CALL_HOOK(0x8019A7D4, ItemObjMgr__startItemShuffleSingle, item_car_shuffle_ex)  // in GeoItemCar::hitItemBoxProc
void item_car_shuffle_ex(ItemObjMgr* const items, const int kart, const int color)
{
    if (no_items())
    {
        return;
    }
    no_box_item(kart);
    if (race_double_items)
    {
        ItemObjMgr__startItemShuffleDouble(items, kart);
    }
    else
    {
        ItemObjMgr__startItemShuffleSingle(items, kart, color);
    }
}
