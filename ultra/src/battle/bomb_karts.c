// Bomb karts as in Mario Kart 64. A kart that loses its last balloon drives on as a bomb and blows up with the first
// kart with balloons it rams. Its KartPad masks are 0 so it can't throw its bob-omb or swap riders, and its matchless
// timer keeps items passing through it.
#define BOMB_ARMED 1
#define BOMB_SPENT 2
#define BOMB_WON 3                      // on the team that won the battle (teams.c), and wins with it
#define BOMB_MATCHLESS 100              // what a bomb keeps its matchless timer at, below the 199 where a blink starts
#define BOMB_MARGIN 10                  // its bob-omb's offset from the top of the screen, as in bob-omb tag

static char s_bombs[RACE_KARTS] STATE;
static unsigned int s_pad_masks[RACE_KARTS][4] STATE;

static void reset_bomb_karts()
{
    for (int i = 0; i < RACE_KARTS; ++i)
    {
        s_bombs[i] = 0;
    }
}

static void restore_pad(const int kart)
{
    unsigned int* const masks = pad_masks(kart);
    for (int k = 0; k < 4; ++k)
    {
        masks[k] = s_pad_masks[kart][k];
    }
}

// Puts a bob-omb in an empty hand. Returns 0 if there's none to spare or the hand holds something else.
static ItemObj* bob_omb_in_hand(const int kart, const int rider)
{
    ItemObj** const held = held_items(kart);
    if (!held[rider])
    {
        ItemObjMgr__equipItemToKart(item_mgr(), BOB_OMB, kart, rider, 0, 0);
    }
    return held[rider] && held[rider]->kind == BOB_OMB ? held[rider] : 0;
}

// In a battle a roulette that stops on a full hand stacks its item under the held one (ItemObjMgr::checkItemByShuffle),
// and ItemObjSuc::initBuildEquip crashes on anything but a shell or a mushroom. The bob-omb comes after the roulette.
static bool roulette_busy(const int kart, const int rider)
{
    const ItemObjMgr* const items = item_mgr();
    const ItemShuffleMgr* const roulette = items->roulettes[kart][rider];
    return (roulette && roulette->rolling == ROULETTE_TURNS) || items->stock[kart][rider].kind != NO_STOCK;
}

// A retry keeps the karts, so a bomb gets its buttons back
static void release_bomb_pads()
{
    for (int kart = 0; kart < RACE_KARTS; ++kart)
    {
        if (s_bombs[kart] == BOMB_ARMED)
        {
            restore_pad(kart);
        }
    }
}

// KartGame::CheckBalloon decides whether a kart without balloons is out
CALL_HOOK(0x802C61B8, KartGame__CheckBalloon, check_balloon_ex)  // in CheckAllClearKeyT
CALL_HOOK(0x802D6200, KartGame__CheckBalloon, check_balloon_ex)  // in DoChapterFive
bool check_balloon_ex(KartGame* const game)
{
    KartBody* const body = game->body;
    const int kart = body->kart;
    const RaceMgr* const race = race_mgr();

    if (!KartGame__CheckBalloon(game))
    {
        return 0;
    }
    if (!race_bomb_karts || kart >= RACE_KARTS || s_bombs[kart] == BOMB_SPENT)
    {
        return 1;
    }
    if (s_bombs[kart] == BOMB_WON)
    {
        return 0;
    }
    if (race->director->race_end)   // give its buttons back and leave its bob-omb where it is
    {
        const bool won = won_battle(kart);  // a bomb, or one that was about to be
        if (s_bombs[kart] == BOMB_ARMED)
        {
            restore_pad(kart);
        }
        s_bombs[kart] = won ? BOMB_WON : BOMB_SPENT;
        return !won;
    }
    ItemObj** const held = held_items(kart);
    if (!s_bombs[kart])
    {
        unsigned int* const masks = pad_masks(kart);
        for (int k = 0; k < 4; ++k)
        {
            s_pad_masks[kart][k] = masks[k];
            masks[k] = 0;
        }
        s_bombs[kart] = BOMB_ARMED;
    }
    // Drops an item held from before or from a roulette still turning. Triple items are ItemSuccession and only drop
    // this way.
    if ((held[0] && held[0]->kind != BOB_OMB) || (held[1] && held[1]->kind != BOB_OMB))
    {
        KartItem__FallAllItem(body->item);
    }
    body->crash->matchless = BOMB_MATCHLESS;
    unsigned short* const flash = race->drawer->karts[kart].flash;
    const int rider = body->driver ? 0 : 1;
    if (!roulette_busy(kart, rider) && bob_omb_in_hand(kart, rider))
    {
        flash[0] = 0;
    }
    else if (!flash[0])
    {
        flash[0] = 1;
        flash[1] = 0;
    }
    return 0;
}

