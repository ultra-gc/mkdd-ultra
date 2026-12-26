// Grand Prix for three and four players, based on AdolescentSeagull's 3 and 4 Karts in Grand Prix. The game keeps
// two players' karts in SequenceInfo (_318). Ultra keeps them in gp_players instead, in every Grand Prix.

#define GP_KARTS 8                      // in every Grand Prix
#define GP_LAST_PLACE (GP_KARTS - 1)
#define CPU_COLOR 4                     // in result_colors, after P1 to P4

// Not static: dolphin_script.py logs their pads
GrandPrixKart gp_players[4] STATE;

// Three and four karts use the two-kart mode select, which has GRAND PRIX
static void as_two_karts(SceneMenu* const menu, void (*const part)(SceneMenu*))
{
    const int last_box = menu->last_box;

    menu->last_box = last_box > 1 ? 1 : last_box;
    part(menu);
    menu->last_box = last_box;
}

// SceneMenu::setRaceData sets up no Grand Prix for three or four. With eight karts this turns on
// RaceInfo::mIsTinyProcess, which retail never does. MKDD Plus plays it the same way.
static void gp_set_race(const SceneMenu* const menu)
{
    const int players = menu->last_box + 1;

    if (menu->mode == MODE_GP && players > 2)
    {
        RaceInfo__setRace(&gRaceInfo, GRAND_PRIX, GP_KARTS, players, players == 3 ? 4 : players, players);
    }
}

// Skips setRaceData's copy of the players' karts to SequenceInfo::_318, which has room for two. gp_players has them.
WORD_HOOK(0x80165330, 0x408200AC, 0x480000AC)  // bne 0x801653DC -> b 0x801653DC

// With three players the fourth screen shows kart 0, as in Versus
static void gp_players_set(const SceneMenu* const menu)
{
    RaceInfo* const info = &gRaceInfo;
    const int players = info->players;

    if (info->mode != GRAND_PRIX)
    {
        return;
    }
    ULTRA_ASSERT(players <= COUNT(gp_players));
    for (int i = 0; i < players; ++i)
    {
        const KartInfo* const kart = &info->kart_info[i];
        GrandPrixKart* const player = &gp_players[i];
        player->characters[0] = kart->drivers[0].character->id;
        player->characters[1] = kart->drivers[1].character->id;
        player->kart = kart->kart_db->id;
        player->coop = kart->drivers[1].pad != 0;
        player->time = 0;
        player->standing = 0;
        player->pad = kart->drivers[0].pad;
    }
    gSequenceInfo.players = menu->last_player + 1;
    gSequenceInfo.player_kart_count = players;
    gSequenceInfo.level = info->level;
    if (players == 3)
    {
        info->screen_karts[3] = 0;
        info->watching[3] = 1;
    }
}

// SequenceInfo::setClrGPCourse for any number of players. With equal points the lower total time ranks first, which
// the game only does for two players.
CALL_HOOK(0x80126088, SequenceInfo__setClrGPCourse, gp_race_done)  // in Goal2D::sequenceGP
void gp_race_done(SequenceInfo* const info)
{
    const RaceMgr* const race = race_mgr();
    const int karts = race->info->karts, players = gRaceInfo.players;
    int scores[GP_KARTS], order[GP_KARTS];

    for (int i = 0; i < GP_KARTS; ++i)
    {
        info->last_standings[i] = info->standings[i];
    }
    for (int kart = 0; kart < karts; ++kart)
    {
        const KartChecker* const checker = race->checkers[kart];
        const int place = checker->rank - 1;
        if (place < 0 || place > GP_LAST_PLACE)
        {
            continue;
        }
        info->start[kart] = place;
        info->race_places[kart][info->course] = place;
        info->points[kart] += SequenceInfo__RANKPOINT[place];
        info->finish[place] = kart;
        if (kart < players)
        {
            const int time = gp_players[kart].time + checker->total_time;
            gp_players[kart].time = time < RACE_TIME_NONE ? time : RACE_TIME_NONE;
        }
    }
    for (int kart = 0; kart < GP_KARTS; ++kart)
    {
        scores[kart] = info->points[kart] * 100 + GP_KARTS - kart;
        order[kart] = kart;
    }
    for (int i = 0; i < players; ++i)
    {
        for (int j = i + 1; j < players; ++j)
        {
            const int time = gp_players[i].time, other = gp_players[j].time;
            if (time != other)
            {
                scores[time < other ? i : j] += 10;
            }
        }
    }
    for (int i = 0; i < karts - 1; ++i)
    {
        for (int j = i + 1; j < karts; ++j)
        {
            if (scores[order[j]] > scores[order[i]])
            {
                const int kart = order[i];
                order[i] = order[j];
                order[j] = kart;
            }
        }
    }
    for (int place = 0; place < GP_KARTS; ++place)
    {
        info->standings[place] = order[place];
        if (order[place] < players)
        {
            gp_players[order[place]].standing = place;
        }
    }
    ++info->course;
}

// Uses SequenceInfo's count of player karts, because the award ceremony has a RaceInfo of its own
static int best_player(const SequenceInfo* const info, int* const kart)
{
    *kart = 0;
    for (int place = 0; place < GP_KARTS; ++place)
    {
        if (info->standings[place] < info->player_kart_count)
        {
            *kart = info->standings[place];
            return place;
        }
    }
    return GP_LAST_PLACE;
}

