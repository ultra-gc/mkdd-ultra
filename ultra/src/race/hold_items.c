// With Hold items (a setting) a kart holds its item behind it and triple shells circle it, as in Mario Kart 64 and
// Mario Kart Wii. X or Y only reaches the game once released. Until then the game still has the item in the hand, but
// it sits behind the kart and collides there like a thrown one, with every kart except its own.

#define DATA_ITEM_BUTTONS (DATA_X | DATA_Y)
#define TRIPLE_SHELLS 3
#define HOLD_BEHIND 45.0f               // from the back of the kart model
#define CIRCLE_OUT 60.0f                // a triple's circle, outside the kart's sides and back
#define HOLD_HEIGHT -54.0f              // on flat ground a dropped banana lies this far below the kart's center
#define CIRCLE_TURN 6.0f                // degrees per frame a triple's shells circle the kart
#define CIRCLE_SPREAD 3.0f              // degrees per frame a shell moves toward its spot among the others
#define HOLD_OUT 8                      // frames an item takes to move from the hand to its spot
#define SHELL_SPIN 8.594f               // degrees per frame a shell spins, like a thrown one (ItemGTurtle::calcRotQuat)

typedef void ItemFn(ItemObj* item);
typedef bool ItemHitKartFn(ItemObj* item, int kart, const float* pos, float radius);

struct ItemObjVtable
{
    union
    {
        FIELD(0x50, ItemFn*, do_univ);              // doUniv: the item's per-state update
        FIELD(0x74, ItemFn*, init_end);             // initEnd
        FIELD(0xC0, ItemHitKartFn*, hit_kart);      // IsHitKart, against the kart's sphere
    };
};

struct J3DJoint
{
    union
    {
        FIELD(0x3C, float, box[6]);                 // mMin followed by mMax, the root's bounds around the whole model
    };
};

typedef struct
{
    ItemObj* item;                      // held item, 0 if none
    const KartGamePad* pad;             // whose X or Y holds it
    ItemObj* shield;                    // the item that collides because it was held, until it's back in a hand
    unsigned char buttons;              // X or Y, whichever started it, passed to the game once both are released
    unsigned char out;                  // frames the shield is on its way out of the hand, up to HOLD_OUT
    bool put;                           // a banana the back rider has yet to put behind the kart
    bool dropping;                      // the game is releasing the shield, which stays behind the kart until then
    ItemObj* let_go;                    // released there, and can't hit the kart while it still touches it
    float size;                         // that item's size on the previous frame, while it grows
} Hold;

typedef struct
{
    ItemObj* shell;                     // a shell of the kart's triple, circling it, 0 for none
    float place;                        // its angle ahead of the shared rotation
    unsigned char out;                  // frames it's on its way out of the hand, up to HOLD_OUT
} Circling;

static Hold s_holds[RACE_KARTS] STATE;
static unsigned char s_item_buttons[16] STATE;  // X and Y on the previous frame, per KartGamePad in KartCtrl::pads
static Circling s_circling[RACE_KARTS][TRIPLE_SHELLS] STATE;
static float s_turn[RACE_KARTS] STATE;          // degrees the shells around each kart have rotated
static float s_spin STATE;                      // degrees every held and circling shell has spun

static void reset_holding()
{
    s_spin = 0.0f;
    for (int i = 0; i < RACE_KARTS; ++i)
    {
        s_holds[i].item = 0;
        s_holds[i].shield = 0;
        s_holds[i].buttons = 0;
        s_holds[i].put = 0;
        s_holds[i].dropping = 0;
        s_holds[i].let_go = 0;
        s_turn[i] = 0.0f;
        for (int j = 0; j < TRIPLE_SHELLS; ++j)
        {
            s_circling[i][j].shell = 0;
        }
    }
    for (int i = 0; i < 16; ++i)
    {
        s_item_buttons[i] = 0;
    }
}

// Bowser's is a big green one (ItemGTurtleBig)
static bool is_shell(const int kind)
{
    return kind == GREEN_SHELL || kind == RED_SHELL || kind == BOWSER_SHELL;
}

static bool holdable(const ItemObj* const item)
{
    const int kind = item->kind;
    return item->state == ITEM_IN_HAND && (is_shell(kind) || kind == BANANA || kind == GIANT_BANANA || kind == EGG);
}

// For a player the item X or Y holds, for a CPU whatever it has until it throws it
static ItemObj* held_item(const int kart)
{
    ItemObj* const item = ItemObjMgr__getKartEquipItem(item_mgr(), kart);
    if (!item || !holdable(item))
    {
        return 0;
    }
    if (kart_has_player(kart))
    {
        return item == s_holds[kart].item ? item : 0;
    }
    return kart_body(kart)->throwing & THROWING ? 0 : item;
}

