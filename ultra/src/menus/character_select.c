// Adds duplicate characters to the character select, with the 3D preview fix they need, and shows the kart stats

extern const unsigned char SceneMenu__mKartPerf[];  // stars for speed, accel and weight
#define BOX_BOTTOM 393        // inside the box frames
#define ONE_KART_TOP 225      // with one kart the missing stats go in a row above OK?
#define ONE_KART_RIGHT 495
#define ONE_KART_SIZE 13
#define STARS 5
#define STAR_GAP 3            // between a stat and its stars
#define LABEL_TOP 0xA0E8FFFF  // the blue the game uses for SPEED
#define LABEL_BOTTOM 0x37A0FFFF
#define STAR_TOP 0xFFD700FF
#define STAR_BOTTOM 0xFF8200FF
#define STATS_BAND 0x040C24C0
#define KING_BOO 19                     // ECharID. The preview draws a shine around him
#define SHINE_SIZE 1.75f                // times his size, as in CharacterSelect3D::calc
static const int SEAT_LIGHTS[2] = {1, 4};               // GX_LIGHT0 for the seat at the right, GX_LIGHT2 at the left

typedef void ExModelFn(ExModel* model, unsigned int view);

struct ExModelVtable
{
    union
    {
        FIELD(0x18, ExModelFn*, update);
        FIELD(0x20, ExModelFn*, set_current_view_no);
    };
};

typedef void* LightFn(LightObj* light);

typedef struct
{
    union
    {
        FIELD(0x0C, LightFn*, get_effect_mtx);
    };
} LightObjVtable;

struct LightObj
{
    union
    {
        FIELD(0x00, const LightObjVtable*, vtable);
    };
};

typedef struct
{
    union
    {
        FIELD(0x0C, Mtx*, joints);                  // mWorldMatrices, one per joint
    };
} J3DMtxBuffer;

struct J3DModel
{
    union
    {
        FIELD(0x84, J3DMtxBuffer*, mtx_buffer);     // mMtxBuffer
    };
};

typedef struct
{
    union
    {
        FIELD(0x48, J3DDrawBuffer*, buffers[2]);    // opaque, translucent
        FIELD(0x50, int, draw_mode);
    };
} J3DSys;
extern J3DSys j3dSys;

// In SceneMenu::setCharacterFlag. With Duplicate characters on, skips clearing the characters other players have, so
// only the locked ones stay locked.
BRANCH_HOOK(0x801639D4, 0x38800000, same_characters)  // li r4,0
asm(R"(
    .pushsection .text
    .globl same_characters
same_characters:
    lis     12, setting_duplicate_characters@ha
    lbz     12, setting_duplicate_characters@l(12)
    cmpwi   12, 0
    bne     1f
    li      4, 0                    # the instruction that was here
    b       same_characters_return
1:  b       SceneMenu__setCharacterFlag_locked
    .popsection
)");

// The 3D preview has one model per character. One model in two seats links its packets to themselves and hangs the
// menu, so CharacterSelect3D::calc only gets the first seat of a character. After its box is drawn we calculate and
// draw every other seat again, King Boo's shine included.
static char s_preview_again[PREVIEW_PLAYERS][2] STATE;

static void double_seats(CharacterSelect3D* const preview)
{
    for (int box = 0; box < PREVIEW_PLAYERS; ++box)
    {
        for (int seat = 0; seat < 2; ++seat)
        {
            const PreviewSeat* const at = &preview->seats[box][seat];
            s_preview_again[box][seat] = 0;
            for (int before = 0; before < 2 * box + seat && at->shown; ++before)
            {
                const PreviewSeat* const other = &preview->seats[before / 2][before % 2];
                s_preview_again[box][seat] |= other->shown && other->character == at->character;
            }
        }
    }
    for (int box = 0; box < PREVIEW_PLAYERS; ++box)
    {
        for (int seat = 0; seat < 2; ++seat)
        {
            if (s_preview_again[box][seat])
            {
                preview->seats[box][seat].shown = 0;
            }
        }
    }
}

