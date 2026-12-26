// Draws with the game's letters and pictures from race2d.arc and window.arc, which both stay loaded.

#define GLYPH 32              // the letters are 32x32 IA4
#define GLYPH_OVERLAP 2       // their outlines overlap this much, in pixels of the texture
#define GLYPH_SPACE 14
#define CLEAR 0x00000000
#define FORMAT_I4 0
#define FORMAT_IA4 2
#define FORMAT_RGB5A3 5
#define FORMAT_CMPR 14
#define WHITE 0xFFFFFFFF
#define LIGHT_GOLD 0xFFF7A0FF   // Ultra's gold (menus.py)
#define DARK_GOLD 0xFF9A00FF
#define LIGHT_ORANGE 0xFFB43CFF // with DARK_GOLD below it: the warning that a row is NOT IN the next race
#define CYAN 0x6EDCFFFF         // the game mode
#define DARK_CYAN 0x3CAAFFFF
#define LIGHT_CYAN 0xC8F0FFFF
#define PALE 0xC8D2E6FF         // the bottom of white letters
#define GREEN 0x82FF6EFF        // READY on the LAN character select
#define GRAY 0x7896C8FF         // what isn't chosen or is off, in SELECT MODE's blue
#define DARK_GRAY 0x4664A0FF
#define AQUA 0x8CF5FAFF         // the rows of OPTIONS and SELECT MODE
#define DARK_AQUA 0x0096B9FF
#define PILL_GOLD 0xFFC846F0    // the game's gold pills (playerbox01.bti) for the labels
#define PILL_GOLD_FILL 0x3C280000
#define ARROW_FILL 0x14204600   // the arrows of SELECT MODE
#define ARROW_RING 0xB4F046FF
#define FILLED_ARROW 0xBEF53C00  // the Ultra menu's arrows beside the chosen value
#define FILLED_ARROW_RING 0x001C46FF
#define DIM_ARROW_FILL 0x14306E00  // and beside the others (ultra_dim_arrow.bti)
#define DIM_ARROW_RING 0x5A9650FF
#define FRAME_GOLD 0xFFC828FF   // the YES and NO frames in the game's dialogs
#define FRAME_BLUE 0x2F83DFFF
#define FRAME_DARK 0x18000000
#define FRAME_FILL 0x0A0A3CFF
#define FRAME_CORNER 12

// J2DFillBox and J2DPicture draw in whatever projection is set
static void set_port(J2DOrthoGraph* const ortho)
{
    ortho->vtable->set_port(ortho);
}

// Where each race2d.arc letter starts in its texture and how wide it is: A to Z, 0 to 9, + - ! ? . : and /
static const unsigned char GLYPH_LEFT[] = {2, 2, 2, 2, 2, 2, 2, 2, 7, 2, 3, 2, 1, 2, 2, 2, 2, 1, 1, 2, 1, 2, 1, 0, 1,
                                           2, 1, 4, 2, 1, 2, 1, 1, 0, 1, 1, 1, 2, 8, 2, 9, 9, 3};
static const unsigned char GLYPH_WIDTH[] = {28, 28, 29, 30, 29, 28, 28, 28, 20, 28, 28, 28, 31, 29, 28, 29, 28, 30, 31,
                                            30, 30, 29, 30, 31, 30, 28, 30, 24, 29, 30, 28, 31, 30, 32, 30, 30, 30, 28,
                                            16, 28, 14, 14, 27};
#define GLYPH_MINUS 37          // as wide as a digit, but a hyphen gets less than half of that
#define MINUS_WIDTH 0.45f
#define GLYPH_COLON 41          // Kart2DCommon has no colon or slash, race2d.arc does
#define GLYPH_SLASH 42

// The map icon of a kart's first driver in the race, 0 for none
static const char* kart_face(const RaceInfo* const info, const int kart)
{
    const SCharDB* const driver = info->kart_info[kart].drivers[0].character;
    return driver && driver->id >= 1 && driver->id <= CHARACTERS ? Race2D__mDriverName[driver->id - 1] : 0;
}

static J2DPicture s_picture STATE __attribute__((aligned(8)));
static JUTTexture s_texture STATE __attribute__((aligned(32)));
static JUTPalette s_palette STATE __attribute__((aligned(4)));
static bool s_picture_made STATE;

