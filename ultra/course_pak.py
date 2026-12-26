"""mkddu/courses.pak: the course packages on the disc, for players without an SD card (src/custom/pak.c). It is the
last file on the disc (disc_order.txt), so the site adds courses to an ISO by writing a new pak in its place.

Big endian: "UPAK", the number of files, the format's version, the pak's size and zeros up to 32 bytes; a record of 64
bytes per file (its offset in the pak, its size, its name in 56 bytes); then the files unchanged, each aligned to 32
bytes. The same format as mkddu/courses/<name>.pak on an SD card is a pack. A pack's ini (docs/custom-courses.md) goes
in unchanged. Then no name may be cut short, as the ini refers to the ZIPs by name, and the ZIPs it lists come first,
in its order. Its cup icons (.bti) go last. A ZIP from a subfolder is named <cup>/<file> or <page>/<cup>/<file>, and
those cups and pages show on the cup select in the pak's order.

The last file, "scan", holds copies of what the game's scan reads of each ZIP, so it reads them in one go instead of
all over the disc: a word per file for where its part starts and one for where the last part ends; a part has the
number of pieces, each piece's offset in the ZIP and size, then the pieces' bytes. The file before it, "previews", has
a slot per file up to the last ZIP, with the ZIP's preview if it is already in the select screen's format, so the
screen reads them in one go.

Run: course_pak.py <out.pak> [folder of ZIPs]   (ultra.sh build, the folder from ULTRA_CUSTOM_COURSES)
"""
import io
import struct
import sys
import zipfile
from pathlib import Path

HEAD = 32
VERSION = 1                             # PAK_VERSION in src/custom/pak.c
CUP = 19                                # the letters of a cup's name (CUP_TEXT in src/custom/package.c)
RECORD = struct.Struct(">II56s")
ALIGN = 32
SECTOR = 512
ZIP_TAIL = 1024                         # these as in src/custom/zip.c and package.c
ZIP_STREAM_CHUNK = 0x4000
SCANNED = ("trackinfo.ini", "minimap.json", "track.arc")
SCAN_MOST, SCAN_PIECES = 0x8000, 16     # as in src/custom/pak.c
PREVIEW = "course_images/english/track_image.bti"
PREVIEW_SLOT = 0x5C20
PREVIEWS = (256, 184), (192, 136)       # a race course's and a stage's, as CMPR after a header of 32 bytes


