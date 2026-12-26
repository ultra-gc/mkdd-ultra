// Ultra's own pictures and its replacements for the game's are in our archives, which every resource lookup checks
// before the game's. Each is mounted into the same heap as a game archive, so it's freed along with it.
#define LIVE_OVERLAYS 4
#define MRAM_PATH "/MRAM.arc"
#define TITLE_OVERLAY "title.arc"
#define ICON_200CC "Entry_Engine4.bti"     // Mirror's, empty in our menu overlay, 96x96 CMPR
#define ICON_200CC_ITEM "item_GoldenKinoko.bti"   // race2d.arc, 64x64 CMPR
#define ICON_200CC_SIZE 70                  // item size in the icon, a bit bigger than 50cc's mushroom
#define ICON_200CC_X 14                     // top left corner, so it sits as low as that mushroom
#define ICON_200CC_Y 11
#define ICON_200CC_OUTLINE 2                // black outline, like the other classes' mushrooms
#define ICON_200CC_SIDE 96
#define MOUNT_HEAD 1                    // JKRArchive::EMountDirection

typedef struct
{
    const char* with;                   // the game's archive
    const char* overlay;                // ours, written by menus.py and read through storage/content.c
} Overlay;

static const Overlay OVERLAYS[] = {
    {MRAM_PATH, "ultra.arc"},           // for the whole game
    {"/SceneData/English/titleline.arc", "menu.arc"},
    {"/SceneData/English/title.arc", TITLE_OVERLAY},
    {"/SceneData/English/title2.arc", TITLE_OVERLAY},
};

static void* s_overlays[LIVE_OVERLAYS] STATE;
static const char* s_overlay_paths[LIVE_OVERLAYS] STATE;
static void* s_overlay_heaps[LIVE_OVERLAYS] STATE;
static void* mram_mount(const char* path, void* heap, int direction);     // mram.c
static void boot_pictures_read(void);                                    // menus/title.c

// A CMPR texture's pixel as 0xRRGGBB, or -1 where it's clear
static int cmpr_texel(const ResTIMG* const texture, const int x, const int y)
{
    const unsigned char* const block = pixels_of(texture) + (y / 8 * (texture->width / 8) * 4 + x / 8 * 4 +
                                                             y % 8 / 4 * 2 + x % 8 / 4) * 8;
    const unsigned int first = big_endian(block, 2), second = big_endian(block + 2, 2);
    const unsigned int a = from_565(first), b = from_565(second);
    const int index = block[4 + y % 4] >> (6 - x % 4 * 2) & 3;
    if (first <= second && index == 3)
    {
        return -1;
    }
    return index == 0 ? a : index == 1 ? b : first > second ? mixed(b, a, 4 - index, 3) : mixed(b, a, 1, 2);
}

// The item scaled into the icon at x, y: the average of the opaque ones of four samples, or -1 if most are clear
static int icon_200cc_pixel(const ResTIMG* const item, const int x, const int y)
{
    unsigned int sum[3] = {0, 0, 0};
    int opaque = 0;
    for (int i = 0; i < 4; ++i)
    {
        const int across = (x - ICON_200CC_X) * 4 + 1 + i % 2 * 2, down = (y - ICON_200CC_Y) * 4 + 1 + i / 2 * 2;
        if (across < 0 || down < 0 || across >= ICON_200CC_SIZE * 4 || down >= ICON_200CC_SIZE * 4)
        {
            continue;
        }
        const int pixel = cmpr_texel(item, across * item->width / (ICON_200CC_SIZE * 4),
                                     down * item->height / (ICON_200CC_SIZE * 4));
        for (int channel = 0; pixel >= 0 && channel < 3; ++channel)
        {
            sum[channel] += pixel >> (16 - channel * 8) & 0xFF;
        }
        opaque += pixel >= 0;
    }
    return opaque < 2 ? -1 : (int)(sum[0] / opaque << 16 | sum[1] / opaque << 8 | sum[2] / opaque);
}

