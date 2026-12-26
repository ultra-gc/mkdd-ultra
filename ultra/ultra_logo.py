"""The Ultra!! lettering of the title screen and the banner, and its U for the loading roulette: Exo 2 Black Italic
(fonts/, OFL), slanted like the game's logo."""
import math
from io import BytesIO
from pathlib import Path

import numpy as np
import PIL
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont, features

from geckokit.cache import cached

ART = Path(__file__).parent / "art"
FONT = ART / "fonts" / "Exo2-Italic.ttf"
WEIGHT = 900
TEXT = "Ultra!!"
CAP = 240           # font size while drawing
SLANT = 0.43        # on top of the font's own 0.14
TRACKING = -2
THICKER = 3
OUTLINE = 8
BLOCK = (3, 5)      # how far the block goes right and down
SUPER = 4           # drawn this many times larger and scaled down, for smooth edges

# Top of the lettering (0) to its bottom (1)
GOLD = [(0.00, (255, 250, 170)), (0.38, (255, 212, 34)), (0.50, (208, 136, 8)), (0.64, (244, 184, 22)),
        (1.00, (255, 232, 90))]
OUTLINE_COLOR = (14, 12, 8)


def letters_mask(text):
    cap = CAP * SUPER
    font = ImageFont.truetype(str(FONT), cap)
    font.set_variation_by_axes([WEIGHT])
    mask = Image.new("L", (int(font.getlength(text)) + cap * 2, cap * 2))
    draw = ImageDraw.Draw(mask)
    x = float(cap)
    for i, c in enumerate(text):
        draw.text((x, cap // 3), c, font=font, fill=255)
        pair = text[i:i + 2]
        if len(pair) == 2:
            x += font.getlength(pair) - font.getlength(pair[1]) + TRACKING * SUPER
    mask = mask.filter(ImageFilter.GaussianBlur(THICKER * SUPER)).point(lambda v: 255 if v > 90 else 0)
    mask = mask.transform(mask.size, Image.AFFINE, (1, SLANT, -SLANT * cap, 0, 1, 0), Image.BICUBIC)
    return mask.point(lambda v: 255 if v > 127 else 0)


def grown(mask, radius):
    out = mask
    steps = math.ceil(2 * math.pi * radius)  # about a pixel each, or it looks polygonal
    for i in range(steps):
        angle = 2 * math.pi * i / steps
        moved = ImageChops.offset(mask, round(radius * math.cos(angle)), round(radius * math.sin(angle)))
        out = ImageChops.lighter(out, moved)
    return out


def lettering(text=TEXT):
    """The lettering as an image, kept in the build cache as drawing it takes seconds."""
    def make():
        png = BytesIO()
        drawn(text).save(png, "PNG")
        return png.getvalue()

    parts = [Path(__file__).read_bytes(), FONT.read_bytes(), text.encode(), PIL.__version__.encode(),
             features.version("freetype2").encode(), np.__version__.encode()]
    return Image.open(BytesIO(cached("lettering", parts, make)))


def drawn(text):
    mask = letters_mask(text)
    _, top, _, bottom = mask.getbbox()
    t = (np.arange(mask.height) - top) / (bottom - top)
    rows = np.stack([np.interp(t, [s for s, _ in GOLD], [c[i] for _, c in GOLD]) for i in range(3)], 1)
    fill = np.repeat(rows[:, None, :], mask.width, 1)

    outline = grown(mask, OUTLINE * SUPER)
    block = outline
    right, down = BLOCK[0] * SUPER, BLOCK[1] * SUPER
    for step in range(1, down + 1):
        block = ImageChops.lighter(block, ImageChops.offset(outline, round(right * step / down), step))
    image = Image.new("RGBA", mask.size)
    image.paste(OUTLINE_COLOR + (255,), (0, 0), block)
    image.paste(Image.fromarray(np.uint8(fill), "RGB").convert("RGBA"), (0, 0), mask)
    image = image.crop(image.getchannel("A").getbbox())
    return image.resize((round(image.width / SUPER), round(image.height / SUPER)), Image.LANCZOS)
