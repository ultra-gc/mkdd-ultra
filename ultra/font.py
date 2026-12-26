"""The menu name letters for src/menus/labels.c (font.h) and name logos for packages without one, drawn in Super
Mario Script 3, which copies the lettering of the game's labels."""
from functools import lru_cache
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont

FONT = Path(__file__).parent / "art" / "fonts" / "super-mario-script-3.ttf"
HEIGHT = 32
TIMES = 8                                              # letters are drawn this much bigger and then scaled down
CAPITALS = 22                                          # capital height
BASELINE = 27
OUTLINE = 3
MARGIN = OUTLINE + 1                                   # room a glyph has on both sides of its letter
NEAREST = 2.3                                          # px between letters, measured on the game's 16 labels
WORD_GAP = 11
PILL_CAPITALS = 13
PILL_BASELINE = 22
PILL_NEAREST = 1.4
PILL_TOP, PILL_BOTTOM, PILL_CORNER = 6, 26, 5
PILL_PAD = 5                                           # on each side of its word
PILL_COLUMN = 44
LOGO_SIZE = (208, 104)                                 # track_big_logo.bti, the course name on the cup select
LOGO_CAPITALS = 30
LOGO_OUTLINE = 4
LOGO_PITCH = 42                                        # from one line to the next
LOGO_ROOM = 200                                        # max line width, a longer line is squeezed


@lru_cache
def font_of(capitals):
    """The font at this capital height, times TIMES."""
    measured = ImageFont.truetype(FONT, 1000).getbbox("H", anchor="ls")
    return ImageFont.truetype(FONT, 1000 * capitals * TIMES / (measured[3] - measured[1]))


@lru_cache
def letter(c, capitals, baseline):
    """A letter as a mask from its left edge to its right one, as high as a glyph."""
    font = font_of(capitals)
    left, _, right, _ = font.getbbox(c, anchor="ls")
    image = Image.new("L", (right - left, HEIGHT * TIMES))
    ImageDraw.Draw(image).text((-left, baseline * TIMES), c, font=font, fill=255, anchor="ls")
    return np.asarray(image) > 127


def edges(mask):
    """Per row, the distance of its pixels from the letter's left and right ends; very large for an empty row."""
    filled = mask.any(1)
    left = np.where(filled, mask.argmax(1), 1 << 20)
    return left, np.where(filled, mask[:, ::-1].argmax(1), 1 << 20)


def gap(a, b, nearest):
    """The gap between two letters, in px times TIMES, so they never get nearer than nearest."""
    _, right = edges(a)
    left, _ = edges(b)
    reach = int(nearest * TIMES)
    rows = np.arange(len(left))
    widest = -1 << 20
    for row in rows[right < 1 << 20]:
        near = rows[max(row - reach, 0):row + reach + 1]
        near = near[left[near] < 1 << 20]
        if len(near):
            need = np.sqrt((nearest * TIMES) ** 2 - np.minimum((near - row) ** 2, reach ** 2))
            widest = max(widest, (need - right[row] - left[near]).max())
    return widest if widest > -1 << 20 else 0            # side by side when no rows come near, like ' and .