// The game's letter for a character. A comma and an apostrophe become a period.
static char letter_for(const char character)
{
    return character == ',' || character == '\'' ? '.' : character;
}

// The index of a letter, or -1 for a space and whatever the game has no letter for
static int glyph(char letter)
{
    static const char marks[] = "+-!?.:/";

    letter = letter_for(letter);
    if (letter >= 'a' && letter <= 'z')
    {
        letter -= 'a' - 'A';
    }
    if (letter >= 'A' && letter <= 'Z')
    {
        return letter - 'A';
    }
    if (letter >= '0' && letter <= '9')
    {
        return 26 + letter - '0';
    }
    for (int i = 0; marks[i]; ++i)
    {
        if (letter == marks[i])
        {
            return 36 + i;
        }
    }
    return -1;
}

static float glyph_scale(const int index)
{
    return index == GLYPH_MINUS ? MINUS_WIDTH : 1.0f;
}

static float advance(const int index, const float scale)
{
    if (index < 0)
    {
        return GLYPH_SPACE * scale;
    }
    return (GLYPH_WIDTH[index] * glyph_scale(index) - GLYPH_OVERLAP) * scale;
}

static int text_width(const char* const text, const int length, const float size)
{
    const float scale = size / GLYPH;
    float width = GLYPH_OVERLAP * scale;
    for (int i = 0; i < length; ++i)
    {
        width += advance(glyph(text[i]), scale);
    }
    return (int)width;
}

static int line_width(const char* const text, const float size)
{
    return text_width(text, strlen_(text), size);
}

// One static J2DPicture draws everything, so nothing is allocated from a heap. storeTIMG would put the palette in the
// heap of the screen it first draws on, which a later screen reuses, so it gets our own. The texture is mapped from
// black to white, then multiplied with top and bottom. Black's alpha fills where the texture is clear.
static J2DPicture* picture(const ResTIMG* const image, const unsigned int black, const unsigned int white,
                           const unsigned int top, const unsigned int bottom)
{
    s_texture.palette = &s_palette;
    s_texture.flags = OWN_PALETTE;
    JUTTexture__storeTIMG(&s_texture, image, 0);
    if (!s_picture_made)
    {
        J2DPicture__J2DPicture(&s_picture, &s_texture);
        s_picture_made = 1;
    }
    s_picture.white = white;
    s_picture.black = black;
    s_picture.corners[0] = s_picture.corners[1] = top;
    s_picture.corners[2] = s_picture.corners[3] = bottom;
    return &s_picture;
}

// Draws u0 to u1, v0 to v1 of the texture (0 to 1, reversed mirrors) over x0 to x1, y0 to y1
static void draw_part(J2DPicture* const picture, const float x0, const float y0, const float x1, const float y1,
                      const float u0, const float v0, const float u1, const float v1)
{
    const float width = (x1 - x0) / (u1 - u0), height = (y1 - y0) / (v1 - v0);
    const float position[] = {x0, y0, x1, y1};
    const float texture[] = {x0 - u0 * width, y0 - v0 * height, x0 + (1 - u0) * width, y0 + (1 - v0) * height};
    J2DPicture__drawOut(picture, position, texture);
}

static const ResTIMG* image_named(const char* const name)
{
    return JKRFileLoader__getGlbResource(name, 0);
}

static unsigned char* pixels_of(const ResTIMG* const timg)
{
    return (unsigned char*)timg + timg->pixels_at;
}

// A CMPR color, 0 to 255 per channel
static void cmpr_color(const unsigned int color, unsigned int* const rgba)
{
    const unsigned int r = color >> 11, g = color >> 5 & 63, b = color & 31;
    rgba[0] = r << 3 | r >> 2;
    rgba[1] = g << 2 | g >> 4;
    rgba[2] = b << 3 | b >> 2;
    rgba[3] = 255;
}

