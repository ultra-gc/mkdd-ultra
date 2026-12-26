// X and Y on the character select pick skins for karts and characters. MRAM.arc stays in memory whole, so a skin
// from our skins.bin (made by skins.py, read through storage/content.c) is read over the kart's or character's files
// in it, and the original is read back from MRAM.arc on the disc. The 3D preview's models point into those files, so a
// skin with a different layout gets its preview model rebuilt. mram.c gives the skins their room in MRAM.arc, and
// skin_voices.c puts a character skin's voices into ARAM.

#define TARGETS (KARTS + CHARACTERS)  // the karts, then the characters, by ID
#define TOAD 17                   // ECharID
#define TOADETTE 18
#define KOOPA_KART 7              // EKartID. These two have six wheels.
#define DIDDY_KART 9
extern const int SceneMenu__mCharIndex[CHARACTERS];   // each face's ECharID, in top and bottom pairs
#define FACE_LEFT 44              // the first column of faces, then every FACE_STEP tenths
#define FACE_STEP 580
#define FACE_ABOVE 62             // a name for the top row ends here, above the cursor's tag
#define FACE_BELOW 208            // a name for the bottom row starts here
#define SKIN_LABEL_HEIGHT 24
#define SKIN_LABEL_SIZE 16
#define SKIN_LABEL_SMALL 12       // for a name too long for a kart's box
#define SKIN_LABEL_FRAMES 300     // after X or Y, the last SKIN_LABEL_FADE fading out
#define SKIN_LABEL_FADE 30
#define SKIN_ORIGINAL "ORIGINAL"  // for what has no other skins
#define SKIN_LABEL_PAD 8
#define SKIN_LABEL_LOW 377        // a kart in three or four boxes
// Which skin out of how many, as wide as a cursor's tag. For a character it replaces the tag.
#define COUNT_NAME_GAP 3
#define COUNT_SIDE_GAP 6
#define TAG_ABOVE (-35)
#define TAG_BELOW 95
#define FAR_MODEL "driver_200.bmd"  // from far away, with three or four screens
#define FULL_MODEL "driver.bmd"

// The 3D preview (CharacterSelect3D in game.h)
#define CALCS (2 * MOTIONS)
#define HAIR CHARACTERS
#define HAIR_MODEL "/Driver/Kinopico/kinoko_hair.bmd"
#define MODELS (CHARACTERS + 1 + KARTS)  // the characters, the hair, then the karts
#define UNSEEN_FRAMES 60              // a rebuilt model unseen this long is freed
#define MODEL_ROOM 0x20000            // the most one takes, with room to spare
#define ALL_THAT_IS_LEFT 0xFFFFFFFF   // JKRSolidHeap::create
#define SCALING 0xF                   // in the joint flags (2 in the game's models, 1 in most mods)
#define SHAPE_DRAW_MASK 0xF000        // in a J3DShape's flags
#define SHAPE_DRAW 0x2000
#define CHARACTER_LOADING 0x11020030  // J3DModelLoaderDataBase::load flags
#define KART_LOADING 0x18020010
#define SHARED_DL 0x40000             // J3DModelData::newSharedDisplayList
#define MODEL_FLAGS 0x1080202         // ExModel::createModel
#define KART_LIGHT 2                  // ExModel::setLightMask
extern const float j3dDefaultMtx[3][4];  // the identity
static const int KART_PARTS[KART_PART_COUNT] = {0, 1, 2, 5, 4};   // KartDataId: body, arm, shock, right and left tire

struct J3DShape
{
    union
    {
        FIELD(0x0C, unsigned int, flags);
    };
};

struct place
{
    const char* path;             // in MRAM.arc or race2d.arc
    int size;                     // of the biggest of its skins
};

struct skin
{
    const char* name;
    int layout;                   // skins with the same layout can be read over each other in the preview
    int far;                      // no FAR_MODEL of its own, so driver.bmd is used far away
    int first;                    // first of its files in the index, one per place
    int voices;                   // the first of its voice blobs, one per region of its target, or -1 for none
};

struct target
{
    int first_place, places;
    int first_skin, skins;        // the original first
    int first_region, regions;    // in the voice regions, a character's waves in the voice banks
};

struct voice_region
{
    int bank;                     // in VOICE_FILES
    unsigned int start, size;     // in its .aw
};

struct voice_blob
{
    int at;                       // from the files in SKINS_FILE, or -1 for the retail bytes
    int first_wave, waves;        // in the voice waves, for a packed bank
};

