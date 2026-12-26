// A package's picture as the game wants one: read in any format packages have them in, scaled and packed as CMPR

#define BTI_HEADER 0x20                 // a picture's pixels come after it
#define PICTURE_SIDE 512                // a picture wider or higher isn't a preview

enum
{
    BTI_RGB565 = 4,
    BTI_RGB5A3 = 5,
    BTI_C8 = 9,
    BTI_CMPR = 14
};

typedef struct
{
    const unsigned char* pixels;
    const unsigned char* palette;       // a C8's colors, RGB565 or RGB5A3
    int format, width, height;
    int across;                         // its width rounded up to whole tiles
    int colors;
    bool palette_5a3;
} Picture;

static unsigned int big_endian(const unsigned char* const at, const int bytes)
{
    unsigned int value = 0;
    for (int i = 0; i < bytes; ++i)
    {
        value = value << 8 | at[i];
    }
    return value;
}

// As 0xRRGGBB
static unsigned int from_565(const unsigned int color)
{
    const unsigned int r = color >> 11, g = color >> 5 & 63, b = color & 31;
    return (r << 3 | r >> 2) << 16 | (g << 2 | g >> 4) << 8 | b << 3 | b >> 2;
}

static unsigned int from_5a3(const unsigned int color)
{
    if (color & 0x8000)
    {
        const unsigned int r = color >> 10 & 31, g = color >> 5 & 31, b = color & 31;
        return (r << 3 | r >> 2) << 16 | (g << 3 | g >> 2) << 8 | b << 3 | b >> 2;
    }
    return (color >> 8 & 15) * 0x110000 | (color >> 4 & 15) * 0x1100 | (color & 15) * 0x11;
}

// A BTI file of size bytes, false if it isn't one this reads or says more than it has
static bool picture_open(const unsigned char* const file, const unsigned int size, Picture* const picture)
{
    if (size < BTI_HEADER)
    {
        return 0;
    }
    const int format = file[0], width = big_endian(file + 2, 2), height = big_endian(file + 4, 2);
    const unsigned int at = big_endian(file + 0x1C, 4), palette = big_endian(file + 0x0C, 4);
    const int tile = format == BTI_RGB565 || format == BTI_RGB5A3 ? 4 : 8, down = format == BTI_CMPR ? 8 : 4;
    const int across = (width + tile - 1) / tile * tile, rows = (height + down - 1) / down * down;
    const unsigned int bytes = format == BTI_CMPR ? across * rows / 2 : format == BTI_C8 ? across * rows
                                                                                           : across * rows * 2;
    *picture = (Picture){file + at, file + palette, format, width, height, across, big_endian(file + 0x0A, 2),
                         file[9] == 2};
    return (format == BTI_RGB565 || format == BTI_RGB5A3 || format == BTI_C8 || format == BTI_CMPR) && width &&
           height && width <= PICTURE_SIDE && height <= PICTURE_SIDE && at <= size && bytes <= size - at &&
           (format != BTI_C8 ||
            ((file[9] == 1 || file[9] == 2) && palette <= size && picture->colors * 2u <= size - palette));
}

static unsigned int picture_pixel(const Picture* const picture, const int x, const int y)
{
    const unsigned char* const pixels = picture->pixels;
    if (picture->format == BTI_CMPR)
    {
        const unsigned char* const block = pixels + (y / 8 * (picture->across / 8) * 4 + x / 8 * 4 + y % 8 / 4 * 2 +
                                                     x % 8 / 4) * 8;
        const unsigned int first = big_endian(block, 2), second = big_endian(block + 2, 2);
        const unsigned int a = from_565(first), b = from_565(second);
        const int index = block[4 + y % 4] >> (6 - x % 4 * 2) & 3;
        // With the first color not the bigger, the third is the middle and the fourth clear, here drawn as the middle
        return index == 0 ? a : index == 1 ? b : first > second ? mixed(b, a, 4 - index, 3) : mixed(b, a, 1, 2);
    }
    if (picture->format == BTI_C8)
    {
        const int index = pixels[(y / 4 * (picture->across / 8) + x / 8) * 32 + y % 4 * 8 + x % 8];
        const unsigned int color = index < picture->colors ? big_endian(picture->palette + index * 2, 2) : 0;
        return picture->palette_5a3 ? from_5a3(color) : from_565(color);
    }
    const int at = (y / 4 * (picture->across / 4) + x / 4) * 16 + y % 4 * 4 + x % 4;
    const unsigned int color = big_endian(pixels + at * 2, 2);
    return picture->format == BTI_RGB5A3 ? from_5a3(color) : from_565(color);
}