// A CMPR picture into an RGB5A3 one a quarter as wide and high, each pixel the average of a 4x4 block
static void shrink_cmpr(ResTIMG* const small, const ResTIMG* const big)
{
    if (!small || !big || big->format != FORMAT_CMPR || small->format != FORMAT_RGB5A3 ||
        big->width != small->width * 4 || big->height != small->height * 4)
    {
        return;
    }
    const unsigned char* const from = pixels_of(big);
    unsigned short* const to = (unsigned short*)pixels_of(small);
    for (int y = 0; y < small->height; ++y)
    {
        for (int x = 0; x < small->width; ++x)
        {
            // 8x8 tiles of four 4x4 blocks
            const unsigned char* const block = from + (y / 2 * (big->width / 8) + x / 2) * 32 + (y % 2 * 2 + x % 2) * 8;
            const unsigned int first = block[0] << 8 | block[1], second = block[2] << 8 | block[3];
            unsigned int colors[4][4], sum[4] = {0};
            cmpr_color(first, colors[0]);
            cmpr_color(second, colors[1]);
            // Colors 3 and 4: 3/8 and 5/8 of the way between the first two on the GameCube, or halfway and transparent
            for (int c = 0; c < 4; ++c)
            {
                const unsigned int one = colors[0][c], two = colors[1][c];
                colors[2][c] = first > second ? (5 * one + 3 * two) / 8 : (one + two) / 2;
                colors[3][c] = first > second ? (3 * one + 5 * two) / 8 : 0;
            }
            for (int k = 0; k < 16; ++k)
            {
                const unsigned int* const color = colors[block[4 + k / 4] >> (6 - k % 4 * 2) & 3];
                for (int c = 0; c < 3; ++c)
                {
                    sum[c] += color[c] * color[3];
                }
                sum[3] += color[3];
            }
            const unsigned int a = sum[3] / 16, r = sum[3] ? sum[0] / sum[3] : 0, g = sum[3] ? sum[1] / sum[3] : 0,
                               b = sum[3] ? sum[2] / sum[3] : 0;
            // 4x4 tiles, without alpha if it's opaque
            to[(y / 4 * (small->width / 4) + x / 4) * 16 + y % 4 * 4 + x % 4] =
                a >= 0xE0 ? 0x8000 | r >> 3 << 10 | g >> 3 << 5 | b >> 3
                          : a >> 5 << 12 | r >> 4 << 8 | g >> 4 << 4 | b >> 4;
        }
    }
    DCStoreRange(to, small->width * small->height * 2);
}

// Converts an IA4 picture to an I4 one of the same size, intensity times alpha
static void intensity_times_alpha(ResTIMG* const to_timg, const ResTIMG* const from_timg)
{
    if (!to_timg || !from_timg || from_timg->format != FORMAT_IA4 || to_timg->format != FORMAT_I4 ||
        from_timg->width != to_timg->width || from_timg->height != to_timg->height)
    {
        return;
    }
    const unsigned char* const from = pixels_of(from_timg);
    unsigned char* const to = pixels_of(to_timg);
    const int tiles = to_timg->width / 8;
    for (int y = 0; y < to_timg->height; ++y)
    {
        for (int x = 0; x < to_timg->width; ++x)
        {
            // IA4 in 8x4 tiles, alpha in the high half; I4 in 8x8 tiles, the left pixel in the high half
            const unsigned int ia = from[(y / 4 * tiles + x / 8) * 32 + y % 4 * 8 + x % 8];
            const unsigned int value = ((ia >> 4) * (ia & 15) + 7) / 15;
            unsigned char* const pair = to + (y / 8 * tiles + x / 8) * 32 + y % 8 * 4 + x % 8 / 2;
            *pair = x % 2 ? (*pair & 0xF0) | value : (*pair & 0x0F) | value << 4;
        }
    }
    DCStoreRange(to, to_timg->width * to_timg->height / 2);
}

static unsigned int ia4_pixel(const ResTIMG* const timg, const int x, const int y)
{
    // 8x4 tiles
    return pixels_of(timg)[(y / 4 * (timg->width / 8) + x / 8) * 32 + y % 4 * 8 + x % 8];
}

// How much of a pixel from at to at + 1 lies between from and to
static float covered(const int at, const float from, const float to)
{
    const float start = at > from ? at : from, end = at + 1 < to ? at + 1 : to;
    return end > start ? end - start : 0;
}

