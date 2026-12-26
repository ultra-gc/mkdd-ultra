// CPUs: the Ultra menu's CPU rows (how many, their characters, how they drive), Random karts and the races for one
// player. Also fixes for the characters the game gives CPUs and for WIN! on the results.

#define VS_KARTS 8                       // the most karts in Versus with CPUs, as many as in Grand Prix
#define CPU_CLASSES 4                   // CPU characters: random and the three weights, then every character
#define CPU_EASY 1                      // CPU level
#define CPU_HARD 2

static const char* const CPUS[] = {"off", "1", "2", "3", "4", "5", "6", "7"};
static const char* const RANDOM_KARTS_VALUES[] = {"off", "karts", "characters", "both"};
static const char* const BATTLE_CPUS[] = {"off", "1", "2", "3", "4", "5", "6", "7"};
static const char* const CPU_LEVELS[] = {"normal", "easy", "hard", "brutal"};
static const float CPU_SPEEDS[] = {1.0f, 0.96f, 1.0f, 1.05f};  // the top speed of a CPU
SAME_COUNT(CPU_LEVELS, CPU_SPEEDS);
SAME_COUNT(CPU_LEVELS, LEVELS);     // how a bot drives at each level (bots.c)
// In ECharID order after the four classes
static const char* const CPU_CHARACTERS[] = {"random", "light", "medium", "heavy", "baby mario", "baby luigi",
                                             "paratroopa", "koopa", "peach", "daisy", "mario", "luigi", "wario",
                                             "waluigi", "yoshi", "birdo", "donkey kong", "diddy kong", "bowser",
                                             "bowser jr.", "toad", "toadette", "king boo", "petey piranha"};
// The words Ralf's AI codes change (gc-forever.com topic 2436), set by the CPU level: the rank speed control in
// RivalSpeedCtrl (doRankSpdCtrl), the beq that keeps three red shells from CPUs, and how long CPUs wait with an item.
#define RANK_SPEED 0
#define TRIPLE_REDS 1
#define ITEM_WAITS 2
static const CodeWord CPU_CODE[] = {
    CODE_HOOK(0x80247A3C, 0x4082000C),  // the bne in RivalSpeedCtrl
    CODE_HOOK(0x8020B1F8, 0x41820064),  // the beq for the three red shells
    CODE_HOOK(0x80241E10, 0x3880005A),  // li r4,90
    CODE_HOOK(0x80241F54, 0x3880005A),  // li r4,90
    CODE_HOOK(0x80242208, 0x3880001E),  // li r4,30
    CODE_HOOK(0x80242318, 0x3880005A),  // li r4,90
    CODE_HOOK(0x80242374, 0x3880001E),  // li r4,30
    CODE_HOOK(0x80242570, 0x388000F0),  // li r4,240
    CODE_HOOK(0x802426C0, 0x388000B4),  // li r4,180
    CODE_HOOK(0x8024281C, 0x388000B4),  // li r4,180
    CODE_HOOK(0x802429A4, 0x3880003C),  // li r4,60
    CODE_HOOK(0x80242B54, 0x388000B4),  // li r4,180
    CODE_HOOK(0x80242C68, 0x3880001E),  // li r4,30
    CODE_HOOK(0x80242CF4, 0x388000B4),  // li r4,180
};

static const char BATTLE_ROWS[] = {BALLOON_BATTLE, ESCAPE_BATTLE, BOMB_BATTLE};

// SceneMenu::setRaceData fills every kart after the players with a CPU, so adding CPUs only raises the kart count.
// A single player gets the most CPUs. With more players the row goes back to off unless someone changed it.
static void cpus_alone(char* const row, const int most, bool* const filled, const int players)
{
    if (players == 1 && !*row)
    {
        *row = most;
        *filled = 1;
    }
    else if (players > 1 && *filled)
    {
        *row = *row == most ? 0 : *row;
        *filled = 0;
    }
}

static int versus_karts(const int players)
{
    static bool s_filled STATE;

    cpus_alone(&rule_vs_cpus, COUNT(CPUS) - 1, &s_filled, players);
    const int karts = players + rule_vs_cpus;
    return karts > VS_KARTS ? VS_KARTS : karts;
}

static int battle_karts(const int players)
{
    static bool s_filled STATE;

    cpus_alone(&rule_battle_cpus, COUNT(BATTLE_CPUS) - 1, &s_filled, players);
    const int karts = players + rule_battle_cpus;
    return karts > BATTLE_KARTS ? BATTLE_KARTS : karts;
}