// The pixel of a picture of width by height at x, y: the mean of four of the source's under it
static unsigned int picture_scaled(const Picture* const from, const int width, const int height, const int x,
                                   const int y)
{
    unsigned int sum[3] = {0, 0, 0};
    for (int i = 0; i < 4; ++i)
    {
        const unsigned int pixel = picture_pixel(from, (4 * x + 1 + i % 2 * 2) * from->width / (4 * width),
                                                 (4 * y + 1 + i / 2 * 2) * from->height / (4 * height));
        for (int channel = 0; channel < 3; ++channel)
        {
            sum[channel] += pixel >> (16 - channel * 8) & 0xFF;
        }
    }
    return sum[0] / 4 << 16 | sum[1] / 4 << 8 | sum[2] / 4;
}

// Sixteen pixels as a CMPR block: the two colors are the corners of their bounding box, and each pixel gets the
// nearest of the four colors on the line between them
static void cmpr_block(const unsigned int pixels[16], unsigned char* const to)
{
    int low[3] = {255, 255, 255}, high[3] = {0, 0, 0}, span[3], length = 0;
    for (int i = 0; i < 16; ++i)
    {
        for (int channel = 0; channel < 3; ++channel)
        {
            const int value = pixels[i] >> (16 - channel * 8) & 0xFF;
            low[channel] = value < low[channel] ? value : low[channel];
            high[channel] = value > high[channel] ? value : high[channel];
        }
    }
    for (int channel = 0; channel < 3; ++channel)
    {
        span[channel] = high[channel] - low[channel];
        length += span[channel] * span[channel];
    }
    const unsigned int first = high[0] >> 3 << 11 | high[1] >> 2 << 5 | high[2] >> 3;
    const unsigned int second = low[0] >> 3 << 11 | low[1] >> 2 << 5 | low[2] >> 3;
    to[0] = first >> 8;
    to[1] = first;
    to[2] = second >> 8;
    to[3] = second;
    for (int row = 0; row < 4; ++row)
    {
        to[4 + row] = 0;
        for (int column = 0; first != second && column < 4; ++column)
        {
            // From the second color to the first: the second, the fourth, the third, the first
            static const unsigned char INDEX[] = {1, 3, 2, 0};
            int along = 0;
            for (int channel = 0; channel < 3; ++channel)
            {
                along += ((int)(pixels[row * 4 + column] >> (16 - channel * 8) & 0xFF) - low[channel]) * span[channel];
            }
            to[4 + row] |= INDEX[(along * 6 + length) / (length * 2)] << (6 - column * 2);
        }
    }
}

// The header of a CMPR BTI of width by height
static void picture_head(unsigned char* const to, const int width, const int height)
{
    __builtin_memset(to, 0, BTI_HEADER);
    to[0] = BTI_CMPR;
    to[2] = width >> 8;
    to[3] = width;
    to[4] = height >> 8;
    to[5] = height;
    to[0x14] = to[0x15] = to[0x18] = 1; // linear both ways, one image
    to[0x1F] = BTI_HEADER;
}

// Whether a picture is already what picture_fit would make of it, apart from its header
static bool picture_fits(const Picture* const picture, const unsigned char* const file, const int width,
                         const int height)
{
    return picture->format == BTI_CMPR && picture->width == width && picture->height == height &&
           picture->pixels == file + BTI_HEADER;
}

// A picture as a CMPR BTI of width by height, both a multiple of 8, into to: its header and width * height / 2 bytes
static void picture_fit(const Picture* const from, unsigned char* const to, const int width, const int height)
{
    picture_head(to, width, height);
    unsigned char* block = to + BTI_HEADER;
    if (from->format == BTI_CMPR && from->width == width && from->height == height)
    {
        __builtin_memcpy(block, from->pixels, width * height / 2);
        return;
    }
    for (int part = 0; part < width * height / 16; ++part, block += 8)
    {
        // Four blocks to a tile of 8 by 8
        const int x = part / 4 % (width / 8) * 8 + part % 2 * 4, y = part / 4 / (width / 8) * 8 + part % 4 / 2 * 4;
        unsigned int pixels[16];
        for (int i = 0; i < 16; ++i)
        {
            pixels[i] = picture_scaled(from, width, height, x + i % 4, y + i / 4);
        }
        cmpr_block(pixels, block);
    }
}
