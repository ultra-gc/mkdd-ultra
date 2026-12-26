"""The retro courses and stages as a pack of custom courses (docs/custom-courses.md): a ZIP per package from
mods/tracks/ and an ini with the pages' cups, stages, names and authors. The music is re-encoded to ADPCM (music.py),
as the packages' PCM is five times the size. Also writes stats.json for dol_patch.py with the course stats of the
game's own races and the retro ones, as their length and difficulty are ranked together.

Run: retro_pack.py <retail iso> <build folder> <pack folder>   (ultra.sh build)
"""
import configparser
import json
import os
import shutil
import struct
import sys
import zipfile
from collections import namedtuple
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np
from PIL import Image

import course_stats
import font
import music
from geckokit.cache import cached
from geckokit.disc import Disc, rarc
from geckokit.disc.rarc import Archive
from geckokit.graphics import gx
from geckokit.graphics.bti import ImageFormat
from pages import RETRO
from retail import BATTLE_PREVIEW, COURSES, RACE_COURSES, RACE_PREVIEW

here = Path(__file__).resolve().parent
TRACKS = here.parent / "mods" / "tracks"
ART = here / "art"
PACK_NAME = "Retro"     # its pages' name
PACK_VERSION = "1.0"    # its own, apart from Ultra's; up to four digits and dots
IMAGES = "course_images/English/"
NAME_PICTURE = IMAGES + "track_big_logo.bti"
LAPS = ("lap_music_normal.ast", "lap_music_fast.ast")
WORDS = ("short", "medium", "long"), ("easy", "medium", "hard")
LANGUAGES = ("English", "French", "German", "Italian", "Japanese", "Spanish")
# ResMgr's course heap and its room beside the archive and the name picture, as src/custom/package.c has them
COURSE_HEAP, COURSE_HEAP_OTHERS = 0x280000, 0xC000
# DS Delfino Square's 100 Piantas nearly fill the race heap in split screen (MKDD Plus cut them to 28), so they're
# only there with one screen
ONE_SCREEN = {"ds-delfino-square": range(3410, 3418)}     # TMapObjMonteA to TMapObjMonteE
STATS_CODE = Path(course_stats.__file__).read_bytes() + Path(rarc.__file__).read_bytes()
# Processes for the music, the course stats and the ZIPs. At most 8, as a song's FFT takes about 1 GB.
WORKERS = min(8, os.cpu_count())
# slot is an index into COURSES
Package = namedtuple("Package", "name source slot console title author settings")


def settings_of(source):
    """trackinfo.ini's settings, whatever sections it has, without the author and track name."""
    lines = [line for line in (source / "trackinfo.ini").read_text(encoding="utf-8-sig").splitlines()
             if line.strip() and not line.startswith(("[", "author", "trackname"))]
    ini = configparser.ConfigParser()
    ini.read_string("\n".join(["[Config]", *lines]))
    return ini["Config"]


def one_screen_only(data, objects):
    """Marks a BOL's objects (by id) to only appear with one screen."""
    count, start = struct.unpack_from(">H", data, 0x1E)[0], struct.unpack_from(">I", data, 0x54)[0]
    for at in range(start, start + 0x40 * count, 0x40):     # 0x40 bytes per object, the id at +0x24
        if struct.unpack_from(">H", data, at + 0x24)[0] in objects:
            data[at + 0x2D] = 1


def split_screen_arc(source, objects):
    """track_mp.arc without the objects that only fit one screen."""
    arc = Archive.from_bytes((source / "track_mp.arc").read_bytes())
    bol = next(data for name, data in arc.root.files.items() if name.endswith(".bol"))
    data = bytearray(bol.getvalue())
    one_screen_only(data, objects)
    bol.replace(data)
    return arc.to_bytes()


def package_image(package, file):
    """An image of a package, in the first language that has it."""
    for language in ("English", package.settings.get("main_language", "English"), *LANGUAGES):
        path = package.source / "course_images" / language / file
        if path.is_file():
            return path.read_bytes()
    return None


def our_art(path):
    if not path.is_file():
        sys.exit(f"its package doesn't have this picture: put one in {path}")
    return path


def name_logo(package):
    """The package's big name logo, or its name drawn in the menu letters."""
    return package_image(package, "track_big_logo.bti") or \
        gx.bti_file(font.name_logo(f"{package.console} {package.title}".strip()), ImageFormat.RGB5A3)


def preview(package, size):
    image = package_image(package, "track_image.bti")
    image = gx.picture(image) if image else Image.open(our_art(ART / "previews" / f"{package.name}.png"))
    return gx.cmpr(image.convert("RGB").resize(size, Image.LANCZOS))


def pictures(package):
    """The preview and the big name logo. The preview is stored as CMPR in the select screens' size so the game
    doesn't have to convert it, and a package without one gets ours."""
    size = RACE_PREVIEW if package.slot < RACE_COURSES else BATTLE_PREVIEW
    head = struct.pack(">BBHH", ImageFormat.CMPR.value, 0, *size) + bytes(14) + gx.BTI_END
    return {IMAGES + "track_image.bti": head + preview(package, size),
            NAME_PICTURE: gx.conformed(name_logo(package), font.LOGO_SIZE, ImageFormat.RGB5A3)}