// The hold whose item this is, colliding because it was held, 0 if none
static Hold* shield_of(const ItemObj* const item)
{
    for (int i = 0; i < RACE_KARTS; ++i)
    {
        if (s_holds[i].shield == item)
        {
            return &s_holds[i];
        }
    }
    return 0;
}

static bool held_behind(const ItemObj* const item)
{
    return item->state == ITEM_IN_HAND && shield_of(item);
}

// The triple this item is a shell of, 0 if none
static ItemObj* triple_of(const ItemObj* const item)
{
    JSUPtrList* const list = item->triple_link.list;
    return list ? (ItemObj*)((char*)list - offsetof(ItemObj, shells)) : 0;
}

// Three green or red shells in the back rider's hand, which circle the kart, except while it's hit or rescued
static ItemObj* circling_triple(const int kart)
{
    ItemObj* const item = ItemObjMgr__getKartEquipItem(item_mgr(), kart);
    const int kind = item ? item->kind : -1;

    if (!race_hold_items || (kind != TRIPLE_GREEN_SHELLS && kind != TRIPLE_RED_SHELLS) ||
        item->state != ITEM_IN_HAND || kart_hit(kart_body(kart)))
    {
        return 0;
    }
    return item;
}

// Where a shell circles a kart, 0 if it doesn't
static Circling* circling_of(const int kart, const ItemObj* const shell)
{
    for (int i = 0; i < TRIPLE_SHELLS; ++i)
    {
        if (s_circling[kart][i].shell == shell)
        {
            return &s_circling[kart][i];
        }
    }
    return 0;
}

// Called from pad_expand_ex (race.c). Returns a pad's buttons as the game should get them.
static unsigned char hold_buttons(const KartGamePad* const pad, const unsigned char buttons)
{
    KartCtrl* const ctrl = kart_ctrl();
    ItemObjMgr* const items = item_mgr();
    int index = 0;

    while (race_hold_items && ctrl && index < 16 && ctrl->pads[index] != pad)
    {
        ++index;
    }
    if (!race_hold_items || !ctrl || !items || index == 16)
    {
        return buttons;
    }
    // While paused the karts don't run, so a release then would throw in the replay where the race didn't
    if (race_paused())
    {
        const Hold* const hold = &s_holds[index / 2];
        return hold->buttons && hold->pad == pad ? buttons & ~DATA_ITEM_BUTTONS : buttons;
    }
    const unsigned char pressed = buttons & DATA_ITEM_BUTTONS & ~s_item_buttons[index];
    s_item_buttons[index] = buttons & DATA_ITEM_BUTTONS;
    const int kart = index / 2;
    if (!kart_has_player(kart) || KartCtrl__GetCoDriveCont(ctrl, kart) != pad)
    {
        return buttons;
    }
    Hold* const hold = &s_holds[kart];
    if (hold->buttons && hold->pad != pad)
    {
        hold->item = 0;             // the riders swapped, so this one's item was never held
        hold->buttons = 0;
    }
    if (!held_item(kart))
    {
        hold->item = 0;             // out of the hand (or in another rider's after Z) for good, even with X or Y held
    }
    if (hold->buttons && buttons & DATA_ITEM_BUTTONS)
    {
        return buttons & ~DATA_ITEM_BUTTONS;    // until both are released, or the other one would press
    }
    if (hold->buttons)
    {
        const unsigned char let_go = held_item(kart) ? hold->buttons : 0;
        hold->item = 0;
        hold->buttons = 0;
        return buttons | let_go;
    }
    ItemObj* const item = ItemObjMgr__getKartEquipItem(items, kart);
    if (pressed && item && holdable(item) && !(kart_body(kart)->throwing & THROWING))
    {
        hold->item = item;
        hold->pad = pad;
        hold->buttons = pressed;
        return buttons & ~DATA_ITEM_BUTTONS;
    }
    return buttons;
}

// Uses the model's bounding box so skins count too. The wall collision box (CubeParamsData) doesn't match the model.
static const float* kart_box(const KartBody* const body)
{
    static const float NO_MODEL[] = {-60.0f, 0.0f, -100.0f, 60.0f, 0.0f, 100.0f};
    const ExModel* const model = body->model;
    J3DModelData* const* const data = model ? model->data : 0;
    const J3DJoint* const root = data && data[0] ? data[0]->root : 0;

    return root ? root->box : NO_MODEL;
}