// SequenceInfo::getPlayerRankGP and its copy in setSecretFlag only handle two players. Here the ending and the
// unlocks use the best player's rank.
CALL_HOOK(0x80136278, SequenceInfo__getPlayerRankGP, gp_player_rank)  // in SceneMap::nextAward
int gp_player_rank(const SequenceInfo* const info)
{
    int kart;
    return best_player(info, &kart);
}

BRANCH_HOOK(0x80140210, 0xA803001E, secret_flag_rank)  // lha r0,0x1E(r3), the players in setSecretFlag's copy
asm(R"(
    .pushsection .text
    .globl secret_flag_rank
secret_flag_rank:
    mr      3, 24                   # the SequenceInfo
    bl      gp_player_rank
    mr      29, 3                   # the rank the unlocks go by
    b       SequenceInfo__setSecretFlag_unlocks
    .popsection
)");

// The award ceremony shows the first of SequenceInfo's player karts, so the constructor gets the best placed one there
CALL_HOOK(0x80188170, Award2D__Award2D, award_ex)  // its only call
Award2D* award_ex(Award2D* const award, void* const heap)
{
    SequenceInfo* const info = &gSequenceInfo;
    const GrandPrixKart first = info->player_karts[0];
    const int points = info->points[0], count = info->player_kart_count;
    int kart;
    const int standing = best_player(info, &kart);

    info->player_karts[0] = gp_players[kart];
    info->player_karts[0].standing = standing;
    info->points[0] = info->points[kart];
    info->player_kart_count = 1;
    Award2D* const made = Award2D__Award2D(award, heap);
    info->player_karts[0] = first;
    info->points[0] = points;
    info->player_kart_count = count;
    return made;
}

// Result2D::mWhiteColor has colors for three players and the grey. P4 gets AdolescentSeagull's yellow.
const unsigned int result_colors[5][2] = {{0xFF505DFF, 0x80283CFF}, {0x0064FFFF, 0x003280FF},
                                          {0x1E871EFF, 0x004600FF}, {0xFFCA00FF, 0xAB8800FF},
                                          {0xB4B4B4FF, 0xB4B4B4FF}};

// Colors go by player number, and a co-op kart counts both its players, as in the game
int result_color(const int kart)
{
    const RaceInfo* const info = &gRaceInfo;
    int player = 0;

    if (kart >= info->players)
    {
        return CPU_COLOR;
    }
    for (int i = 0; i < kart; ++i)
    {
        player += info->kart_info[i].drivers[1].pad ? 2 : 1;
    }
    return player < CPU_COLOR ? player : CPU_COLOR;
}

// setRaceRank and setGPRank take their colours from result_colors, where the grey is the fifth (0x20)
BRANCH_HOOK(0x8013C2DC, 0x3B440ED4, race_rank_colors)  // addi r26,r4,0xED4, mWhiteColor for the CPUs
BRANCH_HOOK(0x8013C30C, 0x3A60FFFF, race_rank_color)   // li r19,-1, before the colour of a player's line
WORD_HOOK(0x8013C3DC, 0x3A630ED4, 0x7F53D378)  // addi r19,r3,0xED4 -> mr r19,r26
WORD_HOOK(0x8013C4A8, 0x801A0018, 0x801A0020)  // lwz r0,0x18(r26) -> lwz r0,0x20(r26)
WORD_HOOK(0x8013C4C4, 0x801A0018, 0x801A0020)  // lwz r0,0x18(r26) -> lwz r0,0x20(r26)
BRANCH_HOOK(0x8013CB98, 0x3BC40ED4, gp_rank_colors)    // addi r30,r4,0xED4
BRANCH_HOOK(0x8013CBC8, 0x3A80FFFF, gp_rank_color)     // li r20,-1
WORD_HOOK(0x8013CC98, 0x3B230ED4, 0x7FD9F378)  // addi r25,r3,0xED4 -> mr r25,r30
WORD_HOOK(0x8013CD64, 0x801E0018, 0x801E0020)  // lwz r0,0x18(r30) -> lwz r0,0x20(r30)
WORD_HOOK(0x8013CD80, 0x801E0018, 0x801E0020)  // lwz r0,0x18(r30) -> lwz r0,0x20(r30)
BRANCH_HOOK(0x8013E528, 0x39290ED4, frame_colors)      // addi r9,r9,0xED4 in getFrameClr
asm(R"(
    .pushsection .text
    .globl race_rank_colors
race_rank_colors:
    lis     26, result_colors@ha
    addi    26, 26, result_colors@l
    b       race_rank_colors_return

    .globl race_rank_color
race_rank_color:
    mr      3, 24                   # the line's kart
    bl      result_color
    mr      19, 3
    b       Result2D__setRaceRank_colored

    .globl gp_rank_colors
gp_rank_colors:
    lis     30, result_colors@ha
    addi    30, 30, result_colors@l
    b       gp_rank_colors_return

    .globl gp_rank_color
gp_rank_color:
    mr      3, 28                   # the line's kart
    bl      result_color
    mr      20, 3
    b       Result2D__setGPRank_colored

    .globl frame_colors
frame_colors:
    lis     9, result_colors@ha
    addi    9, 9, result_colors@l
    b       frame_colors_return
    .popsection
)");

// The results that end a Grand Prix also go on to the award ceremony with three or four players (Result2D::calc)
WORD_HOOK(0x8013A998, 0x40820010, 0x41800010)  // bne 0x8013A9A8 -> blt 0x8013A9A8
