"""An SD card image for dolphin_test.py --custom-card: the ZIPs, inis and cup icons of a folder in mkddu/courses, its
subfolders as folders there, and its paks next to them, in a FAT16 image (geckokit.dolphin.card). Short names only
(8.3), which is all the tests need. --file PATH=FILE adds a file at a path of short names, like APPS/MKDDU/BOOT.DOL or
a disc image in GAMES.

Run: card_image.py <folder of ZIPs> <out.img> [--file PATH=FILE ...]
"""
import sys
from pathlib import Path

from geckokit.dolphin import card

COURSES = "MKDDU/COURSES"


def image(files, folders=(), paks=(), more=()):
    """files: (8.3 name, bytes) for mkddu/courses; folders: (short name, files) for the folders in it; paks: files
    for mkddu/courses too; more: (path of short names, bytes) anywhere else."""
    paths = [(f"{COURSES}/{name}", content) for name, content in [*files, *paks]]
    paths += [(f"{COURSES}/{folder}/{name}", content) for folder, inside in folders for name, content in inside]
    return card.image(paths + list(more), b"ULTRA CARD ")


def main():
    more = [arg.split("=", 1) for arg in sys.argv[1:] if "=" in arg]
    sys.argv = [arg for arg in sys.argv if "=" not in arg and arg != "--file"]
    more = [(path, Path(file).read_bytes()) for path, file in more]
    folder, out = Path(sys.argv[1]), Path(sys.argv[2])

    def zips(folder, suffixes=(".zip", ".ini", ".bti")):
        return [(path.name, path.read_bytes()) for path in sorted(folder.iterdir())
                if path.is_file() and path.suffix.lower() in suffixes]

    folders = [(path.name, zips(path)) for path in sorted(folder.iterdir()) if path.is_dir()]
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(image(zips(folder), folders, zips(folder, (".pak",)), more))
    print(f"ok: {out}, {len(zips(folder)) + sum(len(inside) for _, inside in folders)} packages")


if __name__ == "__main__":
    main()