// Encodes 16 pixels (-1 for clear) as a CMPR block. With a clear pixel the first color is the smaller one, so color 3
// is the midpoint and color 4 is clear.
static void cmpr_clear_block(const int pixels[16], unsigned char* const to)
{
    int low[3] = {255, 255, 255}, high[3] = {0, 0, 0}, length = 0, clear = 0;
    for (int i = 0; i < 16; ++i)
    {
        clear += pixels[i] < 0;
        for (int channel = 0; pixels[i] >= 0 && channel < 3; ++channel)
        {
            const int value = pixels[i] >> (16 - channel * 8) & 0xFF;
            low[channel] = value < low[channel] ? value : low[channel];
            high[channel] = value > high[channel] ? value : high[channel];
        }
    }
    if (!clear)
    {
        cmpr_block((const unsigned int*)pixels, to);
        return;
    }
    const unsigned int first = clear == 16 ? 0 : low[0] >> 3 << 11 | low[1] >> 2 << 5 | low[2] >> 3;
    const unsigned int second = clear == 16 ? 0 : high[0] >> 3 << 11 | high[1] >> 2 << 5 | high[2] >> 3;
    for (int channel = 0; channel < 3; ++channel)
    {
        length += (high[channel] - low[channel]) * (high[channel] - low[channel]);
    }
    to[0] = first >> 8;
    to[1] = first;
    to[2] = second >> 8;
    to[3] = second;
    for (int row = 0; row < 4; ++row)
    {
        to[4 + row] = 0;
        for (int column = 0; column < 4; ++column)
        {
            const int pixel = pixels[row * 4 + column];
            int along = 0;
            for (int channel = 0; pixel >= 0 && channel < 3; ++channel)
            {
                along += ((pixel >> (16 - channel * 8) & 0xFF) - low[channel]) * (high[channel] - low[channel]);
            }
            // Pick the first color, the midpoint or the second, by position between them
            const int index = pixel < 0 ? 3 : length <= 0 || along * 4 < length ? 0 : along * 4 > length * 3 ? 1 : 2;
            to[4 + row] |= index << (6 - column * 2);
        }
    }
}

// Draws the Golden Mushroom from race2d.arc (always loaded) into the 200cc icon, scaled up with an outline
static void icon_200cc(ResTIMG* const icon)
{
    static const ResTIMG* s_made STATE;
    const ResTIMG* const item = JKRFileLoader__getGlbResource(ICON_200CC_ITEM, 0);
    if (icon == s_made || !item || item->format != FORMAT_CMPR || icon->format != FORMAT_CMPR ||
        icon->width != ICON_200CC_SIDE || icon->height != ICON_200CC_SIDE)
    {
        return;
    }
    unsigned char opaque[ICON_200CC_SIDE * ICON_200CC_SIDE / 8];
    for (int i = 0; i < ICON_200CC_SIDE * ICON_200CC_SIDE; ++i)
    {
        const bool there = icon_200cc_pixel(item, i % ICON_200CC_SIDE, i / ICON_200CC_SIDE) >= 0;
        opaque[i / 8] = (opaque[i / 8] & ~(1 << i % 8)) | there << i % 8;
    }
    unsigned char* block = pixels_of(icon);
    for (int part = 0; part < ICON_200CC_SIDE * ICON_200CC_SIDE / 16; ++part, block += 8)
    {
        // Four blocks per 8x8 tile
        const int left = part / 4 % (ICON_200CC_SIDE / 8) * 8 + part % 2 * 4;
        const int top = part / 4 / (ICON_200CC_SIDE / 8) * 8 + part % 4 / 2 * 4;
        int pixels[16];
        for (int i = 0; i < 16; ++i)
        {
            const int x = left + i % 4, y = top + i / 4;
            pixels[i] = icon_200cc_pixel(item, x, y);
            for (int dy = -ICON_200CC_OUTLINE; pixels[i] < 0 && dy <= ICON_200CC_OUTLINE; ++dy)
            {
                for (int dx = -ICON_200CC_OUTLINE; pixels[i] < 0 && dx <= ICON_200CC_OUTLINE; ++dx)
                {
                    const int at = (y + dy) * ICON_200CC_SIDE + x + dx;
                    const bool inside = x + dx >= 0 && x + dx < ICON_200CC_SIDE && y + dy >= 0 &&
                                        y + dy < ICON_200CC_SIDE;
                    if (inside && dx * dx + dy * dy <= ICON_200CC_OUTLINE * ICON_200CC_OUTLINE + 1 &&
                        opaque[at / 8] >> at % 8 & 1)
                    {
                        pixels[i] = 0;
                    }
                }
            }
        }
        cmpr_clear_block(pixels, block);
    }
    DCStoreRange(pixels_of(icon), icon->width * icon->height / 2);
    s_made = icon;
}