// For every pair of karts that bump, both ways round
static void bomb_kart_bump(KartBody* const kart_body, KartBody* const enemy_body)
{
    const int kart = kart_body->kart;
    const int enemy = enemy_body->kart;

    if (!race_bomb_karts || kart >= RACE_KARTS || enemy >= RACE_KARTS || s_bombs[kart] != BOMB_ARMED ||
        teammates(kart, enemy))
    {
        return;
    }
    const KartChecker* const checker = kart_checker(enemy);
    KartCrash* const crash = enemy_body->crash;
    if (!checker || checker->balloons <= 0 || crash->matchless)
    {
        return;
    }
    KartCrash__MakeBombCrash(crash, 0);
    if (!(enemy_body->car_status & CAR_CRASHING))
    {
        return;     // for example a star
    }
    ItemObj** const held = held_items(kart);
    for (int rider = 0; rider < 2; ++rider)
    {
        if (held[rider] && held[rider]->kind == BOB_OMB)
        {
            ItemObj__setStateDisappear(held[rider], 1);
        }
    }
    restore_pad(kart);
    s_bombs[kart] = BOMB_SPENT;
    KartCrash__MakeBombCrash(kart_body->crash, 0);
}

static bool armed_bomb(const int kart)
{
    return race_bomb_karts && kart < RACE_KARTS && s_bombs[kart] == BOMB_ARMED;
}

// Also on the frame it lost its last balloon, before it's armed
static bool bomb_still_in(const int kart)
{
    return race_bomb_karts && kart < RACE_KARTS && s_bombs[kart] != BOMB_SPENT;
}

// KartCtrl::CheckWinner returns one winner. With teams every kart on the winning team that's still in wins, bombs
// included. The other CheckWinner calls only turn a loser's camera.
LINK_HOOK(0x802D61BC, 0x4BFDBE41, battle_winner_r27)  // bl KartCtrl::CheckWinner in DoChapterFive, Balloon Battle
LINK_HOOK(0x802D6290, 0x4BFDBD6D, battle_winner_r27)  // bl KartCtrl::CheckWinner, Shine Thief
LINK_HOOK(0x802D6314, 0x4BFDBCE9, battle_winner_r27)  // bl KartCtrl::CheckWinner, Bob-omb Blast
LINK_HOOK(0x802D6F20, 0x4BFDB0DD, battle_winner_r30)  // bl KartCtrl::CheckWinner in DoChapterBomEsc
asm(R"(
    .pushsection .text
    .globl battle_winner_r27
battle_winner_r27:
    mr      4, 27                   # the kart
    b       battle_winner

    .globl battle_winner_r30
battle_winner_r30:
    mr      4, 30
    b       battle_winner
    .popsection
)");
int battle_winner(KartCtrl* const ctrl, const int kart)
{
    const bool in =
        kart_checker(kart)->rank == 1 || armed_bomb(kart) || (kart < RACE_KARTS && s_bombs[kart] == BOMB_WON);
    return won_battle(kart) && in ? kart : KartCtrl__CheckWinner(ctrl);
}

// A bob-omb at the top of a bomb kart's own screen. The others see it in the row of karts that are out
// (draw_balloons_out).
static void draw_bomb_karts(const RaceMgr* const race)
{
    static int beat STATE;
    const RaceInfo* const info = race->info;

    if (!race_bomb_karts || !info || info->mode != BALLOON_BATTLE)
    {
        return;
    }
    ++beat;
    set_race_port();
    for (int i = 0; i < info->screens && i < 4; ++i)
    {
        const int kart = screen_kart(info, i);
        if (kart < 0 || s_bombs[kart] != BOMB_ARMED)
        {
            continue;
        }
        const Screen screen = race_screen(info, i);
        const int size = screen.height / 6 + (beat % 30 < 15 ? screen.height / 40 : 0);
        draw_icon("item_bomb_hei.bti", screen.left + (screen.width - size) / 2, screen.top + BOMB_MARGIN, size);
    }
}