// Shrinks an IA4 picture into a smaller one, averaging the area each pixel covers; transposed if turned
static void shrink_ia4(ResTIMG* const small, const ResTIMG* const big, const bool turned)
{
    const int width = turned ? big->height : big->width, height = turned ? big->width : big->height;
    if (!small || !big || big->format != FORMAT_IA4 || small->format != FORMAT_IA4 || small->width > width ||
        small->height > height)
    {
        return;
    }
    const float across = (float)width / small->width, down = (float)height / small->height;
    unsigned char* const to = pixels_of(small);
    for (int y = 0; y < small->height; ++y)
    {
        for (int x = 0; x < small->width; ++x)
        {
            float alpha = 0, white = 0;
            for (int from_y = y * down; from_y < (y + 1) * down; ++from_y)
            {
                for (int from_x = x * across; from_x < (x + 1) * across; ++from_x)
                {
                    const float part = covered(from_y, y * down, (y + 1) * down) *
                                       covered(from_x, x * across, (x + 1) * across);
                    const unsigned int ia = turned ? ia4_pixel(big, from_y, from_x) : ia4_pixel(big, from_x, from_y);
                    alpha += part * (ia >> 4);
                    white += part * (ia >> 4) * (ia & 15);
                }
            }
            const unsigned int a = (unsigned int)(alpha / (across * down) + 0.5f);
            const unsigned int i = alpha > 0 ? (unsigned int)(white / alpha + 0.5f) : 0;
            to[(y / 4 * (small->width / 8) + x / 8) * 32 + y % 4 * 8 + x % 8] = a << 4 | i;
        }
    }
    DCStoreRange(to, small->width * small->height);
}

static unsigned int faded(const unsigned int color, const unsigned int alpha)
{
    return (color & ~0xFF) | (color & 0xFF) * alpha / 255;
}

// Draws a game picture from x0, y0 to x1, y1 with its white tinted to color, faded by alpha
static void draw_faded_image(const ResTIMG* const timg, const int x0, const int y0, const int x1, const int y1,
                             const unsigned int color, const unsigned int alpha)
{
    if (timg)
    {
        const unsigned int fade = faded(WHITE, alpha);
        draw_part(picture(timg, CLEAR, color, fade, fade), x0, y0, x1, y1, 0, 0, 1, 1);
    }
}

static void draw_faded_picture(const char* const name, const int x0, const int y0, const int x1, const int y1,
                               const unsigned int color, const unsigned int alpha)
{
    draw_faded_image(image_named(name), x0, y0, x1, y1, color, alpha);
}

static void draw_picture(const char* const name, const int x0, const int y0, const int x1, const int y1,
                         const unsigned int color)
{
    draw_faded_picture(name, x0, y0, x1, y1, color, 0xFF);
}

static void draw_colored_icon(const char* const name, const int x, const int y, const int size,
                              const unsigned int color)
{
    draw_picture(name, x, y, x + size, y + size, color);
}

static void draw_icon(const char* const name, const int x, const int y, const int size)
{
    draw_colored_icon(name, x, y, size, WHITE);
}

// Fills x0, y0 to x1, y1 with one color
static void draw_fill(const float x0, const float y0, const float x1, const float y1, const unsigned int color)
{
    J2DFillBox(x0, y0, x1 - x0, y1 - y0, &color);
}

// The Ultra menu's arrow pointing up or down, dim or lit
static void draw_vertical_arrow(const int x, const float y, const int width, const int height, const bool down,
                                const bool lit, const unsigned int alpha)
{
    const ResTIMG* const timg = image_named(lit ? "ultra_triangle_on.bti" : "ultra_triangle.bti");
    if (timg)
    {
        const unsigned int color = faded(WHITE, alpha);
        J2DPicture* const arrow = lit ? picture(timg, FILLED_ARROW, FILLED_ARROW_RING, color, color)
                                      : picture(timg, DIM_ARROW_FILL, DIM_ARROW_RING, color, color);
        draw_part(arrow, x, y, x + width, y + height, 0, down, 1, !down);
    }
}