// Draws a seat the way calc and draw would have
static void draw_seat_again(CharacterSelect3D* const preview, const int box, const int seat)
{
    const PreviewSeat* const at = &preview->seats[box][seat];
    const int character = at->character;
    J3DModelData* const model_data = preview->characters[character - 1].data;
    ExModel* const model = preview->characters[character - 1].model;
    ExModel* const shine = preview->shine;
    LightObj* const light = preview->lights[2 * seat];
    J3DSys* const j3d = &j3dSys;
    J3DDrawBuffer** const buffers = j3d->buffers;

    buffers[0] = preview->opaque[box];
    buffers[1] = preview->translucent[box];
    J3DDrawBuffer__frameInit(buffers[0]);
    J3DDrawBuffer__frameInit(buffers[1]);
    ExModel__setLightMask(model_data, SEAT_LIGHTS[seat]);
    CharacterSelect3D__calcCharacter(preview, box, seat, character, at->position, at->rotation, at->scale);
    if (character == KING_BOO)
    {
        const int root = JUTNameTab__getIndex(model_data->joint_names, "skl_root");
        Mtx* const joints = model->models[0]->mtx_buffer->joints;
        const float size = at->scale * SHINE_SIZE;
        const float scale[3] = {size, size, size};

        shine->vtable->set_current_view_no(shine, 0);
        ExModel__setBaseTRMtx(shine, joints[root]);
        ExModel__setBaseScale(shine, scale);
        shine->vtable->update(shine, 0);
    }
    model->vtable->set_current_view_no(model, 0);
    ExModel__setEffectMtx(model, light->vtable->get_effect_mtx(light), 1);
    j3d->draw_mode = 3;
    J3DDrawBuffer__draw(buffers[0]);
    j3d->draw_mode = 4;
    J3DDrawBuffer__draw(buffers[1]);
    if (character == KING_BOO)
    {
        SimpleDrawer drawer;

        SimpleDrawer__SimpleDrawer(&drawer);
        SimpleDrawer__drawInit(&drawer, shine);
        while (SimpleDrawer__loadPreDrawSetting(&drawer))
        {
            ExModel__simpleDraw(shine, 0, 0, 1);
        }
    }
}

CALL_HOOK(0x80159830, CharacterSelect3D__draw, preview_draw_ex)  // in SceneMenu::draw
void preview_draw_ex(CharacterSelect3D* const preview, const int box, const float aspect)
{
    CharacterSelect3D__draw(preview, box, s_wide_on ? aspect * WIDE_STRETCH : aspect);
    for (int seat = 0; seat < 2; ++seat)
    {
        if (s_preview_again[box][seat])
        {
            draw_seat_again(preview, box, seat);
        }
    }
}

// The game's three stats, then offroad speed, mini-turbo frames and steering from the kart's .set
static const char* const STAT_NAMES[] = {"SPEED", "ACCEL.", "WEIGHT", "OFFROAD", "TURBO", "HANDLING"};
#define GAME_STATS 3
static const short STAT_OFFSETS[] = {0x58, 0x80, 0xB4};
static const float STAT_STEPS[][STARS - 1] = {{71, 77, 83, 89}, {15, 15, 25, 25}, {1.0f, 1.5f, 2.0f, 3.0f}};
// The boxes for one to four karts, inside their frames
static const short BOX_LEFT[][4] = {{37}, {37, 318}, {31, 220, 408}, {28, 170, 312, 453}};
static const short BOX_RIGHT[][4] = {{573}, {290, 571}, {196, 385, 574}, {152, 294, 436, 577}};

static void kart_stars(const int place, char* const stars)
{
    const unsigned char* const perf = SceneMenu__mKartPerf + GAME_STATS * place;
    const int kart = SceneMenu__mKartIndex[place];
    // As KartBody::setupBody reads it, from MRAM.arc, which stays in memory
    const char* const setting =
        kart >= 0 && kart < KARTS ? ResMgr__getPtrFromArchive(0, kartBody_settingPtr2[kart][0]) : 0;

    for (int i = 0; i < GAME_STATS; ++i)
    {
        stars[i] = perf[i];
    }
    for (int i = 0; i < COUNT(STAT_OFFSETS); ++i)
    {
        char* const star = &stars[GAME_STATS + i];
        *star = setting ? 1 : 0;
        for (int step = 0; step < STARS - 1 && setting; ++step)
        {
            if (*(const float*)(setting + STAT_OFFSETS[i]) >= STAT_STEPS[i][step])
            {
                ++*star;
            }
        }
    }
}