// side is to the left of the kart's center. The model gets the kart's rotation without its scale. Over the first
// HOLD_OUT frames it moves there from the hand, and up onto higher ground as a thrown one does.
static void hold_at(ItemObj* const item, const KartBody* const body, const float side, const float ahead, const int out)
{
    const float(*const m)[4] = body->mtx;
    const float scale = body->scale > 0.0f ? body->scale : 1.0f;
    const float height = item->height;
    const bool shell = is_shell(item->kind);
    const float s = shell ? sine(s_spin) : 0.0f, c = shell ? sine(s_spin + 90.0f) : 1.0f;
    const float left = 1.0f - (float)out / HOLD_OUT;    // fraction of the way from the hand still left
    const float way = out < HOLD_OUT ? 1.0f - left * left : 1.0f;
    float* const pos = item->pos;
    float mtx[3][4];
    CrsGround ground;

    for (int row = 0; row < 3; ++row)
    {
        const float place =
            m[row][3] + ((HOLD_HEIGHT + height) * m[row][1] + side * m[row][0] + ahead * m[row][2]) / scale;
        pos[row] += (place - pos[row]) * way;
        mtx[row][0] = (c * m[row][0] - s * m[row][2]) / scale;
        mtx[row][1] = m[row][1] / scale;
        mtx[row][2] = (s * m[row][0] + c * m[row][2]) / scale;
    }
    CrsGround__CrsGround(&ground, 0);
    CrsGround__search(&ground, pos);
    const float on_ground = ground.height + height;
    if (ground.attribute != NO_GROUND && pos[1] < on_ground)
    {
        pos[1] = on_ground;
    }
    for (int row = 0; row < 3; ++row)
    {
        mtx[row][3] = pos[row];
    }
    ExModel__setBaseTRMtx(&item->model, mtx);
}

static void hold_behind(ItemObj* const item, const KartBody* const body, const int out)
{
    hold_at(item, body, 0.0f, kart_box(body)[2] - HOLD_BEHIND, out);
}

// The first shell keeps its spot and the others spread out evenly from it, so they close the gap when one is gone.
// Returns false on the frame the riders swap, when there's no slot for it yet.
static bool circle(ItemObj* const shell, const int kart, const ItemObj* const triple)
{
    const JSUPtrLink* link = triple->shells.head;
    const int count = triple->shells.count;
    const Circling* const first = circling_of(kart, link->value);
    Circling* circling = circling_of(kart, shell);
    int index = 0;

    for (; link && link->value != shell; link = link->next)
    {
        ++index;
    }
    const float place = (first ? first->place : 0.0f) + 360.0f * index / count;
    if (!circling)
    {
        circling = circling_of(kart, 0);
        if (!circling)
        {
            return 0;
        }
        circling->shell = shell;
        circling->place = place;
        circling->out = 0;
    }
    float move = place - circling->place;
    move = move > 180.0f ? move - 360.0f : move < -180.0f ? move + 360.0f : move;
    circling->place += move > CIRCLE_SPREAD ? CIRCLE_SPREAD : move < -CIRCLE_SPREAD ? -CIRCLE_SPREAD : move;
    circling->out += circling->out < HOLD_OUT;

    const KartBody* const body = kart_body(kart);
    const float* const box = kart_box(body);
    const float angle = s_turn[kart] + circling->place;
    hold_at(shell, body, (box[0] + box[3]) / 2.0f + ((box[3] - box[0]) / 2.0f + CIRCLE_OUT) * sine(angle),
            (box[2] + box[5]) / 2.0f + ((box[5] - box[2]) / 2.0f + CIRCLE_OUT) * sine(angle + 90.0f), circling->out);
    return 1;
}

static void collide(ItemObj* const item, const int kart, const bool on)
{
    item->flags = on ? item->flags | 1 : item->flags & ~1u;
    item->karts = on ? ~(1u << kart) : 0;
}

// A banana is closed in a hand (ItemBanana::checkAnmState), so show a held one open
static void open_banana(ItemObj* const item, const bool open)
{
    if (item->kind == BANANA || item->kind == GIANT_BANANA)
    {
        item->transfer = open ? item->transfer | BANANA_OPEN : item->transfer & ~BANANA_OPEN;
    }
}

// As ItemObjMgr::releaseItemByKartEquipItemList does for a thrown item
static void out_of_hand(const int kart, const ItemObj* const item)
{
    ItemObj** const hands = held_items(kart);
    for (int rider = 0; rider < 2; ++rider)
    {
        if (hands[rider] == item)
        {
            hands[rider] = 0;
        }
    }
}