// A game window of any size. The corners are drawn size big, the edges and the middle are stretched.
static void draw_window(const char* const name, const int corner, const int size, const int x0, const int y0,
                        const int x1, const int y1, const unsigned int black, const unsigned int white)
{
    const ResTIMG* const timg = image_named(name);
    if (!timg)
    {
        return;
    }
    J2DPicture* const window = picture(timg, black, white, WHITE, WHITE);
    const float u = (float)corner / timg->width;
    const float v = (float)corner / timg->height;
    const float xs[] = {x0, x0 + size, x1 - size, x1}, us[] = {0, u, 1 - u, 1};
    const float ys[] = {y0, y0 + size, y1 - size, y1}, vs[] = {0, v, 1 - v, 1};
    for (int i = 0; i < 3; ++i)
    {
        for (int j = 0; j < 3; ++j)
        {
            draw_part(window, xs[i], ys[j], xs[i + 1], ys[j + 1], us[i], vs[j], us[i + 1], vs[j + 1]);
        }
    }
}

// The same from a texture holding only the top left corner, mirrored into the others
static void draw_quarter_window(const char* const name, const int corner, const int size, const int x0, const int y0,
                                const int x1, const int y1, const unsigned int black, const unsigned int white)
{
    const ResTIMG* const timg = image_named(name);
    if (!timg)
    {
        return;
    }
    J2DPicture* const window = picture(timg, black, white, WHITE, WHITE);
    const float u = (float)corner / timg->width, v = (float)corner / timg->height;
    const float edge_u = 1 - 1.0f / timg->width, edge_v = 1 - 1.0f / timg->height;
    const float xs[] = {x0, x0 + size, x1 - size, x1}, us[][2] = {{0, u}, {edge_u, 1}, {u, 0}};
    const float ys[] = {y0, y0 + size, y1 - size, y1}, vs[][2] = {{0, v}, {edge_v, 1}, {v, 0}};
    for (int i = 0; i < 3; ++i)
    {
        for (int j = 0; j < 3; ++j)
        {
            draw_part(window, xs[i], ys[j], xs[i + 1], ys[j + 1], us[i][0], vs[j][0], us[i][1], vs[j][1]);
        }
    }
}

// The YES or NO frame of the game's dialogs
static void draw_choice(const int x0, const int y0, const int x1, const int y1, const bool chosen)
{
    const int size = y1 - y0 < 2 * FRAME_CORNER ? (y1 - y0) / 2 : FRAME_CORNER;
    draw_fill(x0 + 4, y0 + 4, x1 - 4, y1 - 4, FRAME_FILL);
    draw_quarter_window("selcourse_ok_box1.bti", 16, size, x0, y0, x1, y1, FRAME_DARK,
                        chosen ? FRAME_GOLD : FRAME_BLUE);
}

// An arrow pointing left or right, with its texture mapped between fill and ring
static void draw_arrow(const char* const name, const unsigned int fill, const unsigned int ring, const float x,
                       const float y, const float size, const bool right, const unsigned int alpha)
{
    const ResTIMG* const timg = image_named(name);
    if (timg)
    {
        const unsigned int color = faded(WHITE, alpha);
        draw_part(picture(timg, fill, ring, color, color), x, y, x + size, y + size, right, 0, !right, 1);
    }
}

// A horizontal or vertical game pill from x0, y0 to x1, y1, with its edge in one color and its middle in the other
static void draw_colored_pill(const int x0, const int y0, const int x1, const int y1, const unsigned int fill,
                              const unsigned int edge)
{
    draw_window("playerbox01.bti", 22, (y1 - y0 < x1 - x0 ? y1 - y0 : x1 - x0) / 2, x0, y0, x1, y1, fill, edge);
}

// A label's gold pill, like the page on the cup select, faded by alpha
static void draw_pill(const int x0, const int y0, const int x1, const int y1, const unsigned int alpha)
{
    draw_colored_pill(x0, y0, x1, y1, PILL_GOLD_FILL, faded(PILL_GOLD, alpha));
}

// circle1.bti's disc is 46 of its 64 pixels across, starting 9 from the left and 10 from the top
static void draw_disc(const int x, const int y, const int size, const unsigned int color, const unsigned int alpha)
{
    draw_faded_picture("circle1.bti", x - size * 9 / 46, y - size * 10 / 46, x + size + size * 9 / 46,
                       y + size + size * 8 / 46, color, alpha);
}

