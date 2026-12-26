"""Ultra's changes to the menu and race archives: the title screen, wide title bars, 200cc in place of Mirror, the
pause screen controls and our own images, in overlays the game searches first (src/overlays.c).

Run: menus.py <retail iso> <layer> <crash title>   (ultra.sh build; menus.json goes beside the crash title)
"""
import json
import math
import struct
import sys
from io import BytesIO
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont

import scrn
from dpad import d_pad
from geckokit.graphics import bti
from geckokit.disc import Disc
from geckokit.graphics.gx import cmpr
from geckokit.disc.rarc import Archive, Folder
from lettering import gold, out_banner, script, sharpened, ultra

here = Path(__file__).resolve().parent
ART = here / "art"
SCENES = "SceneData/English"
LOC_ARC = "MRAM_Locale/English/MRAMLoc.arc"
ULTRA_OVERLAY = "mkddu/ultra.arc"                      # in the keep heap with MRAM.arc
MENU_OVERLAY = "mkddu/menu.arc"                        # with the menus' titleline.arc
TITLE_OVERLAY = "mkddu/title.arc"                      # with the title screen
# The title screen artwork: file, size, the rows the screen shows (top and bottom) and the plate's size (title.h)
ARTWORK = ("title_wallpaper.webp", 1611, 2048, 296, 1608, 704, 656)
LOGO = ("title_logo.webp", 470)                        # file and width
TITLE_LOGO_SIZE = (472, 196)
COPYRIGHT = ("© 2003 Nintendo", 17)                    # text and height
# The bottoms line the gold bands up with the 4x4 CMPR blocks
LETTERS = (181, 462, 177)                          # width, right, bottom: its !! under the !! of Double Dash!!
CREDIT = ("BY ASMGECKO", 12, 448, 189)                 # text, height, right, bottom
PROMPT = ("ULTRA MENU", 15)
VERSION = 15
LOADING_HEIGHT = 24
CRASH_TITLE = ("OH NO!", 34)                            # text and height
# The NOW LOADING roulette reads these from race2d.arc in MRAM.arc on the disc, before MRAM.arc is loaded
ROULETTE = ["slot2"] + [f"item_{name}" for name in (
    "banana", "big_banana", "kame_green", "kame_red", "kame_wing", "kinoko", "goldenkinoko", "star", "thunder",
    "bomb_hei", "wanwan", "koopa", "heart", "egg", "fire_ball")]
ULTRA_ITEM = 58                                        # the U the roulette stops on, within a 64 px item
# The Ultra menu's Mirror icon and stars, made by src/menus/title.c from these on the disc
MIRROR = (f"{SCENES}/menu.arc", "menu/timg/entry_engine4.bti", 24)     # a quarter as big
STARS = (f"{SCENES}/option.arc", "option/timg/star1.bti")
D_PAD = 32                                             # as big as the C-stick button
ARROW = 16                                             # pause screen
DIM_ARROW = 16                                         # unselected Ultra menu values
UP_ARROW = (40, 24)                                    # above and below a list with more rows than fit
LABEL_200CC = "200cc"
LABEL_200CC_SCALE = 0.94                # of 100cc's height
LABEL_200CC_OUTLINE = 4
SELECT_CHARACTERS = "SELECT CHARACTERS"

