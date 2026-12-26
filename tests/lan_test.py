"""Two scripted Dolphins play LAN through geckokit/geckokit/dolphin/lan.py, following a spec in tests/lan/, and check
that their races stay in sync. Run by ultra.sh lantest.

Besides "sequence", a spec may have: "base", a spec it extends. "card", folders of the build's Retro Pack ZIPs on an SD
card in slot B of both consoles: {"FOLDER": ["package", ...]}, each folder a cup. Run those on a build without the
pack (ULTRA_NO_PACK=1), since a course the disc already has would be a duplicate on the card. "custom", the custom
course both consoles have to load (custom_course), or true for any. "karts", the number of karts in the race.
"sequence_done", to check that both consoles reached their sequence's last step. "race_until", a frame both have to
race to. "race": false when the spec has no race. "dhcp", to have the hub hand out addresses.

With --wii both consoles start boot.dol in Wii mode, each from its own Wii SD folder, with the disc in the drive. They
keep the Broadband Adapter, on which Ultra runs the game's own network stack as Deluxe does; the Wii's own network
(wii_lan.c) would need a console each with its own address. A spec with a card is for GameCube mode only.

About one run in five loses the link after SELECT MODE, and a stick tap in the Ultra menu sometimes counts twice. Run a
failing spec again before looking into it.
"""
import json
import os
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path

from geckokit import dolphin
from geckokit.disc.banner import MAKER

from card_image import image
from dol_test import wii_card
from dolphin_test import USA

root = Path(__file__).resolve().parents[1]
SCRIPT = Path(__file__).with_name("dolphin_script.py")
NEVER = 10 ** 9            # a field no run reaches


def read_spec(path):
    spec = json.loads(path.read_text())
    if "base" in spec:
        spec = {**read_spec(path.with_name(spec["base"] + ".json")), **spec}
    return spec


def plan_of(spec, console, symbols):
    steps = []
    for item in spec["sequence"][console]:
        wait, delay, button = item[:3]
        step = {"wait": wait, "delay": delay, "press": [button] if button else [], "port": 0,
                "shot": bool(item[3]) if len(item) > 3 else False}
        if len(item) > 4 and item[4]:
            until = item[4]
            if until.startswith("mem:"):
                _, name, value = until.split(":")
                until = f"mem:{symbols[name]:08x}:{value}"
            step["until"], step["every"] = until, item[5] if len(item) > 5 else 120
        steps.append(step)
    if "pokes" in spec:
        wait, pokes = spec["pokes"][console]
        next(step for step in steps if step["wait"] == wait)["pokes"] = [[symbols[name], value]
                                                                        for name, value in pokes.items()]
    holds = [[start, end, [0], [button]] for start, end, button in spec.get("race_holds", [[], []])[console]]
    if spec.get("gas"):
        holds.append([0, NEVER, [0], ["A"]])
    race_shots = list(spec.get("race_shots", [[], []])[console])
    if "race_shots_every" in spec:
        race_shots += [[frame, f"r{frame:04d}"] for frame in range(*spec["race_shots_every"])]
    first, last, every = spec.get("shots", [0, 0, 60])
    return {"presses": [], "drive": NEVER, "players": 1, "press_shots": False, "debug_lan": True,
            "custom_course": symbols.get("custom_course"),
            "pokes": [],
            "shots": [[field, f"t{field:05d}"] for field in range(first, last, every)], "sequence": steps,
            "shots_every": spec.get("shots_every", 0), "pos_every": spec.get("pos_every", 120),
            "race_holds": holds, "race_shots": race_shots, "scale": spec.get("scale", 1)}


def start_console(number, plan, out, card, iso, hub, sd, wii):
    """A Dolphin on the hub at normal speed, since LAN consoles run in lockstep. wii: the retail disc, build/ultra and
    boot.dol's folder, for Wii mode."""
    user = out / f"user{number}"
    core = f"SerialPort1 = 11\nBBA_TAPSERVER_DESTINATION = {hub}\nBBA_MAC = 00:09:bf:00:00:0{number}\n"
    wii_sd = None
    if wii:
        disc, build, app = wii
        core += f"DefaultISO = {disc}\nFallbackRegion = {USA}\n"
        wii_sd = out / f"sd{number}"
        wii_card(wii_sd, build, app, dolphin.save_of(card, disc, MAKER)[1])
        iso = build / "boot.dol"
    dolphin.user_folder(user, 1, speed=1, game_ini=root / "dolphin/GM4EJ8.ini", core=core, sd=sd, wii_sd=wii_sd)
    dolphin.memory_card(card, user, wii[0] if wii else iso)
    (user / "Config" / "GFX.ini").write_text(f"[Settings]\nInternalResolution = {plan.get('scale', 1)}\n")
    with open(user / "Config" / "Dolphin.ini", "a") as ini:
        ini.write("[Input]\nBackgroundInput = True\n")
    with open(user / "Config" / "Logger.ini", "a") as ini:
        ini.write("SP1 = True\nEXI = True\n")
    # No input devices, so typing on this computer doesn't reach the game
    (user / "Config" / "GCPadNew.ini").write_text("".join(f"[GCPad{port}]\nDevice = Quartz/9/None\n"
                                                          for port in range(1, 5)))
    (out / f"plan{number}.json").write_text(json.dumps(plan))
    shots = out / f"shots{number}"
    shots.mkdir()
    return dolphin.start(user, iso, SCRIPT, out / f"plan{number}.json", out / f"script{number}.log", shots)