// A clip's place in a packed bank, set in its wave table
struct voice_wave
{
    int id;
    unsigned int rate;            // the bits of a float
    unsigned int offset, bytes, samples;
};

#include "skins.h"                // dol_patch.py: SKINS_ROOM, ITEMS_ROOM, SKIN_FOLDERS, VOICE_FILES

// The skin index and files (skins.py). The index goes into the keep heap, which dol_patch.py grows by SKINS_ROOM for
// it and MRAM.arc's growth. Without the index each target only has its original.
#define SKINS_FILE "skins.bin"          // one of our own files (storage/content.c)
#define SKIN_INDEX_VERSION 1            // skins.py
#define SKIN_INDEX_HEAD 11              // words: the version, its size, the growth, then the counts of tables and names

static struct
{
    const struct target* targets;       // TARGETS entries
    const struct place* places;
    const int (*files)[2];
    const struct skin* skins;
    const struct voice_region* regions;
    const struct voice_blob* blobs;
    const struct voice_wave* waves;
    int place_count;
    unsigned int growth;                // of MRAM.arc
    unsigned int files_at;              // in SKINS_FILE; file offsets are relative to it
} s_skin_index STATE;
static struct target s_no_skins STATE;

static const struct target* skin_target(const int target)
{
    return s_skin_index.targets ? &s_skin_index.targets[target] : &s_no_skins;
}

static bool skin_fits(const unsigned int first, const unsigned int count, const unsigned int all)
{
    return first <= all && count <= all - first;
}

// Points the tables into the index; false if one overlaps the next or runs past the end
static bool skin_index_take(unsigned int* const words, const unsigned int size)
{
    static const unsigned char WORDS[] = {sizeof(struct target) / 4, sizeof(struct place) / 4, 2,
                                          sizeof(struct skin) / 4, sizeof(struct voice_region) / 4,
                                          sizeof(struct voice_blob) / 4, sizeof(struct voice_wave) / 4};
    const unsigned int* const count = words + 3;   // TARGETS, then the other tables' counts, then the name bytes
    unsigned int* table[COUNT(WORDS)];
    unsigned int at = SKIN_INDEX_HEAD;
    if (size < SKIN_INDEX_HEAD * 4 || words[0] != SKIN_INDEX_VERSION || count[0] != TARGETS)
    {
        return 0;
    }
    for (int i = 0; i < COUNT(WORDS); ++i)
    {
        table[i] = words + at;
        if (count[i] > size / 4 / WORDS[i])
        {
            return 0;
        }
        at += count[i] * WORDS[i];
        if (at > size / 4)
        {
            return 0;
        }
    }
    const char* const names = (const char*)(words + at);
    const unsigned int name_bytes = count[COUNT(WORDS)];
    if (name_bytes > size - at * 4 || (name_bytes && names[name_bytes - 1]))
    {
        return 0;
    }
    struct place* const places = (struct place*)table[1];
    struct skin* const skins = (struct skin*)table[3];
    for (unsigned int i = 0; i < count[1]; ++i)
    {
        const unsigned int name = (unsigned int)places[i].path;
        // Place sizes stay 32-byte aligned for disc reads
        if (name >= name_bytes || places[i].size <= 0 || places[i].size & 31)
        {
            return 0;
        }
        places[i].path = names + name;
    }
    for (unsigned int i = 0; i < count[3]; ++i)
    {
        const unsigned int name = (unsigned int)skins[i].name;
        if (name >= name_bytes)
        {
            return 0;
        }
        skins[i].name = names + name;
    }
    const struct target* const targets = (const struct target*)table[0];
    const struct voice_region* const regions = (const struct voice_region*)table[4];
    const struct voice_blob* const blobs = (const struct voice_blob*)table[5];
    for (int t = 0; t < TARGETS; ++t)
    {
        const struct target* const target = &targets[t];
        if (!skin_fits(target->first_place, target->places, count[1]) ||
            !skin_fits(target->first_skin, target->skins, count[3]) ||
            !skin_fits(target->first_region, target->regions, count[4]) || target->places > 31)
        {
            return 0;
        }
        for (int k = 0; k < target->skins; ++k)
        {
            const struct skin* const skin = &skins[target->first_skin + k];
            if (!skin_fits(skin->first, target->places, count[2]) ||
                (skin->voices != -1 && !skin_fits(skin->voices, target->regions, count[5])))
            {
                return 0;
            }
        }
    }
    for (unsigned int i = 0; i < count[4]; ++i)
    {
        if ((unsigned int)regions[i].bank >= VOICE_BANKS)
        {
            return 0;
        }
    }
    for (unsigned int i = 0; i < count[5]; ++i)
    {
        if (!skin_fits(blobs[i].first_wave, blobs[i].waves, count[6]))
        {
            return 0;
        }
    }
    s_skin_index.targets = targets;
    s_skin_index.places = places;
    s_skin_index.files = (const int(*)[2])table[2];
    s_skin_index.skins = skins;
    s_skin_index.regions = regions;
    s_skin_index.blobs = blobs;
    s_skin_index.waves = (const struct voice_wave*)table[6];
    s_skin_index.place_count = count[1];
    s_skin_index.growth = words[2];
    return 1;
}

