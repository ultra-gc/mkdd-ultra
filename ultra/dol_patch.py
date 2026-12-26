"""Builds src/ultra.c into the retail main.dol (USA, GM4E01), with the generated headers it includes (pages.h,
names.h, font.h, skins.h, crash.h, title.h, save.h), the heap sizes and the SSDP server name.
"""
import json
import os
import re
import struct
import sys
from pathlib import Path

from PIL import Image

import font
import skins
import voices
from geckokit import code
from geckokit.graphics import crash_art
from geckokit.code import c_list, string, word, write_words
from geckokit.disc.banner import MAKER
from menus import ARTWORK
from pages import (ALL_STAGES_TITLE, ALL_TAB, ALL_TITLE, CONSOLES, FAN_COURSES_TITLE, FAN_PILL, FAN_TAB, FAN_TITLE,
                   ORIGINAL_PAGE, PAGE_BACKGROUNDS)
from retail import COURSE_IDS, COURSE_NAMES, COURSES, MINIMAP_CORNERS, MINIMAP_ORIENTATIONS, RACE_COURSES
from course_stats import difficulties, length_limits

PIPE_PLAZA_CORNERS = (0x80142C48, 0x80142C50, 0x80142C5C, 0x80142C64)  # lfs of its minimap in Race2D::Race2D
SDA2 = 0x803D45A0                          # r2
KEEP_HEAP_SIZE = 0x801CE678                # lis r3,0x78 in ResMgr::create
MENU_HEAP_SIZE = 0x801D93DC                # lis r4,0x68 in SequenceApp::SequenceApp
SERVER_NAME = 0x80348774                   # SSDPInit's format string for the server name
SERVER_NAME_ROOM = 52
KEEP_HEAP = 0x780000                       # mscKeepHeapSize; we subtract ITEMS_ROOM, add SKINS_ROOM and our overlay
OVERLAY_ROOM = 0x400                       # what JKRMemArchive takes besides the file (src/overlays.c)
MENU_HEAP = 0x660000                       # retail's 0x680000 left over 1 MB unused and doesn't fit beside a BBA
ARENA = 0x803E22F8                         # __ArenaLo; our code goes at 0x803E2300
# OSInit's lis/addi of __ArenaLo, and of _db_stack_end, which it uses when there's boot info at 0x800000F4
ARENA_INSTRUCTIONS = {0x800E5C9C: 0x803E4300, 0x800E5CD4: ARENA}
SOURCE = Path(__file__).with_name("src")
ART = Path(__file__).with_name("art")
# third-party.json; ULTRA_MODS is ultra.sh's mods folder, for a build of another checkout (ultra.sh same)
FATFS = Path(os.environ.get("ULTRA_MODS", Path(__file__).parent.parent / "mods")) / "fatfs"
FATFS_FILES = ("ff.c", "ff.h", "diskio.h", "ffunicode.c")
VERSION = Path(__file__).with_name("version.txt").read_text().strip()
# The crash screen (src/crash.c)
CRASH_TITLE_COLORS = 32                    # for the gold letters, their outline and the edges between them
CRASH_PAGE = {"BACKGROUND": (10, 10, 60), "WHITE": (255, 255, 255), "DIM": (110, 116, 160),
              "BAND_LIGHT": (100, 165, 235), "BAND_DARK": (40, 60, 220), "BAND_EDGE": (150, 200, 250)}

# The game's functions and labels, for the linker (src/game.ld)
SYMBOLS = code.symbols(SOURCE)

# The retail words patched here, checked so a different DOL stops the build
INSTRUCTIONS = {
    KEEP_HEAP_SIZE: 0x3C600078,            # lis r3,0x78
    MENU_HEAP_SIZE: 0x3C800068,            # lis r4,0x68
    **dict(zip(PIPE_PLAZA_CORNERS, (0xC0229A44, 0xC0029A48, 0xC0229A4C, 0xC0029A50))),  # lfs f1,-26044(r2) and on
}


