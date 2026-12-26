"""Tests Ultra in Dolphin without a player. Goes through the menus to the first course of the Retro Pack (A01, SNES
Mario Circuit 1) or to the --course slot, drives, and checks that the game doesn't crash. Run by ultra.sh test, mem,
rules and the like.

dolphin_script.py presses the buttons inside Dolphin field by field; this script writes its plan, starts Dolphin and
judges the run.
"""
import argparse
import json
import re
import shutil
import sys
import tempfile
import time
import wave
from pathlib import Path

import numpy as np

from geckokit import dolphin
from geckokit.audio import stream
from geckokit.disc.banner import MAKER

root = Path(__file__).resolve().parents[1]
ULTRA = root / "ultra"
sys.path.insert(0, str(ULTRA))

from retail import COURSES, RACE_COURSES  # noqa: E402

# Routes are written with START at field 1780 and the menus from 2180; faster() moves them up and speeds up the menus
START_AT = 1420
TITLE_AT = 565             # the field PRESS START shows on with the ISO; a DOL's run is set to it there
ROUTE_START, MENU_START = 1780, 2180
TEMPO = 4
AFTER_SHOT = 60            # fields after a press for its screenshot
POKE_AT = START_AT + 300   # on the title screen, after the save is read
LOAD_MARGIN = 60           # seconds of game time past the drive, for the load
CUP_FIELDS = 60 * 600      # fields for --whole-cup, which takes about 24,000
USA = 1                    # DiscIO::Region for a DOL, which has none; picks the memory card's folder
BBA_HEAP = 0x19000         # what a BBA takes at boot (BBAMgr::BBAMgr)
FINAL_LAP = 22             # seconds of game time --final-lap drives in the final lap, past its fanfare; A01's is 26
DSP_RATE = 32028           # Dolphin's 32 kHz for the DSP: 108 MHz / 3372
MUSIC_SCORE = 0.15         # the right song scores about 0.45 under the effects, a wrong one 0.05

# Holds wait for screens that a DOL or a card reaches later than the ISO: the probe (a scene by its USA destructor) and
# how many fields the screen has to show
TITLE_STARTED = ["title_started", 0, "START"]   # press START until the title accepts it
TITLE_MENU = ["title_menu", 30]
CUP_SELECT = ["scene:8016A2A8", 90]         # SceneCourseSelect
STAGE_SELECT = ["scene:80173E8C", 90]       # SceneMapSelect

BATTLES = ["balloon", "shine", "bomb"]      # BATTLE_ROWS in ultra/src/battle/cpus.c
BATTLE_MODES = [4, 7, 6]                    # RaceInfo::mRaceMode

# Every rule and setting in ultra/src/ultra.h one step forward in the menu, and what race_start_ex then locks in
MENU = (ULTRA / "src/menus/menu.c").read_text().replace("TEAMS_ROW(", "&rule_teams TEAMS_ROW(")
ROWS = {name: re.findall(r"&((?:rule|setting)_\w+)", rows)
        for name, rows in re.findall(r"^static const Row (\w+)\[\] = \{(.*?)^\};", MENU, re.M | re.S)}
# Not the LAN play pages
OFFLINE = re.search(r"^static const Page PAGES_OF_MENU\[\] = \{(.*?)^\};", MENU, re.M | re.S).group(1)
PAGES = [ROWS[name] for name in re.findall(r'^    \{"\w+", (\w+),', OFFLINE, re.M) if name in ROWS]
BATTLE_PAGE = next(page for page, rows in enumerate(PAGES) if "rule_balloons" in rows)
RULES = list(dict.fromkeys(name for rows in PAGES for name in rows if name.startswith("rule_")))  # Teams is on two
SETTINGS = [name for rows in PAGES for name in rows if name.startswith("setting_")]
HEADER = (ULTRA / "src/ultra.h").read_text()
STARTS = dict(re.findall(r"^char (setting_\w+) STATE(?: = (\d+))?;", HEADER, re.M))
DEFAULTS = [int(STARTS[name] or 0) for name in SETTINGS]
DECLARED = re.findall(r"^char ((?:rule|setting)_\w+) STATE", HEADER, re.M)
assert sorted(RULES + SETTINGS) == sorted(DECLARED), "a rule or setting without a row"
STEPPED = {name: 1 - default for name, default in zip(SETTINGS, DEFAULTS)}
EXPECTED = dict({name: 1 for name in RULES}, **STEPPED,
                race_bumper=1, race_grip=0.7, race_gravity=0.6, race_easy_mini_turbos=1, race_200cc=1, class_speed=1.5,
                race_game_mode=1, race_balloons=1, race_underdog=1, race_slide_attack=STEPPED["setting_slide_attack"],
                race_bomb_karts=0, race_cpu_level=1, race_slipstream=STEPPED["setting_slipstream"],
                race_hop=STEPPED["setting_hop"], race_tricks=STEPPED["setting_tricks"],
                race_hold_items=STEPPED["setting_hold_items"], race_look_back=STEPPED["setting_look_back"],
                race_item_boxes=0xFE, race_no_blue_shells=1, race_double_items=1, race_no_triple_shells=1,
                race_all_specials=1, race_box_refill=1)
