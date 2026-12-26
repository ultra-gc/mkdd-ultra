"""The graphics of boot.dol's pages (loader.c), in the style of the game's menus: letters with a dark outline, which
canvas.c colors top to bottom, pills for the rows, button icons and a tile of stars for the background. All drawn with
geckokit's loader helpers; nothing comes from the disc.
"""
import math

from geckokit.graphics.crash_art import ycbcr
from geckokit.loader.art import drawn, font_at, letters_header, picture

SIZES = {"TITLE": 30, "ROW": 17, "TEXT": 14, "SMALL": 13}   # letter height with the outline, as in the menus
NAVY = (0, 36, 80)
STAR = (0, 54, 124)
OUTLINE = (30, 22, 20)
PILL_HEIGHT = 28
PILL_CAP = 14                           # the round ends, the middle is one column stretched
PILL_FILL = (10, 32, 80, 235)
PILL_EDGE = (40, 110, 200)
PILL_CHOSEN = (255, 200, 70)
ARROW = 20
ARROW_ON, ARROW_OFF, ARROW_RING = (190, 245, 60), (90, 150, 80), (0, 28, 70)
BUTTON = 22
BUTTONS = {"A": (60, 200, 90), "B": (220, 40, 40)}
COLORS = {"BAND_LIGHT": (100, 165, 235), "BAND_DARK": (40, 60, 220),
          "BAND_EDGE": (150, 200, 250), "GOLD_TOP": (255, 247, 160), "GOLD_BOTTOM": (255, 154, 0),
          "AQUA_TOP": (140, 245, 250), "AQUA_BOTTOM": (0, 150, 185), "WHITE_TOP": (255, 255, 255),
          "WHITE_BOTTOM": (200, 210, 230), "VERSION_TOP": (160, 185, 225), "VERSION_BOTTOM": (120, 145, 200),
          "OUTLINE": OUTLINE, "PANEL": (6, 18, 52), "PANEL_EDGE": (40, 110, 200), "PILL_EDGE": PILL_EDGE}


def stars():
    """The background tile: a star with eyes, plus halves of two more so every other row is offset."""
    def draw(d, s):
        d.rectangle([0, 0, 77 * s, 76 * s], fill=NAVY + (255,))
        for cx, cy in ((38, 19), (0, 57), (77, 57)):
            points = [(cx * s + (17 if i % 2 == 0 else 7.5) * s * math.cos(math.pi * (-0.5 + i / 5)),
                       (cy + 1.5) * s + (17 if i % 2 == 0 else 7.5) * s * math.sin(math.pi * (-0.5 + i / 5)))
                      for i in range(10)]
            d.polygon(points, fill=STAR + (255,))
            for ex in (-3.2, 3.2):
                d.ellipse([(cx + ex - 1.4) * s, (cy - 2) * s, (cx + ex + 1.4) * s, (cy + 3.5) * s], fill=NAVY + (255,))
    return drawn(77, 76, draw)


def pill(chosen):
    width = 2 * PILL_CAP + 1
    edge = PILL_CHOSEN if chosen else PILL_EDGE
    line = 3 if chosen else 2

    def draw(d, s):
        r = PILL_HEIGHT * s // 2
        d.rounded_rectangle([0, 0, width * s - 1, PILL_HEIGHT * s - 1], r, fill=edge + (255,))
        d.rounded_rectangle([line * s, line * s, width * s - 1 - line * s, PILL_HEIGHT * s - 1 - line * s],
                            r - line * s, fill=PILL_FILL)
    return drawn(width, PILL_HEIGHT, draw)


def arrow(right, on):
    def draw(d, s):
        x0, x1 = (4 * s, (ARROW - 3) * s) if right else ((ARROW - 4) * s, 3 * s)
        d.polygon([(x0, 1 * s), (x1, ARROW * s // 2), (x0, (ARROW - 1) * s)],
                  fill=(ARROW_ON if on else ARROW_OFF) + (255,), outline=ARROW_RING + (255,), width=s)
    return drawn(ARROW, ARROW, draw)


def button(path, letter, color):
    font = font_at(path, 10)

    def draw(d, s):
        d.ellipse([0, 0, BUTTON * s - 1, BUTTON * s - 1], fill=OUTLINE + (255,))
        d.ellipse([2 * s, 2 * s, (BUTTON - 2) * s - 1, (BUTTON - 2) * s - 1], fill=color + (255,))
        d.text((BUTTON * s / 2, BUTTON * s / 2), letter, font=font, fill=(255, 255, 255, 255), anchor="mm",
               stroke_width=s, stroke_fill=OUTLINE + (255,))
    return drawn(BUTTON, BUTTON, draw)


def header(path):
    """The colors, letters (from the font file at path) and pictures for screen.h, and per size a function that
    measures a line in pixels, for the build's checks."""
    letters, widths = letters_header(path, SIZES)
    parts = [f"#define SCREEN_{name} {ycbcr(rgb):#08x}\n" for name, rgb in COLORS.items()]
    parts += [letters, picture("STARS", stars()),
              picture("PILL", pill(False)), picture("PILL_CHOSEN", pill(True)),
              picture("ARROW_LEFT", arrow(False, False)), picture("ARROW_RIGHT", arrow(True, False)),
              picture("ARROW_LEFT_ON", arrow(False, True)), picture("ARROW_RIGHT_ON", arrow(True, True))]
    parts += [picture(f"BUTTON_{letter}", button(path, letter, color)) for letter, color in BUTTONS.items()]
    return "".join(parts), widths
