"""Rounds of dolphin_test.py runs, as many Dolphins at once as the machine has cores for (dolphin.AT_ONCE): every
course with four players, or a one lap Grand Prix with 1 to 4 players. A run's log is <out>/<name>.log, with the
command to run it again on its first line, and is deleted when the run passes. stress.py and dol_test.py use run_all
too.

Run: rounds.py courses <card> <iso> <out> [slot ...]   (ultra.sh courses)
     rounds.py cup <card> <iso> <out>                 (ultra.sh cup)
"""
import os
import signal
import subprocess
import sys
import time
from pathlib import Path

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / "ultra"))

from geckokit import dolphin  # noqa: E402
from pages import RETRO  # noqa: E402

TIME_LIMIT = 900                # seconds, only a backstop: dolphin_test.py stops by game time


def kill(process):
    """Kills a run with its Dolphin: its own session on a Mac, its process tree on Windows."""
    if os.name == "nt":
        subprocess.run(["taskkill", "/F", "/T", "/PID", str(process.pid)], capture_output=True)
    else:
        os.killpg(process.pid, signal.SIGKILL)
    process.wait()


def run_all(card, iso, out, runs, time_limit=TIME_LIMIT):
    """Plays (name, flags) or (name, flags, iso) runs and yields (name, passed, its last line) as each ends."""
    out.mkdir(parents=True, exist_ok=True)
    todo, running = list(runs), {}
    while todo or running:
        while todo and len(running) < dolphin.AT_ONCE:
            name, flags, *image = todo.pop(0)
            command = [sys.executable, str(root / "tests/dolphin_test.py"), card, str(image[0]) if image else iso,
                       str(out / name), *flags]
            log = open(out / f"{name}.log", "w")
            log.write(" ".join(command) + "\n")
            log.flush()
            # A session of its own, so kill() takes its Dolphin along
            process = subprocess.Popen(command, stdout=log, stderr=subprocess.STDOUT, start_new_session=True)
            running[name] = process, time.time(), log
        time.sleep(1)
        for name, (process, at, log) in list(running.items()):
            code = process.poll()
            if code is None and time.time() - at < time_limit:
                continue
            if code is None:
                kill(process)
            log.close()
            last = (out / f"{name}.log").read_text(errors="replace").strip().splitlines()[-1]
            if code is None:
                last = f"not done after {time_limit} seconds"
            elif code == 0:
                (out / f"{name}.log").unlink()
            del running[name]
            yield name, code == 0, last


def packages():
    """The package of every slot of the Retro Pack, A01 to E22: sixteen courses and six stages a page."""
    return {f"{chr(ord('A') + page)}{slot + 1:02}": name
            for page, courses in enumerate(RETRO) for slot, (name, *_) in enumerate(courses)}


def course_runs(slots):
    """Every slot's course with four players, and its music before encoding for the test to compare with."""
    names = packages()
    for slot in slots or sorted(names):
        music = root / "mods/tracks/race" / names[slot]
        flags = ["--course", slot, "--mem"]
        if any(music.glob("lap_music_*.ast")):
            flags += ["--music", str(music)]
        yield slot, flags


def cup_runs():
    """A one lap cup for 1 to 4 players; with three a Broadband Adapter, which leaves the award ceremony less room."""
    for players in range(1, 5):
        yield str(players), ["--whole-cup", "--players", str(players), "--leader", str(players - 1),
                             *(["--bba"] if players == 3 else [])]


def main():
    kind, card, iso, out = sys.argv[1], sys.argv[2], sys.argv[3], Path(sys.argv[4])
    courses = kind == "courses"
    runs = course_runs(sys.argv[5:]) if courses else cup_runs()
    names = packages() if courses else {}
    failed = []
    # A whole cup takes longer than a race
    for name, passed, last in run_all(card, iso, out, runs, TIME_LIMIT if courses else 2 * TIME_LIMIT):
        label = f"{name} {names[name]}" if courses else f"{name} players"
        print(f"{label}: {last}" if passed else f"{label}: FAILED: {last}", flush=True)
        if not passed:
            failed.append(name)
    if failed:
        sys.exit(f"failed: {' '.join(failed)}")


if __name__ == "__main__":
    main()