# The pause screen (pause2.blo): SINGLE PLAY's panes are children of the controller's center (PICT_037). Positions
# are of each pane's anchor on the 608x448 screen, and for a box its width and height.
PAUSE_MIDDLE = (302, 182)
PAUSE_CORNER = (218.5, 121)
PAUSE_MOVES = {
    "WIND_008": (109, 55, 188, 56), "PICT_002": (18, 76), "PICT_059": (40, 62), "PICT_060": (178, 62),
    "TEXT_038": (109, 75.5),                                                        # DRIFT, with L and R
    "WIND_011": (109, 117, 188, 56), "PICT_039": (17, 138), "PICT_062": (107, 124), "TEXT_042": (109, 137.5),
    "WIND_009": (499, 38, 188, 56), "PICT_003": (499, 61), "PICT_061": (568, 50), "TMGW1": (499, 58.5),
    "WIND_010": (498, 100, 188, 56), "PICT_038": (497, 123), "PICT_063": (578, 114), "PICT_064": (520, 93),
    "TEXT_032": (498, 120.5),                                                       # USE ITEMS, with X and Y
    "WIND_012": (405, 162, 188, 56), "PICT_040": (499, 183, 182), "PICT_065": (499, 170), "TEXT_005": (499, 182.5),
}
# The lines from the buttons to the boxes, segment by segment through these points. Ours (U...) are copies of PICT_042
PAUSE_LINES = [
    (["PICT_042", "PICT_048"], [(201, 100), (206, 100), (243.3, 137.3)]),                    # L
    (["PICT_043", "PICT_047"], [(201, 80), (305, 80), (353.7, 128.8)]),                      # R
    (["PICT_070", "PICT_046"], [(201, 150), (231, 150), (255, 174)]),                        # the stick
    (["UDPL"], [(201, 205), (264, 205)]),                                                    # the D-pad
    (["PICT_024", "PICT_049", "PICT_051"], [(367, 144), (378, 133), (378, 94), (405, 67)]),  # Z
    (["PICT_044", "UACL"], [(352, 172), (380, 200), (405, 200)]),                            # A
    (["PICT_057", "PICT_045"], [(328, 181), (305, 181), (305, 258)]),                        # B, past the C-stick
]
PAUSE_YELLOW = 0xFDD600FF              # the box text
PAUSE_OUTLINE = 0x1E160000             # alpha 0 keeps the texture's alpha
PAUSE_PICTURES = [                     # pane, texture, center, size, angle, black and white
    ("UDPI", "ultra_dpad.bti", (107, 186), 29, 0, 0, 0xFFFFFFFF),
    ("USAL", "ultra_arrow.bti", (27, 216), 14, 0, PAUSE_OUTLINE, PAUSE_YELLOW),
    ("USAR", "ultra_arrow.bti", (43, 216), 14, 180, PAUSE_OUTLINE, PAUSE_YELLOW),
    ("ULBA", "ultra_arrow.bti", (35, 239), 14, 90, PAUSE_OUTLINE, PAUSE_YELLOW),
    ("UTAL", "ultra_arrow.bti", (417, 262), 14, 0, PAUSE_OUTLINE, PAUSE_YELLOW),
    ("UTAR", "ultra_arrow.bti", (433, 262), 14, 180, PAUSE_OUTLINE, PAUSE_YELLOW),
    ("UTAU", "ultra_arrow.bti", (417, 282), 14, 270, PAUSE_OUTLINE, PAUSE_YELLOW),
    ("UTAD", "ultra_arrow.bti", (433, 285), 14, 90, PAUSE_OUTLINE, PAUSE_YELLOW),
]
HOP_TEXT = 22                          # letter size of HOP / DRIFT; the game's box texts are 24
DPAD_TEXT = 17                         # of the D-pad and trick lines


def load(disc, path):
    return Archive.from_bytes(disc.read(f"files/{path}"))


def save(disc, path, arc):
    disc.write(f"files/{path}", arc.to_bytes())


def texture(arc, path):
    return bti.BTI(BytesIO(arc[path].getvalue()))


def add_texture(arc, name, data):
    arc.root.subdirs["timg"].add(name, data)


def overlay(name):
    """An archive of ours that the game searches before its own (src/overlays.c)."""
    root = Folder(name)
    root.subdirs["timg"] = Folder("timg")
    return Archive(root)


def new_texture(template, image_format, image):
    """A new texture with template's wrap, filter and mipmaps."""
    template.image_format = image_format
    template.replace_image(image)
    template.save_changes()
    return template.data.getvalue()