static void draw_stats(const int left, const int right, const int top, const int size, const char* const stars,
                       const int first, const int count, const int rows)
{
    const int columns = count / rows, step = size - 1;
    int widths[COUNT(STAT_NAMES)], total = 0;

    for (int column = 0; column < columns; ++column)
    {
        widths[column] = 0;
        for (int row = 0; row < rows; ++row)
        {
            const char* const name = STAT_NAMES[first + column * rows + row];
            const int width = line_width(name, size);
            if (width > widths[column])
            {
                widths[column] = width;
            }
        }
        widths[column] += STAR_GAP;
        total += widths[column] + STARS * step + 2;
    }
    const ResTIMG* const star = image_named("sc_mp_point.bti");
    const int gap = (right - left - total) / (columns + 1);
    int x = left + gap;
    for (int column = 0; column < columns; ++column)
    {
        for (int row = 0; row < rows; ++row)
        {
            const int stat = first + column * rows + row, y = top + row * (size + 1);
            draw_line(x, y, size, STAT_NAMES[stat], LABEL_TOP, LABEL_BOTTOM);
            if (!star)
            {
                continue;
            }
            J2DPicture* const stamp = picture(star, CLEAR, WHITE, STAR_TOP, STAR_BOTTOM);
            for (int i = 0; i < stars[stat]; ++i)
            {
                const int star_x = x + widths[column] + i * step;
                draw_part(stamp, star_x, y - 1, star_x + size + 1, y + size, 0, 0, 1, 1);
            }
        }
        x += widths[column] + STARS * step + 2 + gap;
    }
}

static bool choosing_kart(const MenuBox* const box)
{
    return box->characters[0] >= 0 && box->characters[0] < CHARACTERS && box->characters[1] >= 0 &&
           box->characters[1] < CHARACTERS && box->kart >= 0 && box->kart < KARTS && box->step != STEP_DONE;
}

static int stats_size(const int last)
{
    return last == 1 ? 11 : 10;
}

static int stats_rows(const int last)
{
    return last == 1 ? 3 : 6;
}

static int stats_top(const int last)
{
    return last == 0 ? ONE_KART_TOP : BOX_BOTTOM - 3 - stats_rows(last) * (stats_size(last) + 1);
}

// Where a new skin's name shows in place of the stats
static int stats_middle(const int last)
{
    return last == 0 ? ONE_KART_TOP + ONE_KART_SIZE / 2 : (stats_top(last) - 3 + BOX_BOTTOM) / 2;
}

// With one kart the game shows three stats and we add the other three in the same plain style. With more karts all
// six go in a band at the bottom of each box. A box with its bit set in hidden shows a skin name instead.
static void draw_kart_stats(const SceneMenu* const scene, const unsigned int hidden)
{
    const int last = scene->last_box;

    if (last < 0 || last >= COUNT(BOX_LEFT))
    {
        return;
    }
    set_port(scene->ortho);
    for (int k = 0; k <= last; ++k)
    {
        const MenuBox* const box = &scene->boxes[k];
        if (!choosing_kart(box) || hidden >> k & 1)
        {
            continue;
        }
        char stars[COUNT(STAT_NAMES)];
        kart_stars(box->kart, stars);
        const int left = BOX_LEFT[last][k], right = BOX_RIGHT[last][k], top = stats_top(last);
        if (last == 0)
        {
            draw_stats(left, ONE_KART_RIGHT, top, ONE_KART_SIZE, stars, GAME_STATS, COUNT(STAT_NAMES) - GAME_STATS,
                       1);
            continue;
        }
        draw_fill(left, top - 3, right, BOX_BOTTOM, STATS_BAND);
        draw_stats(left, right, top, stats_size(last), stars, 0, COUNT(STAT_NAMES), stats_rows(last));
    }
}