def stock_minimaps(dol):
    """Returns the retail minimap of every slot. Retail Pipe Plaza reads Tilt-a-Kart's corners, so it gets a copy of its
    own."""
    stock = []
    for course in COURSES:
        corners = dol.read(MINIMAP_CORNERS["Mini5" if course == "Mini8" else course], 16)
        stock.append(list(struct.unpack(">4f", corners)) + [word(dol, MINIMAP_ORIENTATIONS[course]) & 0xFFFF])
    pipe = MINIMAP_CORNERS["Mini8"]
    dol.write(pipe, struct.pack(">4f", *stock[COURSES.index("Mini8")][:4]))
    # Point its lfs at that copy
    for i, lfs in enumerate(PIPE_PLAZA_CORNERS):
        write_words(dol, {lfs: word(dol, lfs) & 0xFFFF0000 | (pipe + 4 * i - SDA2) & 0xFFFF})
    return stock


def c_table(rows, cell=str):
    """A two-dimensional C initializer."""
    return c_list(c_list(cell(value) for value in row) for row in rows)


def pages_header(dol, stats):
    """pages.h for src/menus/pages.c: the game's own courses, with their stats from stats.json."""
    minimaps = stock_minimaps(dol)
    # A third of all races, with the Retro Pack's, are short and a third long at their own lap count
    ranked = [stats["own"], stats["retro"]]
    medium, long = length_limits(ranked)
    return "\n".join((
        f"#define SLOTS {len(COURSES)}",
        f"static const unsigned char COURSE_DIFFICULTY[16] = {c_list(map(str, difficulties(ranked)[0]))};",
        f"static const unsigned char COURSE_LAPS[16] = {c_list(str(track[1]) for track in stats['own'])};",
        f"static const unsigned int LAP_LENGTHS[16] = {c_list(str(track[0]) for track in stats['own'])};",
        f"#define MEDIUM_RACE {medium}",
        f"#define LONG_RACE {long}",
        f"static const char COURSE_IDS[SLOTS] = {c_list(str(COURSE_IDS[course]) for course in COURSES)};",
        "static float* const MINIMAP_CORNERS[SLOTS] = "
        f"{c_list(f'(float*){MINIMAP_CORNERS[course]:#x}' for course in COURSES)};",
        "static unsigned int* const MINIMAP_ORIENTATIONS[SLOTS] = "
        f"{c_list(f'(unsigned int*){MINIMAP_ORIENTATIONS[course]:#x}' for course in COURSES)};",
        "static const float MINIMAPS[SLOTS][4] = "
        f"{c_table((minimap[:4] for minimap in minimaps), lambda v: f'{float(v)!r}f')};",
        f"static const char ORIENTATIONS[SLOTS] = {c_list(str(minimap[4]) for minimap in minimaps)};",
    )) + "\n"


def skins_header(room):
    """skins.h for src/menus/skins.c: the game values it needs besides skins.bin (skins.py)."""
    return (f"#define SKINS_ROOM {room}\n#define ITEMS_ROOM {skins.ITEMS_ROOM}\n"
            f"static const char* const SKIN_FOLDERS[CHARACTERS] = "
            f"{c_list(json.dumps(folder) for folder, _, _ in skins.CHARACTERS)};\n"
            f"#define VOICE_BANKS {len(voices.BANKS)}\n"
            f"static const char* const VOICE_FILES[VOICE_BANKS] = "
            f"{c_list(json.dumps(f'/AudioRes/Waves/{bank}_0.aw') for bank in voices.BANKS)};\n")


def crash_header(title):
    """crash.h for src/crash.c: the title, the kitties and the A button."""
    return crash_art.header(crash_art.FONT, CRASH_PAGE,
                            {"title": crash_art.quantized(Image.open(title), CRASH_TITLE_COLORS),
                             "kitties": Image.open(ART / "kitties.png"),
                             "button": Image.open(ART / "crash_button.png")})


def own_courses():
    """The game's own courses as (console, name, author)."""
    return [(CONSOLES[0][1], COURSE_NAMES[course], "Nintendo") for course in COURSES]


def console_pills():
    return [*(pill for _, pill, _ in CONSOLES), FAN_PILL]


