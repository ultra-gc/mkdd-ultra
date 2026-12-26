// After the picks every console shows the game's course select, or its stage select for a battle, as MKDD Extender
// does (AdolescentSeagull). There is no SequenceApp here, so the scene gets its own SceneFactory in its own heap inside
// NetGateApp's, created while every console sleeps. Its calc only runs until the scene closes, where SequenceApp would
// take over, and it reads console 1's first pad.
#define FADE_FRAMES 15                  // matches LAN Entry's fade
#define SCENE_SPARE 0x10000             // what NetGateApp's heap keeps free outside the scene's heap
#define SCENE_BACK 3                    // scene_state once closed: back to the previous screen
#define SCENE_PICKED 4                  // scene_state once closed: on to the race
enum
{
    SCENE_FADING = 1,                   // the picks fade out
    SCENE_SLEEPING,                     // waiting for every console to sleep
    SCENE_LOADING,                      // the scene's archives load in the background
    SCENE_WAKING,                       // waiting for every console to wake up
    SCENE_UP,
};

typedef struct
{
    union
    {
        FIELD(0x04, void*, heap);                   // mHeap
        FIELD(0x1C, void*, title_archive);          // mpTitleArc, titleline.arc
        FIELD(0x20, LANSelectMode*, select_mode);   // mpSelectMode
    };
} NetGateApp;
extern NetGateApp* NetGateApp__mspNetGateApp;

typedef struct
{
    union
    {
        FIELD(0x40, int, previous);                 // mPrevScene
        SIZE(0x48);
    };
} SequenceApp;

static struct
{
    char step;
    bool loaded;
    bool freeing;                       // free the heap once a preview still being read has landed
    int mode;                           // gRaceInfo.mode from before the scene, restored by scene_free
    void* heap;
    SceneFactory* factory;
    Scene* scene;
} s_scene STATE;
static SequenceApp s_sequence STATE;    // stands in for SequenceApp while the scene inits

static bool course_stages()
{
    return gLANPlayInfo.mode != 0;
}

static void fade(const bool in)
{
    JUTFader* const fader = System__mspDisplay->fader;
    if (fader)
    {
        (in ? fader->vtable->start_fade_in : fader->vtable->start_fade_out)(fader, FADE_FRAMES);
    }
}

static bool faded_out()
{
    const JUTFader* const fader = System__mspDisplay->fader;
    return !fader || fader->status == FADER_BLACK;
}

static int scene_type()
{
    return course_stages() ? SCENE_MAP_SELECT : SCENE_COURSE;
}

static int scene_state()
{
    return course_stages() ? ((SceneMapSelect*)s_scene.scene)->scene_state
                           : ((SceneCourseSelect*)s_scene.scene)->scene_state;
}

static void scene_load_task(void* const unused)
{
    (void)unused;
    SceneFactory__loadData(s_scene.factory, scene_type(), s_scene.heap);
    s_scene.loaded = 1;
}

// Creates the heap and a SceneFactory that uses NetGateApp's titleline.arc, then loads the other archives in the
// background
static void scene_load()
{
    void* const parent = NetGateApp__mspNetGateApp->heap;
    s_scene.heap = JKRExpHeap__create(JKRHeap__getFreeSize(parent) - SCENE_SPARE, parent, 0);
    s_scene.factory = SceneFactory__SceneFactory(operator_new(sizeof(SceneFactory), s_scene.heap, 4));
    s_scene.factory->archives[TITLELINE_ARCHIVE] = NetGateApp__mspNetGateApp->title_archive;
    SceneFactory__sInstance = s_scene.factory;
    s_scene.loaded = 0;
    lan_scene = 1;
    if (!JKRTask__request(System__mspLoTask, scene_load_task, 0, 0))
    {
        scene_load_task(0);
    }
}

// The lists and the custom course left over from other menus differ per console, so reset them on every console
static void scene_lists_alike()
{
    List* const lists[] = {&s_courses, &s_stages};
    for (int i = 0; i < COUNT(lists); ++i)
    {
        lists[i]->on = 0;
        lists[i]->tab = lists[i]->row = lists[i]->top = 0;
        list_reset(lists[i]);
    }
    custom_course = 0;
    s_page_of_stages = 0;
}

// Creates the scene as SequenceApp does: the course select for a race, the stage select for a battle
static void scene_make()
{
    scene_lists_alike();
    void* const previous = JKRHeap__becomeCurrentHeap(s_scene.heap);
    s_scene.mode = gRaceInfo.mode;
    gRaceInfo.mode = VERSUS_RACE + gLANPlayInfo.mode;   // mode 1 and 2 are a balloon battle and Shine Thief
    s_scene.scene = SceneFactory__createScene(s_scene.factory, scene_type(), s_scene.heap);
    s_sequence.previous = SCENE_MENU;
    SequenceApp__mspSequenceApp = &s_sequence;
    s_scene.scene->vtable->init(s_scene.scene);
    SequenceApp__mspSequenceApp = 0;
    JKRHeap__becomeCurrentHeap(previous);
}