CALL_HOOK(0x80164F14, RaceInfo__setRace, versus_set_race_ex)  // in SceneMenu::setRaceData, for Versus
CALL_HOOK(0x80164F38, RaceInfo__setRace, versus_set_race_ex)
CALL_HOOK(0x80164F5C, RaceInfo__setRace, versus_set_race_ex)
void versus_set_race_ex(void* info, int mode, int karts, int players, int consoles, int screens)
{
    RaceInfo__setRace(info, mode, versus_karts(karts), players, consoles, screens);
}

CALL_HOOK(0x80165064, RaceInfo__setRace, battle_set_race_ex)  // and for the battles, two to four karts there
CALL_HOOK(0x80165084, RaceInfo__setRace, battle_set_race_ex)
CALL_HOOK(0x801650A4, RaceInfo__setRace, battle_set_race_ex)
void battle_set_race_ex(void* info, int mode, int karts, int players, int consoles, int screens)
{
    RaceInfo__setRace(info, mode, battle_karts(karts), players, consoles, screens);
}

// SceneMenu::setRaceData sets up no race for a single kart in Versus or a battle
static void one_kart_race(const SceneMenu* const menu)
{
    const int mode = menu->mode;
    RaceInfo* const info = &gRaceInfo;

    if (menu->last_box)
    {
        return;
    }
    if (mode == MODE_VS)
    {
        RaceInfo__setRace(info, VERSUS_RACE, versus_karts(1), 1, 1, 1);
    }
    if (mode == MODE_BATTLE)
    {
        RaceInfo__setRace(info, BATTLE_ROWS[menu->battle], battle_karts(1), 1, 1, 1);
    }
}

// A panel says WIN! when its kart's start number is 0 (Result2D::setBattleCharacter). Goal2D::setVSMGRank only sets
// it for places within mStatusNum, so a player behind the CPUs can keep a 0. This makes it check mKartNum.
WORD_HOOK(0x80126248, 0xA8030022, 0xA803001C)  // lha r0,0x22(r3) -> lha r0,0x1C(r3)

static bool fits_cpu_characters(const int character)
{
    const int style = rule_cpu_characters;

    if (style >= CPU_CLASSES)
    {
        return character == style - CPU_CLASSES + 1;
    }
    return !style || char_db(character)->weight == style - 1;
}

static unsigned int s_cpu_random STATE;

// A random character that fits and that no kart has yet, else one that fits anyway. Runs in the menus, so the time
// base can be mixed in.
static int cpu_character(const unsigned int taken)
{
    s_cpu_random += time_base();
    for (int pass = 0; pass < 2; ++pass)
    {
        int count = 0;
        for (int character = 1; character <= CHARACTERS; ++character)
        {
            count += fits_cpu_characters(character) && (pass || !(taken >> character & 1));
        }
        if (!count)
        {
            continue;
        }
        int pick = random_below(&s_cpu_random, count);
        for (int character = 1; character <= CHARACTERS; ++character)
        {
            if (fits_cpu_characters(character) && (pass || !(taken >> character & 1)) && pick-- == 0)
            {
                return character;
            }
        }
    }
    return 1;   // never reached, since every choice fits a character
}

static unsigned int taken_characters(const RaceInfo* const info, const int karts)
{
    unsigned int taken = 0;
    for (int kart = 0; kart < karts; ++kart)
    {
        for (int seat = 0; seat < 2; ++seat)
        {
            const SCharDB* const db = info->kart_info[kart].drivers[seat].character;
            if (db)
            {
                taken |= 1u << db->id;
            }
        }
    }
    return taken;
}

// A character, plus its partner if that one is free and fits. The heavier of the two drives.
static void add_cpu(RaceInfo* const info, const int kart, unsigned int* const taken)
{
    const int first = cpu_character(*taken);
    *taken |= 1u << first;
    int second = char_db(first)->partner;
    if (*taken >> second & 1 || !fits_cpu_characters(second))
    {
        second = cpu_character(*taken);
    }
    *taken |= 1u << second;
    const bool swap = char_db(second)->weight > char_db(first)->weight;
    const int driver = swap ? second : first, co_driver = swap ? first : second;
    RaceInfo__setKart(info, kart, char_db(driver)->kart, driver, 0, co_driver, 0);
}