def scan_part(content):
    """What the scan reads of a ZIP: its end, its list of files, and the start of each file in SCANNED."""
    try:
        with zipfile.ZipFile(io.BytesIO(content)) as archive:
            entries = {}
            for info in sorted(archive.infolist(), key=lambda info: info.filename.count("/"), reverse=True):
                entries[info.filename.rpartition("/")[2].lower()] = info
            at = content.rindex(b"PK\5\6")
            length, offset = struct.unpack_from("<II", content, at + 12)
    except (zipfile.BadZipFile, ValueError):
        return b""
    spans = [(max(0, len(content) - ZIP_TAIL), len(content)), (offset, offset + length)]
    for info in (entries[name] for name in SCANNED if name in entries):
        name, extra = struct.unpack_from("<HH", content, info.header_offset + 26)
        data = info.header_offset + 30 + name + extra
        # The game reads a file from the start of a sector, a chunk at a time
        spans.append((info.header_offset // SECTOR * SECTOR,
                      min(data + info.compress_size, data // SECTOR * SECTOR + ZIP_STREAM_CHUNK, len(content))))
    pieces = []
    for start, end in sorted(spans):
        if pieces and start <= pieces[-1][1]:
            pieces[-1][1] = max(end, pieces[-1][1])
        else:
            pieces.append([start, end])
    part = struct.pack(">I", len(pieces)) + b"".join(struct.pack(">II", start, end - start) for start, end in pieces)
    part += b"".join(content[start:end] for start, end in pieces)
    return part + bytes(-len(part) % 4) if len(pieces) <= SCAN_PIECES and len(part) <= SCAN_MOST else b""


def preview_slot(content):
    """A ZIP's preview, beside its trackinfo.ini where the game looks for it, if the game can show it unconverted."""
    try:
        with zipfile.ZipFile(io.BytesIO(content)) as archive:
            names = {name.lower(): name for name in reversed(archive.namelist())}
            ini = next((name.lower() for name in archive.namelist()
                        if name.lower().rpartition("/")[2] == "trackinfo.ini"), None)
            name = names.get(ini[:-len("trackinfo.ini")] + PREVIEW) if ini else None
            picture = archive.read(name) if name and archive.getinfo(name).file_size <= PREVIEW_SLOT else b""
    except (zipfile.BadZipFile, ValueError, NotImplementedError, RuntimeError):
        picture = b""
    ready = len(picture) >= 32 and picture[0] == 14 and struct.unpack_from(">I", picture, 0x1C)[0] == 32 and \
        any(struct.unpack_from(">HH", picture, 2) == size and len(picture) == 32 + size[0] * size[1] // 2
            for size in PREVIEWS)
    return (picture if ready else b"").ljust(PREVIEW_SLOT, b"\0")


def scan_file(files):
    parts = [scan_part(content) if name.lower().endswith(".zip") else b"" for name, content in files]
    starts = [4 * (len(files) + 1) + sum(map(len, parts[:i])) for i in range(len(files) + 1)]
    return struct.pack(f">{len(starts)}I", *starts) + b"".join(parts)


def listed_first(files):
    """A pack's ZIPs in the order its ini lists them, so the previews of a stage page are in a row; then the rest, and
    the icons, which need no previews, last."""
    lines = [name.lower()[:name.rfind("/") + 1] + line.strip().lower()
             for name, content in files if name.lower().endswith(".ini")
             for line in content.decode("latin-1").splitlines()]
    place = {line: at for at, line in reversed(list(enumerate(lines)))}
    return sorted(files, key=lambda file: (file[0].lower().endswith(".bti"), place.get(file[0].lower(), len(lines))))


def pak(files):
    """files: (name, bytes) of each ZIP, ini and icon. The pak gets its previews and scan files after them."""
    files = listed_first(files)
    slots = max((at + 1 for at, (name, _) in enumerate(files) if name.lower().endswith(".zip")), default=0)
    files += [("previews", b"".join(preview_slot(content) for _, content in files[:slots]))] if files else []
    files += [("scan", scan_file(files))] if files else []
    position = HEAD + RECORD.size * len(files)
    index, data = b"", bytearray()
    listed = any(name.lower().endswith(".ini") for name, _ in files)
    for name, content in files:
        *folders, file = name.split("/")
        stem, dot, suffix = file.rpartition(".")
        start = "".join(folder[:CUP] + "/" for folder in folders)
        short = (start + stem[:55 - len(start + dot + suffix)] + dot + suffix).encode("ascii", "replace")
        if listed and short.decode() != name:
            sys.exit(f"{name} is too long for a pack with an ini: 55 letters, a folder {CUP}")
        index += RECORD.pack(position, len(content), short)
        data += content + bytes(-len(content) % ALIGN)
        position += len(content) + -len(content) % ALIGN
    return struct.pack(f">4sIII{HEAD - 16}x", b"UPAK", len(files), VERSION, position) + index + data


def main():
    folder = Path(sys.argv[2]) if len(sys.argv) > 2 else None
    found = [*folder.glob("*"), *folder.glob("*/*"), *folder.glob("*/*/*")] if folder else []
    zips = sorted(path for path in found if path.is_file() and path.suffix.lower() in (".zip", ".ini", ".bti")
                  and not path.name.startswith("."))
    Path(sys.argv[1]).parent.mkdir(parents=True, exist_ok=True)
    Path(sys.argv[1]).write_bytes(pak([(path.relative_to(folder).as_posix(), path.read_bytes()) for path in zips]))


if __name__ == "__main__":
    main()
