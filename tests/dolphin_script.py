"""Runs inside the scripting Dolphin, started by dolphin_test.py or lan_test.py. Presses the buttons of TEST_PLAN and
logs the race and the free heap to TEST_LOG every second. Both scripts parse the log lines by their first word.
"""
import json
import math
import os
import sys
from dolphin import controller, emulation, event, memory

sys.path.insert(0, os.environ["GECKOKIT_IN_DOLPHIN"])  # Felk's Python ignores PYTHONPATH
from in_dolphin import heartbeat, logged, pad, save_shot, waiting  # noqa: E402

# USA addresses
RACE_MGR = 0x803CB7E8      # RaceMgr::sRaceManager
SEQUENCE_APP = 0x803CBE20  # SequenceApp::mspSequenceApp
APP_HEAP = 0x803CBD74      # System::mspAppHeap
KEEP_HEAP = 0x803CBD28     # ResMgr::mspKeepHeap
ARAM_BLOCKS = 0x803A4B0C   # JKRAramHeap::sAramList: its first link, last link and count
SEQUENCE_INFO = 0x803B0F34   # gSequenceInfo
GAME_RACE_INFO = 0x803B145C  # gRaceInfo
GPA_KART_PAD = 0x80352808  # gpaKartPad
NET_GAME_MGR = 0x803CBE18  # NetGameMgr
IP_ADDRESS = 0x8036FCE4     # from DHCP (IPGetAddr)
IP_ALIAS = 0x8036FCF4       # from AutoIP (IPGetAlias)
KART_CTRL = 0x803CC588     # KartCtrl
NET_GATE_APP = 0x803CBE28  # NetGateApp::mspNetGateApp
JAUDIO = 0x803B06D4        # sJAudio, the GameAudio::Main
LAN_MUSIC = 0x01000001     # LAN Entry's music, which lan.c also plays on the character select
SCENE_TITLE_DTOR = 0x8012D810  # SceneTitle::~SceneTitle
KART_POSITION = 0x23C      # KartBody: x, y and z
KART_AHEAD = 0x1A0         # KartBody: the kart's matrix
KART_SPEED = 0x444         # KartBody: speed, times 2.16 is km/h
HOLD = 6                   # fields a press is held
HOLD_MOST = 3600           # most fields the plan waits at a hold
STEP_SHOT = 150            # fields from a sequence step to its screenshot

plan = json.load(open(os.environ["TEST_PLAN"]))
log = open(os.environ["TEST_LOG"], "w", buffering=1)
shots = os.environ.get("TEST_SHOTS")
after = plan.get("after", 150)      # fields from a press to its screenshot
moments = {}                        # {field: name of the screenshot taken then}
for k, (at, ports, buttons) in enumerate(plan["presses"] if plan.get("press_shots", True) else []):
    moments[at - 3] = f"{k:02d}_{at}_before_{'+'.join(buttons)}"
    moments[at + after] = f"{k:02d}_{at + after}_after_{'+'.join(buttons)}"
for at, name in plan.get("shots", []):
    moments[at] = name

field, wanted = 0, None
frames = 0                          # keeps counting during a hold, unlike field
# [field, probe, fields, press]: wait before field until probe is true for fields, pressing press every second
holds = plan.get("holds", [])
hold_index, held, true_since = 0, 0, None
title_seen = False
poked = set()
traced = {}
last_frame = None
seq_index, seq_ready_at = 0, None


def pointer(address):
    value = memory.read_u32(address)
    return value if 0x80000000 <= value < 0x81800000 else None


def read(kind, address):
    return getattr(memory, "read_" + kind)(address)


def kart_body(kart):
    ctrl = pointer(KART_CTRL)
    return pointer(ctrl + 0xA0 + 4 * kart) if ctrl else None


def free_blocks(heap):
    """The sizes of the free blocks in a JKRExpHeap, None if the list is broken."""
    block, sizes = pointer(heap + 0x78), []
    for _ in range(10000):              # a broken list can go round in circles
        if not block:
            return sizes
        sizes.append(memory.read_u32(block + 4))
        block = pointer(block + 0xC)
    return None


def free_bytes(heap):
    sizes = free_blocks(heap)
    return -1 if sizes is None else sum(sizes)


def app_largest():
    heap = pointer(APP_HEAP)
    sizes = free_blocks(heap) if heap else None
    return -1 if sizes is None else max(sizes, default=0)