def list_tabs(slots, all_title, fan_title):
    """A list's tabs as (tab, title in capitals, [slot]): one per console, one for fan courses, one for all.
    The game leaves out a tab without courses, as custom courses can fill one (list_build in src/menus/list.c)."""
    rows = sorted((name.upper(), console, slot) for slot, (console, name, _) in enumerate(own_courses())
                  if slot in slots)
    tabs = [(tab, title.upper(), [slot for _, console, slot in rows if console == pill])
            for tab, pill, title in (*CONSOLES, (FAN_TAB, "", fan_title))]
    assert sum(len(courses) for *_, courses in tabs) == len(rows), "a lost course"
    return [*tabs, (ALL_TAB, all_title.upper(), [slot for *_, slot in rows])]


def race_tabs():
    return list_tabs(range(RACE_COURSES), ALL_TITLE, FAN_COURSES_TITLE)


def stage_tabs():
    return list_tabs(range(RACE_COURSES, len(COURSES)), ALL_STAGES_TITLE, FAN_TITLE)


def tab_tables(prefix, tabs, first_slot):
    """A list's tabs for names.h, with a course as its offset from first_slot."""
    longest = max(len(courses) for *_, courses in tabs)
    places = [[str(slot - first_slot) for slot in courses] for *_, courses in tabs]
    return (f"#define {prefix}TABS {len(tabs)}\n"
            f"static const char* const {prefix}TAB_NAMES[{prefix}TABS] = "
            f"{c_list(json.dumps(name) for name, *_ in tabs)};\n"
            f"static const char* const {prefix}TAB_TITLES[{prefix}TABS] = "
            f"{c_list(json.dumps(title) for _, title, _ in tabs)};\n"
            f"static const unsigned char {prefix}TAB_SIZES[{prefix}TABS] = "
            f"{c_list(str(len(courses)) for *_, courses in tabs)};\n"
            f"static const unsigned char {prefix}TAB_COURSES[{prefix}TABS][{longest}] = "
            f"{c_list(c_list(items) for items in places)};\n")


def names_header():
    """names.h for src/menus/pages.c: the page names, every course, the consoles and the list tabs, and the game's
    course names for ghost file names (src/storage/memory_card.c)."""
    pills = console_pills()
    courses = c_list(f"{{{json.dumps(name.upper())}, {json.dumps(author.replace(", ", " + "))}, "
                     f"{pills.index(console or FAN_PILL)}}}" for console, name, author in own_courses())
    return (f"#define ORIGINAL_PAGE {json.dumps(ORIGINAL_PAGE)}\n"
            f"static const unsigned int PAGE_BACKGROUNDS[{len(PAGE_BACKGROUNDS)}][3] = "
            f"{c_list(c_list(hex(color) for color in page) for page in PAGE_BACKGROUNDS)};\n"
            f"static const CourseName COURSE_NAMES[SLOTS] = {courses};\n"
            f"static const char* const GAME_COURSE_NAMES[SLOTS] = "
            f"{c_list(json.dumps(COURSE_NAMES[course]) for course in COURSES)};\n"
            f"static const char* const CONSOLE_PILLS[] = {c_list(json.dumps(pill) for pill in pills)};\n"
            f"#define FAN_CONSOLE {pills.index(FAN_PILL)}\n"
            + tab_tables("", race_tabs(), 0)
            + tab_tables("STAGE_", stage_tabs(), RACE_COURSES))


# The letters a custom course's name may have (CUSTOM_MARKS in custom/ini.c)
CUSTOM_LETTERS = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789'-.!?&:+"


def font_header():
    """font.h and font.bin: the letters used in the names and tab titles, and the console pills."""
    names = [name.upper() for _, name, _ in own_courses()]
    titles = [title for _, title, _ in race_tabs() + stage_tabs()]
    return font.header("".join(names + titles) + CUSTOM_LETTERS, console_pills())


def save_header():
    """save.h for src/menus/save.c and src/storage/memory_card.c: the maker code of the save."""
    return f"#define SAVE_MAKER {json.dumps(MAKER.decode())}\n"


