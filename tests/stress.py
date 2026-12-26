"""Plays every course with random rules and 1 to 4 players to find crashes, many Dolphins at once (rounds.py).
Results go to <out>/summary.txt; a run already in it is skipped, so delete it for a new round. A failed run's log has
the command to play it again.

Run: ultra.sh stress [run ...]
"""
import random
import re
import sys
import time
from pathlib import Path

from rounds import run_all

root = Path(__file__).resolve().parents[1]
SOURCE = root / "ultra/src"
PAGES = "@ABCDE"                # @ is the first page, dolphin_test.py's A the second
BATTLES = {"balloon": [0, 3, 5], "shine": [0, 3, 5], "bomb": [0, 3]}    # game modes per battle, as in modes.c

# How many values every rule and setting has in the Ultra menu
TEXT = "".join(path.read_text() for path in SOURCE.rglob("*.c"))
VALUES = {name: len(re.findall(r'"[^"]*"', values))
          for name, values in re.findall(r"static const char\* const (\w+)\[\] = \{(.*?)\};", TEXT, re.S)}
COUNTS = {choice: VALUES[values] for values, choice in re.findall(r"(\w+), COUNT\(\1\), &((?:rule|setting)_\w+)", TEXT)}
RACE_RULES = ["rule_all_specials", "rule_no_triple_shells", "rule_double_items", "rule_item_boxes",
              "rule_no_blue_shells", "rule_bumper", "rule_fragile", "rule_grip", "rule_gravity",
              "rule_easy_mini_turbos", "rule_laps", "rule_race_balloons", "rule_mirror", "rule_cpu_level",
              "rule_cpu_characters", "rule_underdog", "rule_teams", "rule_box_refill"]
BATTLE_RULES = ["rule_all_specials", "rule_no_triple_shells", "rule_double_items", "rule_item_boxes",
                "rule_bumper", "rule_grip", "rule_gravity", "rule_easy_mini_turbos", "rule_mirror", "rule_balloons",
                "rule_battle_class", "rule_battle_cpu_level", "rule_teams", "rule_box_refill"]
# Each turned off in about a quarter of the runs
SETTINGS = ["setting_slide_attack", "setting_slipstream", "setting_hop", "setting_tricks", "setting_hold_items",
            "setting_duplicate_characters", "setting_kart_stats", "setting_look_back"]


def rules(rng, names):
    pokes = {name: rng.randrange(1, COUNTS[name]) for name in names if rng.random() < 0.4}
    pokes.update({name: 0 for name in SETTINGS if rng.random() < 0.25})
    return pokes


def runs():
    """(name, dolphin_test.py flags, pokes) of every run, the same every time."""
    for i in range(16 * len(PAGES)):
        slot = f"{PAGES[i // 16]}{i % 16 + 1:02d}"
        rng = random.Random(i)
        players = [1, 4, 2, 3][(i // 8) % 4]
        pokes = rules(rng, RACE_RULES)
        pokes["rule_game_mode"] = i % 8
        flags = ["--course", slot, "--players", str(players)]
        if players == 1:
            pokes["rule_laps"] = 1
            flags.append("--cpu-drives")
        pokes["rule_vs_cpus"] = rng.randrange(0, 9 - players) if players > 1 else rng.choice([0, 3, 7])
        yield f"race-{slot}", flags, pokes
    k = 0
    for page in PAGES:
        for stage in range(17, 23):
            for battle, modes in BATTLES.items():
                slot = f"{page}{stage}"
                rng = random.Random(1000 + k)
                pokes = rules(rng, BATTLE_RULES)
                pokes["rule_game_mode"] = modes[k % len(modes)]
                pokes["rule_battle_cpus"] = rng.randrange(0, 4)
                if battle == "balloon" and rng.random() < 0.5:
                    pokes["rule_bomb_karts"] = 1
                players = [1, 4, 2, 3][k % 4]
                k += 1
                yield f"{battle}-{slot}", ["--course", slot, "--battle", battle, "--players", str(players)], pokes


def main():
    card, iso, out = sys.argv[1], sys.argv[2], Path(sys.argv[3])
    wanted = set(sys.argv[4:])
    out.mkdir(parents=True, exist_ok=True)
    summary = out / "summary.txt"
    done = {line.split()[1] for line in summary.read_text().splitlines()} if summary.exists() else set()
    todo = [run for run in runs() if (not wanted or run[0] in wanted) and run[0] not in done]
    chosen = {name: " ".join(f"{key.split('_', 1)[1]}={value}" for key, value in pokes.items())
              for name, _, pokes in todo}
    flags = [(name, ["--mem", *flags, *[f"--poke={key}={value}" for key, value in pokes.items()]])
             for name, flags, pokes in todo]
    failed, started = [], time.time()
    with open(summary, "a") as results:
        for name, passed, last in run_all(card, iso, out, flags):
            line = f"{'ok  ' if passed else 'FAIL'} {name} {last} [{chosen[name]}]"
            print(line, flush=True)
            results.write(line + "\n")
            results.flush()
            if not passed:
                failed.append(name)
    print(f"{len(failed)} failed in {time.time() - started:.0f} seconds{': ' if failed else ''}{' '.join(failed)}")
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