def title_plate():
    """The part of the artwork the title screen ever shows, as src/menus/title.c moves it."""
    name, art_width, _, top, bottom, width, height = ARTWORK
    plate = Image.open(ART / name).convert("RGB").crop((0, top, art_width, bottom))
    return plate.resize((width, height), Image.LANCZOS)


def title_logo(letters):
    """The game's HD logo with Ultra and the credit, as a separate image over the plate."""
    name, logo_width = LOGO
    logo = Image.open(ART / name).convert("RGBA")
    logo = logo.crop(logo.getchannel("A").getbbox())
    logo = logo.resize((logo_width, round(logo.height * logo_width / logo.width)), Image.LANCZOS)
    image = Image.new("RGBA", TITLE_LOGO_SIZE)
    image.alpha_composite(logo, ((TITLE_LOGO_SIZE[0] - logo_width) // 2, 0))
    for letter, right, bottom in letters:
        image.alpha_composite(letter, (right - letter.width, bottom - letter.height))
    return image


def title_copyright():
    """(c) 2003 Nintendo in Pillow's own font, as Nintendo puts it on a title screen."""
    text, size = COPYRIGHT
    font = ImageFont.load_default(size=size)
    box = ImageDraw.Draw(Image.new("RGBA", (1, 1))).textbbox((0, 0), text, font=font, stroke_width=2)
    image = Image.new("RGBA", (box[2] - box[0], box[3] - box[1]))
    ImageDraw.Draw(image).text((-box[0], -box[1]), text, font=font, fill="white", stroke_width=2,
                               stroke_fill=(20, 20, 30))
    return image


def in_blocks(image, right=False):
    """Padded with transparency at the side to a multiple of a texture's 4x4 tiles."""
    new = Image.new("RGBA", ((image.width + 3) // 4 * 4, (image.height + 3) // 4 * 4))
    new.alpha_composite(image, (new.width - image.width if right else 0, 0))
    return new


def layers(arc, path):
    """Alpha, and white times alpha, of a gray texture. Two of them combine by taking the max of each."""
    rgba = np.asarray(texture(arc, path).render().convert("RGBA")) / 255
    return np.stack([rgba[..., 3], rgba[..., 0] * rgba[..., 3]])


def ia4(layer):
    alpha, white = layer
    intensity = np.where(alpha > 0, white / np.maximum(alpha, 1e-6), 0)
    pixels = np.round(alpha * 15).astype(np.uint8) << 4 | np.round(intensity * 15).astype(np.uint8)
    height, width = pixels.shape
    return pixels.reshape(height // 4, 4, width // 8, 8).swapaxes(1, 2).tobytes()


def ia4_texture(header, width, height, layer):
    return header[:2] + bytes([0, width, 0, height]) + header[6:0x20] + ia4(layer)


def lettering_layers(image):
    """Alpha, and white times alpha, of an image, as layers() has them."""
    rgba = np.asarray(image.convert("RGBA")) / 255
    return np.stack([rgba[..., 3], rgba[..., :3].mean(2) * rgba[..., 3]])


def label_200cc(menu):
    """The 200cc class label, a bit shorter than 100cc's since its letters are wider, on the same line and centered."""
    hundred = layers(menu, "menu/timg/power_mozi.2.bti")
    top, bottom = extent_alpha(hundred, 1)
    letters = lettering_layers(script(LABEL_200CC, round((bottom - top + 1) * LABEL_200CC_SCALE), LABEL_200CC_OUTLINE))
    label = np.zeros_like(hundred)
    x, y = (hundred.shape[2] - letters.shape[2]) // 2, bottom + 1 - letters.shape[1]
    label[:, y:y + letters.shape[1], x:x + letters.shape[2]] = letters
    return menu["menu/timg/power_mozi.2.bti"].getvalue()[:0x20] + ia4(label)


def select_characters(titles):
    """SELECT CHARACTERS in place of SELECT CHARACTER COMBINATION, which runs into the skins hint. Same height,
    centered, and squeezed to the width of SELECT CHARACTER if wider."""
    bar = layers(titles, "titleline/timg/selectcharacter.bti")
    (top, bottom), (left, _) = extent_alpha(bar, 1), extent_alpha(bar[:, :, :296], 0)   # COMBINATION from 298
    widest = extent_alpha(bar[:, :, :296], 0)[1] - left + 1
    letters = script(SELECT_CHARACTERS, bottom - top + 1)
    if letters.width > widest:
        letters = letters.resize((widest, letters.height), Image.LANCZOS)
    image = Image.new("RGBA", (bar.shape[2], bar.shape[1]))
    image.alpha_composite(letters, ((bar.shape[2] - letters.width) // 2, top))
    return image


def extent_alpha(layer, axis):
    """First and last row (axis 1) or column (axis 0) with anything of the letters, their outline included."""
    used = np.flatnonzero((layer[0] > 0.1).any(axis))
    return used[0], used[-1]


def arrow(size, fine=8):
    """A left-pointing arrow as layers for ia4, drawn fine times larger and scaled down."""
    y, x = (np.mgrid[0:size * fine, 0:size * fine] + 0.5) / fine
    corners = [(1.5, size / 2), (size - 1.5, 1.5), (size - 1.5, size - 1.5)]
    inside = np.full(x.shape, np.inf)
    for (x0, y0), (x1, y1) in zip(corners, corners[1:] + corners[:1]):
        # Distance inside each edge, with the corners going clockwise on the screen
        inside = np.minimum(inside, ((x1 - x0) * (y - y0) - (y1 - y0) * (x - x0)) / np.hypot(x1 - x0, y1 - y0))
    alpha = (inside >= 0).astype(float)
    light = (inside >= 1.5).astype(float)
    return np.stack([part.reshape(size, fine, size, fine).mean((1, 3)) for part in (alpha, light)])


def boot_pictures(retail, retail_race2d):
    """The pictures src/menus/title.c reads from the disc during NOW LOADING: the roulette's, then the Mirror icon and
    the stars. For each: the file, the offset in it and the size."""
    pictures = [("MRAM.arc", retail_race2d[f"mram_race2d/timg/{part}.bti"].getvalue()) for part in ROULETTE]
    pictures += [(file, load(retail, file)[name].getvalue()) for file, name, *_ in (MIRROR, STARS)]
    files = list(dict.fromkeys(file for file, _ in pictures))
    places = []
    for file, data in pictures:
        at = retail.read(f"files/{file}").find(data)
        assert at >= 0 and at % 32 == 0 and len(data) % 32 == 0, f"a picture isn't as it is in {file}"
        places.append([files.index(file), at, len(data)])
    return {"files": [f"/{file}" for file in files], "pictures": places, "roulette": len(ROULETTE)}


def empty_texture(header, image_format, width, height, size):
    """A texture of size bytes with nothing in it, with header's wrap and filter."""
    return bytes([image_format]) + header[1:2] + struct.pack(">HH", width, height) + header[6:0x20] + bytes(size)


def title_screens(disc, retail, retail_race2d, crash_title):
    """Both title screens' pictures, NOW LOADING and the crash screen's OH NO!."""
    width, right, bottom = LETTERS
    text, height, credit_right, credit_bottom = CREDIT
    letters = [(ultra(width), right, bottom), (gold(sharpened(script(text, height))), credit_right, credit_bottom)]
    version = f"VER. {(here / 'version.txt').read_text().strip()}".upper()
    pictures = {"ultra_title_logo.bti": title_logo(letters),
                "ultra_title_prompt.bti": in_blocks(script(*PROMPT), right=True),   # after the game's Z button
                "ultra_title_copyright.bti": in_blocks(title_copyright()),
                "ultra_title_version.bti": in_blocks(script(version, VERSION))}
    loading = script("NOW LOADING", LOADING_HEIGHT)
    gold(script(*CRASH_TITLE)).save(crash_title)
    loading_image = Image.new("RGBA", ((loading.width + 7) // 8 * 8, LOADING_HEIGHT))
    loading_image.alpha_composite(loading, (0, 0))
    u = ultra(ULTRA_ITEM, "U")
    ultra_item = Image.new("RGBA", (64, 64))
    ultra_item.alpha_composite(u, ((64 - u.width) // 2, (64 - u.height) // 2))
    star = "mram_race2d/timg/item_star.bti"
    arc = load(retail, f"{SCENES}/title.arc")
    screen = texture(arc, "title/timg/titlemariokartdd.bti")
    plate = title_plate()
    screen.image_data, screen.width, screen.height = BytesIO(cmpr(plate.convert("RGBA"))), plate.width, plate.height
    screen.save_changes()
    title = overlay("title")
    add_texture(title, "titlemariokartdd.bti", screen.data.getvalue())
    for file_name, image in pictures.items():
        add_texture(title, file_name, new_texture(texture(retail_race2d, star), bti.ImageFormat.RGB5A3, image))
    # Based on the PRESS START image
    add_texture(title, "ultra_loading.bti", new_texture(texture(arc, "title/timg/ttl_mozi_pressstartbutton.bti"),
                                                           bti.ImageFormat.IA8, loading_image))
    add_texture(title, "ultra_item_ultra.bti",
                new_texture(texture(retail_race2d, star), bti.ImageFormat.RGB5A3, ultra_item))
    save(disc, TITLE_OVERLAY, title)


def title_bars(disc, menu):
    """SELECT CHARACTERS, as SELECT CHARACTER COMBINATION runs into the skins hint."""
    titles = load(disc, f"{SCENES}/titleline.arc")
    bar = texture(titles, "titleline/timg/selectcharacter.bti")
    bar.replace_image(select_characters(titles))
    bar.save_changes()
    add_texture(menu, "selectcharacter.bti", bar.data.getvalue())


def class_200cc(disc, ours, menus):
    """200cc in place of Mirror, with its own label. Mirror's icon becomes transparent, and src/overlays.c puts the
    Golden Mushroom in its place."""
    menu = load(disc, f"{SCENES}/menu.arc")
    icon = menu["menu/timg/entry_engine4.bti"].getvalue()
    assert icon[0] == bti.ImageFormat.CMPR.value and icon[0x1C:0x20] == bytes([0, 0, 0, 0x20]), \
        "Mirror's icon isn't CMPR"
    # A CMPR block of four transparent colors
    add_texture(menus, "entry_engine4.bti", icon[:0x20] + bytes.fromhex("00000000FFFFFFFF") * (len(icon) - 0x20 >> 3))
    # Ours is found before every archive's copy of Mirror's label
    add_texture(ours, "power_mozi.4.bti", label_200cc(menu))


def out_with_teams(disc, ours):
    """OUT! instead of LOSE with teams, in LOSE's format since the game supplies its colors, as big as GOAL!."""
    locale = load(disc, LOC_ARC)
    timg = f"{locale.root.name}/timg"
    out = texture(locale, f"{timg}/minigame2dlose00.bti")
    goal = texture(locale, f"{timg}/goal00.bti")
    out.replace_image(out_banner(goal.width, goal.height))
    out.save_changes()
    add_texture(ours, "ultra_out.bti", out.data.getvalue())


def race_textures(disc, retail, ours):
    """The lap digit in race2d.arc and our pictures for the race and the menus."""
    mram = load(disc, "MRAM.arc")
    race2d = Archive.from_bytes(mram["mram/race2d.arc"].getvalue())
    # A hidden ones digit under the lap digit, which src/fixes.c shows from ten laps on
    before_race = race2d["mram_race2d/scrn/before_race.blo"].getvalue()
    intro = scrn.read(before_race)
    at = scrn.find(intro, "laps") + 1
    assert scrn.kind(intro[at]) != b"BGN1", "laps has children"
    intro[at:at] = [bytearray(b"BGN1\0\0\0\x08"), scrn.picture("LapO", 0, 0, 30, 30, "mariofont_number_0.bti",
                                                                  visible=False), bytearray(b"END1\0\0\0\x08")]
    ours.root.add("before_race.bld", scrn.delta(before_race, scrn.write(intro)))
    small = race2d["mram_race2d/timg/item_kinoko.bti"].getvalue()      # clamped and without mipmaps, like the items
    size = MIRROR[2]
    add_texture(ours, "ultra_mirror.bti",
                empty_texture(small, bti.ImageFormat.RGB5A3.value, size, size, size * size * 2))
    button = race2d["mram_race2d/timg/fs_btcst_ia4.bti"].getvalue()
    assert button[0] == 2 and button[2:6] == bytes([0, D_PAD, 0, D_PAD]) and len(button) == 0x20 + D_PAD * D_PAD, \
        "the C-stick button isn't 32x32 IA4 without mipmaps"
    add_texture(ours, "ultra_dpad.bti", button[:0x20] + ia4(d_pad(D_PAD)))
    add_texture(ours, "ultra_arrow.bti", ia4_texture(button, ARROW, ARROW, arrow(ARROW)))
    # src/menus/title.c shrinks the menus' filled arrow into these, since the GPU would shrink it without mipmaps
    triangle = race2d["mram_race2d/timg/coomontriangle00.bti"].getvalue()
    assert triangle[0] == 2 and triangle[2:6] == bytes([0, 48, 0, 48]) and len(triangle) == 0x20 + 48 * 48, \
        "the arrow coomontriangle00.bti of the menus isn't 48x48 IA4 without mipmaps"
    for name, header, (width, height) in (("ultra_triangle_on.bti", triangle, UP_ARROW),
                                          ("ultra_dim_arrow.bti", button, (DIM_ARROW, DIM_ARROW)),
                                          ("ultra_triangle.bti", button, (DIM_ARROW, DIM_ARROW))):
        add_texture(ours, name, empty_texture(header, bti.ImageFormat.IA4.value, width, height, width * height))
    # The menu stars as I4, since the Ultra menu only needs their intensity times their alpha
    stars = texture(load(retail, STARS[0]), STARS[1])
    add_texture(ours, "ultra_stars.bti", empty_texture(stars.data.getvalue(), bti.ImageFormat.I4.value, stars.width,
                                                       stars.height, stars.width * stars.height // 2))


def pause_screen(disc, ours):
    """The SINGLE PLAY controls on the pause screen, with boxes for the D-pad and the tricks added."""
    retail = load(disc, LOC_ARC)["mramloc/scrn/pause2.blo"].getvalue()
    chunks = scrn.read(retail)

    def place(chunk, x, y, **fields):
        return scrn.pane(chunk, x=x - PAUSE_MIDDLE[0], y=y - PAUSE_MIDDLE[1], **fields)

    def copy(name, source):
        return scrn.pane(bytearray(chunks[scrn.find(chunks, source)]), name=name)

    def add(chunk, after):
        """Inserts after a pane without children, so it draws over that one and under the ones that follow."""
        at = scrn.find(chunks, after) + 1
        assert scrn.kind(chunks[at]) != b"BGN1", f"{after} has children"
        chunks.insert(at, chunk)

    for name, (x, y, *size) in PAUSE_MOVES.items():
        chunk = place(chunks[scrn.find(chunks, name)], x, y)
        if len(size) == 2:
            scrn.window(chunk, *size)
        elif size:
            scrn.pane(chunk, width=size[0])
    for names, points in PAUSE_LINES:
        for k, name in enumerate(names):
            (x0, y0), (x1, y1) = points[k:k + 2]
            thickness = 5 if x0 != x1 and y0 != y1 else 4
            angle = math.atan2(y0 - y1, x1 - x0)
            # Only the top half of white3_1.bti shows, so a segment shifts a quarter of its thickness to put its line
            # on the points, and extends past a corner to fill it
            shift = thickness / 4
            past = 0.0
            if k < len(names) - 1:
                x2, y2 = points[k + 2]
                turn = abs((math.atan2(y1 - y2, x2 - x1) - angle + math.pi) % (2 * math.pi) - math.pi)
                past = shift * math.tan(turn / 2)
            chunk = copy(name, "PICT_042") if name.startswith("U") else chunks[scrn.find(chunks, name)]
            length = math.hypot(x1 - x0, y1 - y0) + past
            place(chunk, x0 + shift * math.sin(angle), y0 + shift * math.cos(angle), width=length, height=thickness,
                  base=3, angle=math.degrees(angle) % 360)
            if name.startswith("U"):
                add(chunk, "PICT_024")
    add(scrn.window(place(copy("UDPW", "WIND_011"), 109, 179), 188, 76), "WIND_014")
    add(scrn.window(place(copy("UTRW", "WIND_009"), 499, 224), 188, 76), "WIND_014")
    add(place(copy("UDPS", "PICT_039"), 17, 200), "PICT_068")
    add(place(copy("UTRS", "PICT_003"), 499, 247), "PICT_068")
    add(scrn.text(place(copy("UHOP", "TEXT_038"), 109, 75.5, width=184), "HOP / DRIFT", HOP_TEXT), "TMG01")
    for name, x, y, text in (("USAT", 52, 204, "SLIDE ATTACK"), ("ULBT", 52, 227, "LOOK BACK"),
                             ("UTRO", 442, 250, "TRICK ROLL"), ("UTSP", 442, 273, "TRICK SPIN")):
        line = place(copy(name, "TEXT_042"), x, y, width=150, height=24, base=0)
        add(scrn.text(line, text, DPAD_TEXT, True), "TMG01")
    # The tricks box gets L and R like DRIFT, with the stick between them
    add(place(copy("UTRL", "PICT_059"), 430, 231), "PICT_069")
    add(place(copy("UTRR", "PICT_060"), 568, 231), "PICT_069")
    add(place(copy("UTRI", "PICT_062"), 497, 231), "PICT_069")
    for name, picture, (x, y), size, angle, black, white in PAUSE_PICTURES:
        add(scrn.picture(name, round(x - size / 2 - PAUSE_CORNER[0]), round(y - size / 2 - PAUSE_CORNER[1]), size,
                         size, picture, angle, 4, black, white), "PICT_069")
    ours.root.add("pause2.bld", scrn.delta(retail, scrn.write(chunks)))


def main():
    iso, layer, crash_title = (Path(arg).resolve() for arg in sys.argv[1:4])
    disc, retail = Disc(iso, layer), Disc(iso)
    retail_race2d = Archive.from_bytes(load(retail, "MRAM.arc")["mram/race2d.arc"].getvalue())
    ours, menus = overlay("ultra"), overlay("menu")
    title_screens(disc, retail, retail_race2d, crash_title)
    title_bars(disc, menus)
    class_200cc(disc, ours, menus)
    out_with_teams(disc, ours)
    race_textures(disc, retail, ours)
    pause_screen(disc, ours)
    save(disc, ULTRA_OVERLAY, ours)
    save(disc, MENU_OVERLAY, menus)
    # dol_patch.py adds the size of ours to the keep heap
    crash_title.with_name("menus.json").write_text(json.dumps({"keep_overlay": len(ours.to_bytes()),
                                                               "boot_pictures": boot_pictures(retail, retail_race2d)}))


if __name__ == "__main__":
    main()