// A thrown shell is already set up by the game
static void stop_circling(Circling* const circling)
{
    const int state = circling->shell->state;
    if (state == ITEM_IN_HAND || state == ITEM_PASSED)
    {
        collide(circling->shell, 0, 0);
    }
    circling->shell = 0;
}

static Circling* circled(const ItemObj* const shell)
{
    for (int kart = 0; kart < RACE_KARTS; ++kart)
    {
        Circling* const circling = circling_of(kart, shell);
        if (circling)
        {
            return circling;
        }
    }
    return 0;
}

// A triple whose last shell broke ends as after the last throw (USA 0x80214814)
static void end_triple(ItemObj* const triple)
{
    out_of_hand(triple->owner, triple);
    triple->wait = 0;
    triple->state = ITEM_END;
    triple->vtable->init_end(triple);
}

// Plays the throw animation for a held banana once the rider isn't taking an item or turned around
static void put_banana(Hold* const hold, const int kart)
{
    KartAnime* const anime = kart_ctrl()->animes[kart];
    if (hold->put && !KartAnime__IsGetItemAnime(anime, kart) && !KartAnime__IsRun(anime, kart))
    {
        KartAnime__MakeThrowAnime(anime, 1, 1, 0);
        hold->put = 0;
    }
}

// A released item can't hit its own kart for 10 frames (ItemObj::setFrameNoColKart). That's too short for one released
// behind it, so the frames are renewed while it touches the kart or still grows. A banana grows past the space it has.
static void spare_kart(Hold* const hold, ItemObj* const item, const int kart)
{
    if (item->state != ITEM_LET_GO)
    {
        hold->let_go = 0;
        return;
    }
    float pos[3], radius;
    GeographyObjManager__getKartCollidePosRadius(GeographyObjManager__gMgr, pos, &radius, kart);
    if (item->vtable->hit_kart(item, kart, pos, radius))
    {
        item->sparing = 1;
        item->spared = 0;
    }
    else if (item->size == hold->size && !ItemObj__tstAnyObjectHitting(item))
    {
        hold->let_go = 0;
    }
    hold->size = item->size;
}

// Replaces the virtual doUniv call in ItemObj::calc. After doEquip put a held item in the hand, this moves it behind
// the kart before calc moves its collision there. While the kart is hit the item stays in the hand, but circling
// shells are gone.
LINK_HOOK(0x802152AC, 0x4E800421, item_univ_ex)  // bctrl
void item_univ_ex(ItemObj* const item)
{
    item->vtable->do_univ(item);
    const int kart = item->owner;
    const int state = item->state;
    if (kart < 0 || kart >= RACE_KARTS)
    {
        return;
    }
    if (s_holds[kart].let_go == item)
    {
        spare_kart(&s_holds[kart], item, kart);
    }
    const bool dropping = s_holds[kart].dropping && s_holds[kart].shield == item && state == ITEM_IN_HAND &&
                          kart_body(kart)->throwing & THROWS;
    if (race_hold_items && (held_item(kart) == item || dropping) && !kart_hit(kart_body(kart)))
    {
        Hold* const hold = &s_holds[kart];
        if (hold->shield != item)
        {
            hold->out = 0;
            hold->put = item->kind == BANANA || item->kind == GIANT_BANANA;
            hold->dropping = 0;
        }
        hold->out += hold->out < HOLD_OUT;
        put_banana(hold, kart);
        hold_behind(item, kart_body(kart), hold->out);
        collide(item, kart, 1);
        open_banana(item, 1);
        hold->shield = item;
        return;
    }
    // A slide attack that steals a triple only gives the triple itself its new owner (ItemObjMgr::robRivalOfItem)
    const ItemObj* const triple = triple_of(item);
    const int holder = triple ? triple->owner : -1;
    if (holder >= 0 && holder < RACE_KARTS && triple == circling_triple(holder) && state == ITEM_IN_HAND &&
        circle(item, holder, triple))
    {
        collide(item, holder, 1);
        return;
    }
    Hold* const hold = shield_of(item);
    Circling* const circling = circled(item);
    if ((!hold && !circling) || state == ITEM_BREAKING)    // item_calc_ex removes that from the hand or the triple
    {
        return;
    }
    if (hold)
    {
        if (state == ITEM_IN_HAND || state == ITEM_PASSED)
        {
            collide(item, kart, 0);
            open_banana(item, 0);
        }
        if (hold->dropping && state == ITEM_LET_GO)
        {
            hold->let_go = item;
            hold->size = item->size;
        }
        hold->shield = 0;
        hold->dropping = 0;
    }
    if (circling)
    {
        // When the kart is hit or rescued they disappear, as in Mario Kart Wii. A crash that drops the items already
        // made them fall.
        if (state == ITEM_IN_HAND && holder >= 0 && holder < RACE_KARTS && kart_hit(kart_body(holder)))
        {
            ItemObj__setStateDisappear(item, 1);
            return;
        }
        stop_circling(circling);
    }
}