def aram_free():
    """The ARAM heap's free bytes after each of its blocks (JKRAramBlock::mFreeSize), or None if the list is broken."""
    sizes, link = [], pointer(ARAM_BLOCKS)
    for _ in range(memory.read_u32(ARAM_BLOCKS + 8)):
        block = pointer(link) if link else None
        if not block:
            return None
        sizes.append(memory.read_u32(block + 0x1C))
        link = pointer(link + 0xC)
    return sizes


def scene_dtor():
    """The current scene's destructor, to identify its class, or None between scenes."""
    app = pointer(SEQUENCE_APP)
    scene = pointer(app + 0xC) if app else None
    vtable = pointer(scene + 8) if scene else None
    return pointer(vtable + 8) if vtable else None


def title_state():
    """SceneTitle's state (1 PRESS START, 4 the title menu), -1 in another scene."""
    app = pointer(SEQUENCE_APP)
    scene = pointer(app + 0xC) if app else None
    vtable = pointer(scene + 8) if scene else None
    if vtable and memory.read_u32(vtable + 8) == SCENE_TITLE_DTOR:
        return memory.read_s32(scene + 0x15C)
    return -1


def lan_screen(offset):
    app = pointer(NET_GATE_APP)
    screen = pointer(app + offset) if app else None
    return memory.read_s32(screen) if screen else -1


def probe(name, race_frame):
    if name == "title_press_start":
        return title_state() == 1
    if name == "title_menu":
        return title_state() == 4
    if name == "title_started":         # START accepted, which the title delays while it loads
        return title_state() >= 3 or scene_dtor() not in (None, SCENE_TITLE_DTOR)
    if name == "lan_linked":
        net = pointer(NET_GAME_MGR)
        return bool(net) and memory.read_u8(net + 0xA99) >= 1
    if name == "lan_title":
        return lan_screen(0x24) == 1
    if name == "select_mode":
        return lan_screen(0x20) == 2
    if name == "entry_waiting":
        return lan_screen(0x28) == 1
    if name == "entry_all":
        app = pointer(NET_GATE_APP)
        entry = pointer(app + 0x28) if app else None
        return bool(entry) and memory.read_s32(entry) == 1 and memory.read_u8(entry + 0x14) == 3
    if name == "entry_done":
        return lan_screen(0x28) == 2
    if name == "lan_music":
        sequence = pointer(JAUDIO + 0x6C)
        return bool(sequence) and memory.read_u32(sequence + 0x18) == LAN_MUSIC
    if name == "race":
        return race_frame >= 0
    if name.startswith("scene:"):         # scene:<its destructor>
        return scene_dtor() == int(name[6:], 16)
    if name.startswith("mem:"):          # mem:<address>:<byte>
        _, address, value = name.split(":")
        return memory.read_u8(int(address, 16)) == int(value)
    raise KeyError(name)


def sequence(race_frame, pressed):
    """Runs the plan's "sequence" steps, which wait for a screen instead of counting fields."""
    global seq_index, seq_ready_at, wanted
    steps = plan.get("sequence", [])
    if seq_index >= len(steps):
        return
    step = steps[seq_index]
    if seq_ready_at is None:
        if step.get("wait") is not None and not probe(step["wait"], race_frame):
            return
        seq_ready_at = field
        log.write(f"seq {seq_index} ready at field {field} after {step.get('wait')}\n")
        for address, value in step.get("pokes", []):
            memory.write_u8(address, value)
            log.write(f"poke {address:08X} {value} at field {field}\n")
    start = seq_ready_at + step.get("delay", 0)
    buttons = step.get("press", [])
    port = step.get("port", 0)
    if shots and step.get("shot") and field == start - 2:
        wanted = f"s{seq_index:02d}_{'+'.join(buttons)}_before"
    if shots and step.get("shot") and field == start + STEP_SHOT:
        wanted = f"s{seq_index:02d}_{'+'.join(buttons)}_after"
    if step.get("until"):
        # A press the game isn't ready for is lost, so repeat it
        every = step.get("every", 120)
        if field >= start and (field - start) % every < HOLD:
            pressed[port] += buttons
            if (field - start) % every == 0:
                log.write(f"seq {seq_index} press {'+'.join(buttons)} at field {field}\n")
        if field >= start + HOLD and probe(step["until"], race_frame):
            log.write(f"seq {seq_index} done at field {field}, {step['until']}\n")
            seq_index, seq_ready_at = seq_index + 1, None
        return
    if start <= field < start + HOLD:
        pressed[port] += buttons
    if field >= start + (STEP_SHOT if step.get("shot") else HOLD):
        seq_index, seq_ready_at = seq_index + 1, None