// Going back to the picks, the heap is destroyed once no preview is still being read into it, since every console
// reads at its own pace. Going on to the race it is freed with NetGateApp's heap; the course loads after any preview.
static void scene_heap_free()
{
    if (s_scene.freeing && !read_busy())
    {
        read_finished();
        JKRHeap__destroy(s_scene.heap);
        s_scene.freeing = 0;
    }
}

static void scene_free(const bool to_race)
{
    GXDrawDone();                       // the frame may still be drawing the scene
    s_scene.scene->vtable->destroy(s_scene.scene, 1);
    SceneFactory__destroy(s_scene.factory, 1);
    s_scene.freeing = !to_race;
    scene_heap_free();
    MenuBackground__mspMenuBackground = 0;
    Cup2D__mspCup2D = 0;
    BattleName2D__mspBattleName2D = 0;
    s_glyph_pixels = 0;
    gRaceInfo.mode = s_scene.mode;
    s_scene.step = 0;
    lan_scene = 0;
}

// The game's roulettes, L+R on the cup and stage select, pick from the time, which differs per console
CALL_HOOK(0x8016C68C, OSGetTime, roulette_time_ex)  // in SceneCourseSelect's roulette
CALL_HOOK(0x80174D58, OSGetTime, roulette_time_ex)  // in SceneMapSelect's
unsigned long long roulette_time_ex()
{
    return roulette_random();
}

// Their init asks SequenceApp to get the next scene ready, which LAN play skips
CALL_HOOK(0x8016A170, SequenceApp__ready, scene_ready_ex)  // in SceneCourseSelect::init
CALL_HOOK(0x8016A1A0, SequenceApp__ready, scene_ready_ex)
CALL_HOOK(0x80173E48, SequenceApp__ready, scene_ready_ex)  // in SceneMapSelect::init
bool scene_ready_ex(void* const app, const int type)
{
    return lan_scene || SequenceApp__ready(app, type);
}

// The scene reads gpaGamePad[0], so point it at console 1's pad while it runs
static void scene_calc()
{
    KartGamePad* const own = gpaGamePad[0];
    gpaGamePad[0] = gpaKartPad[0];
    s_scene.scene->vtable->calc(s_scene.scene);
    gpaGamePad[0] = own;
}

// From the picks to the scene and back, or on to the race with the course or stage it picked
static void scene_go_on()
{
    NetGameMgr* const net = NetGameMgr__mspNetGameMgr;
    switch (s_scene.step)
    {
    case 0:
        fade(0);
        s_pick_since.closing = 0;
        s_scene.step = SCENE_FADING;
        break;
    case SCENE_FADING:
        if (faded_out())
        {
            NetGameMgr__sleep(net);
            s_scene.step = SCENE_SLEEPING;
        }
        break;
    case SCENE_SLEEPING:
        if (net->state == NET_ASLEEP && !s_scene.freeing)
        {
            scene_load();
            s_scene.step = SCENE_LOADING;
        }
        break;
    case SCENE_LOADING:
        if (s_scene.loaded)
        {
            scene_make();
            NetGameMgr__awake(net);
            NetGameMgr__initPadConv(net);
            s_scene.step = SCENE_WAKING;
        }
        break;
    case SCENE_WAKING:
        if (net->state == NET_RUNNING)
        {
            s_scene.step = SCENE_UP;
        }
        break;
    case SCENE_UP:
        if (scene_state() < SCENE_BACK)
        {
            scene_calc();
        }
        else if (scene_state() == SCENE_PICKED)
        {
            scene_free(1);
            lan_picking = PICKED;
        }
        else
        {
            scene_free(0);
            for (int kart = 0; kart < s_pick_karts; ++kart)
            {
                pick_step(kart, PICK_KART);
            }
            s_pick_since.opened = 0;
            s_pick_since.closing = LONG_AGO;
            lan_picking = PICKING;
            fade(1);
        }
        break;
    }
}

// Loads the course console 1 picked on the course select instead of SELECT MODE's. On a CUSTOM page every console
// loads the course it has in that place, in the slot of the course it replaces, so the consoles need the same paks.
CALL_HOOK(0x801DA0CC, ResMgr__loadCourseData, lan_course_ex)  // in NetGateApp::calc
void lan_course_ex(const int id, const int order)
{
    const int place = lan_place, custom = lan_custom;
    (void)id;
    custom_course = custom + 1;
    ResMgr__loadCourseData(custom >= 0              ? COURSE_IDS[s_custom_courses[custom].slot]
                           : course_stages() ? SceneMapSelect__mMapData[place].id
                                             : SceneCourseSelect__mCourseData[place].id,
                           order);
}
