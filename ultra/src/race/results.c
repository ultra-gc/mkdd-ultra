// With Race results (a setting) the results at the end of a Grand Prix or Versus race stay on screen until P1 presses
// A, as in Tournament Edition. With more than one screen the place still slides off, or its big finish number would
// cover the lap times.

// The retail words, written at the start of a race with Race results off
static const CodeWord RESULTS_CODE[] = {
    CODE_HOOK(0x801513C4, 0x40800010),  // bge: the place slides off from frame 215 of the end (PLACE_SLIDE)
    CODE_HOOK(0x8014964C, 0x980D8610),  // stb r0: Race2D::calc fades the race screen out after J2DManager::hideRace2D
    CODE_HOOK(0x8014965C, 0x986D8610),  // stb r3: and then it's gone
    CODE_HOOK(0x80148D3C, 0x40820010),  // bne in Race2D::drawCourse: one or two screens lose the minimap at the goal
    // bgt in the kart function at 0x802D66F4: no cheering 1920 frames after the finish
    CODE_HOOK(0x802D6730, 0x41810094),
};
static const unsigned int RESULTS_ON[] = {NOP, NOP, NOP, 0x48000034 /* b 0x80148D70, the minimap */, NOP};
#define PLACE_SLIDE 0
// The lap times slide off with this bge. Not in RESULTS_CODE since 16:9 nops it for good (widescreen.c).
#define LAP_TIMES_SLIDE ((unsigned int*)0x8015186C)
#define LAP_TIMES_SLIDE_BGE 0x40800064
static void set_results(const bool on, const int screens)
{
    for (int i = 0; i < COUNT(RESULTS_CODE); ++i)
    {
        const bool kept = on && (i != PLACE_SLIDE || screens == 1);
        write_code(RESULTS_CODE[i].word, kept ? RESULTS_ON[i] : RESULTS_CODE[i].retail);
    }
    if (!setting_widescreen)
    {
        write_code(LAP_TIMES_SLIDE, on ? NOP : LAP_TIMES_SLIDE_BGE);
    }
}

// With Race results on, RaceDirector::doEnding also waits for P1 to press A
bool results_end(const bool done)
{
    return done && (!race_results || gpaGamePad[0]->trigger & PAD_A);
}

// The portraits slide to the middle one by one, from AdolescentSeagull's Demo Results Animation (mkdd.org), the variant
// whose portraits stay. This takes over Race2D::getGoalCharPos from frame 80 of the ending.
#define PORTRAIT_SLIDE 150              // ending frame the first portrait starts sliding in
#define PORTRAIT_AFTER 5                // frames between one portrait and the next
#define PORTRAIT_RIGHT 700              // how far right a portrait starts
#define PORTRAIT_STEP 35                // how far it moves per frame
#define PORTRAIT_WIDESCREEN 100.0f
#define PORTRAIT_TURNS ((float*)0x8037FF40)     // the rotation drawCourse draws each kart's portrait with
float results_portrait(Race2D* const race2d, const int frame, const int place, const int kart)
{
    const float* const spot = PauseManager__mspPauseManager->results->spots[place];
    GoalChar* const portrait = &race2d->portraits[kart];
    GoalCharAnm* const anm = &race2d->anms[kart];
    const int slid = frame - PORTRAIT_SLIDE - PORTRAIT_AFTER * place;
    float x;

    portrait->alpha = 255;
    PORTRAIT_TURNS[kart] = 0.0f;
    anm->frame = 0;
    anm->anms[0] = 0;
    anm->anms[1] = 1;
    portrait->y = spot[1];
    x = spot[0] - portrait->x;
    x += slid < 0 ? (float)PORTRAIT_RIGHT
         : slid < PORTRAIT_RIGHT / PORTRAIT_STEP ? (float)(PORTRAIT_RIGHT - PORTRAIT_STEP * slid) : 0.0f;
    if (setting_widescreen)
    {
        x += PORTRAIT_WIDESCREEN;
    }
    return x;
}

// drawCourse calls getGoalCharPos twice per portrait, with the kart in r18 and then in r17, which the stubs pass on
CALL_HOOK(0x801487EC, Race2D__getGoalCharPos, goal_char_pos_r18)  // in Race2D::drawCourse
CALL_HOOK(0x80148C08, Race2D__getGoalCharPos, goal_char_pos_r17)
void goal_char_pos_ex(Race2D* const race2d, const int frame, const int place, float* const x, const int kart)
{
    if (race_results && frame >= 80)
    {
        *x = results_portrait(race2d, frame, place, kart);
    }
    else
    {
        Race2D__getGoalCharPos(race2d, frame, place, x);
    }
}

LINK_HOOK(0x8019FF88, 0x7F84E378, results_wait)         // mr r4,r28 in RaceDirector::doEnding
asm(R"(
    .pushsection .text
    .globl goal_char_pos_r18
goal_char_pos_r18:
    mr      7, 18
    b       goal_char_pos_ex

    .globl goal_char_pos_r17
goal_char_pos_r17:
    mr      7, 17
    b       goal_char_pos_ex

    .globl results_wait
results_wait:
    stwu    1, -16(1)
    mflr    0
    stw     0, 20(1)
    mr      3, 28                   # isAllGoalAnmEnd
    bl      results_end
    mr      4, 3                    # the instruction that was here was mr r4,r28
    lwz     0, 20(1)
    mtlr    0
    addi    1, 1, 16
    blr
    .popsection
)");
