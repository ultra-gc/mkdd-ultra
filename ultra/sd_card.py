"""The SD card version as two ZIPs to unpack onto a card: Ultra, boot.dol (with our files inside, dol_files.py) and its
Homebrew Channel entry and icon in their folder (apps/mkddu), and the Retro Pack in mkddu/courses, which changes far
less often. Stored without compression; the same build gives the same ZIPs.

Run: sd_card.py <build/ultra> <boot.dol's folder> <the Retro Pack> <Ultra's zip> <the pack's zip>   (ultra.sh sd)
"""
import sys
import zipfile
from pathlib import Path


def write(target, files):
    with zipfile.ZipFile(target, "w", zipfile.ZIP_STORED) as card:
        for name, path in files:
            info = zipfile.ZipInfo(name, (1980, 1, 1, 0, 0, 0))
            info.external_attr = 0o644 << 16
            with open(path, "rb") as source, card.open(info, "w") as into:
                while block := source.read(1 << 22):
                    into.write(block)
    print(f"ok: {target}, {target.stat().st_size:,} bytes")


def main():
    out, app, pak, ultra, pack = Path(sys.argv[1]), sys.argv[2], *(Path(arg) for arg in sys.argv[3:6])
    write(ultra, [(f"{app}/boot.dol", out / "boot.dol"), (f"{app}/meta.xml", out / "meta.xml"),
                  (f"{app}/icon.png", out / "icon.png")])
    write(pack, [("mkddu/courses/Retro Pack.pak", pak)])


if __name__ == "__main__":
    main()