# 150cc's speed multiplier, which 200cc sets
ADDRESSES = {"class_speed": 0x80361D4C}


def parse_args():
    def split(by, kind=str):
        return lambda text: [kind(part) for part in text.split(by)]

    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0], allow_abbrev=False)
    parser.add_argument("card", type=Path, help="your own Dolphin's memory card folder, which is copied")
    parser.add_argument("iso", type=Path)
    parser.add_argument("out", type=Path, help="the run folder: user folder, plan, logs and shots/")
    parser.add_argument("--players", type=int, help="number of players; 4 by default with --course, else 1")
    parser.add_argument("--mem", action="store_true", help="also report free memory")
    parser.add_argument("--record", action="store_true",
                        help="keep a screenshot before and after every press in shots/, to check a menu route that "
                             "fails, and of the race with --skins")
    parser.add_argument("--menus", action="store_true",
                        help="stop after the menus, once the screenshot after the last press exists: checks a menu "
                             "with --record in about half the time")
    parser.add_argument("--bba", action="store_true",
                        help="a Broadband Adapter in the console, as for LAN play; it takes 102,400 bytes of the App "
                             "heap at boot and links to nothing")
    parser.add_argument("--disc", type=Path,
                        help="with a DOL as iso, such as build/ultra/boot.dol: the disc in the drive, as when Swiss "
                             "or the Homebrew Channel starts it")
    parser.add_argument("--scale", type=int, default=1, help="render at n times the resolution, for screenshots")
    parser.add_argument("--symbols", type=Path, default=root / "build/ultra/symbols.json",
                        help="the build's symbols.json, with the names for --poke, --watch, --dump and --rules")

    ultra = parser.add_argument_group("the route",
                                      "by default a Grand Prix at 200cc on the first cup of page A (RETRO 1)")
    ultra.add_argument("--rules", action="store_true",
                       help="step every rule and setting one forward and check them in the race")
    ultra.add_argument("--skins", action="store_true",
                       help="every player moves both characters' and the kart's skin one forward with X")
    ultra.add_argument("--picks", type=split(","), metavar="PRESS,PRESS",
                       help="presses every player makes on the character screen instead")
    ultra.add_argument("--cup", type=int, default=0, help="that cup of the page instead of the first")
    ultra.add_argument("--page", default="A",
                       help="the cup's page, A (the second page) by default: A and on are the pak's pages, RETRO 1 to "
                            "5 of the Retro Pack or those of an ULTRA_CUSTOM_COURSES build; @ is the game's own")
    ultra.add_argument("--course", metavar="SLOT",
                       help="Versus on that slot (B06: page B, sixth course; @ is the game's own page), or a battle "
                            "on a stage (B17 to B22); one player against CPUs or bots with --players 1")
    ultra.add_argument("--battle", choices=BATTLES, default=BATTLES[0], help="the battle on a --course stage")
    ultra.add_argument("--time-trial", action="store_true",
                       help="with --course and --players 1: Time Trial instead of Versus")
    ultra.add_argument("--select", type=split(","), metavar="PRESS,PRESS",
                       help="with --course and --players 1: these presses on the select screen instead of picking "
                            "the course (L+R presses both)")
    ultra.add_argument("--custom", type=int, metavar="INDEX",
                       help="with --course and --players 1: the course at that index of the CUSTOM tab instead, "
                            "from the disc of an ULTRA_CUSTOM_COURSES build or from --custom-card")
    ultra.add_argument("--custom-card", type=Path, metavar="IMAGE",
                       help="an SD card in slot B with this FAT image (tests/card_image.py), read by the game's SPI "
                            "driver; needs our Mac build of Dolphin")
    ultra.add_argument("--wii-sd", type=Path, metavar="FOLDER",
                       help="a Wii SD card made from this folder, for boot.dol in Wii mode")
    ultra.add_argument("--no-card-a", action="store_true",
                       help="no memory card in slot A, to use the one on our SD card (src/storage/memory_card.c)")
    ultra.add_argument("--empty-drive", action="store_true",
                       help="with --disc and --wii-sd or --custom-card: no disc in the drive, so the image on the "
                            "card plays")
    ultra.add_argument("--insert-disc", type=float, metavar="SECONDS",
                       help="with --disc: the drive starts empty and the disc goes in that many seconds after the "
                            "start, as File > Change Disc does")
    ultra.add_argument("--select-frames", type=split(",", int), default=[], metavar="N,N",
                       help="take a screenshot that many frames after each --select press")

    memory = parser.add_argument_group("our variables, by name from --symbols or by address (0x80355667)")
    memory.add_argument("--poke", action="append", default=[], type=split("="), metavar="VARIABLE=VALUE",
                        help="set it to that value on the title screen, after the save is read: rule_game_mode=5 "
                             "picks a game mode without the Ultra menu")
    memory.add_argument("--watch", action="append", default=[], type=split(":"), metavar="VARIABLE:u8|s32|f32",
                        help="log it to script.log every second")
    memory.add_argument("--trace", action="append", default=[], type=split(":"), metavar="VARIABLE:u8|s32|f32",
                        help="log it to script.log with the field whenever it changes")
    memory.add_argument("--dump", action="append", default=[], type=split(":"), metavar="SECONDS:VARIABLE:SIZE",
                        help="write that many bytes of it to shots/ that many seconds into the drive "
                             "(research/botmap.py shows a bot_map dump)")

    race = parser.add_argument_group("the race")
    race.add_argument("--drive", type=int, default=60,
                      help="drive that many seconds of game time; a shot or press later than that needs a longer drive")
    race.add_argument("--no-gas", action="store_true", help="don't hold A in the race, for a pause menu")
    race.add_argument("--keep-user", action="store_true",
                      help="keep the user folder after a passing run: its GC folder can be the card for the next run")
    race.add_argument("--gas-for", type=float, metavar="SECONDS",
                      help="let go of A that many seconds into the drive, for presses on the screens after a race")
    race.add_argument("--shots", type=split(",", float), default=[], metavar="SECONDS,SECONDS",
                      help="screenshots that many seconds after the drive starts (the race starts 7 seconds later)")
    race.add_argument("--race-press", action="append", default=[], type=split(":"), metavar="SECONDS:PORTS:BUTTON",
                      help="10.5:0+1:Left presses the button on those ports that many seconds into the drive: Left "
                           "to Down are the D-pad, C-LEFT to C-DOWN the C-stick, LEFT to DOWN the stick")
    race.add_argument("--race-shots", type=split(":", int), metavar="FROM:TO:STEP",
                      help="screenshots by race frame, named r00900.png and on")
    race.add_argument("--race-tap", action="append", default=[], type=split(":"),
                      metavar="FROM:TO:STEP:PORTS:BUTTON",
                      help="press that button on those ports every STEP race frames")
    race.add_argument("--whole-cup", action="store_true",
                      help="the game's AI drives every player's kart through a one lap cup, and P1 presses A "
                           "through the results and the award ceremony; the run ends back in the menus")
    race.add_argument("--leader", type=int, metavar="KART",
                      help="with --whole-cup: that kart wins the Grand Prix (0 is P1's)")
    race.add_argument("--cpu-drives", action="store_true",
                      help="the game's AI drives the first kart (its pads removed in RaceInfo), with the title "
                           "demo camera and no results; not on a battle stage, which has no AI paths")
    race.add_argument("--pos-every", type=int, help="log every kart's position every that many race frames")
    race.add_argument("--follow", type=Path,
                      help="steer the players along this line ([[x, z], ...] from the pos lines of --cpu-drives "
                           "--pos-every 15) with the normal camera and HUD")
    race.add_argument("--lanes", type=split(",", float), default=[0, 0, 0, 0],
                      help="with --follow: each player's sideways offset from the line")
    race.add_argument("--final-lap", action="store_true",
                      help="a two lap race that ends 22 seconds into the final lap (FINAL_LAP); with --music the "
                           "final lap's song has to play")
    race.add_argument("--music", type=Path, metavar="FOLDER",
                      help="check that the course music plays: one of the lap_music_*.ast in the folder")
    args = parser.parse_args()
    args.players = args.players or (4 if args.course else 1)
    return args


