"""The disc banner, the title screen artwork with our lettering on the left, and the names Dolphin and Swiss show. Also
the Homebrew Channel's icon for boot.dol: the lettering on the stars of boot.dol's pages.

Run: banner.py <retail iso> <layer>  (ultra.sh build)
     banner.py --icon <png>  the icon (ultra.sh build)
     banner.py --preview <png>  the image next to it at the console's 96x32, for tweaking
"""
import sys
from pathlib import Path

import numpy as np
from PIL import Image

from geckokit.disc import Disc, banner
from loader import art
from ultra_logo import lettering

here = Path(__file__).resolve().parent

VERSION = (here / "version.txt").read_text().strip()
SIZE = (384, 128)                       # 3:1, banner.write makes it 96x32
ARTWORK = (0, 900, 1611)                # crop: left, top and width
DARK, DARK_WIDTH = (4, 12, 48), 270     # the color it darkens to on the left, and how far that reaches
LETTERING = (8, 216)                    # left and width
ICON = (128, 48)                        # exactly, or the Homebrew Channel shows none
ICON_TIMES = 4                          # drawn this much bigger
ICON_STARS = 0.5                        # the stars' size against boot.dol's pages
ICON_LETTERING = (40, 4)                # height, and the least margin left and right


def fit(image, width=None, height=None):
    if width:
        return image.resize((width, round(image.height * width / image.width)), Image.LANCZOS)
    return image.resize((round(image.width * height / image.height), height), Image.LANCZOS)


def picture():
    width, height = SIZE
    left, top, part = ARTWORK
    artwork = Image.open(here / "art" / "title_wallpaper.webp").convert("RGB")
    image = artwork.crop((left, top, left + part, top + part // 3)).resize(SIZE, Image.LANCZOS).convert("RGBA")
    dark = np.zeros((height, width, 4))
    dark[..., :3] = DARK
    dark[..., 3] = np.clip((DARK_WIDTH - np.arange(width)) / DARK_WIDTH * 1.5, 0, 1) * 225
    image.alpha_composite(Image.fromarray(np.uint8(dark), "RGBA"))
    ultra = fit(lettering(), width=LETTERING[1])
    image.alpha_composite(ultra, (LETTERING[0], (height - ultra.height) // 2))
    return image


def icon():
    width, height = (side * ICON_TIMES for side in ICON)
    tile = art.stars()
    tile = tile.resize((round(tile.width * ICON_STARS * ICON_TIMES), round(tile.height * ICON_STARS * ICON_TIMES)),
                       Image.LANCZOS)
    image = Image.new("RGBA", (width, height))
    for y in range(-tile.height // 3, height, tile.height):
        for x in range(-tile.width // 4, width, tile.width):
            image.paste(tile, (x, y))
    tall, room = ICON_LETTERING
    ultra = fit(lettering(), height=tall * ICON_TIMES)
    ultra = fit(ultra, width=min(ultra.width, width - 2 * room * ICON_TIMES))
    image.alpha_composite(ultra, ((width - ultra.width) // 2, (height - ultra.height) // 2))
    return image.resize(ICON, Image.LANCZOS)


if sys.argv[1] == "--icon":
    icon().save(sys.argv[2])
elif sys.argv[1] == "--preview":
    image = picture().convert("RGB")
    small = image.resize((96, 32), Image.LANCZOS).resize(SIZE, Image.NEAREST)
    sheet = Image.new("RGB", (SIZE[0] * 2 + 8, SIZE[1]))
    sheet.paste(image, (0, 0))
    sheet.paste(small, (SIZE[0] + 8, 0))
    sheet.save(sys.argv[2])
else:
    banner.write(Disc(sys.argv[1], sys.argv[2]), picture(), [
        "MarioKart:DoubleDash Ultra",
        "NINTENDO, AsmGecko",
        "Mario Kart: Double Dash!! Ultra",
        "NINTENDO, AsmGecko",
        f"Made for FUN!\nVersion {VERSION} by AsmGecko",
    ], "Mario Kart Double Dash!! Ultra")