def card_of(spec, out):
    """The image of the spec's card, or None."""
    if "card" not in spec:
        return None
    if not os.environ.get("ULTRA_NO_PACK"):
        sys.exit("a spec with a card needs ULTRA_NO_PACK=1")
    packages = root / "build/ultra/retro-pack"
    folders = [(folder, [(f"C{i}.ZIP", (packages / f"{name}.zip").read_bytes()) for i, name in enumerate(names, 1)])
               for folder, names in spec["card"].items()]
    sd = out / "card.img"
    sd.write_bytes(image([], folders))
    return sd


def run(plans, out, card, iso, hub, seconds, dhcp, sd, wii):
    """Runs both consoles until the time is up; returns the ones that stopped. With dhcp the hub assigns addresses."""
    hub_process = subprocess.Popen([sys.executable, "-m", "geckokit.dolphin.lan", hub, *(["dhcp"] if dhcp else [])])
    processes = []
    try:
        time.sleep(1)
        for number, plan in enumerate(plans, 1):
            processes.append(start_console(number, plan, out, card, iso, hub, sd, wii))
            time.sleep(2)
        end = time.time() + seconds
        while time.time() < end and all(process.poll() is None for process in processes):
            time.sleep(2)
        return [number for number, process in enumerate(processes, 1) if process.poll() is not None]
    finally:
        for process in [*processes, hub_process]:
            process.kill()
            process.wait()


def positions(log):
    found = {}
    for line in log.read_text().splitlines():
        if line.startswith("pos "):
            _, frame, _, _, _, *race = line.split()
            found[int(frame)] = race
    return found


def one_frame_apart(first, second):
    """Whether two samples of a race differ by at most a frame of driving: the level the same, each kart no further
    off than its speed (the log's km/h over 2.16, a frame's distance) with some room."""
    if len(first) != len(second) or first[0] != second[0]:
        return False
    for a, b in zip(first[1:], second[1:]):
        (where_a, speed_a), (where_b, speed_b) = a.split("@"), b.split("@")
        off = sum((float(p) - float(q)) ** 2 for p, q in zip(where_a.split(","), where_b.split(","))) ** 0.5
        if off > 1.5 * max(float(speed_a), float(speed_b)) / 2.16 + 1:
            return False
    return True


def main():
    card, iso, symbols, hub, out, spec_file, seconds = sys.argv[1:8]
    wii = (Path(sys.argv[9]), Path(sys.argv[10]), sys.argv[11]) if sys.argv[8:9] == ["--wii"] else None
    out = Path(out)
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    spec = read_spec(Path(spec_file))
    symbols = json.loads(Path(symbols).read_text())
    if wii and "card" in spec:
        sys.exit("a spec with a card is for GameCube mode")
    plans = [plan_of(spec, console, symbols) for console in range(2)]
    stopped = run(plans, out, card, iso, hub, float(seconds), spec.get("dhcp", False), card_of(spec, out), wii)
    for number in range(1, len(plans) + 1):
        dolphin.pngs(out / f"shots{number}")
    for number in range(1, len(plans) + 1):
        crash = dolphin.crash(out / f"user{number}" / "Logs" / "dolphin.log") \
            or dolphin.crash(out / f"script{number}.log")
        if crash:
            sys.exit(f"console {number}: {crash}")
    if stopped:
        sys.exit(f"console {stopped[0]} stopped before the time was up: {out}")
    for number in (1, 2) if spec.get("sequence_done") else ():
        last = len(spec["sequence"][number - 1]) - 1
        if not re.search(rf"^seq {last} ready", (out / f"script{number}.log").read_text(), re.M):
            sys.exit(f"console {number} didn't get to its last step: {out}")
    # A course of the build's pak or the card
    wanted = r"[1-9]\d*" if spec.get("custom") is True else str(spec["custom"]) if spec.get("custom") else None
    loaded = [re.findall(r"^custom (\d+)$", (out / f"script{number}.log").read_text(), re.M) for number in (1, 2)]
    if wanted and not all(any(re.fullmatch(wanted, course) for course in courses) for courses in loaded):
        sys.exit(f"not custom course {wanted} in the race on both consoles: {out}")
    if wanted and loaded[0][-1:] != loaded[1][-1:]:
        sys.exit(f"the consoles loaded other courses, {loaded[0][-1:]} and {loaded[1][-1:]}: {out}")
    first, second = positions(out / "script1.log"), positions(out / "script2.log")
    both = sorted(first.keys() & second.keys())
    if "race_until" in spec and not both or both and both[-1] < spec.get("race_until", 0):
        sys.exit(f"the race ended before frame {spec['race_until']}: {out}")
    karts = len(first[both[-1]]) - 1 if both else 0     # after the level
    if both and "karts" in spec and karts != spec["karts"]:
        sys.exit(f"{karts} karts in the race, not {spec['karts']}: {out}")
    # A sample can be off by one frame of driving and match again; only a lasting difference is a desync
    differ = [frame for frame in both if not one_frame_apart(first[frame], second[frame])]
    if differ and differ[-1] == both[-1]:
        sys.exit(f"the consoles differ at the end of the race, first at frame {differ[0]} of {len(both)}: {out}")
    if both:
        print(f"ok: the consoles the same, give or take a frame, in {len(both) - len(differ)} of {len(both)} "
              f"samples of the race, the last at frame {both[-1]}: {out}")
    elif spec.get("race", True):
        sys.exit(f"no race on both consoles: {out}")
    else:
        print(f"ok: {out}")


if __name__ == "__main__":
    main()