def small(image):
    return np.asarray(image.resize((image.width // TIMES, HEIGHT), Image.BOX)).astype(int)


def glyph(alpha, light):
    """IA4 from two images TIMES bigger, one for alpha and one for brightness."""
    return ((small(alpha) * 15 + 127) // 255 << 4 | (small(light) * 15 + 127) // 255).astype(np.uint8)


def letter_glyph(c):
    font = font_of(CAPITALS)
    left, _, right, _ = font.getbbox(c, anchor="ls")
    size = ((right - left + 2 * MARGIN * TIMES + TIMES - 1) // TIMES * TIMES, HEIGHT * TIMES)
    place = (MARGIN * TIMES - left, BASELINE * TIMES)
    alpha, light = Image.new("L", size), Image.new("L", size)
    ImageDraw.Draw(alpha).text(place, c, font=font, fill=255, anchor="ls", stroke_width=OUTLINE * TIMES)
    ImageDraw.Draw(light).text(place, c, font=font, fill=255, anchor="ls")
    return glyph(alpha, light)


def pill_word(word):
    """The letters of a pill as one mask."""
    letters = [letter(c, PILL_CAPITALS, PILL_BASELINE) for c in word]
    places = [0]
    for a, b in zip(letters, letters[1:]):
        places.append(places[-1] + a.shape[1] + round(gap(a, b, PILL_NEAREST)))
    mask = np.zeros((HEIGHT * TIMES, places[-1] + letters[-1].shape[1]), bool)
    for place, mask_of_letter in zip(places, letters):
        mask[:, place:place + mask_of_letter.shape[1]] |= mask_of_letter
    return mask


def pill_glyph(word, width=None):
    """White with its word dark inside. With a given width, a longer word is squeezed to fit."""
    mask = pill_word(word)
    width = width or (mask.shape[1] + 2 * PILL_PAD * TIMES + TIMES - 1) // TIMES
    room = (width - 2 * PILL_PAD) * TIMES
    if mask.shape[1] > room:
        scaled = Image.fromarray(mask.astype(np.uint8) * 255).resize((room, HEIGHT * TIMES), Image.LANCZOS)
        mask = np.asarray(scaled) > 127
    size = ((width + 2 * MARGIN) * TIMES, HEIGHT * TIMES)
    alpha, light = Image.new("L", size), Image.new("L", size)
    box = np.array([MARGIN, PILL_TOP, MARGIN + width, PILL_BOTTOM]) * TIMES
    ImageDraw.Draw(alpha).rounded_rectangle(tuple(box + np.array([-1, -1, 1, 1]) * OUTLINE * TIMES),
                                            (PILL_CORNER + OUTLINE) * TIMES, fill=255)
    ImageDraw.Draw(light).rounded_rectangle(tuple(box), PILL_CORNER * TIMES, fill=255)
    pixels = np.asarray(light).copy()
    left = int(box[0]) + (width * TIMES - mask.shape[1]) // 2
    pixels[:, left:left + mask.shape[1]][mask] = 0
    return glyph(alpha, Image.fromarray(pixels))


def logo_line(text):
    """A logo line as an image TIMES bigger, with its outline."""
    font = font_of(LOGO_CAPITALS)
    left, top, right, bottom = font.getbbox(text, anchor="ls", stroke_width=LOGO_OUTLINE * TIMES)
    image = Image.new("RGBA", (right - left, bottom - top))
    ImageDraw.Draw(image).text((-left, -top), text, font=font, fill="white", anchor="ls",
                               stroke_width=LOGO_OUTLINE * TIMES, stroke_fill="black")
    return image, -top


def name_logo(text):
    """The name on one or two lines, whichever split makes the widest line narrowest, each line centered."""
    text = text.upper()            # like the game's own names and the menus
    words = text.split()
    splits = [[text]] + [[" ".join(words[:k]), " ".join(words[k:])] for k in range(1, len(words))]
    lines = min(([logo_line(line) for line in split] for split in splits),
                key=lambda drawn: (max(image.width for image, _ in drawn) > LOGO_ROOM * TIMES * (len(drawn) == 1),
                                   max(image.width for image, _ in drawn)))
    logo = Image.new("RGBA", (LOGO_SIZE[0] * TIMES, LOGO_SIZE[1] * TIMES))
    top = (LOGO_SIZE[1] - LOGO_PITCH * (len(lines) - 1)) // 2 + LOGO_CAPITALS // 2
    for k, (image, ascent) in enumerate(lines):
        if image.width > LOGO_ROOM * TIMES:
            image = image.resize((LOGO_ROOM * TIMES, image.height), Image.LANCZOS)
        logo.alpha_composite(image, ((logo.width - image.width) // 2, (top + k * LOGO_PITCH) * TIMES - ascent))
    return logo.resize(LOGO_SIZE, Image.BOX)


def c_bytes(data):
    return "{" + ",".join(str(value) for value in data) + "}"


def header(text, pills):
    """font.h for src/menus/labels.c, and the glyphs' pixels it reads from the disc."""
    characters = sorted(set(text) - {" "})
    glyphs = [letter_glyph(c) for c in characters]
    pills_at = len(glyphs)
    glyphs += [pill_glyph(word) for word in pills]
    column_at = len(glyphs)
    glyphs += [pill_glyph(word, PILL_COLUMN) for word in pills]
    masks = [letter(c, CAPITALS, BASELINE) for c in characters]
    advances = [[round((a.shape[1] + gap(a, b, NEAREST)) / TIMES) for b in masks] for a in masks]
    places = np.cumsum([0] + [g.size for g in glyphs])
    glyph_of = [characters.index(chr(c)) if chr(c) in characters else 0 for c in range(128)]
    pixels = np.concatenate([g.ravel() for g in glyphs]).astype(np.uint8).tobytes()
    pixels += bytes(-len(pixels) % 32)                 # DVD reads go by 32 bytes
    return "\n".join((
        f"#define GLYPH_MARGIN {MARGIN}",
        f"#define WORD_GAP {WORD_GAP}",
        f"#define PILLS_AT {pills_at}",
        f"#define COLUMN_PILLS_AT {column_at}",
        f"#define FONT_SIZE {len(pixels)}",
        f"static const unsigned char GLYPH_OF[128] = {c_bytes(glyph_of)};",
        f"static const int GLYPH_AT[] = {c_bytes(places)};",
        f"static const unsigned char GLYPH_ADVANCE[{len(characters)}][{len(characters)}] = "
        f"{{{','.join(c_bytes(row) for row in advances)}}};",
    )) + "\n", pixels