static void* overlay_resource(const char* const name)
{
    for (int i = 0; i < LIVE_OVERLAYS; ++i)
    {
        void* const resource = s_overlays[i] ? JKRFileLoader__getGlbResource(name, s_overlays[i]) : 0;
        if (resource)
        {
            if (same_text(name, ICON_200CC))
            {
                icon_200cc(resource);
            }
            return resource;
        }
    }
    return 0;
}

// Heap of one of our overlays while it's mounted, else 0
static void* overlay_heap(const char* const overlay)
{
    for (int i = 0; i < LIVE_OVERLAYS; ++i)
    {
        if (s_overlays[i] && same_text(s_overlay_paths[i], overlay))
        {
            return s_overlay_heaps[i];
        }
    }
    return 0;
}

// Reads the whole file into the heap, like the game mounts its archives
static void* overlay_read(const char* const name, void* const heap, const int direction)
{
    Content file;
    if (!content_open(&file, name))
    {
        return 0;
    }
    const unsigned int size = (file.size + 31) & ~31;
    unsigned char* const arc = operator_new(size, heap, direction == MOUNT_HEAD ? 32 : -32);
    const bool read = arc && content_read(&file, arc, size, 0);
    content_close(&file);
    JKRMemArchive* const archive = read ? JKRArchive__mountMemory(arc, heap, direction) : 0;
    if (archive)
    {
        archive->owns_file = 1;
    }
    else if (arc)
    {
        JKRHeap__free(arc, heap);
    }
    return archive;
}

static void overlay_mount(const char* const path, void* const heap, const int direction)
{
    int free = -1;
    for (int i = 0; i < LIVE_OVERLAYS; ++i)
    {
        if (s_overlays[i] && s_overlay_paths[i] == path && s_overlay_heaps[i] == heap)
        {
            return;
        }
        free = s_overlays[i] ? free : i;
    }
    if (free >= 0)
    {
        s_overlays[free] = overlay_read(path, heap, direction);
        s_overlay_paths[free] = path;
        s_overlay_heaps[free] = heap;
    }
}

ENTRY_HOOK(0x8000DB44, 0x9421FFE0, JKRArchive__mount, archive_mount_ex)  // stwu r1,-0x20(r1)
void* archive_mount_ex(const char* const path, const int mode, void* const heap, const int direction)
{
    void* archive = same_text(path, MRAM_PATH) ? mram_mount(path, heap, direction) : 0;
    archive = archive ? archive : JKRArchive__mount(path, mode, heap, direction);
    for (int i = 0; archive && i < COUNT(OVERLAYS); ++i)
    {
        if (same_text(path, OVERLAYS[i].with))
        {
            overlay_mount(OVERLAYS[i].overlay, heap, direction);
            if (same_text(OVERLAYS[i].overlay, TITLE_OVERLAY))
            {
                boot_pictures_read();
            }
        }
    }
    return archive;
}

ENTRY_HOOK(0x8000CF4C, 0x9421FFF0, JKRArchive__destroy, archive_destroy_ex)  // stwu r1,-0x10(r1)
void archive_destroy_ex(void* const archive, const short flags)
{
    for (int i = 0; i < LIVE_OVERLAYS; ++i)
    {
        s_overlays[i] = s_overlays[i] == archive ? 0 : s_overlays[i];
    }
    JKRArchive__destroy(archive, flags);
}

ENTRY_HOOK(0x80014594, 0x9421FFF0, JKRFileLoader__getGlbResource, file_resource_ex)  // stwu r1,-0x10(r1)
void* file_resource_ex(const char* const name, void* const loader)
{
    void* const resource = overlay_resource(name);
    return resource ? resource : JKRFileLoader__getGlbResource(name, loader);
}

ENTRY_HOOK(0x8000DF6C, 0x9421FFE0, JKRArchive__getGlbResource, archive_resource_ex)  // stwu r1,-0x20(r1)
void* archive_resource_ex(const unsigned int type, const char* const name, void* const archive)
{
    void* const resource = overlay_resource(name);
    return resource ? resource : JKRArchive__getGlbResource(type, name, archive);
}