// Reads the index into the end of the keep heap, if it and MRAM.arc's growth fit in SKINS_ROOM
static void skins_index_read(void* const heap)
{
    static unsigned int head[SKIN_INDEX_HEAD + 5] __attribute__((aligned(32))) STATE;
    Content file;
    if (!content_open(&file, SKINS_FILE))
    {
        return;
    }
    bool read = content_read(&file, head, sizeof(head), 0);
    const unsigned int size = head[1], room = (size + 31) & ~31;
    read &= head[0] == SKIN_INDEX_VERSION && size >= sizeof(head) && size <= SKINS_ROOM - 64 && room <= file.size;
    unsigned int* const index = read ? operator_new(room, heap, -32) : 0;
    read = index && content_read(&file, index, room, 0) && skin_index_take(index, size) &&
           s_skin_index.growth <= SKINS_ROOM - 64 - room;
    content_close(&file);
    if (!read)
    {
        s_skin_index.targets = 0;
        s_skin_index.growth = 0;
        return;
    }
    s_skin_index.files_at = room;
}

static char s_skin[TARGETS] STATE;     // 0 for the original
static bool s_voices_unsent STATE;     // the task queue was full, so skins_calc tries again
static void queue_voices(void);        // skin_voices.c
static signed char s_label_targets[4] STATE;  // per box what X and Y turn
static short s_label_frames[4] STATE;         // frames its name still shows

// A shown model that doesn't fit the current files is rebuilt in its own heap. That heap is freed once the model is
// unseen for a while or no longer fits, and then the preview's original goes back.
static CharacterSelect3D* s_preview STATE;
static void* s_preview_heap STATE;
// A character's J3DModelData, J3DModel and J3DMtxCalcs, or a kart's parts
static void* s_custom_models[MODELS][2 + CALCS > KART_PART_COUNT ? 2 + CALCS : KART_PART_COUNT] STATE;
static char s_custom_layouts[MODELS] STATE;   // of the files the preview's originals were built from
static char s_layouts[MODELS] STATE;       // of those the current model was built from
static void* s_heaps[MODELS] STATE;        // a rebuilt model's heap
static char s_unseen[MODELS] STATE;

// MRAM.arc's data, and whether each place a skin replaces could grow, else no skins load (mram.c)
static const unsigned char* s_mram_data STATE;
static bool s_mram_grown STATE;
static int mram_disc_offset(const char* file);

#define SKIN_CHANGES_HEAD 256           // bytes in the first read of a skin file's changes

// Applies a file stored as changes to the game's file (file_entry in skins.py), after the original is read. Layout:
// size, count, then each change's offset, length and bytes, in words. Briefly read into the system heap.
static bool read_changes(Content* const skins, char* const at, const int* const file)
{
    static unsigned char head[SKIN_CHANGES_HEAD] __attribute__((aligned(32))) STATE;
    const unsigned int from = s_skin_index.files_at + -2 - file[0];
    if (!content_read(skins, head, sizeof(head), from))
    {
        return 0;
    }
    // Most fit the first read. skins.py keeps them under half the file.
    const unsigned int size = big_endian(head, 4), room = file[1];
    unsigned char* const changes = size < 8 || size > room ? 0 : size <= sizeof(head) ? head
                                   : operator_new(size, JKRHeap__sSystemHeap, 32);
    if (!changes)
    {
        return 0;
    }
    bool read = changes == head || content_read(skins, changes, size, from);
    const unsigned char* change = changes + 8;
    for (unsigned int i = read ? big_endian(changes + 4, 4) : 0; read && i > 0; --i)
    {
        const unsigned int left = changes + size - change;
        const unsigned int offset = left >= 8 ? big_endian(change, 4) : 0;
        const unsigned int length = left >= 8 ? big_endian(change + 4, 4) : 0;
        read = left >= 8 && offset <= room && length <= room - offset && ((length + 3) & ~3) <= left - 8;
        if (read)
        {
            __builtin_memcpy(at + offset, change + 8, length);
            change += 8 + ((length + 3) & ~3);
        }
    }
    DCFlushRange(at, file[1]);
    if (changes != head)
    {
        JKRHeap__free(changes, JKRHeap__sSystemHeap);
    }
    return read;
}