def race():
    """The race setup, the free race heap and the first kart's characters, or None outside a race."""
    manager = pointer(RACE_MGR)
    info, heap = (pointer(manager + 0x38), pointer(manager + 0x28)) if manager else (None, None)
    if not (info and heap):
        return None
    setup = (memory.read_u32(info + 8), memory.read_s16(info + 0x1C), memory.read_s16(info + 0x1E),
             memory.read_s16(info + 0x20))
    drivers = [pointer(info + 0x30 + offset) for offset in (8, 0x10)]
    return setup, free_bytes(heap), tuple(memory.read_u16(driver) if driver else -1 for driver in drivers)


def steer(pressed):
    """Drives the players' karts along the plan's "follow" path, for screenshots."""
    follow = plan.get("follow")
    if not follow or not pointer(KART_CTRL):
        return
    path = follow["path"]
    look = follow.get("look", 6)        # path points ahead
    for port, lane in enumerate(follow["lanes"][:plan["players"]]):
        body = kart_body(port)
        if not body:
            continue
        x, z = memory.read_f32(body + KART_POSITION), memory.read_f32(body + KART_POSITION + 8)
        ahead_x, ahead_z = memory.read_f32(body + KART_AHEAD + 8), memory.read_f32(body + KART_AHEAD + 0x28)
        nearest = min(range(len(path)), key=lambda k: (path[k][0] - x) ** 2 + (path[k][1] - z) ** 2)
        goal, beyond = path[(nearest + look) % len(path)], path[(nearest + look + 1) % len(path)]
        along = math.atan2(beyond[1] - goal[1], beyond[0] - goal[0])
        goal_x, goal_z = goal[0] - lane * math.sin(along), goal[1] + lane * math.cos(along)
        off = math.atan2(goal_z - z, goal_x - x) - math.atan2(ahead_z, ahead_x)
        off = (off + math.pi) % (2 * math.pi) - math.pi
        pressed[port].append(f"STICKX={max(-1.0, min(1.0, off * follow.get('gain', 2.5))):f}")


def dumps():
    for at, address, size, name in plan.get("dumps", []):
        if field == at and shots:
            data = b"".join(memory.read_u32(address + i).to_bytes(4, "big") for i in range(0, size, 4))
            with open(os.path.join(shots, name + ".bin"), "wb") as f:
                f.write(data)
            log.write(f"dump {name} at {address:08X} field {field}\n")


def log_second():
    found = race()
    if found:
        (mode, karts, players, screens), free, drivers = found
        log.write(f"race {mode} {karts} {players} {screens} free {free}\n")
        log.write(f"drivers {drivers[0]} {drivers[1]}\n")
        # The first kart's KartChecker::mLap and mMaxLap
        checker = pointer(pointer(RACE_MGR) + 0x48)
        if checker:
            log.write(f"lap {memory.read_s32(checker + 0x2C)} of {memory.read_s32(checker + 0x0C)}\n")
        if plan.get("custom_course"):
            log.write(f"custom {memory.read_s32(plan['custom_course'])}\n")
        log.write(f"app largest {app_largest()}\n")
    for name, (address, kind) in plan.get("watch", {}).items():
        log.write(f"watch {name} {read(kind, address)!r}\n")
    app = pointer(SEQUENCE_APP)
    heap = pointer(app + 4) if app else None
    if heap:
        log.write(f"menu free {free_bytes(heap)}\n")
        log.write(f"menu app largest {app_largest()}\n")
    keep = pointer(KEEP_HEAP)
    if keep:
        log.write(f"keep free {memory.read_u32(keep + 0x6C)}\n")
    aram = aram_free()
    if aram != []:
        log.write(f"aram free {sum(aram) if aram is not None else -1}\n")
        log.write(f"aram largest {max(aram) if aram is not None else -1}\n")


def log_positions(frame, info):
    parts = []
    for kart in range(memory.read_s16(info + 0x1C)):
        body = kart_body(kart)
        if body:
            x, y, z = (memory.read_f32(body + KART_POSITION + offset) for offset in (0, 4, 8))
            parts.append(f"{x:.2f},{y:.2f},{z:.2f}@{2.16 * memory.read_f32(body + KART_SPEED):.1f}")
    log.write(f"pos {frame} field {field} level {memory.read_s32(info + 0x10)} {' '.join(parts)}\n")