// A held item that broke leaves the hand at once, or the kart would throw it next frame and the next item box would
// be skipped. The game only removes it up to 35 frames later. A broken circling shell leaves its triple.
CALL_HOOK(0x80189DAC, ItemObjMgr__calc, item_calc_ex)
void item_calc_ex(ItemObjMgr* const items)
{
    ItemObjMgr__calc(items);
    s_spin += s_spin + SHELL_SPIN < 360.0f ? SHELL_SPIN : SHELL_SPIN - 360.0f;
    for (int kart = 0; kart < RACE_KARTS; ++kart)
    {
        ItemObj* const shield = s_holds[kart].shield;
        if (shield && shield->state == ITEM_BREAKING)
        {
            out_of_hand(kart, shield);
            s_holds[kart].shield = 0;
        }
        s_turn[kart] += s_turn[kart] + CIRCLE_TURN < 360.0f ? CIRCLE_TURN : CIRCLE_TURN - 360.0f;
        for (int i = 0; i < TRIPLE_SHELLS; ++i)
        {
            Circling* const circling = &s_circling[kart][i];
            ItemObj* const triple = circling->shell ? triple_of(circling->shell) : 0;
            if (triple && circling->shell->state == ITEM_BREAKING)
            {
                JSUPtrList__remove(&triple->shells, &circling->shell->triple_link);
                if (triple->shells.count == 0)
                {
                    end_triple(triple);
                }
                circling->shell = 0;
            }
            else if (circling->shell && triple != circling_triple(kart))
            {
                stop_circling(circling);
            }
        }
    }
}

// Two shells of the same kart don't hit each other when one is held or circling, as in Mario Kart 64 (actors.c), so
// a shell thrown from the circle flies past the others
CALL_HOOK(0x8020AB74, ItemObjMgr__calcIsHitItem, item_hit_ex)
CALL_HOOK(0x8020ABBC, ItemObjMgr__calcIsHitItem, item_hit_ex)
void item_hit_ex(ItemObjMgr* const items, JSUPtrLink** const first, JSUPtrLink** const second)
{
    const ItemObj* const a = (*first)->value;
    const ItemObj* const b = (*second)->value;
    const int kind_a = a->kind, kind_b = b->kind;

    if (is_shell(kind_a) && is_shell(kind_b) &&
        a->owner == b->owner && (shield_of(a) || circled(a) || shield_of(b) || circled(b)))
    {
        return;
    }
    ItemObjMgr__calcIsHitItem(items, first, second);
}

// The throw that puts a banana behind the kart (KartItem). A held one is already there and stays until
// KartItem::DoTandemItemRelease five frames later.
CALL_HOOK(0x802BC810, KartAnime__MakeThrowAnime, banana_put_ex)
void banana_put_ex(KartAnime* const anime, const int back, const int behind, const int triple)
{
    KartCtrl* const ctrl = kart_ctrl();
    for (int kart = 0; kart < RACE_KARTS; ++kart)
    {
        if (ctrl->animes[kart] == anime && s_holds[kart].shield &&
            s_holds[kart].shield == ItemObjMgr__getKartEquipItem(item_mgr(), kart))
        {
            s_holds[kart].dropping = 1;
            return;
        }
    }
    KartAnime__MakeThrowAnime(anime, back, behind, triple);
}

// A held Bowser's shell breaks on the first item or kart it hits, instead of going through them like a thrown one
VTABLE_HOOK(0x80355D84, ItemGTurtleBig__calcColReaction, big_shell_reaction_ex)  // its vtable +0x24
int big_shell_reaction_ex(ItemObj* const shell, ItemObj* const other)
{
    return held_behind(shell) ? COL_BREAKS : ItemGTurtleBig__calcColReaction(shell, other);
}

VTABLE_HOOK(0x80355E10, ItemGTurtleBig__checkKartColDisappear, big_shell_kart_ex)  // its vtable +0xB0
bool big_shell_kart_ex(ItemObj* const shell, const int kart)
{
    return held_behind(shell) || ItemGTurtleBig__checkKartColDisappear(shell, kart);
}