// Where read_files reads a file: MRAM.arc in the first pass, skins.bin in the second
static int skin_file_at(const int file, const int place, const int pass)
{
    const int at = s_skin_index.files[file][0];
    if (pass == 0)
    {
        return at < 0 ? mram_disc_offset(JKRFileLoader__getGlbResourceByPath(s_skin_index.places[place].path)) : 0;
    }
    return at < -1 ? -2 - at : at;
}

static bool read_files(const int target, const int skin)
{
    const struct target* const places = skin_target(target);
    Content skins;
    DVDFileInfo game;
    bool done = 1;
    if (!s_mram_grown || skin < 0 || skin >= places->skins)
    {
        return 0;
    }
    const int first = s_skin_index.skins[places->first_skin + skin].first;

    for (int i = 0; i < places->places; ++i)
    {
        const char* const at = JKRFileLoader__getGlbResourceByPath(s_skin_index.places[places->first_place + i].path);
        // DVD reads need 32-byte aligned addresses
        if (!at || (int)at & 31 || s_skin_index.files[first + i][1] > s_skin_index.places[places->first_place + i].size)
        {
            return 0;
        }
    }
    if (!content_open(&skins, SKINS_FILE))
    {
        return 0;
    }
    if (!DVDOpen(MRAM_PATH, &game))
    {
        content_close(&skins);
        return 0;
    }
    GXDrawDone();  // the GPU may still be drawing from them
    // The game's own files first, then skins.bin, each in disc order, since seeking back is slow
    for (int pass = 0; pass < 2; ++pass)
    {
        unsigned int to_read = (1u << places->places) - 1;
        while (to_read)
        {
            int i = -1;
            for (int k = 0; k < places->places; ++k)
            {
                if (to_read >> k & 1 && (i < 0 || skin_file_at(first + k, places->first_place + k, pass) <
                                                      skin_file_at(first + i, places->first_place + i, pass)))
                {
                    i = k;
                }
            }
            to_read &= ~(1u << i);
            const int* const file = s_skin_index.files[first + i];
            char* const at = JKRFileLoader__getGlbResourceByPath(s_skin_index.places[places->first_place + i].path);
            if (pass == 0 && file[0] < 0)
            {
                DCInvalidateRange(at, file[1]);
                done &= s_mram_data && DVDReadPrio(&game, at, file[1], mram_disc_offset(at), DVD_PRIORITY) == file[1];
            }
            else if (pass == 1 && file[0] >= 0)
            {
                done &= content_read(&skins, at, file[1], s_skin_index.files_at + file[0]);
            }
            else if (pass == 1 && file[0] < -1)
            {
                done &= read_changes(&skins, at, file);
            }
        }
    }
    content_close(&skins);
    DVDClose(&game);
    GXInvalidateTexAll();
    return done;
}

// On failure reads the previous skin again, so the files don't end up half one and half the other
static bool read_skin(const int target, const int skin)
{
    if (read_files(target, skin))
    {
        return 1;
    }
    read_files(target, s_skin[target]);
    return 0;
}


static int files_layout(const int target)
{
    const struct target* const skins = skin_target(target);
    return skins->skins ? s_skin_index.skins[skins->first_skin + s_skin[target]].layout : 0;
}

// The hair is in Toadette's places
static int model_target(const int model)
{
    return model < CHARACTERS ? KARTS + model : model == HAIR ? KARTS + TOADETTE - 1 : model - HAIR - 1;
}

// The hair shows with Toad or Toadette. With hide it stops showing it for this frame.
static bool model_shown(CharacterSelect3D* const preview, const int model, const bool hide)
{
    bool shown = 0;

    for (int box = 0; box < PREVIEW_PLAYERS; ++box)
    {
        PreviewKart* const kart = &preview->karts[box];
        if (model > HAIR && kart->shown && kart->kart == model - HAIR - 1)
        {
            shown = 1;
            if (hide)
            {
                kart->shown = 0;
            }
        }
        for (int i = 0; i < 2 && model <= HAIR; ++i)
        {
            PreviewSeat* const seat = &preview->seats[box][i];
            const int character = seat->character;
            if (seat->shown &&
                (character == model + 1 || (model == HAIR && (character == TOAD || character == TOADETTE))))
            {
                shown = 1;
                if (hide)
                {
                    seat->shown = 0;
                }
            }
        }
    }
    return shown;
}

