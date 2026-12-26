"""Checks the site's course ZIP check (course-pak.js) against the game's own (ultra/src/custom, through the unit
test's ZIP reader). Both judge the same good and bad ZIPs and have to agree on whether the game accepts each one, under
which name, as which course and whether with its minimap. Also checks that the site writes the same pak as
ultra/course_pak.py and makes the same previews as the game.

Run: package_rules.py <the unit tests' zip program> <the site's folder>   (ultra.sh packages)
"""
import json
import random
import struct
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parents[1] / "ultra"))
from course_pak import pak

INI = "trackname = N64 Kalimari Desert\r\nauthor = Someone\r\nreplaces_music = Peach Beach\r\n"
ARC = b"RARC" + bytes(60) + b"\0luigi_course.bol\0luigi_course.bmd\0"
MAP = ('{"Top Left Corner X": -1500.5, "Top Left Corner Z": 250, "Bottom Right Corner X": 3000,\n'
       ' "Bottom Right Corner Z": -0.25, "Orientation": %s}')
JUDGE = """
const fs = require("fs");
const core = require(process.argv[1] + "/patcher-core.js");
Object.assign(globalThis, { PatchError: core.PatchError, crc32: core.crc32, CHUNK: 4 << 20, DISC_SIZE: 1459978240 });
const { courseInfo } = require(process.argv[1] + "/course-pak.js");
(async () => {
  for (const path of process.argv.slice(2)) {
    const info = await courseInfo(await fs.openAsBlob(path)).catch(error => error.message);
    console.log(typeof info === "string" ? "no|" + info : `yes|${info.label}|${info.slot}|${Number(info.minimap)}`);
  }
})();
"""

# Prints a checksum of each picture as the site makes it for the cup select and for the stage select
PICTURES = """
const fs = require("fs");
const { pictureFit } = require(process.argv[1] + "/course-pak.js");
for (const path of process.argv.slice(2)) {
  const sums = [[256, 184], [192, 136]].map(([width, height]) => pictureFit(fs.readFileSync(path), width, height)
    .reduce((sum, byte) => Math.imul(sum ^ byte, 0x01000193) >>> 0, 0x811c9dc5).toString(16).padStart(8, "0"));
  console.log("yes|" + sums.join("|"));
}
"""