// Random karts: new characters, a new kart or both for every kart a player drives, at the start of each race
#define RANDOM_KARTS 1                  // rule_random_karts: off, karts, characters, both
#define RANDOM_CHARACTERS 2
// A pair drives a kart of its heavier character's weight
static bool kart_weighs(const int kart, const int weight)
{
    return kart == PARADE_KART || KartInfo__getKartWeight(kart) == weight;
}

static int random_kart(unsigned int* const random, const int weight)
{
    int count = 0;
    for (int kart = 0; kart < KARTS; ++kart)
    {
        count += kart_weighs(kart, weight);
    }
    int pick = random_below(random, count);
    for (int kart = 0; kart < KARTS; ++kart)
    {
        if (kart_weighs(kart, weight) && pick-- == 0)
        {
            return kart;
        }
    }
    return PARADE_KART;
}

// One that no kart has, as eight karts have at most 16 of the 20
static int random_character(unsigned int* const random, unsigned int* const taken)
{
    int count = 0;
    for (int character = 1; character <= CHARACTERS; ++character)
    {
        count += !(*taken >> character & 1);
    }
    int pick = random_below(random, count);
    for (int character = 1; character <= CHARACTERS; ++character)
    {
        if (!(*taken >> character & 1) && pick-- == 0)
        {
            *taken |= 1u << character;
            return character;
        }
    }
    return 1;
}

// Before the karts are made (race_start_ex). LAN rolls from the race's seed, the same on every console.
static void random_players(RaceInfo* const info, const int rule)
{
    if (!rule)
    {
        return;
    }
    unsigned int random = info->lan ? info->random : info->random ^ time_base();
    const int players = info->players;
    unsigned int taken = 0;
    for (int kart = players; kart < info->karts; ++kart)
    {
        for (int seat = 0; seat < 2; ++seat)
        {
            const SCharDB* const db = info->kart_info[kart].drivers[seat].character;
            taken |= db ? 1u << db->id : 0;
        }
    }
    for (int kart = 0; kart < players; ++kart)
    {
        KartInfo* const kart_info = &info->kart_info[kart];
        int driver = kart_info->drivers[0].character->id, co_driver = kart_info->drivers[1].character->id;
        if (rule != RANDOM_KARTS)
        {
            driver = random_character(&random, &taken);
            co_driver = random_character(&random, &taken);
        }
        const int heavier = char_db(driver)->weight >= char_db(co_driver)->weight ? driver : co_driver;
        const int weight = char_db(heavier)->weight;
        int kart_id = kart_info->kart_db->id;
        if (rule != RANDOM_CHARACTERS)
        {
            kart_id = random_kart(&random, weight);
        }
        else if (!kart_weighs(kart_id, weight))
        {
            kart_id = char_db(heavier)->kart;
        }
        RaceInfo__setKart(info, kart, kart_id, driver, kart_info->drivers[0].pad, co_driver,
                          kart_info->drivers[1].pad);
        // RaceApp already gave the sound the old karts
        GameAudio_Parameters_setChrType(kart, kart_id);
        GameAudio_Parameters_setKartType(kart, KartInfo__getKartWeight(kart_id));
    }
}

static char s_cpu_characters STATE;     // the CPU characters setting the CPUs in gRaceInfo were picked with

// The characters the game assigns count as random
static void set_cpu_characters(RaceInfo* const info)
{
    const int mode = info->mode;

    if (s_cpu_characters == rule_cpu_characters || (mode != GRAND_PRIX && mode != VERSUS_RACE))
    {
        return;
    }
    s_cpu_characters = rule_cpu_characters;
    const int players = info->players, karts = info->karts;
    unsigned int taken = taken_characters(info, players);
    for (int kart = players; kart < karts; ++kart)
    {
        add_cpu(info, kart, &taken);
    }
}

// Runs once the characters are picked
CALL_HOOK(0x80162750, SceneMenu__setRaceData, set_race_data_ex)  // its only call
void set_race_data_ex(SceneMenu* menu)
{
    one_kart_race(menu);
    gp_set_race(menu);
    SceneMenu__setRaceData(menu);
    gp_players_set(menu);
    s_cpu_characters = 0;
    set_cpu_characters(&gRaceInfo);
    bot_pads(&gRaceInfo);
}