// As the constructor does
static void set_kart_models(CharacterSelect3D* const preview, const int kart)
{
    J3DModelData* const* const parts = preview->kart_parts[kart];
    ExModel* const* const arms = preview->kart_arms[kart];
    ExModel* const* const shocks = preview->kart_shocks[kart];
    ExModel* const* const tires = preview->kart_tires[kart];

    ExModel__setModelData(preview->kart_bodies[kart], parts[0]);
    for (int i = 0; i < (kart == KOOPA_KART || kart == DIDDY_KART ? WHEELS : 4); ++i)
    {
        ExModel__setModelData(arms[i], parts[1]);
        if (parts[2])
        {
            ExModel__setModelData(shocks[i], parts[2]);
        }
        ExModel__setModelData(tires[i], parts[i % 2 ? 4 : 3]);
    }
}

// One per animation, then the ones that blend them
static void** character_calc(PreviewCharacter* const at, const int calc)
{
    return calc < MOTIONS ? &at->motions[2 * calc + 1] : &at->blends[calc - MOTIONS];
}

static void keep_own_model(CharacterSelect3D* const preview, const int model)
{
    void** const own = s_custom_models[model];

    if (model <= HAIR)
    {
        PreviewCharacter* const at = &preview->characters[model];
        own[0] = at->data;
        own[1] = at->model->models[0];
        for (int i = 0; i < CALCS; ++i)
        {
            own[2 + i] = *character_calc(at, i);
        }
        return;
    }
    for (int i = 0; i < KART_PART_COUNT; ++i)
    {
        own[i] = preview->kart_parts[model - HAIR - 1][i];
    }
}

static void use_own_model(CharacterSelect3D* const preview, const int model)
{
    void* const* const own = s_custom_models[model];

    if (model <= HAIR)
    {
        PreviewCharacter* const at = &preview->characters[model];
        ExModel* const exmodel = at->model;
        at->data = own[0];
        ExModel__setModelData(exmodel, own[0]);
        exmodel->models[0] = own[1];
        for (int i = 0; i < CALCS; ++i)
        {
            *character_calc(at, i) = own[2 + i];
        }
        return;
    }
    for (int i = 0; i < KART_PART_COUNT; ++i)
    {
        preview->kart_parts[model - HAIR - 1][i] = own[i];
    }
    set_kart_models(preview, model - HAIR - 1);
}

// As the constructor does
static void make_character(CharacterSelect3D* const preview, const int model, void* const heap)
{
    PreviewCharacter* const at = &preview->characters[model];
    ExModel* const exmodel = at->model;
    void* const eyes = at->eyes;
    const void* const file = model == HAIR ? ResMgr__getPtrFromArchive(0, HAIR_MODEL) : ResMgr__getDriverPtr(0, model);
    J3DModelData* const data = J3DModelLoaderDataBase__load(file, CHARACTER_LOADING);
    J3DShape* const* const shapes = data->shapes;
    J3DMaterial* const* const materials = data->material_table.materials;

    ExModel__disableMipmap(data);
    for (int i = 0; i < data->shape_count; ++i)
    {
        shapes[i]->flags = (shapes[i]->flags & ~SHAPE_DRAW_MASK) | SHAPE_DRAW;
    }
    J3DModelData__newSharedDisplayList(data, SHARED_DL);
    ExModel__setModelData(exmodel, data);
    ExModel__createModel(exmodel, heap, 1, MODEL_FLAGS, 1);
    ExModel__makeDL(exmodel);
    ExModel__lockDL(exmodel);
    J3DAnmTexPattern__searchUpdateMaterialID(eyes, data);
    for (int i = 0; i < data->material_table.count; ++i)
    {
        ExModel__newMaterialAnm(materials[i]);
    }
    J3DMaterialTable__entryTexNoAnimator(&data->material_table, eyes);
    const unsigned int scaling = data->joint_flags & SCALING;
    void* const* const motions = at->motions;
    for (int i = 0; i < MOTIONS; ++i)
    {
        *character_calc(at, i) = J3DNewMtxCalcAnm(scaling, motions[2 * i]);
    }
    *character_calc(at, MOTIONS) = J3DUNewMtxCalcAnm(scaling, motions[0], motions[2], 0, 0, 0);
    *character_calc(at, MOTIONS + 1) = J3DUNewMtxCalcAnm(scaling, motions[2], motions[4], 0, 0, 0);
    *character_calc(at, MOTIONS + 2) = J3DUNewMtxCalcAnm(scaling, motions[0], motions[4], 0, 0, 0);
    at->data = data;
}