// Draws text in the game's letters (Kart2DCommon::getAsciiTexture) and returns where it ends
static int draw_text(const int x, const int y, const float size, const char* const text, const int length,
                     const unsigned int top, const unsigned int bottom)
{
    Kart2DCommon* const common = kart_2d();
    const float scale = size / GLYPH;
    float left = x;

    for (int i = 0; i < length && common; ++i)
    {
        const int index = glyph(text[i]);
        if (index >= 0)
        {
            const ResTIMG* const image = index == GLYPH_COLON ? image_named("MarioFontColon.bti")
                                         : index == GLYPH_SLASH ? image_named("mariofontslash.bti")
                                         : Kart2DCommon__getAsciiTexture(common, letter_for(text[i]));
            const float x0 = left - GLYPH_LEFT[index] * glyph_scale(index) * scale;
            const float x1 = x0 + GLYPH * glyph_scale(index) * scale;
            const int y0 = text[i] == '\'' ? y - (int)size / 2 : y;
            draw_part(picture(image, CLEAR, WHITE, top, bottom), x0, y0, x1, y0 + size, 0, 0, 1, 1);
        }
        left += advance(index, scale);
    }
    return (int)left;
}

// Where draw_line ends. line_width is a bit further because it counts the last letter's outline.
static int line_end(const int x, const float size, const char* const text)
{
    const float scale = size / GLYPH;
    float left = x;
    for (const char* c = text; *c; ++c)
    {
        left += advance(glyph(*c), scale);
    }
    return (int)left;
}

static int draw_line(const int x, const int y, const float size, const char* const text, const unsigned int top,
                     const unsigned int bottom)
{
    return draw_text(x, y, size, text, strlen_(text), top, bottom);
}

// Text with its middle at x
static int draw_middle(const int x, const int y, const float size, const char* const text, const unsigned int top,
                       const unsigned int bottom)
{
    return draw_line(x - line_width(text, size) / 2, y, size, text, top, bottom);
}

#define COUNT_WIDTH 44
#define COUNT_HEIGHT 18
#define COUNT_FILL 0x10102000
#define COUNT_SIZE 12
#define COUNT_SLASH 9
#define COUNT_UNDER 2
#define COUNT_PAD 6

static int count_width(const int of)
{
    char all[4];
    snprintf_(all, sizeof(all), "%d", of);
    const int width = 2 * (COUNT_PAD + line_width(all, COUNT_SIZE)) + COUNT_SLASH;
    return width > COUNT_WIDTH ? width : COUNT_WIDTH;
}

// Width of the text "3/7"
static int count_text_width(const int number, const int of)
{
    char one[4], all[4];
    snprintf_(one, sizeof(one), "%d", number);
    snprintf_(all, sizeof(all), "%d", of);
    return line_width(one, COUNT_SIZE) + COUNT_SLASH + line_width(all, COUNT_SIZE);
}

// "3/7" from left, in one color
static void draw_count_text(const int left, const int y, const int number, const int of, const unsigned int color)
{
    char one[4], all[4];
    snprintf_(one, sizeof(one), "%d", number);
    snprintf_(all, sizeof(all), "%d", of);
    const int slash = left + line_width(one, COUNT_SIZE);
    draw_line(left, y, COUNT_SIZE, one, color, color);
    draw_picture("mariofontslash.bti", slash + (COUNT_SLASH - COUNT_SIZE) / 2, y,
                 slash + (COUNT_SLASH - COUNT_SIZE) / 2 + COUNT_SIZE, y + COUNT_SIZE, color);
    draw_line(slash + COUNT_SLASH, y, COUNT_SIZE, all, color, color);
}

// A small dark pill with "3/7" in it, sized for the highest count
static void draw_count(const int middle, const int top, const int number, const int of, const unsigned int edge,
                       const unsigned int alpha)
{
    const int pill = count_width(of), x0 = middle - pill / 2, y = top + (COUNT_HEIGHT - COUNT_SIZE) / 2;

    // The middle of the pill is a little see-through
    for (int i = 0; i < COUNT_UNDER; ++i)
    {
        draw_colored_pill(x0, top, x0 + pill, top + COUNT_HEIGHT, COUNT_FILL, faded(COUNT_FILL | 0xFF, alpha));
    }
    draw_colored_pill(x0, top, x0 + pill, top + COUNT_HEIGHT, COUNT_FILL, faded(edge, alpha));
    draw_count_text(middle - count_text_width(number, of) / 2, y, number, of, faded(WHITE, alpha));
}

