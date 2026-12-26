"""Builds boot.dol: our program (loader/loader.c) with geckokit's loader helpers, its look (loader/art.py) and our
payload, so it starts the retail disc, or an image of it on a card, with our code patched in.

Run: boot_dol.py <payload> <retail iso> <boot.dol> <FatFs folder> <its folder on a card> [--gamecube]

The folder on the card (like apps/mkddu) is used when boot.dol is started without a path, as Dolphin does.
--gamecube makes one that Dolphin starts in GameCube mode, for the tests.
"""
import json
import sys
from pathlib import Path

from geckokit.loader import build as build_dol, game
from geckokit.loader.art import drawable
from loader import art

PROGRAM = Path(__file__).with_name("loader") / "loader.c"
FONT = Path(__file__).with_name("art") / "fonts" / "super-mario-script-3.ttf"
VERSION = Path(__file__).with_name("version.txt").read_text().strip()
FILES = "/mkddu"                        # our folder on the card, with the settings
NAME = "Double Dash Ultra"              # in the band at the top of the pages
LINE_WIDTH = 544                        # pixels for a line on the pages, from x 48
NAME_WIDTH = 576                        # pixels for the name in the band, 48 from either side


def screen_header(iso, folder):
    """screen.h for loader.c: the game's ID and name from its retail ISO, our folders, name and version, and the
    look."""
    game_id, title, region = game(iso)
    region = f" {region}" if region else ""
    needed = f"This needs {title}{region} ({game_id})."
    look, widths = art.header(FONT)
    # A Japanese title isn't in the font, and a line has to fit the page
    if not drawable(needed) or widths["TEXT"](needed) > LINE_WIDTH:
        needed = f"This needs {game_id}{region}."
    assert drawable(NAME) and widths["TITLE"](NAME) <= NAME_WIDTH, "the name doesn't fit the band"
    assert drawable(VERSION) and widths["SMALL"](VERSION) <= LINE_WIDTH, "the version doesn't fit"
    return (f"#define GAME_ID {json.dumps(game_id)}\n#define NEEDED {json.dumps(needed)}\n"
            f"#define ISO_FOLDER {json.dumps(f"/{folder.strip('/')}/")}\n#define FILES_FOLDER {json.dumps(FILES)}\n"
            f"#define NAME {json.dumps(NAME)}\n#define VERSION {json.dumps(VERSION)}\n" + look)


def build(payload, iso, fatfs, folder, gamecube_only=False):
    return build_dol(PROGRAM, {"screen.h": screen_header(iso, folder)}, payload, fatfs, gamecube_only)


if __name__ == "__main__":
    dol = build(Path(sys.argv[1]).read_bytes(), sys.argv[2], sys.argv[4], sys.argv[5], "--gamecube" in sys.argv[6:])
    Path(sys.argv[3]).write_bytes(dol)
    print(f"ok: {sys.argv[3]}")