// As the constructor does
static void make_kart(CharacterSelect3D* const preview, const int model)
{
    const int kart = model - HAIR - 1;

    for (int i = 0; i < KART_PART_COUNT; ++i)
    {
        if (!s_custom_models[model][i])
        {
            continue;
        }
        J3DModelData* const data = J3DModelLoaderDataBase__load(ResMgr__getKartPtr(KART_PARTS[i], kart), KART_LOADING);
        ExModel__disableMipmap(data);
        ExModel__setLightMask(data, KART_LIGHT);
        J3DModelData__newSharedDisplayList(data, SHARED_DL);
        J3DModelData__simpleCalcMaterial(data, 0, j3dDefaultMtx);
        J3DModelData__makeSharedDL(data);
        preview->kart_parts[kart][i] = data;
    }
    set_kart_models(preview, kart);
}

// Builds in its own heap, which takes all that's left and then shrinks to what it used, as the constructor does
static bool make_model(CharacterSelect3D* const preview, const int model)
{
    if (JKRHeap__getFreeSize(s_preview_heap) < MODEL_ROOM)
    {
        return 0;
    }
    void* const heap = JKRSolidHeap__create(ALL_THAT_IS_LEFT, s_preview_heap, 0);
    if (!heap)
    {
        return 0;
    }
    void* const previous = JKRHeap__becomeCurrentHeap(heap);

    if (model <= HAIR)
    {
        make_character(preview, model, heap);
    }
    else
    {
        make_kart(preview, model);
    }
    JKRSolidHeap__adjustSize(heap);
    JKRHeap__becomeCurrentHeap(previous);
    s_heaps[model] = heap;
    return 1;
}

// Runs before the preview calculates its models. A shown one that doesn't fit the current files and can't be rebuilt
// is hidden for this frame.
static void fit_preview()
{
    CharacterSelect3D* const preview = CharacterSelect3D__mCharacterSelect3D;

    if (!preview || preview != s_preview)
    {
        return;
    }
    for (int model = 0; model < MODELS; ++model)
    {
        const int layout = files_layout(model_target(model));
        const bool shown = model_shown(preview, model, 0);
        s_unseen[model] = shown ? 0 : s_unseen[model] < UNSEEN_FRAMES ? s_unseen[model] + 1 : UNSEEN_FRAMES;
        if (s_heaps[model] && (s_unseen[model] == UNSEEN_FRAMES || s_layouts[model] != layout))
        {
            GXDrawDone();  // the GPU may still be drawing from it
            use_own_model(preview, model);
            JKRHeap__destroy(s_heaps[model]);
            s_heaps[model] = 0;
            s_layouts[model] = s_custom_layouts[model];
        }
        if (shown && s_layouts[model] != layout)
        {
            if (make_model(preview, model))
            {
                s_layouts[model] = layout;
            }
            else
            {
                model_shown(preview, model, 1);
            }
        }
    }
}

// The heaps of models rebuilt for an earlier preview were freed with its heap
CALL_HOOK(0x80156698, CharacterSelect3D__CharacterSelect3D, preview_create_ex)  // in SceneMenu::SceneMenu
CALL_HOOK(0x80296A50, CharacterSelect3D__CharacterSelect3D, preview_create_ex)  // in SecretScene
CharacterSelect3D* preview_create_ex(CharacterSelect3D* const preview, void* const heap)
{
    CharacterSelect3D__CharacterSelect3D(preview, heap);
    s_preview = preview;
    s_preview_heap = heap;
    for (int model = 0; model < MODELS; ++model)
    {
        keep_own_model(preview, model);
        s_custom_layouts[model] = s_layouts[model] = files_layout(model_target(model));
        s_heaps[model] = 0;
        s_unseen[model] = 0;
    }
    return preview;
}

static void turn_skin(const int target, const int step)
{
    const struct target* const skins = skin_target(target);
    const int skin = (s_skin[target] + step + skins->skins) % skins->skins;

    if (!read_skin(target, skin))
    {
        return;
    }
    s_skin[target] = skin;
    if (skins->regions)
    {
        queue_voices();
    }
    play_sound(SE_CHANGE);
}

// For LAN play, where a skin would place held items differently on one console than on the others (hold_items.c)
static void original_skins()
{
    for (int target = 0; target < TARGETS; ++target)
    {
        if (s_skin[target] && read_files(target, 0))
        {
            s_skin[target] = 0;
        }
    }
    queue_voices();
}