last_scene = None
last_dtor = None
taken_pads = {}             # pads "CPU" took away


def kart_at_goal(manager, kart):
    """KartChecker::mRaceEnd"""
    checker = pointer(manager + 0x48 + 4 * kart) if manager else None
    return bool(checker and memory.read_u8(checker + 0x29))


def log_scene():
    global last_scene
    app = pointer(SEQUENCE_APP)
    scene = pointer(app + 0xC) if app else None
    vtable = pointer(scene + 8) if scene else None
    if vtable != last_scene:
        last_scene = vtable
        log.write(f"scene {vtable or 0:08X} field {field} app largest {app_largest()}\n")
        # SequenceInfo::mRankPoint and the standings
        points = [memory.read_s32(SEQUENCE_INFO + 0x298 + 4 * kart) for kart in range(8)]
        standings = [memory.read_s32(SEQUENCE_INFO + 0x2D8 + 4 * place) for place in range(8)]
        # gp_players in src/grand_prix.c
        pads = [memory.read_u32(plan["gp_players"] + 0x1C * player + 0x18) for player in range(4)]
        log.write(f"gp points {' '.join(map(str, points))} standings {' '.join(map(str, standings))} "
                  f"pads {' '.join(f'{pad:08X}' for pad in pads)}\n")


def in_race():
    """The race frame, -1 outside a race."""
    global last_frame
    manager = pointer(RACE_MGR)
    info = pointer(manager + 0x38) if manager else None
    checker = pointer(manager + 0x48) if manager else None
    if not (info and checker):
        return -1
    frame = memory.read_s32(checker + 0x7C)
    if frame != last_frame and frame % plan.get("pos_every", 120) == 0 and frame > 0:
        last_frame = frame
        log_positions(frame, info)
    return frame


def log_lan():
    app = pointer(NET_GATE_APP)
    net = pointer(NET_GAME_MGR)
    parts = []
    for offset in (0x20, 0x24, 0x28):
        screen = pointer(app + offset) if app else None
        parts.append(f"{screen!r}:{memory.read_s32(screen) if screen else None!r}")
    pad0 = pointer(GPA_KART_PAD)
    repeat = [f"{memory.read_u32(pad0 + k):08X}" for k in (0x3C, 0x40, 0x44)] if pad0 else []
    state = memory.read_s32(app + 0xC) if app else None
    others = memory.read_u8(net + 0xA99) if net else None
    link = memory.read_s32(net + 0x96C) if net else None
    address = "/".join(".".join(str(memory.read_u8(at + k)) for k in range(4)) for at in (IP_ADDRESS, IP_ALIAS))
    log.write(f"lan app={app!r} state={state!r} screens {' '.join(parts)} net={net!r} others={others!r} "
              f"link={link!r} address={address} pad0 repeat mask/delay/rate {' '.join(repeat)}\n")


def hold_step():
    """The button to press while waiting at the next hold (for a screen a DOL or a slow card reaches later than the
    ISO), "" when waiting without a press, None when not waiting."""
    global hold_index, held, true_since, wanted
    if hold_index >= len(holds):
        return None
    at, name, fields, *press = holds[hold_index]
    true_since = (true_since if true_since is not None else frames) if probe(name, -1) else None
    if field + 1 < at:
        return None
    if (true_since is not None and frames - true_since >= fields) or held >= HOLD_MOST:
        log.write(f"hold {hold_index} {name} waited {held} at field {field}\n")
        hold_index, held, true_since = hold_index + 1, 0, None
        return None
    held += 1
    if shots and held % 600 == 1:
        wanted = f"hold{hold_index}_{held:04d}"
    return press[0] if press and held % 60 < HOLD else ""