def pictures(folder):
    """A picture file in each format the game reads, with noise for pixels."""
    noise = random.Random(1)
    paths = []
    for kind, width, height, per in ((4, 300, 200, 2), (5, 256, 184, 2), (9, 128, 96, 1), (14, 320, 240, 0.5),
                                     (14, 256, 184, 0.5)):
        tile, down = (4, 4) if kind in (4, 5) else (8, 8 if kind == 14 else 4)
        pixels = int((width + tile - 1) // tile * tile * ((height + down - 1) // down * down) * per)
        palette = noise.randbytes(512) if kind == 9 else b""
        head = struct.pack(">BBHH3xBHI12xI", kind, 0, width, height, noise.choice((1, 2)), len(palette) // 2, 32,
                           32 + len(palette))
        paths.append(str(Path(folder) / f"{len(paths)}.bti"))
        Path(paths[-1]).write_bytes(head + palette + noise.randbytes(pixels))
    return paths


def package(path, ini=INI, arc=ARC, minimap=MAP % 2, folder="pkg/", arc_folder=None, method=zipfile.ZIP_DEFLATED,
            arc_method=None, comment=b"", locked=False, names=("trackinfo.ini", "track.arc", "minimap.json"), more=0):
    with zipfile.ZipFile(path, "w") as z:
        for i in range(more):
            z.writestr(f"{folder}course_images/english/a rather long file name to fill the list {i:04}.bti", b"")
        entries = ((names[0], folder, ini, method), (names[1], folder if arc_folder is None else arc_folder, arc,
                                                     method if arc_method is None else arc_method),
                   (names[2], folder, minimap, method))
        for name, where, data, how in entries:
            if data is None:
                continue
            info = zipfile.ZipInfo(where + name)
            info.compress_type = how
            z.writestr(info, data)
        z.comment = comment
    if locked:
        data = bytearray(Path(path).read_bytes())
        at = data.index(b"PK\1\2")
        while at >= 0:
            data[at + 8] |= 1
            at = data.find(b"PK\1\2", at + 4)
        Path(path).write_bytes(data)


CASES = {
    "good": {},
    "stored, no folder": {"folder": "", "method": zipfile.ZIP_STORED},
    "capital file names": {"names": ("TRACKINFO.INI", "Track.ARC", "Minimap.JSON")},
    "a short comment": {"comment": b"c" * 600},
    "a long comment": {"comment": b"c" * 1100},
    "a console the game has": {"ini": "trackname=wii luigi circuit\n"},
    "a console alone": {"ini": "trackname=N64\n"},
    "a long name": {"ini": "trackname=" + "abcdefghij" * 5 + "\n"},
    "letters the labels lack": {"ini": "trackname = Café (Night) #2\n"},
    "no letter the labels have": {"ini": "trackname = ééé\n"},
    "no name": {"ini": "author = x\n"},
    "trackname without a value": {"ini": "trackname\nauthor = x\n"},
    "tabs around the equals sign": {"ini": "TrackName\t=\tDS  Delfino Square  \r\n"},
    "replaces another course than its files": {"ini": INI + "replaces = Yoshi Circuit\r\n"},
    "replaces, as packages spell two": {"ini": INI + "Replaces=bowser castle\r\n"},
    "replaces a stage with a race course": {"ini": INI + "replaces = Block City\r\n"},
    "replaces no course of the game": {"ini": INI + "replaces = Block Plaza\r\n"},
    "code of its own": {"ini": INI + "code_patches = patch.gct\r\n"},
    "an empty code_patches": {"ini": INI + "code_patches =\r\n"},
    "a big ini": {"ini": INI + "x" * 0x800},
    "no archive": {"arc": None},
    "the archive in another folder": {"arc_folder": "abc/"},
    "the archive in no folder": {"arc_folder": ""},
    "not one of the game's courses": {"arc": ARC.replace(b"luigi", b"other")},
    "a battle stage": {"arc": ARC.replace(b"luigi", b"mini5")},
    "the course's name far into the archive": {"arc": bytes(0x2000) + ARC},
    "the course's name just inside the start": {"arc": bytes(0x2000 - 21) + b"\0luigi_course.bol\0"},
    "a big archive": {"arc": ARC + bytes(0x250000)},
    "an archive just small enough": {"arc": ARC + bytes(0x250000 - len(ARC))},
    "an archive packed another way": {"arc_method": zipfile.ZIP_BZIP2},
    "locked with a password": {"locked": True},
    "more files than the list holds": {"more": 200},
    "no minimap": {"minimap": None},
    "a minimap turned a way the game can't": {"minimap": MAP % 4},
    "a minimap turned by a fraction": {"minimap": MAP % 2.5},
    "a minimap turned by a negative": {"minimap": MAP % -1},
    "a minimap with a huge corner": {"minimap": MAP.replace("3000", "9" * 30) % 1},
    "a minimap without a corner": {"minimap": MAP.replace("Bottom Right Corner Z", "Other") % 1},
    "a minimap with text for a corner": {"minimap": MAP.replace("250", '"x"') % 1},
    "a big minimap": {"minimap": MAP % 1 + " " * 0x800},
}


# Writes a disc with these ZIPs in its pak, and prints the disc
PAK = """
const fs = require("fs");
const core = require(process.argv[1] + "/patcher-core.js");
Object.assign(globalThis, { PatchError: core.PatchError, crc32: core.crc32, CHUNK: 4 << 20, DISC_SIZE: 1459978240 });
const { courseSink, pakWhole, previewSlot, scanPart } = require(process.argv[1] + "/course-pak.js");
(async () => {
  const parts = [];
  const courses = [];
  for (const path of process.argv.slice(3)) {
    const blob = await fs.openAsBlob(path), name = path.split("/").pop();
    courses.push(name.endsWith(".zip") ? { name, blob, scan: await scanPart(blob), previews: await previewSlot(blob) }
                                       : { name, blob });
  }
  const sink = courseSink({ write: async bytes => parts.push(Buffer.from(bytes)), close: async () => {} },
                          pakWhole(courses));
  await sink.write(fs.readFileSync(process.argv[2]));
  await sink.close();
  process.stdout.write(Buffer.concat(parts));
})();
"""
PAK_AT = 0x800


def empty_disc():
    """The start of a disc whose only file is an empty mkddu/courses.pak at PAK_AT."""
    names = b"\0mkddu\0courses.pak\0"
    table = struct.pack(">III", 1 << 24, 0, 3) + struct.pack(">III", 1 << 24 | 1, 0, 3)
    table += struct.pack(">III", 7, PAK_AT, 32) + names
    disc = bytearray(PAK_AT + 32)
    struct.pack_into(">II", disc, 0x424, 0x440, len(table))
    disc[0x440:0x440 + len(table)] = table
    return bytes(disc)


def same_pak(site, folder, paths):
    disc = Path(folder) / "disc.bin"
    disc.write_bytes(empty_disc())
    written = subprocess.run(["node", "-e", PAK, site, str(disc), *paths], capture_output=True, check=True).stdout
    ours = pak([(Path(path).name, Path(path).read_bytes()) for path in paths])
    return written[PAK_AT:PAK_AT + len(ours)] == ours and not any(written[PAK_AT + len(ours):])


def main():
    judge, site = sys.argv[1], sys.argv[2]
    with tempfile.TemporaryDirectory(prefix="rules_") as folder:
        paths = []
        for i, (name, case) in enumerate(CASES.items()):
            paths.append(str(Path(folder) / f"{i:02}.zip"))
            text = lambda key, value: key in ("ini", "minimap") and value
            package(paths[-1], **{key: value.encode("latin-1", "replace") if text(key, value) else value
                                  for key, value in case.items()})
        game = subprocess.run([judge, *paths], capture_output=True, text=True, check=True).stdout.splitlines()
        page = subprocess.run(["node", "-e", JUDGE, site, *paths], capture_output=True, text=True, check=True)
        page = page.stdout.splitlines()
        # A cup's icon goes after the ZIPs, without a preview slot
        icon = Path(folder) / "cup.bti"
        icon.write_bytes(bytes.fromhex("0e01006000600000000000000000000000000000010100000100000000000020") +
                         bytes(4608))
        paks = same_pak(site, folder, [str(icon), *paths[:3]])
        drawn = pictures(folder)
        fitted = [subprocess.run(command + drawn, capture_output=True, text=True, check=True).stdout
                  for command in ([judge], ["node", "-e", PICTURES, site])]
    drawn = fitted[0] == fitted[1] and fitted[0].count("yes|") == len(drawn)
    differ = (not paks) + (not drawn)
    print(f"{'ok  ' if paks else 'DIFFER'} the pak the site writes")
    print(f"{'ok  ' if drawn else 'DIFFER'} the previews the site makes")
    for name, ours, theirs in zip(CASES, game, page, strict=True):
        same = ours == theirs if ours.startswith("yes") else theirs.startswith("no")
        differ += not same
        print(f"{'ok  ' if same else 'DIFFER'} {name}: the game {ours}, the site {theirs}")
    sys.exit(f"{differ} differ" if differ else None)


if __name__ == "__main__":
    main()