// The 2D port the race draws in
static void set_race_port()
{
    set_port(System__mspJ2DOrtho);
}

static J2DOrthoGraph s_screen STATE __attribute__((aligned(8)));
static bool s_screen_made STATE;

// Our own J2DOrthoGraph of the whole screen
static void set_screen_port()
{
    if (!s_screen_made)
    {
        J2DOrthoGraph__J2DOrthoGraph(&s_screen, 0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, -1, 1);
        s_screen_made = 1;
    }
    J2DOrthoGraph__setPort(&s_screen);
}

// Menu animation timings in frames, matching OPTIONS and SELECT MODE
#define LONG_AGO 255        // frame counters of menu animations stop here
#define OPEN_FRAMES 12
#define CLOSE_FRAMES 8
#define SCROLL_FRAMES 8
#define TURN_FRAMES 8
#define TURN_SHIFT 24
#define BREATH_OUT 10
#define BREATH_WAIT 3
#define BREATH_IN 18
#define BOB 3               // how far a list's arrows go up and down
#define ROW_PILL_FILL 0x0A0A3C00
#define ROW_PILL_EDGE 0x2F83DF90  // the game's frame blue, see-through
#define HELP_SIZE 12
#define BUTTON_SIZE 18

// The size of a row's name as it becomes the chosen one, as on SELECT MODE
static const float CHOSEN_POPS[] = {0.9f, 1.09f, 1.19f, 1.10f};

static void count_frames(unsigned char* const since, const int count)
{
    for (int i = 0; i < count; ++i)
    {
        if (since[i] < LONG_AGO)
        {
            ++since[i];
        }
    }
}

// Eases out from 0 to 1
static float eased(const int since, const int frames)
{
    const float rest = since + 1 < frames ? 1 - (float)(since + 1) / frames : 0;
    return 1 - rest * rest;
}

static int next_breath(const int frame)
{
    return frame + 1 < BREATH_OUT + BREATH_WAIT + BREATH_IN ? frame + 1 : 0;
}

// How far out the breathing lit arrows are at that frame, 0 to 1
static float breath(const int frame)
{
    float t = 0;
    if (frame >= BREATH_OUT + BREATH_WAIT)
    {
        t = 1 - (float)(frame - BREATH_OUT - BREATH_WAIT) / BREATH_IN;
    }
    else if (frame >= BREATH_OUT)
    {
        t = 1;
    }
    else if (frame > 0)
    {
        t = (float)frame / BREATH_OUT;
    }
    return t * t * (3 - 2 * t);
}

static int button_width(const char* const word)
{
    return BUTTON_SIZE + 2 + line_width(word, HELP_SIZE);
}

// A race2d.arc button with its label after it, keeping its proportions (X is tall and Y wide)
static void draw_faded_button(const char* const icon, const char* const word, const int x, const int y,
                              const unsigned int alpha)
{
    const ResTIMG* const timg = image_named(icon);
    if (timg)
    {
        const int longest = timg->width > timg->height ? timg->width : timg->height;
        const int width = BUTTON_SIZE * timg->width / longest, height = BUTTON_SIZE * timg->height / longest;
        const int left = x + (BUTTON_SIZE - width) / 2, top = y + (HELP_SIZE - height) / 2;
        draw_picture(icon, left, top, left + width, top + height, faded(WHITE, alpha));
    }
    draw_line(x + BUTTON_SIZE + 2, y, HELP_SIZE, word, faded(WHITE, alpha), faded(PALE, alpha));
}

static void draw_button(const char* const icon, const char* const word, const int x, const int y)
{
    draw_faded_button(icon, word, x, y, 0xFF);
}

#define LR_BUTTON 20                    // L and R, the same size wherever they show

// L R and what they do
static int lr_hint_width(const char* const word, const int size)
{
    return 2 * LR_BUTTON + 3 + line_width(word, size);
}

static void draw_lr_hint(const int x, const int y, const char* const word, const int size)
{
    draw_icon("l_trigger.bti", x, y - LR_BUTTON / 2, LR_BUTTON);
    draw_icon("r_trigger.bti", x + LR_BUTTON, y - LR_BUTTON / 2, LR_BUTTON);
    draw_line(x + 2 * LR_BUTTON + 3, y - size / 2, size, word, WHITE, PALE);
}