// Applies settings changed after the character select, on the cup and stage select
static void fit_cpus()
{
    RaceInfo* const info = &gRaceInfo;
    const int mode = info->mode;
    const int karts = info->karts, players = info->players;
    const bool battle = BATTLE_MODE(mode);
    const int wanted = mode == VERSUS_RACE ? versus_karts(players) : battle ? battle_karts(players) : karts;

    if (karts != wanted)
    {
        unsigned int taken = taken_characters(info, karts < wanted ? karts : wanted);
        for (int kart = karts; kart < wanted; ++kart)
        {
            add_cpu(info, kart, &taken);
        }
        info->karts = wanted;
        info->tiny = info->screens >= 3 && wanted >= 5;     // as RaceInfo::setRace does
    }
    set_cpu_characters(info);
    bot_pads(info);
}

static int free_character(SceneMenu* const menu)
{
    bool* const free = menu->free_characters;

    for (int i = 0; i < CHARACTERS; ++i)
    {
        if (free[i])
        {
            free[i] = 0;
            return i;
        }
    }
    return 0;
}

// With Duplicate characters SceneMenu::getCharSel can leave a CPU's second character unset, and setRaceData then
// reads far past the character table
CALL_HOOK(0x80165404, SceneMenu__getCharSel, cpu_characters_ex)
void cpu_characters_ex(SceneMenu* menu, int* first, int* second)
{
    *first = -1;
    *second = -1;
    SceneMenu__getCharSel(menu, first, second);
    if (*first < 0)
    {
        *first = free_character(menu);
    }
    if (*second < 0)
    {
        *second = free_character(menu);
    }
}

// Easy waits twice as long with items. Hard and brutal lose the rank speed control, wait half as long and can get
// three red shells.
static void set_cpu_level(const int level)
{
    write_code(CPU_CODE[RANK_SPEED].word, level >= CPU_HARD ? NOP : CPU_CODE[RANK_SPEED].retail);
    write_code(CPU_CODE[TRIPLE_REDS].word, level >= CPU_HARD ? NOP : CPU_CODE[TRIPLE_REDS].retail);
    for (int i = ITEM_WAITS; i < COUNT(CPU_CODE); ++i)
    {
        const unsigned int frames = CPU_CODE[i].retail & 0xFFFF;
        const unsigned int wait = level == CPU_EASY ? frames * 2 : level >= CPU_HARD ? frames / 2 : frames;
        write_code(CPU_CODE[i].word, (CPU_CODE[i].retail & 0xFFFF0000) | wait);
    }
}

// The CPU level's top speed, for CPUs and bots only
static float cpu_speed_factor(const KartBody* const body)
{
    const RaceInfo* const info = race_info();
    const int kart = body->kart;

    if (!race_cpu_level || !info || kart >= info->karts ||
        (kart_has_player(kart) && !kart_has_bot(info, kart)))
    {
        return 1.0f;
    }
    return CPU_SPEEDS[(int)race_cpu_level];
}

static bool only_bots_left(const RaceMgr* const race)
{
    const RaceInfo* const info = race->info;
    bool bots = 0;

    for (int i = 0; i < info->karts && i < RACE_KARTS; ++i)
    {
        if (kart_has_bot(info, i))
        {
            bots = 1;
        }
        else if (race->checkers[i]->balloons > 0 || bomb_still_in(i))
        {
            return 0;
        }
    }
    return bots;
}

// Balloon Battle also ends once only bots are left, unless the teams are tied on balloons
CALL_HOOK(0x801A0720, RaceDirector__checkRaceEndForBalloonBattle, balloon_battle_end_ex)  // in checkRaceEnd
bool balloon_battle_end_ex(RaceDirector* const director)
{
    const RaceMgr* const race = race_mgr();
    const bool over = only_bots_left(race);
    int balloons[2] = {0, 0};

    if (!with_teams())
    {
        return over || RaceDirector__checkRaceEndForBalloonBattle(director);
    }
    for (int i = 0; i < race->info->karts && i < RACE_KARTS; ++i)
    {
        if (race->checkers[i]->balloons > 0)
        {
            balloons[(int)s_teams[i]] += race->checkers[i]->balloons;
        }
    }
    const int red = balloons[RED_TEAM], blue = balloons[BLUE_TEAM];
    if (red && blue && (!over || red == blue))
    {
        return 0;
    }
    team_won(red > blue ? RED_TEAM : blue > red ? BLUE_TEAM : first_team());
    return 1;
}