static bool ends_with(const char* const text, const int length, const char* const end, const int count)
{
    for (int i = 0; i < count; ++i)
    {
        if (text[length - count + i] != end[i])
        {
            return 0;
        }
    }
    return 1;
}

// folder is in lowercase, the path's folder in any case
static bool in_folder(const char* path, const char* folder)
{
    for (path += sizeof("/Driver/") - 1; *folder; ++path, ++folder)
    {
        if ((*path | 0x20) != *folder)
        {
            return 0;
        }
    }
    return *path == '/';
}

// In DriverLoader::createModelData. A skin without its own FAR_MODEL would look like the original from far away, so
// it gets its driver.bmd there as well.
CALL_HOOK(0x801BE8EC, ResMgr__getPtrFromArchive, driver_model_ex)
void* driver_model_ex(const int archive, const char* const path)
{
    const int length = strlen_(path), far = sizeof(FAR_MODEL) - 1, full = sizeof(FULL_MODEL);
    char model[64];

    if (length <= far || length - far + full > (int)sizeof(model) || !ends_with(path, length, FAR_MODEL, far))
    {
        return ResMgr__getPtrFromArchive(archive, path);
    }
    for (int character = 0; character < CHARACTERS; ++character)
    {
        const struct target* const skins = skin_target(KARTS + character);
        if (skins->skins > 1 && s_skin_index.skins[skins->first_skin + s_skin[KARTS + character]].far &&
            in_folder(path, SKIN_FOLDERS[character]))
        {
            for (int i = 0; i < length - far; ++i)
            {
                model[i] = path[i];
            }
            for (int i = 0; i < full; ++i)
            {
                model[length - far + i] = FULL_MODEL[i];
            }
            return ResMgr__getPtrFromArchive(archive, model);
        }
    }
    return ResMgr__getPtrFromArchive(archive, path);
}

static int valid_target(const int target)
{
    return target >= 0 && target < TARGETS ? target : -1;
}

static bool has_skins(const int target)
{
    return skin_target(target)->skins > 1;
}

// Its kart while that's being chosen, or else the character under its cursor, or -1 for none
static int box_target(const SceneMenu* const scene, const int k)
{
    const MenuBox* const box = &scene->boxes[k];
    const int cursor = box->cursor;

    if (box->step == STEP_DONE)
    {
        return -1;
    }
    if (choosing_kart(box))
    {
        return valid_target(SceneMenu__mKartIndex[box->kart]);
    }
    return cursor >= 0 && cursor < CHARACTERS ? valid_target(KARTS + SceneMenu__mCharIndex[cursor] - 1) : -1;
}

// The first press of X or Y only shows the skin's name. A press while it shows turns the skin.
void skins_calc(const SceneMenu* const scene)
{
    const int last = scene->last_box;

    if (s_voices_unsent)
    {
        queue_voices();
    }
    for (int k = 0; k < COUNT(s_label_targets); ++k)
    {
        const int target = k <= last ? box_target(scene, k) : -1;
        if (target != s_label_targets[k])
        {
            s_label_targets[k] = target;
            s_label_frames[k] = 0;
        }
        else if (s_label_frames[k] > 0)
        {
            --s_label_frames[k];
        }
    }
    for (int player = 0; player < 4; ++player)
    {
        const int k = scene->player_boxes[player];
        const unsigned int trigger = gpaGamePad[player]->trigger;
        const int step = trigger & PAD_X ? 1 : trigger & PAD_Y ? -1 : 0;
        if (k >= 0 && k <= last && s_label_targets[k] >= 0 && step)
        {
            if (s_label_frames[k] > 0 && has_skins(s_label_targets[k]))
            {
                turn_skin(s_label_targets[k], step);
            }
            s_label_frames[k] = SKIN_LABEL_FRAMES;
        }
    }
}

static int pill_width(const char* const name, const int size)
{
    return 2 * SKIN_LABEL_PAD + line_width(name, size);
}

static const unsigned int PLAYER_COLORS[4] = {0xFF3232FF, 0x006AFFFF, 0x00C800FF, 0xFFC800FF};  // of their boxes

static void draw_skin_name(const int middle, const int top, const char* const name, const int size,
                           const unsigned int alpha)
{
    const int pill = pill_width(name, size);

    draw_pill(middle - pill / 2, top, middle - pill / 2 + pill, top + SKIN_LABEL_HEIGHT, alpha);
    draw_line(middle - pill / 2 + SKIN_LABEL_PAD, top + (SKIN_LABEL_HEIGHT - size) / 2, size, name,
              faded(LIGHT_GOLD, alpha), faded(DARK_GOLD, alpha));
}