def faster(at):
    if at < MENU_START:
        return START_AT + (at - ROUTE_START)
    return START_AT + MENU_START - ROUTE_START + (at - MENU_START) // TEMPO


def menu_presses(route, at, walk):
    """Steps every row of the pages in walk one forward in the Ultra menu; returns the field for the next press."""
    route.append((at, [0], "Z"))
    at += 150
    for page, rows in enumerate(PAGES[:max(walk) + 1]):
        for k, name in enumerate(rows if page in walk else []):
            # Teams is on the RACE page too, so it's already one step forward
            if name != "rule_teams" or page != BATTLE_PAGE:
                route.append((at, [0], "Right"))
            # Down from the last row goes to the tabs
            if k < len(rows) - 1:
                route.append((at + 120, [0], "Down"))
            at += 240
        route.append((at, [0], "R"))
        at += 240
    route.append((at, [0], "Z"))
    return at + 300


def menu_ultra(args, symbols):
    """A Grand Prix at 200cc on page A. With --rules the battle page is stepped at SELECT CUP and the rest on the
    title, since duplicate characters has to be set before the character select."""
    players = args.players
    route = []
    holds = [[1780, *TITLE_STARTED], [2180, *TITLE_MENU]]
    start = menu_presses(route, 2180, set(range(len(PAGES))) - {BATTLE_PAGE}) + 300 if symbols else 2180
    route += [(start + 300, [0], "A")]
    route += [(start + at, [0], "DOWN") for at in (700, 900, 1100)[:players - 1]]
    route += [(start + 1300, [0], "A")] + ([(start + 1700, [0], "A")] if players > 1 else [])  # VS.? CO-OP? with more
    route += [(start + 2100, [0], "A")]                                             # GRAND PRIX, then the class
    at = start + 2400
    route += [(at + 200, [0], "RIGHT"), (at + 600, [0], "A")]   # 200cc
    at += 600
    everyone = list(range(players))
    if symbols:
        # With duplicate characters UP goes back to the first character, so the kart gets it twice
        route += [(at + 400, everyone, "A"), (at + 600, everyone, "UP"), (at + 800, everyone, "A"),
                  (at + 1100, everyone, "A")]
        at += 1400
    else:
        # X shows the skin, a second X picks the next one
        choices = args.picks or (["X", "X", "A", "X", "X", "A", "X", "X", "A"] if args.skins else ["A", "A", "A"])
        route += [(at + 400 + 300 * k, everyone, button) for k, button in enumerate(choices)]
        at += 400 + 300 * len(choices)
    # SELECT CUP takes longer at this tempo
    cup_from = len(route)
    page = ord(args.page) - ord("A") + 1
    route += [(at + 300 + 200 * k, [0], "R") for k in range(page)]
    at += 400 + 200 * page
    route += [(at + 200 * k, [0], "RIGHT") for k in range(args.cup)]
    at += 200 * args.cup
    if symbols:
        at = menu_presses(route, at, {BATTLE_PAGE})
    route += [(at, [0], "A"), (at + 300, [0], "A")]
    holds.append([route[cup_from][0], *CUP_SELECT])
    plan = {"presses": [[at, ports, [button]] for at, ports, button in route], "drive": at + 600, "players": players,
            "holds": holds}
    if args.skins:
        plan["shots"] = [[at + 600 + seconds * 60, f"race_{seconds}s"] for seconds in (20, 30)]
    if symbols:
        plan["watch"] = {name: [symbols.get(name, ADDRESSES.get(name)), "f32" if isinstance(value, float) else "u8"]
                         for name, value in EXPECTED.items()}
        # The settings start from their defaults, whatever the memory card saved
        plan["pokes"] = [[POKE_AT, symbols[name], default] for name, default in zip(SETTINGS, DEFAULTS)]
    return plan


