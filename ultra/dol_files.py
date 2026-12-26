"""Appends Ultra's own files to boot.dol, so the card needs no mkddu folder for them (src/storage/content.c): each
aligned to 32 bytes, then an index of DolFile entries, then 32 bytes with DOL_FILES_MAGIC and the index's offset. A
loader only loads what the DOL header lists, so the files stay on the card until the game reads them.

Run: dol_files.py <boot.dol> <the disc's mkddu folder>
"""
import struct
import sys
from pathlib import Path

MAGIC = b"UDOL"                         # DOL_FILES_MAGIC
NAME = 24                               # DOL_NAME_SIZE
MOST = 8                                # DOL_FILES_MOST
LEFT_OUT = {"courses.pak"}              # the Retro Pack, which goes in mkddu/courses on the card


def append(dol, folder):
    """Appends the folder's files to the DOL."""
    data = bytearray(dol.read_bytes())
    index = bytearray()
    for file in sorted(folder.iterdir()):
        if file.name in LEFT_OUT or not file.is_file() or file.name.startswith("."):
            continue
        assert len(file.name) < NAME, f"{file.name} is too long a name"
        data += bytes(-len(data) % 32)
        content = file.read_bytes()
        index += struct.pack(f">{NAME}sII", file.name.encode("ascii"), len(data), len(content))
        data += content
    assert len(index) // 32 <= MOST, "more files than src/storage/content.c takes"
    data += bytes(-len(data) % 32)
    at = len(data)
    data += index + struct.pack(">4sII20x", MAGIC, at, len(index))
    dol.write_bytes(data)
    print(f"ok: {dol}, {len(index) // 32} files, {len(data):,} bytes")


if __name__ == "__main__":
    append(Path(sys.argv[1]), Path(sys.argv[2]))
