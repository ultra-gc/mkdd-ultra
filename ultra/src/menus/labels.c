// The game's menu names are 256x32 IA4 pictures, so we print our names into them with the glyphs of font.h
// (made by font.py). The glyph pixels are in our font.bin, loaded into the heap of the screen that prints.

#include "font.h"

#define FONT_FILE "font.bin"
static bool content_whole(const char* name, void* to, unsigned int room);   // storage/content.c

#define LABEL_HEADER 0x20
#define LABEL_WIDTH 256
#define LABEL_HEIGHT 32
#define LABEL_SIZE (LABEL_HEADER + LABEL_WIDTH * LABEL_HEIGHT)
#define LABEL_ROOM 232                  // the widest of the game's labels; a longer name is squeezed
#define LABEL_MIDDLE (-1)               // as a name's start, centers the pill and the name
#define NO_PILL (-1)
#define PILL_GAP 7                      // between a pill and its name
#define WHOLE 0x10000                   // no squeeze

static const unsigned char* s_glyph_pixels STATE;  // none if the read failed, and then the names stay blank

// Call from the constructor of a screen that prints names (the course and stage selects, LAN's SELECT MODE)
static void font_load(void* const heap)
{
    s_glyph_pixels = 0;
    if (JKRHeap__getFreeSize(heap) < FONT_SIZE + 64)  // the game stops on a failed allocation
    {
        return;
    }
    unsigned char* const to = operator_new(FONT_SIZE, heap, 32);
    if (content_whole(FONT_FILE, to, FONT_SIZE))
    {
        s_glyph_pixels = to;
    }
}

static int glyph_width(const int glyph)
{
    return (GLYPH_AT[glyph + 1] - GLYPH_AT[glyph]) / LABEL_HEIGHT;
}

// From the left of a letter to that of the next
static int next_letter(const char* const name)
{
    if (name[0] == ' ')
    {
        return 0;
    }
    const int glyph = GLYPH_OF[(int)name[0]];
    return name[1] && name[1] != ' ' ? GLYPH_ADVANCE[glyph][GLYPH_OF[(int)name[1]]]
                                     : glyph_width(glyph) - 2 * GLYPH_MARGIN + (name[1] ? WORD_GAP : 0);
}

static int name_width(const char* name)
{
    int width = 0;
    for (; *name; ++name)
    {
        width += next_letter(name);
    }
    return width;
}

// Each pixel keeps the larger of the old and new value, so an outline never cuts into the letter next to it
static void put_glyph(unsigned char* const pixels, const int glyph, const int x, const int squeeze)
{
    if (!s_glyph_pixels)
    {
        return;
    }
    const int width = glyph_width(glyph);
    const unsigned char* const from = s_glyph_pixels + GLYPH_AT[glyph];

    for (int column = 0; column * squeeze < width * WHOLE; ++column)
    {
        const int to_x = x + column, start = column * squeeze, end = start + squeeze;
        for (int y = 0; y < LABEL_HEIGHT && to_x >= 0 && to_x < LABEL_WIDTH; ++y)
        {
            int alpha = 0, light = 0;
            for (int source = start / WHOLE; source * WHOLE < end && source < width; ++source)
            {
                const int left = source * WHOLE > start ? source * WHOLE : start;
                const int right = (source + 1) * WHOLE < end ? (source + 1) * WHOLE : end;
                const int pixel = from[y * width + source];
                alpha += (pixel >> 4) * (right - left);
                light += (pixel & 15) * (right - left);
            }
            alpha /= squeeze;
            light /= squeeze;
            // IA4 comes in tiles of 8x4
            unsigned char* const to = pixels + (y / 4 * 32 + to_x / 8) * 32 + y % 4 * 8 + to_x % 8;
            alpha = alpha > *to >> 4 ? alpha : *to >> 4;
            light = light > (*to & 15) ? light : *to & 15;
            *to = alpha << 4 | light;
        }
    }
}

typedef struct
{
    int pill_width, natural, squeeze, start;
} LabelPlace;

// Where a name goes in its label
static LabelPlace label_place(const int pill, const int left, const char* const name)
{
    const int pill_width = pill == NO_PILL ? 0 : glyph_width(pill) - 2 * GLYPH_MARGIN + PILL_GAP;
    const int natural = name_width(name);
    const int room = LABEL_ROOM - pill_width;
    const int squeeze = natural > room ? natural * WHOLE / room : WHOLE;
    const int start = left == LABEL_MIDDLE ? (LABEL_WIDTH - pill_width - natural * WHOLE / squeeze) / 2 : left;
    const LabelPlace place = {pill_width, natural, squeeze, start};
    return place;
}

static void print_label(char* const picture, const int pill, const int left, const char* const name)
{
    unsigned char* const pixels = (unsigned char*)picture + LABEL_HEADER;
    const LabelPlace place = label_place(pill, left, name);
    const int pill_width = place.pill_width, squeeze = place.squeeze, start = place.start;
    int at = 0;

    GXDrawDone();  // the previous frame may still be drawing the old one
    for (int i = 0; i < LABEL_WIDTH * LABEL_HEIGHT; ++i)
    {
        pixels[i] = 0;
    }
    if (pill != NO_PILL)
    {
        put_glyph(pixels, pill, start - GLYPH_MARGIN, WHOLE);
    }
    for (const char* c = name; *c; ++c)
    {
        if (*c != ' ')
        {
            put_glyph(pixels, GLYPH_OF[(int)*c], start + pill_width + (at - GLYPH_MARGIN) * WHOLE / squeeze, squeeze);
        }
        at += next_letter(c);
    }
    DCFlushRange(picture, LABEL_SIZE);
    GXInvalidateTexAll();
}