def title_header(menus):
    """title.h for src/menus/title.c: the size of the title screen artwork and the plate's rows in it, and where the
    pictures it reads during NOW LOADING are on the disc."""
    _, width, height, top, bottom, *_ = ARTWORK
    boot = menus["boot_pictures"]
    pictures = boot["pictures"]
    return (f"#define ART_WIDTH {width}.0f\n#define ART_HEIGHT {height}.0f\n"
            f"#define PLATE_TOP {top}.0f\n#define PLATE_BOTTOM {bottom}.0f\n"
            f"#define ROULETTE_PARTS {boot['roulette']}\n#define BOOT_MIRROR {boot['roulette']}\n"
            f"#define BOOT_STARS {boot['roulette'] + 1}\n#define BOOT_PICTURES {len(pictures)}\n"
            f"#define BOOT_BYTES {sum(size for *_, size in pictures)}\n"
            f"static const char* const BOOT_FILES[] = {c_list(f'\"{file}\"' for file in boot['files'])};\n"
            f"static const unsigned int BOOT_DISC[][3] = "
            f"{c_list(c_list(map(str, picture)) for picture in pictures)};\n")


def fatfs():
    """Copies FatFs from mods/fatfs into storage/ next to our ffconf.h. Its file-scope variables without an initializer
    get STATE to put them in .data, as the DOL has no .bss."""
    for name in FATFS_FILES:
        text = (FATFS / name).read_bytes()
        if name.endswith(".c"):
            text = re.sub(rb"(?m)^static [^=;\n]*;", lambda m: m.group() if b"(" in m.group().split(b"[")[0]
                          else m.group()[:-1] + b" STATE;", text)
        (Path("storage") / name).write_bytes(text)


def patch_dol(data, stats, crash_title):
    hooks = code.hooks(SOURCE)
    menus = json.loads(crash_title.with_name("menus.json").read_text())
    overlay = menus["keep_overlay"] + OVERLAY_ROOM
    # MRAM.arc's /item isn't in the keep heap. The size is rounded up to 64 KB and the skins get what that adds.
    kept = KEEP_HEAP - skins.ITEMS_ROOM
    keep = (kept + skins.SKINS_ROOM + overlay + 0xFFFF) & ~0xFFFF
    with code.workspace(data, SOURCE) as dol:
        for address, instruction in INSTRUCTIONS.items():
            assert word(dol, address) == instruction, f"unexpected instruction at {address:#x}"
        assert string(dol, SERVER_NAME) == "Nintendo-GameCube/1.0 UPnP/1.0 %2.2s-%4.4s/1.0"
        server_name = f"Nintendo-GameCube/1.0 UPnP/1.0 Ultra/{VERSION}".encode("ascii")
        assert len(server_name) < SERVER_NAME_ROOM, "version.txt too long for the SSDP server name"
        dol.write(SERVER_NAME, server_name + b"\0")
        write_words(dol, {MENU_HEAP_SIZE: 0x3C800000 | MENU_HEAP >> 16,   # lis r4
                          KEEP_HEAP_SIZE: 0x3C600000 | keep >> 16})       # lis r3
        Path("pages.h").write_text(pages_header(dol, stats))
        Path("names.h").write_text(names_header())
        font_h, font_pixels = font_header()
        Path("font.h").write_text(font_h)
        Path("skins.h").write_text(skins_header(keep - kept - overlay))
        Path("crash.h").write_text(crash_header(crash_title))
        Path("title.h").write_text(title_header(menus))
        Path("save.h").write_text(save_header())
        fatfs()
        return (*code.build(dol, "ultra.c", SYMBOLS, hooks, ARENA, ARENA_INSTRUCTIONS), font_pixels)


if __name__ == "__main__":
    # dol_patch.py <main.dol> <stats.json> <crash title> <out.dol> [<font.bin> <symbols.json> <ultra.bin>]
    stats = json.loads(Path(sys.argv[2]).read_text())
    retail = Path(sys.argv[1]).read_bytes()
    dol, variables, font_pixels = patch_dol(retail, stats, Path(sys.argv[3]).resolve())
    Path(sys.argv[4]).write_bytes(dol)
    if len(sys.argv) > 5:
        Path(sys.argv[5]).parent.mkdir(parents=True, exist_ok=True)
        Path(sys.argv[5]).write_bytes(font_pixels)
        Path(sys.argv[6]).write_text(json.dumps(variables, indent=1))
        # The same code as a payload for geckokit.loader, checked to rebuild this DOL
        payload = code.payload(retail, dol, variables["boot_iso"])
        assert code.apply(retail, payload) == dol, "the payload doesn't make the DOL"
        Path(sys.argv[7]).write_bytes(payload)