def select_presses(page, index):
    if index < RACE_COURSES:
        return ["R"] * page + ["RIGHT"] * (index // 4) + ["A"] + ["DOWN"] * (index % 4) + ["A", "A"]
    stage = index - RACE_COURSES
    return ["R"] * page + ["RIGHT"] * (stage // 2) + ["DOWN"] * (stage % 2) + ["A", "A"]


def menu_course(args):
    """Versus on 150cc or a battle; with --players 1 one kart against CPUs (cpus.c)."""
    players, battle = args.players, BATTLES.index(args.battle)
    page, index = ord(args.course[0]) - ord("A") + 1, int(args.course[1:]) - 1
    stage = index >= RACE_COURSES
    holds = [[1780, *TITLE_STARTED], [2480, *TITLE_MENU]]
    if players == 1:
        route = [(2480, [0], "A"), (3480, [0], "A"), (4280, [0], "DOWN")]
        if not stage:
            # A Time Trial asks for the three letters of a name, and whether it is right
            route += ([(4680 + 150 * k, [0], "A") for k in range(6)] if args.time_trial
                      else [(4480, [0], "DOWN"), (4680, [0], "A"), (5080, [0], "A")])
        else:
            route += [(4480, [0], "DOWN"), (4680, [0], "DOWN"), (4880, [0], "A")]
            route += [(5080 + 200 * k, [0], "DOWN") for k in range(battle)] + [(5280 + 200 * battle, [0], "A")]
    else:
        route = [(2480, [0], "A")]
        route += [(at, [0], "DOWN") for at in (2880, 3080, 3280)[:players - 1]]
        route += [(3480, [0], "A"), (3880, [0], "A"), (4280, [0], "DOWN")]
        if not stage:
            route += [(4480, [0], "A"), (4880, [0], "A"), (5280, [0], "A")]
        else:
            route += [(4480, [0], "DOWN"), (4680, [0], "A")]
            route += [(4880 + 200 * k, [0], "DOWN") for k in range(battle)] + [(5080 + 200 * battle, [0], "A")]
    presses = select_presses(page, index)
    if players == 1:
        custom = ["X", "L", "L"] + ["DOWN"] * (args.custom or 0) + ["A", "A"]
        presses = args.select or (custom if args.custom is not None else presses)
    later = 200 * battle if stage else 0
    # Without CPUs the characters' OK? takes a press more
    route += [(5580 + later + 300 * k, list(range(players)), "A") for k in range(4 if args.time_trial else 3)]
    later += 300 if args.time_trial else 0
    at = 6580 + later
    holds.append([at, *(STAGE_SELECT if stage else CUP_SELECT)])
    route += [(at + 300 * k, [0], button) for k, button in enumerate(presses)]
    at += 300 * len(presses)
    return {"presses": [[when, ports, button.split("+")] for when, ports, button in route], "drive": at + 300,
            "players": players, "holds": holds}


def address_of(name, addresses):
    return addresses[name] if name in addresses else int(name, 0)


def make_plan(args, addresses):
    symbols = addresses if args.rules else None
    plan = menu_course(args) if args.course else menu_ultra(args, symbols)
    plan["title_at"] = TITLE_AT
    plan["presses"] = [[faster(at), ports, buttons] for at, ports, buttons in plan["presses"]]
    plan["drive"] = faster(plan["drive"])
    plan["shots"] = [[faster(at), name] for at, name in plan.get("shots", [])]
    plan["holds"] = [[faster(at), *rest] for at, *rest in plan["holds"]]
    plan["shots"] += [[at + frames, f"{k:02d}_{'+'.join(buttons)}_plus_{frames:02d}"]
                      for k, (at, _, buttons) in enumerate(plan["presses"][-len(args.select):] if args.select else [])
                      for frames in args.select_frames]
    plan["after"] = AFTER_SHOT
    if args.cpu_drives or args.whole_cup:
        plan["CPU"] = max(at for at, ports, buttons in plan["presses"])       # after the menus
    if args.whole_cup:
        plan["whole_cup"] = True
        plan["leader"] = args.leader
        plan["gp_players"] = addresses["gp_players"]
        args.no_gas = True      # a held A would hide the presses
        plan["pokes"] = plan.get("pokes", []) + [[POKE_AT, addresses["rule_laps"], 1]]
    if args.final_lap:
        plan["pokes"] = plan.get("pokes", []) + [[POKE_AT, addresses["rule_laps"], 2]]
    plan["custom_course"] = addresses.get("custom_course")
    plan["pokes"] = plan.get("pokes", []) + [[POKE_AT, address_of(name, addresses), int(value)] for name, value in args.poke]
    plan["watch"] = dict(plan.get("watch", {}), **{name: [address_of(name, addresses), kind]
                                                    for name, kind in args.watch})
    plan["trace"] = {name: [address_of(name, addresses), kind] for name, kind in args.trace}

    def in_drive(seconds):
        return plan["drive"] + round(float(seconds) * 60)

    if args.shots:
        plan["shots"] = [[in_drive(seconds), f"race_{seconds:g}s"] for seconds in args.shots]
    plan["presses"] += [[in_drive(seconds), [int(port) for port in ports.split("+")], [button]]
                        for seconds, ports, button in args.race_press]
    plan["dumps"] = [[in_drive(seconds), address_of(name, addresses), int(size), name]
                     for seconds, name, size in args.dump]
    plan["press_shots"] = args.record or args.menus
    if args.insert_disc is not None:
        plan["insert_disc"] = [round(args.insert_disc * 60), str(args.disc)]
    plan["gas"] = not args.no_gas
    if args.gas_for:
        plan["gas_until"] = in_drive(args.gas_for)
    if args.pos_every:
        plan["pos_every"] = args.pos_every
    if args.race_shots:
        plan["race_shots"] = [[frame, f"r{frame:05d}"] for frame in range(*args.race_shots)]
    plan["race_holds"] = [[frame, frame + 6, [int(port) for port in ports.split("+")], [button]]
                          for first, last, step, ports, button in args.race_tap
                          for frame in range(int(first), int(last), int(step))]
    if args.follow:
        plan["follow"] = {"path": json.loads(args.follow.read_text()), "lanes": args.lanes}
    return plan


def setup_user(args, user):
    shutil.rmtree(user, ignore_errors=True)
    core = f"SerialPort1 = 11\nBBA_TAPSERVER_DESTINATION = {args.out / 'none.sock'}\n" if args.bba else ""
    if args.disc:
        empty = args.empty_drive or args.insert_disc is not None
        core += (f"DefaultISO = {args.disc}\n" if not empty else "") + f"FallbackRegion = {USA}\n"
    core += "SlotA = 255\n" if args.no_card_a else ""
    dolphin.user_folder(user, args.players, args.music, every_frame=bool(args.select_frames),
                            game_ini=root / "dolphin/GM4EJ8.ini", core=core, sd=args.custom_card,
                            wii_sd=args.wii_sd)
    (user / "Config" / "GFX.ini").write_text(f"[Settings]\nInternalResolution = {args.scale}\n")
    dolphin.memory_card(args.card, user, args.disc or args.iso, MAKER)


def track_file(args):
    """The track file Dolphin's log names when the race loads, not the title demo's."""
    page = args.course[0] if args.course else args.page
    if args.custom is not None or page != "@":
        return r"never, as it comes out of a ZIP"
    return rf"Course/{COURSES[int(args.course[1:]) - 1 if args.course else 4 * args.cup]}\w*\.arc"


def run(args, plan, user, shots, last_shot):
    """Runs Dolphin until the drive is over or it crashes; returns the load time, the crash, the race and its free
    heap at the end and lowest."""
    log, script_log = user / "Logs" / "dolphin.log", args.out / "script.log"
    script_log.unlink(missing_ok=True)
    loaded, crash, setup, free, lowest, first = None, None, None, None, None, None
    track = track_file(args)
    fields = CUP_FIELDS if args.whole_cup else plan["drive"] + 60 * (args.drive + LOAD_MARGIN)
    process = dolphin.start(user, args.iso, Path(__file__).with_name("dolphin_script.py"), args.out / "plan.json",
                                script_log, shots if shots.exists() else None)
    heart = dolphin.Heartbeat(script_log)
    try:
        while heart.field is None or heart.field < fields:
            time.sleep(2)
            text = log.read_text(errors="replace") if log.exists() else ""
            script = script_log.read_text() if script_log.exists() else ""
            races = re.findall(r"race (-?\d+) (-?\d+) (-?\d+) (-?\d+) free (-?\d+)\n", script)
            # Dolphin's log doesn't name a course from a ZIP or from a disc image on a card, so use the game's
            # custom_course line or the race
            custom = re.search(r"^custom [1-9]", script, re.M)
            if loaded is None and (re.search(track, text) or (races and (args.empty_drive or custom))):
                loaded, first = time.time(), len(races)
            crash = dolphin.stopped([process], [log])
            if crash:
                break
            if args.menus and last_shot.exists():
                time.sleep(1)   # until it's written
                break
            if heart.stuck():
                crash = "the script stopped writing"
                break
            if args.whole_cup:
                # Done once a menu follows the award ceremony (AWARD_DEMO)
                text = script_log.read_text() if script_log.exists() else ""
                award = text.find("race 8 ")
                if award >= 0 and re.search(r"^scene (?!00000000)", text[award:], re.M):
                    setup = (8, 0, 0, 0)
                    break
                continue
            if loaded and len(races) > first:
                setup, free = tuple(map(int, races[-1][:4])), int(races[-1][4])
                lowest = min(int(race[4]) for race in races[first:])
                done = final_lap_seconds(script) >= FINAL_LAP if args.final_lap else len(races) - first >= args.drive
                if done:
                    break
    finally:
        process.kill()
        process.wait()
    return loaded, crash, setup, free, lowest


def final_lap_seconds(log):
    """How many seconds the first kart has been in its final lap."""
    return sum(int(lap) == int(laps) - 1 for lap, laps in re.findall(r"^lap (-?\d+) of (\d+)$", log, re.M))


def expected_race(args):
    players = args.players
    # With three players the fourth screen watches kart 0 (RaceInfo::mIsDemoKart)
    screens = 4 if players == 3 else players
    if not args.course:
        return (2, 8, players, screens)
    if args.time_trial:
        return (1, 4, 4, 1)     # the ghosts have karts and count as players
    # As in cpus.c
    stage = int(args.course[1:]) > RACE_COURSES
    cpus = int(dict(args.poke).get("rule_battle_cpus" if stage else "rule_vs_cpus", "0"))
    if players == 1:
        cpus = cpus or 7
    return (BATTLE_MODES[BATTLES.index(args.battle)] if stage else 3, min(players + cpus, 8), players, screens)


def lowest(name, log):
    return min(map(int, re.findall(rf"^{name} (-?\d+)\n", log, re.M)))


def rules_wrong(log):
    watched = dict(re.findall(r"watch (\w+) (\S+)\n", log))
    wrong = [f"{name} {watched.get(name)} (expected {value})" for name, value in EXPECTED.items()
             if name not in watched or abs(float(watched[name]) - value) > 1e-6]
    drivers = re.findall(r"drivers (-?\d+) (-?\d+)\n", log)
    # One step forward turns duplicate characters off if a new save has it on
    if EXPECTED["setting_duplicate_characters"] and (not drivers or drivers[-1][0] != drivers[-1][1]):
        wrong.append(f"the first kart has {drivers[-1] if drivers else None}, not one character twice")
    return wrong


def wav(path):
    with wave.open(str(path), "rb") as f:
        samples = np.frombuffer(f.readframes(f.getnframes()), "<i2").reshape(-1, f.getnchannels())
        return samples.mean(1), f.getframerate()


def music_score(dump, ast):
    """The song's best match with three 10 second stretches near the end of the dump; effects can drown out one."""
    played, rate = wav(dump)
    # A DOL's dumps say 32000 Hz, but the DSP runs at DSP_RATE as with a disc
    rate = DSP_RATE if rate == 32000 else rate
    info = stream.info(ast)
    with tempfile.TemporaryDirectory(prefix="music_") as tmp:
        stream.to_wav(ast, Path(tmp) / "music.wav")
        song, song_rate = wav(Path(tmp) / "music.wav")
    # So the match can span the loop point
    song = song[:info.loop_end]
    song = np.concatenate([song, song[info.loop_start:]])
    song = np.interp(np.arange(round(len(song) * rate / song_rate)) * song_rate / rate, np.arange(len(song)), song)
    energy = np.cumsum(np.concatenate([[0], song ** 2]))
    best = 0.0
    for end in (2, 12, 22):
        part = played[-(end + 10) * rate:-end * rate]
        size = 1 << (len(part) + len(song)).bit_length()
        correlation = np.fft.irfft(np.fft.rfft(song, size) * np.conj(np.fft.rfft(part, size)), size)
        correlation = correlation[:len(song) - len(part)]
        window = np.sqrt(energy[len(part):len(part) + len(correlation)] - energy[:len(correlation)])
        best = max(best, (correlation / np.maximum(window * np.sqrt((part ** 2).sum()), 1e-9)).max())
    return best


def main():
    args = parse_args()
    if args.cpu_drives and args.course and int(args.course[1:]) > RACE_COURSES:
        sys.exit("--cpu-drives is for tracks: the game has no AI for a battle")
    addresses = json.loads(args.symbols.read_text())
    args.out.mkdir(parents=True, exist_ok=True)
    user = args.out / "user"
    setup_user(args, user)
    plan = make_plan(args, addresses)
    (args.out / "plan.json").write_text(json.dumps(plan))
    shots = args.out / "shots"
    shutil.rmtree(shots, ignore_errors=True)
    shooting = args.record or args.shots or args.menus or args.race_shots or args.select_frames or args.whole_cup
    if shooting or args.dump:
        shots.mkdir()
    # With --menus the run ends with the screenshot after the last press
    last = len(plan["presses"]) - 1
    last_at, last_buttons = plan["presses"][last][0] + AFTER_SHOT, "+".join(plan["presses"][last][2])
    last_shot = shots / f"{last:02d}_{last_at}_after_{last_buttons}.ppm"

    started = time.time()
    loaded, crash, setup, free, lowest_free = run(args, plan, user, shots, last_shot)
    if shooting:
        dolphin.pngs(shots)
    if args.menus and not crash:
        if not list(shots.glob(last_shot.stem + ".*")):
            sys.exit("the menus didn't get to the last press in time")
        if not args.keep_user:
            shutil.rmtree(user, ignore_errors=True)
        print(f"no crash in the menus, after {time.time() - started:.0f} seconds")
        return
    if loaded is None:
        sys.exit(f"the course didn't load (log: {user / 'Logs' / 'dolphin.log'})")
    if crash:
        sys.exit("crash: " + crash.split(": ", 1)[-1])
    if args.whole_cup:
        if setup != (8, 0, 0, 0):
            sys.exit("the award ceremony didn't come, or no menu after it")
        shutil.rmtree(user, ignore_errors=True)
        print(f"no crash, a whole cup and the award ceremony, after {time.time() - started:.0f} seconds")
        return
    expected = expected_race(args)
    if setup != expected:
        sys.exit(f"not race {expected} but {setup} (mode, karts, players, screens); check the menus with --record")

    log = (args.out / "script.log").read_text()
    menu, keep = lowest("menu free", log), lowest("keep free", log)
    aram, aram_largest = lowest("aram free", log), lowest("aram largest", log)
    spare, menu_spare = lowest("app largest", log), lowest("menu app largest", log)
    if lowest_free < 0 or menu < 0 or spare < 0 or menu_spare < 0:
        sys.exit("the list of free blocks in the race heap, the menu or the app heap is broken")
    # A BBA would take its room from the App heap
    if menu_spare < (0 if args.bba else BBA_HEAP):
        sys.exit(f"only {menu_spare:,} bytes beside the menu heap: with a BBA ({BBA_HEAP:,}) the game crashes at boot")
    if args.rules:
        wrong = rules_wrong(log)
        if wrong:
            sys.exit("rules not picked up: " + ", ".join(wrong) + "; check the menu with --record")
    if args.final_lap and final_lap_seconds(log) < FINAL_LAP:
        sys.exit("the final lap didn't come; check the drive with --race-shots")
    if args.music:
        # A DOL's run has a dump per DSP start; the game's is the biggest
        dumps = list((user / "Dump" / "Audio").glob("*dspdump*.wav"))
        if not dumps:
            sys.exit("Dolphin wrote no audio dump, so the music can't be checked")
        dump = max(dumps, key=lambda path: path.stat().st_size)
        songs = [args.music / "lap_music_fast.ast"] if args.final_lap else args.music.glob("lap_music_*.ast")
        score = max(music_score(dump, ast) for ast in songs)
        if score < MUSIC_SCORE:
            sys.exit(f"the music of the course doesn't play (correlation {score:.2f}, expected about 0.45)")
    if not args.keep_user:
        shutil.rmtree(user, ignore_errors=True)
    print(f"no crash, after {time.time() - started:.0f} seconds"
          + (f", {len(RULES)} rules and {len(SETTINGS)} settings picked up" if args.rules else "")
          + (f", the music plays ({score:.2f})" if args.music else "")
          + (f", free in the race heap: {free:,} bytes (lowest {lowest_free:,}), in the menu at least {menu:,}, and "
             f"beside the race heap at least {spare:,} in one block, beside the menu {menu_spare:,}, in the keep heap "
             f"{keep:,}, in ARAM at least {aram:,} ({aram_largest:,} in one block)" if args.mem else ""))


if __name__ == "__main__":
    main()