def write_zip(package, path, songs):
    """songs: the build's file for each song the ZIP gets, None for one another ZIP has."""
    source = package.source
    files = {file.relative_to(source).as_posix(): file for file in sorted(source.rglob("*")) if file.is_file()}
    drawn = pictures(package)
    room = COURSE_HEAP - COURSE_HEAP_OTHERS - len(drawn[NAME_PICTURE])
    with zipfile.ZipFile(path, "w") as archive:
        for name, data in drawn.items():
            archive.writestr(zipfile.ZipInfo(name, (1980, 1, 1, 0, 0, 0)), data, zipfile.ZIP_DEFLATED)
        for name, file in sorted((files | songs).items()):
            if name.startswith("course_images/") or name.endswith(".DS_Store") or not file:
                continue
            data = file.read_bytes()
            if name == "track_mp.arc" and source.name in ONE_SCREEN:
                data = split_screen_arc(source, ONE_SCREEN[source.name])
            elif name == "track_mp.arc" and data == (source / "track.arc").read_bytes():
                continue    # split screen has track.arc then
            # The game leaves such a package out
            if name in ("track.arc", "track_mp.arc") and len(data) > room:
                sys.exit(f"{package.name}: {name} doesn't fit the course heap with its name picture")
            # An uncompressed song plays straight from the ZIP
            info = zipfile.ZipInfo(name, (1980, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_STORED if name.endswith(".ast") else zipfile.ZIP_DEFLATED
            archive.writestr(info, data)


def encoded_songs(pool, sources, folder):
    """Every song as ADPCM in the folder, under a key of its file and the encoder: {source: encoded file}."""
    folder.mkdir(exist_ok=True)
    made = {source: folder / f"{key}.ast" for source, key in zip(sources, pool.map(music.key, sources))}
    for stale in set(folder.iterdir()) - set(made.values()):
        stale.unlink()
    # Packages can share a song, which is encoded once
    first = {encoded: source for source, encoded in made.items()}
    list(pool.map(music.encoded, first.values(), first))
    return made


def cached_stats(data):
    return json.loads(cached("stats", [STATS_CODE, np.__version__.encode(), data],
                             lambda: json.dumps(course_stats.stats_of(data)).encode()))


def main():
    iso, out, pack = (Path(arg).resolve() for arg in sys.argv[1:])
    packages = []
    for page in RETRO:
        for slot, (name, console, title, author) in enumerate(page):
            source = TRACKS / ("race" if slot < RACE_COURSES else "battle") / name
            packages.append(Package(name, source, slot, console, title, author, settings_of(source)))
            # The game leaves such a package out
            if packages[-1].settings.get("code_patches"):
                sys.exit(f"{name} asks for code the game doesn't have: {packages[-1].settings['code_patches']}")
    races = [package for package in packages if package.slot < RACE_COURSES]
    shutil.rmtree(pack, ignore_errors=True)
    pack.mkdir(parents=True)
    with ProcessPoolExecutor(WORKERS) as pool:
        encoded = encoded_songs(pool, [file for package in packages for lap in LAPS
                                       if (file := package.source / lap).is_file()], out / "music")
        arcs = [(package.source / "track.arc").read_bytes() for package in races]
        own = [Disc(iso).read(f"files/Course/{course}.arc") for course in COURSES[:RACE_COURSES]]
        stats = list(pool.map(cached_stats, arcs + own))
        stats = {"own": stats[len(races):], "retro": stats[:len(races)]}
        (out / "stats.json").write_text(json.dumps(stats, indent=1))
        # The words the game's own page shows: all races ranked together
        limits = course_stats.length_limits(stats.values())
        rated = zip(stats["retro"], course_stats.difficulties(stats.values())[1])
        ini = ["[pack]", f"name = {PACK_NAME}", f"version = {PACK_VERSION}", "format = 1", "custom = no"]
        courses, jobs, shared = [], [], {}
        for package in packages:
            name, race = package.name, package.slot < RACE_COURSES
            songs = {lap: encoded[package.source / lap] for lap in LAPS if package.source / lap in encoded}
            if LAPS[1] in songs:
                songs.setdefault(LAPS[0], songs[LAPS[1]])   # N64 Rainbow Road only has the fast one, for both
            # Courses with the same songs have them once, in the first one's ZIP
            first = shared.setdefault(tuple(songs.values()), name) if songs else name
            jobs.append((package, pack / f"{name}.zip", songs if first == name else dict.fromkeys(songs)))
            if race and package.slot % 4 == 0:
                ini += ["", "[cup]"]
            elif package.slot == RACE_COURSES:
                ini += ["", "[battle]"]
            ini.append(f"{name}.zip")
            courses += ["", f"[course {name}.zip]", f"name = {package.title}", f"author = {package.author}"]
            courses += [f"console = {package.console}"] * bool(package.console)
            courses += [f"music = {first}.zip"] * (first != name)
            if race:
                (lap, laps, *_), hard = next(rated)
                courses += [f"length = {WORDS[0][sum(lap * laps >= limit for limit in limits)]}",
                            f"difficulty = {WORDS[1][hard]}"]
        list(pool.map(write_zip, *zip(*jobs)))
    (pack / "retro.ini").write_text("\n".join(ini + courses) + "\n", newline="\n")     # LF on Windows too
    size = sum(file.stat().st_size for file in pack.iterdir())
    print(f"ok: {len(jobs)} courses in {pack}, {size:,} bytes")


if __name__ == "__main__":
    main()
