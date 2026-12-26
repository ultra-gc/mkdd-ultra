"""Plays boot.dol in Dolphin from SD cards set up like a player's: boot.dol with our files in it, the Retro Pack and a
save (without one the game offers to make it and the route's presses land there). GameCube mode runs with the disc
and with the image on a card over SPI, where another mod's copy of the game comes first and has to be passed over.
Wii mode runs with the disc, with the image on the Wii's card, and with boot.dol on the Wii's card and the image on
one over SPI. Both modes also start with the drive empty and get the disc a few seconds later, as with Change Disc.
Several Dolphins run at once (rounds.py). The cards are rebuilt when the build changes.

With --courses it drives every course (or those slots) with four players in Wii mode instead, and with --cup a whole
one lap Grand Prix with 1 to 4 players, as rounds.py does on the ISO.

Run: dol_test.py <memory card folder> <retail iso> <build/ultra> <boot.dol's folder> <out> [dolphin_test.py flags
     for every run]
     (ultra.sh dol [--record])
     dol_test.py <memory card folder> <retail iso> <build/ultra> <boot.dol's folder> <out> --courses [slot ...]|--cup
     (ultra.sh courses --wii [slot ...], ultra.sh cup --wii)
"""
import os
import shutil
import struct
import subprocess
import sys
from pathlib import Path

from geckokit.code import CHANGE, PAYLOAD, Dol
from geckokit.disc import Disc
from geckokit.disc.banner import MAKER
from geckokit.dolphin import save_of

from card_image import image
from rounds import TIME_LIMIT, course_runs, cup_runs, packages, run_all

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / "ultra"))

import boot_dol  # noqa: E402
from dol_files import append  # noqa: E402

SAVE = "MKDDU/CARD/SAVE.GCI"            # memory_card.c accepts any name
PAK = "RETRO.PAK"
IMAGE = "SOME/FOLDER/MKDD.ISO"          # boot.dol searches the whole card
CHANGED = "GAMES/EXTENDED/MKDD.ISO"     # another mod's copy, found before IMAGE, which boot.dol has to pass over
INSERT_DISC = 5                         # seconds after the start, while boot.dol's page waits for the disc


def stale(target, *sources):
    return not target.exists() or any(source.stat().st_mtime > target.stat().st_mtime for source in sources)


def place(source, target):
    """Puts a file in a Wii SD folder (Dolphin syncs the card back to it): an APFS clone since the disc image is big,
    else a copy."""
    target.parent.mkdir(parents=True, exist_ok=True)
    target.unlink(missing_ok=True)
    if subprocess.run(["cp", "-c", str(source), str(target)], capture_output=True).returncode:
        shutil.copy(source, target)


def wii_card(folder, build, app, save):
    """A Wii SD folder like a player's: boot.dol and meta.xml in app, the Retro Pack and save."""
    for name in ("boot.dol", "meta.xml"):
        place(build / name, folder / app / name)
    place(build / "disc/files/mkddu/courses.pak", folder / "mkddu/courses/Retro Pack.pak")
    (folder / "mkddu/card").mkdir(parents=True, exist_ok=True)
    (folder / "mkddu/card/save.gci").write_bytes(save)


def own_card(folder, target):
    """A Wii SD folder for one run, of hard links where it can: Dolphin swaps the folder it syncs the card back to for
    a new one as it quits, which a Dolphin starting from the same folder then finds gone or half there."""
    shutil.rmtree(target, ignore_errors=True)
    for file in folder.rglob("*"):
        if file.is_file():
            to = target / file.relative_to(folder)
            to.parent.mkdir(parents=True, exist_ok=True)
            try:
                os.link(file, to)
            except OSError:
                shutil.copy(file, to)


def changed_image(iso, payload):
    """An image of the game whose main.dol differs at the first spot the payload patches, as another mod's copy with
    the same disc ID: the retail header, BI2 and apploader, then that DOL and an empty FST, which boot.dol takes for a
    trimmed image."""
    disc = Disc(iso)
    start = bytearray(disc.read("sys/boot.bin") + disc.read("sys/bi2.bin") + disc.read("sys/apploader.img"))
    dol = Dol(disc.read("sys/main.dol"))
    address, _ = CHANGE.unpack_from(payload, PAYLOAD.size)
    dol.write(address, bytes([dol.read(address, 1)[0] ^ 0xFF]))
    dol_at = (len(start) + 31) & ~31
    fst_at = (dol_at + len(dol.data) + 31) & ~31
    struct.pack_into(">IIII", start, 0x420, dol_at, fst_at, 12, 12)
    image = bytearray(fst_at) + struct.pack(">III", 0x01000000, 0, 1)
    image[:len(start)] = start
    image[dol_at:dol_at + len(dol.data)] = dol.data
    return bytes(image)