static void draw_skin_count(const int middle, const int top, const int target, const int player,
                            const unsigned int alpha)
{
    draw_count(middle, top, s_skin[target] + 1, has_skins(target) ? skin_target(target)->skins : 1,
               PLAYER_COLORS[player], alpha);
}

static bool tag_count(const SceneMenu* const scene, const int k)
{
    const int target = box_target(scene, k);
    const int face = scene->boxes[k].cursor;
    return target >= KARTS && target == s_label_targets[k] && s_label_frames[k] > 0 && face >= 0 && face < CHARACTERS;
}

// SceneMenu::characterAnm shows them again every frame
void hide_skin_tags(const SceneMenu* const scene)
{
    for (int k = 0; k <= scene->last_box && k < 4; ++k)
    {
        const int face = scene->boxes[k].cursor;
        if (tag_count(scene, k))
        {
            scene->face_bcks[face / 2][face % 2].pane->visible = 0;
        }
    }
}

static int fit(const int middle, const int width, const int low, const int high)
{
    return middle - width / 2 < low ? low + width / 2 : middle + width / 2 > high ? high - width / 2 : middle;
}

// A bit per box that shows a kart's skin name in place of its stats
static unsigned int skin_names_shown(const SceneMenu* const scene)
{
    unsigned int shown = 0;
    for (int k = 0; k <= scene->last_box && k < 4; ++k)
    {
        const int target = box_target(scene, k);
        if (target >= 0 && target < KARTS && target == s_label_targets[k] && s_label_frames[k] > 0)
        {
            shown |= 1u << k;
        }
    }
    return shown;
}

// A character's name goes on the side of the tag away from the faces. A kart's goes where its stats were.
void draw_skins(const SceneMenu* const scene)
{
    const int last = scene->last_box;

    if (last < 0 || last >= COUNT(BOX_RIGHT))
    {
        return;
    }
    set_port(scene->ortho);
    for (int k = 0; k <= last; ++k)
    {
        const int target = box_target(scene, k);
        const int frames = target >= 0 && target == s_label_targets[k] ? s_label_frames[k] : 0;
        const unsigned int alpha = frames >= SKIN_LABEL_FADE ? 255 : 255 * frames / SKIN_LABEL_FADE;
        const int left = BOX_LEFT[last][k], right = BOX_RIGHT[last][k];
        const int face = scene->boxes[k].cursor;
        const int middle = FACE_LEFT + FACE_STEP * (face / 2) / 10;
        if (tag_count(scene, k))
        {
            const float* const at = scene->face_screens[face / 2];
            const int top = at[1] + (face % 2 ? TAG_BELOW : TAG_ABOVE) - COUNT_HEIGHT / 2;
            draw_skin_count(at[0], top, target, k, 0xFF);
        }
        if (!alpha)
        {
            continue;
        }
        const char* const name = has_skins(target)
                                     ? s_skin_index.skins[skin_target(target)->first_skin + s_skin[target]].name
                                     : SKIN_ORIGINAL;
        if (target >= KARTS)
        {
            const int top = face % 2 ? FACE_BELOW : FACE_ABOVE - SKIN_LABEL_HEIGHT;
            draw_skin_name(fit(middle, pill_width(name, SKIN_LABEL_SIZE), 0, SCREEN_WIDTH), top, name, SKIN_LABEL_SIZE,
                           alpha);
            continue;
        }
        const int size = pill_width(name, SKIN_LABEL_SIZE) <= right - left ? SKIN_LABEL_SIZE : SKIN_LABEL_SMALL;
        const int name_top = (last >= 2 ? SKIN_LABEL_LOW : stats_middle(last)) - SKIN_LABEL_HEIGHT / 2;
        const int box_middle = (left + right) / 2;
        if (last == 0)
        {
            // No room above it in the single wide box
            const int width = pill_width(name, size), x = box_middle - (width + COUNT_SIDE_GAP + COUNT_WIDTH) / 2;
            draw_skin_name(x + width / 2, name_top, name, size, alpha);
            draw_skin_count(x + width + COUNT_SIDE_GAP + COUNT_WIDTH / 2,
                            name_top + (SKIN_LABEL_HEIGHT - COUNT_HEIGHT) / 2, target, k, alpha);
        }
        else
        {
            draw_skin_name(fit(box_middle, pill_width(name, size), left, right), name_top, name, size, alpha);
            draw_skin_count(box_middle, name_top - COUNT_NAME_GAP - COUNT_HEIGHT, target, k, alpha);
        }
    }
}