def advance():
    global field, wanted, title_seen, last_dtor, frames, hold_index, held, true_since
    frames += 1
    if frames == plan.get("insert_disc", [0])[0]:
        emulation.change_disc(plan["insert_disc"][1])
        log.write(f"disc in at frame {frames}\n")
    hold_press = hold_step()
    if hold_press is None:
        field += 1
    else:
        waiting(log, frames)
    # Plans are timed from when the ISO reaches the title; a DOL gets there earlier or later
    if not title_seen and title_state() == 1:
        title_seen = True
        log.write(f"title at field {field}\n")
        field = plan.get("title_at", field)
        hold_index, held, true_since = 0, 0, None   # every hold is after the title
    heartbeat(log, field)
    dumps()
    for name, (address, kind) in plan.get("trace", {}).items():
        value = read(kind, address)
        if traced.get(name) != value:
            traced[name] = value
            log.write(f"trace {name} {value!r} field {field}\n")
    if field % 60 == 0:
        log_second()
    race_frame = in_race()
    if shots:
        for at, name in plan.get("race_shots", []):
            if at == race_frame:
                wanted = name
    for i, (at, address, value) in enumerate(plan.get("pokes", [])):
        if at <= field and i not in poked:
            poked.add(i)
            memory.write_u8(address, value)
    # The first kart, or with "whole_cup" every player's kart, drives itself
    CPU = field >= plan.get("CPU", field + 1)
    # Not in the award ceremony, which needs the players' pads
    manager = pointer(RACE_MGR)
    info = pointer(manager + 0x38) if manager else None
    grand_prix = info and memory.read_u32(info + 8) == 2
    # A kart gets its pads back at its goal, or the Grand Prix doesn't count it as a player's
    driven = [kart for kart in range(plan["players"] if plan.get("whole_cup") else 1)
              if not (plan.get("whole_cup") and kart_at_goal(manager, kart))]
    pads = [GAME_RACE_INFO + 0x18 * kart + offset for kart in driven for offset in (0x34, 0x3C)]
    if plan.get("whole_cup") and shots and info and memory.read_u32(info + 8) == 8 and field % 300 == 0:
        wanted = f"award{field:06d}"
    if plan.get("whole_cup") and shots and grand_prix and kart_at_goal(manager, 0) and field % 120 == 0:
        wanted = f"goal{field:06d}"
    # The plan's "leader" kart wins the Grand Prix
    if grand_prix and plan.get("leader") is not None:
        memory.write_u32(SEQUENCE_INFO + 0x298 + 4 * plan["leader"], max(90, memory.read_u32(
            SEQUENCE_INFO + 0x298 + 4 * plan["leader"])))
    if CPU and (grand_prix or not plan.get("whole_cup")):
        for address in pads:
            taken_pads.setdefault(address, memory.read_u32(address))
            memory.write_u32(address, 0)
        for address in [address for address in taken_pads if address not in pads]:
            memory.write_u32(address, taken_pads.pop(address))
    elif taken_pads:
        # The ceremony builds its race from these
        for address, value in taken_pads.items():
            memory.write_u32(address, value)
        taken_pads.clear()
    if plan.get("whole_cup") and field % 60 == 0:
        log_scene()
    dtor = (scene_dtor(), title_state())
    if dtor != last_dtor:
        last_dtor = dtor
        log.write(f"screen {dtor[0] or 0:08X} title {dtor[1]} field {field} frame {frames}\n")
    wanted = moments.get(field, wanted) if shots else None
    pressed = [[] for _ in range(4)]
    if hold_press:
        pressed[0].append(hold_press)
    for at, ports, buttons in plan["presses"]:
        if at <= field < at + HOLD:
            for port in ports:
                pressed[port] += buttons
    if plan.get("debug_lan") and field % 60 == 0:
        log_lan()
    if shots and plan.get("shots_every") and field % plan["shots_every"] == 0 and pointer(NET_GATE_APP):
        wanted = f"lan{field:05d}"
    sequence(race_frame, pressed)
    for start, end, ports, buttons in plan.get("race_holds", []):
        if start <= race_frame < end:
            for port in ports:
                pressed[port] += buttons
    # Through the results and the award ceremony
    if plan.get("whole_cup") and CPU and field % 30 < HOLD:
        for port in range(plan["players"]):
            pressed[port].append("A")
    # START ends the name entry of a new Grand Prix record
    if plan.get("whole_cup") and info and memory.read_u32(info + 8) == 8 and 15 <= field % 30 < 15 + HOLD:
        for port in range(plan["players"]):
            pressed[port].append("START")
    if plan["drive"] <= field < plan.get("gas_until", field + 1):
        if plan.get("gas", True):
            for port in range(1 if CPU else 0, plan["players"]):
                pressed[port].append("A")
        steer(pressed)
    for port in range(4):
        controller.set_gc_buttons(port, pad(pressed[port]))


def drawn(width, height, data):
    global wanted
    if wanted:
        save_shot(os.path.join(shots, wanted + ".ppm"), width, height, data)
        wanted = None


event.on_frameadvance(logged(advance, log, lambda: field))
if shots:
    event.on_framedrawn(drawn)