def main():
    card, iso, build, app, out = sys.argv[1], Path(sys.argv[2]), Path(sys.argv[3]), sys.argv[4], Path(sys.argv[5])
    extra = sys.argv[6:]
    dol = f"{app.upper()}/BOOT.DOL"        # short names on the card image
    ours, wii_dol = build / "disc/files/mkddu", build / "boot.dol"
    pak = ours / "courses.pak"
    cards = out / "cards"
    cards.mkdir(parents=True, exist_ok=True)
    save, saved = save_of(card, iso, MAKER)[1], cards / "save.gci"
    if not saved.exists() or saved.read_bytes() != save:
        saved.write_bytes(save)
    # Dolphin starts a DOL in GameCube mode only if it has no Wii code
    gamecube_dol = cards / "boot_gamecube.dol"
    if stale(gamecube_dol, wii_dol):
        gamecube_dol.write_bytes(boot_dol.build((build / "ultra.bin").read_bytes(), iso, root / "mods/fatfs", app,
                                                True))
        append(gamecube_dol, ours)
    changed = cards / "changed.iso"
    if stale(changed, iso, build / "ultra.bin"):
        changed.write_bytes(changed_image(iso, (build / "ultra.bin").read_bytes()))
    images = {"gamecube.img": [(dol, gamecube_dol)],
              "gamecube_image.img": [(dol, gamecube_dol), (CHANGED, changed), (IMAGE, iso)],
              "image.img": [(IMAGE, iso)]}
    for name, files in images.items():
        target = cards / name
        if stale(target, pak, saved, *(file for _, file in files)):
            more = [(path, file.read_bytes()) for path, file in files] + [(SAVE, save)]
            paks = [(PAK, pak.read_bytes())] if dol in dict(files) else []
            target.write_bytes(image([], paks=paks, more=more))
    wii, wii_image = cards / "wii", cards / "wii_image"
    for folder in (wii, wii_image):
        wii_card(folder, build, app, save)
    place(iso, wii_image / "some/folder/mkdd.iso")
    disc = ["--disc", str(iso)]
    runs = [("gamecube", ["--page", "@", *disc, "--custom-card", str(cards / "gamecube.img")], gamecube_dol),
            ("gamecube-image", ["--page", "@", "--players", "4", *disc, "--empty-drive", "--custom-card",
                                str(cards / "gamecube_image.img")], gamecube_dol),
            ("gamecube-battle", ["--course", "@18", "--battle", "bomb", "--players", "2", *disc, "--custom-card",
                                 str(cards / "gamecube.img")], gamecube_dol),
            ("gamecube-change-disc", [*disc, "--insert-disc", str(INSERT_DISC), "--custom-card",
                                      str(cards / "gamecube.img")], gamecube_dol),
            ("wii", [*disc, "--wii-sd", str(wii)], wii_dol),
            ("wii-change-disc", [*disc, "--insert-disc", str(INSERT_DISC), "--wii-sd", str(wii)], wii_dol),
            ("wii-image", ["--page", "@", "--players", "4", *disc, "--empty-drive", "--wii-sd", str(wii_image)],
             wii_dol),
            ("wii-image-over-spi", ["--page", "@", *disc, "--empty-drive", "--wii-sd", str(wii), "--custom-card",
                                    str(cards / "image.img")], wii_dol)]
    names, time_limit = {}, TIME_LIMIT
    if extra[:1] == ["--courses"]:
        runs, names, extra = [(slot, [*flags, *disc, "--wii-sd", str(wii)], wii_dol)
                              for slot, flags in course_runs(extra[1:])], packages(), []
    elif extra == ["--cup"]:
        runs, extra, time_limit = [(f"cup-{players}", [*flags, *disc, "--wii-sd", str(wii)], wii_dol)
                                   for players, flags in cup_runs()], [], 2 * TIME_LIMIT
    for name, flags, _ in runs:
        if "--wii-sd" in flags:
            at = flags.index("--wii-sd") + 1
            own_card(Path(flags[at]), out / name / "sd")
            flags[at] = str(out / name / "sd")
    failed = []
    for name, passed, last in run_all(card, None, out, [(name, flags + extra, dol) for name, flags, dol in runs],
                                      time_limit):
        label = f"{name} {names[name]}" if names else name
        print(f"{label}: {last}" if passed else f"{label}: FAILED: {last}", flush=True)
        if not passed:
            failed.append(name)
    if failed:
        sys.exit(f"failed: {' '.join(failed)}")


if __name__ == "__main__":
    main()
