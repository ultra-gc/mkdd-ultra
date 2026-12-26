"""Lettering for menus.py: text in Super Mario Script 3 (font.py), the Ultra gold and our Ultra lettering."""
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

from font import font_of
from ultra_logo import TEXT, lettering

BANNER_SCALE = 4    # drawn this much bigger
BANNER_EDGE = 5.5
BANNER_LINE = 3.2
BANNER_GAP = -4     # the black lines of two letters overlap
SCRIPT_OUTLINE = 0.1  # of the height, at least SCRIPT_OUTLINE_LEAST px
SCRIPT_OUTLINE_LEAST = 2
SHARPEN = 80        # percent


def trimmed(image, height):
    """Without empty borders, height pixels high."""
    image = image.crop(image.getchannel("A").getbbox())
    return image.resize((round(image.width * height / image.height), height), Image.LANCZOS)


def script(text, height, outline=None, dark=(30, 22, 20)):
    """White letters with a dark outline like the game's, height pixels high including the outline."""
    font = font_of(100)
    left, top, right, bottom = font.getbbox(text, anchor="ls")
    pad = (bottom - top) // 2
    size, at = (right - left + 2 * pad, bottom - top + 2 * pad), (pad - left, pad - top)
    outline = outline or max(SCRIPT_OUTLINE_LEAST, SCRIPT_OUTLINE * height)
    stroke = round(outline * (bottom - top) / (height - 2 * outline))
    fill, edge = Image.new("L", size), Image.new("L", size)
    ImageDraw.Draw(fill).text(at, text, font=font, fill=255, anchor="ls")
    ImageDraw.Draw(edge).text(at, text, font=font, fill=255, anchor="ls", stroke_width=stroke)
    white = np.asarray(fill)[..., None] / 255
    rgb = white * 255 + (1 - white) * np.array(dark)
    image = Image.fromarray(np.dstack([rgb, np.asarray(edge)]).astype(np.uint8), "RGBA")
    return trimmed(image, height)


def sharpened(image):
    """Small lettering a bit crisper after scaling down."""
    sharp = image.filter(ImageFilter.UnsharpMask(1, SHARPEN, 0))
    sharp.putalpha(image.getchannel("A").filter(ImageFilter.UnsharpMask(1, SHARPEN, 0)))
    return sharp


def bevelled(contours, width, height):
    """A letter like those on the race banners, from contours going clockwise; one going the other way is a hole."""
    def inset(big, i):
        (ax, ay), (bx, by), (cx, cy) = big[i - 1], big[i], big[(i + 1) % len(big)]
        before, after = np.array([bx - ax, by - ay], float), np.array([cx - bx, cy - by], float)
        before, after = before / np.linalg.norm(before), after / np.linalg.norm(after)
        side, turned = np.array([-before[1], before[0]]), np.array([-after[1], after[0]])
        middle = (side + turned) / np.linalg.norm(side + turned)
        return tuple(np.array([bx, by]) + middle * BANNER_EDGE * BANNER_SCALE / max(0.35, middle @ side))

    def clockwise(points):
        return sum(x0 * y1 - x1 * y0 for (x0, y0), (x1, y1) in zip(points, points[1:] + points[:1])) > 0

    grey = Image.new("L", (width * BANNER_SCALE, height * BANNER_SCALE))
    shape = Image.new("L", grey.size)
    draw = ImageDraw.Draw(grey)
    # Holes go last, so their edges cut into the face
    for points in sorted(contours, key=lambda points: not clockwise(points)):
        big = [(x * BANNER_SCALE, y * BANNER_SCALE) for x, y in points]
        solid = clockwise(points)
        inner = [inset(big, i) for i in range(len(big))]
        draw.polygon(inner if solid else big, fill=255 if solid else 0)
        for i, (start, end) in enumerate(zip(big, big[1:] + big[:1])):
            along = np.array([end[0] - start[0], end[1] - start[1]], float)
            along /= np.linalg.norm(along)
            light = -(along[1] * 0.6 - along[0] * 0.8)      # 1 faces the upper left
            draw.polygon([start, end, inner[(i + 1) % len(big)], inner[i]], fill=int(175 + 70 * light))
        draw.line(inner + inner[:1], fill=205, width=round(0.9 * BANNER_SCALE))
        ImageDraw.Draw(shape).polygon(big, fill=255 if solid else 0)
    alpha = shape.filter(ImageFilter.MaxFilter(2 * round(BANNER_LINE * BANNER_SCALE) + 1))
    return Image.merge("RGBA", (grey, grey, grey, alpha)).resize((width, height), Image.LANCZOS)


def out_banner(width, height):
    """OUT! with letters like those of the race banners, width by height like GOAL!."""
    letters = [
        bevelled([[(8, 48), (38, 18), (56, 18), (78, 40), (78, 64), (60, 82), (30, 82), (8, 60)],
                  [(47, 32), (34, 48), (47, 63), (60, 48)]], 86, height),
        bevelled([[(8, 16), (35, 11), (39, 65), (46, 72), (53, 65), (53, 12), (80, 15), (82, 68), (63, 92), (28, 93),
                   (9, 72)]], 92, height),
        bevelled([[(6, 14), (84, 9), (86, 36), (62, 37), (64, 92), (34, 95), (33, 39), (8, 41)]], 92, height),
        bevelled([[(6, 7), (39, 7), (35, 63), (11, 63)], [(8, 76), (37, 76), (37, 97), (8, 97)]], 46, height),
    ]
    banner = Image.new("RGBA", (width, height))
    x = (width - sum(letter.width for letter in letters) - 3 * BANNER_GAP) // 2
    for letter in letters:
        banner.alpha_composite(letter, (x, 0))
        x += letter.width + BANNER_GAP
    return banner


def gold(image, top=(255, 247, 160), bottom=(255, 154, 0)):
    """Turns the white of the letters into a gradient from top to bottom, the Ultra gold by default."""
    rgba = np.asarray(image).astype(float)
    t = np.linspace(0, 1, image.height)[:, None, None]
    rgba[..., :3] *= (np.array(top) * (1 - t) + np.array(bottom) * t) / 255
    return Image.fromarray(rgba.astype(np.uint8), "RGBA")


def ultra(width, text=TEXT):
    """Our Ultra lettering (ultra_logo.py), width pixels wide."""
    image = lettering(text)
    return image.resize((width, round(image.height * width / image.width)), Image.LANCZOS)
