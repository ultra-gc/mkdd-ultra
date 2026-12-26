"""How long and how hard a race course is, from the BOL and the collision in its arc, for the race length and
difficulty in the course list. "The list of courses" in docs/screens.md explains the weights."""
import math
import struct
from collections import Counter, namedtuple

import numpy as np

from geckokit.disc.rarc import Archive

Stats = namedtuple("Stats", "lap laps fall sharp width slope hazards")
DEADLY = {0x05, 0x0A, 0x0E, 0x0F, 0x10, 0x11}          # surface kinds, the high byte of a triangle's type
WALLS = {0x02, 0x06, 0x12}
OFF_ROAD = {0x00, 0x03, 0x0C, 0x13}
HAZARDS = {3402, 3410, 3411, 3412, 3414, 3415, 3704, 3705, 3706, 3711, 3712, 3713, 4001, 4002, 4003, 4005, 4006, 4008,
           4009, 4201, 4203, 4206, 4502, 4503, 4510, 4511, 4513, 4514, 4515, 4517, 4518, 4519, 4520, 4701, 4703, 4704,
           4705, 4706, 4707, 5001, 5003, 5005, 5006, 5007, 5008, 5101, 5102, 5103, 5104}  # objects that get in the way
SPOT = 1000.0                                          # along the CPU route, between spots where the road is measured
LOOK = 400.0                                           # step of a look sideways from a spot
FAR = 12000.0                                          # how far a look goes at most
HAZARD_NEAR = 4000.0                                   # how near the route a hazard counts
ARC = 8                                                # a bend is measured over twice this many steps
ARC_STEP = 250.0
SHARP = 4000.0                                         # a bend with a smaller radius is sharp
CEILING = 800.0                                        # how far above the route a road still counts as the route's
DROP = 1500.0                                          # how far below the road the ground must be to count as a fall
MARGIN = 300.0                                         # around a look, for the triangles it can hit
EYE = 200.0                                            # above the road, where a look sideways starts
DIRECTION = 300.0                                      # before and after a point, for its direction
FATAL_SHARE = .2                                       # a deadly surface under this share of the route counts as safe
WEIGHTS = {"fall": .35, "sharp": .2, "width": -.15, "slope": .15, "hazards": .15}


def bol_and_collision(file):
    arc = Archive.from_bytes(file)
    return tuple(next(data for name, data in arc.root.files.items() if name.endswith(end)).getvalue()
                 for end in (".bol", ".bco"))


def first_way(bol):
    """The checkpoints from the first group all the way round, taking the first branch where it splits."""
    count, start = struct.unpack_from(">H", bol, 0x1C)[0], struct.unpack_from(">I", bol, 0x48)[0]
    groups = [struct.unpack_from(">H10x4h", bol, start + 20 * i) for i in range(count)]
    at, lines = start + 20 * count, []
    for size, *_ in groups:
        lines.append([struct.unpack_from(">6f", bol, at + 28 * i) for i in range(size)])
        at += 28 * size
    way, group, seen = [], 0, set()
    while group not in seen:
        seen.add(group)
        way += lines[group]
        group = next(link for link in groups[group][1:] if link >= 0)
    return way


def triangles_of(bco):
    """Per triangle, its three corners and its surface kind."""
    triangles, vertices, materials = struct.unpack_from(">III", bco, 0x20)
    count, corners = (vertices - triangles) // 0x24, (materials - vertices) // 12
    points = np.frombuffer(bco, ">f4", corners * 3, vertices).reshape(-1, 3).astype(np.float64)
    read = np.frombuffer(bco, np.dtype([("i", ">i4", 3), ("x", "V10"), ("t", ">u2"), ("y", "V12")]), count, triangles)
    good = ((read["i"] >= 0) & (read["i"] < corners)).all(1)
    index = read["i"][good]
    return points[index[:, 0]], points[index[:, 1]], points[index[:, 2]], read["t"][good] >> 8


def surface_at(x, z, ceiling, tris):
    """Surface kind and height of the top triangle at x, z below ceiling, or None if there's none."""
    a, b, c, kinds = tris
    u, v = b - a, c - a
    area = u[:, 0] * v[:, 2] - u[:, 2] * v[:, 0]
    solid = np.abs(area) > 1e-6
    if not solid.any():
        return None
    px, pz = x - a[:, 0], z - a[:, 2]
    safe = np.where(solid, area, 1)
    s, t = (px * v[:, 2] - pz * v[:, 0]) / safe, (pz * u[:, 0] - px * u[:, 2]) / safe
    heights = a[:, 1] + s * u[:, 1] + t * v[:, 1]
    under = solid & (s >= 0) & (t >= 0) & (s + t <= 1) & (heights <= ceiling)
    if not under.any():
        return None
    top = np.flatnonzero(under)[np.argmax(heights[under])]
    return int(kinds[top]), float(heights[top])


def wall_at(origin, way, tris):
    """Distance from origin to a wall along way, a vector of length FAR."""
    a, b, c, kinds = tris
    walls = np.isin(kinds, list(WALLS))
    if not walls.any():
        return FAR + 1
    u, v = b[walls] - a[walls], c[walls] - a[walls]
    cross = np.cross(np.broadcast_to(way, v.shape), v)
    det = (u * cross).sum(1)
    solid = np.abs(det) > 1e-6
    inverse = np.where(solid, 1 / np.where(solid, det, 1), 0)
    off = origin - a[walls]
    across = np.cross(off, u)
    s = inverse * (off * cross).sum(1)
    t = inverse * (np.broadcast_to(way, across.shape) * across).sum(1)
    hit = inverse * (v * across).sum(1)
    hits = solid & (s >= 0) & (t >= 0) & (s + t <= 1) & (hit > 0) & (hit <= 1)
    return hit[hits].min() * FAR if hits.any() else FAR + 1


def in_box(tris, low, high):
    a, b, c, kinds = tris
    lows = np.minimum(np.minimum(a, b), c)[:, [0, 2]]
    highs = np.maximum(np.maximum(a, b), c)[:, [0, 2]]
    near = ((lows <= high) & (highs >= low)).all(1)
    return a[near], b[near], c[near], kinds[near]


def look_sideways(origin, side, level, fatal, tris):
    """Walks off the road and returns how far it goes and whether what ends it can kill you."""
    wall, ended = wall_at(origin, side * FAR, tris), None
    dist = LOOK
    while dist <= FAR:
        if dist >= wall:
            return (wall, False) if ended is None else (ended, False)
        spot = origin + side * dist
        found = surface_at(spot[0], spot[2], level + CEILING, tris)
        if found is None or found[0] in fatal or found[1] < level - DROP:
            return (dist, True) if ended is None else (ended, False)
        if found[0] in WALLS or found[0] in OFF_ROAD:
            ended = dist if ended is None else ended
            if found[0] in WALLS:
                return ended, False
        dist += LOOK
    return (FAR, False) if ended is None else (ended, False)


def along(route, spacing):
    """Points along a line at a fixed spacing as (x, y, z, x and z of its direction), and its length."""
    length = np.hypot(np.diff(route[:, 0]), np.diff(route[:, 2]))
    total = np.concatenate([[0], np.cumsum(length)])
    at = np.arange(0, total[-1], spacing)

    def at_distance(distance, axis):
        return np.interp(distance, total, route[:, axis])

    points = [at_distance(at, axis) for axis in range(3)]
    directions = [at_distance(at + DIRECTION, axis) - at_distance(at - DIRECTION, axis) for axis in (0, 2)]
    return np.column_stack(points + directions), total[-1]


def route_lines(bol):
    """The CPU route as one line per group, all its points, and whether it's flat (no heights)."""
    count, start = struct.unpack_from(">H", bol, 0x1A)[0], struct.unpack_from(">I", bol, 0x44)[0]
    route = np.array([struct.unpack_from(">3f", bol, start + 32 * i) for i in range(count)])
    in_group = np.array([bol[start + 32 * i + 22] for i in range(count)])
    lines = [route[in_group == group] for group in dict.fromkeys(in_group.tolist())]
    flat = route[:, 1].max() - route[:, 1].min() < 1
    return [line for line in lines if len(line) >= 2], route, flat


def road_under(x, y, z, flat, tris):
    return surface_at(x, z, 1e9 if flat else y + CEILING, tris)


def fatal_surfaces(spots, flat, tris):
    """The deadly surface kinds, minus those the route mostly runs over, like the tide on Peach Beach."""
    seen = Counter()
    for x, y, z, *_ in spots:
        found = road_under(x, y, z, flat, in_box(tris, np.array([x, z]) - MARGIN, np.array([x, z]) + MARGIN))
        seen[found[0] if found else -1] += 1
    return DEADLY - {kind for kind, times in seen.items() if times >= FATAL_SHARE * len(spots)}


def widths_and_falls(spots, flat, fatal, tris):
    """The road's width at every spot, and the share of looks sideways that end in a fall."""
    widths, falls, sides = [], 0, 0
    for x, y, z, dx, dz in spots:
        side = np.array([dz, 0.0, -dx])
        size = np.linalg.norm(side)
        if size < 1:
            continue
        near = in_box(tris, np.array([x, z]) - FAR - MARGIN, np.array([x, z]) + FAR + MARGIN)
        here = road_under(x, y, z, flat, near)
        if here is None or here[0] in fatal or here[0] in WALLS or (not flat and here[1] < y - DROP):
            continue
        reach = 0
        for out in (side / size, -side / size):
            origin = np.array([x, here[1] + EYE, z])
            ends = origin[[0, 2]] + out[[0, 2]] * FAR
            box = in_box(near, np.minimum(origin[[0, 2]], ends) - MARGIN, np.maximum(origin[[0, 2]], ends) + MARGIN)
            far, fall = look_sideways(origin, out, here[1], fatal, box)
            reach += far
            falls += fall
            sides += 1
        widths.append(reach)
    return widths, falls / max(sides, 1)


def bends_and_slopes(lines):
    """The radius of the bends along the route, over twice ARC steps, and how steep every piece of it is."""
    radii, slopes = [], []
    for line in lines:
        line = line[np.concatenate([[True], np.hypot(np.diff(line[:, 0]), np.diff(line[:, 2])) > 1e-3])]
        if len(line) < 2:
            continue
        pieces = np.hypot(np.diff(line[:, 0]), np.diff(line[:, 2]))
        slopes.extend(np.abs(np.diff(line[:, 1])) / np.maximum(pieces, 1))
        points = along(line, ARC_STEP)[0]
        if len(points) > 2 * ARC:
            xs, zs = points[:, 0], points[:, 2]
            ax, az = xs[ARC:-ARC] - xs[:-2 * ARC], zs[ARC:-ARC] - zs[:-2 * ARC]
            bx, bz = xs[2 * ARC:] - xs[ARC:-ARC], zs[2 * ARC:] - zs[ARC:-ARC]
            bend = np.abs(np.arctan2(ax * bz - az * bx, ax * bx + az * bz))
            radii.append(ARC * ARC_STEP / np.maximum(bend, 1e-4))
    return np.concatenate(radii), slopes


def hazards_near(bol, route):
    """The objects that get in the way near the route."""
    objects, at = struct.unpack_from(">H", bol, 0x1E)[0], struct.unpack_from(">I", bol, 0x54)[0]
    hazards = 0
    for i in range(objects):
        x, _, z = struct.unpack_from(">3f", bol, at + 64 * i)
        if struct.unpack_from(">H", bol, at + 64 * i + 36)[0] in HAZARDS:
            hazards += np.hypot(route[:, 0] - x, route[:, 2] - z).min() < HAZARD_NEAR
    return hazards


def stats_of(file):
    bol, bco = bol_and_collision(file)
    way = first_way(bol)
    middles = [((l[0] + l[3]) / 2, (l[1] + l[4]) / 2, (l[2] + l[5]) / 2) for l in way]
    lap = sum(math.dist(a, b) for a, b in zip(middles, middles[1:] + middles[:1]))
    lines, route, flat = route_lines(bol)
    tris = triangles_of(bco)
    spots = np.vstack([along(line, SPOT)[0] for line in lines if along(line, SPOT)[1] >= 1])
    widths, falls = widths_and_falls(spots, flat, fatal_surfaces(spots, flat, tris), tris)
    radii, slopes = bends_and_slopes(lines)
    sharp = float((radii < SHARP).mean())
    return Stats(round(lap), bol[0x18], round(falls, 4), round(sharp, 4), round(float(np.median(widths))),
                 round(float(np.percentile(slopes, 90)), 4), round(float(hazards_near(bol, route)) / (lap / 100000), 3))


def length_limits(pages):
    """The lap length times laps from which a race is medium and from which long, each a third of all races."""
    races = sorted(track[0] * track[1] for page in pages for track in page)
    return races[len(races) // 3], races[len(races) * 2 // 3]


def difficulties(pages):
    """Per page per course 0 to 2 from easy to hard, each a third of all courses, from the weighted ranks in WEIGHTS."""
    stats = [Stats(*track) for page in pages for track in page]
    score = [0.0] * len(stats)
    for field, weight in WEIGHTS.items():
        order = sorted(range(len(stats)), key=lambda i: getattr(stats[i], field) * (1 if weight > 0 else -1))
        for place, i in enumerate(order):
            score[i] += abs(weight) * place / (len(stats) - 1)
    ranked = sorted(score)
    limits = ranked[len(ranked) // 3], ranked[len(ranked) * 2 // 3]
    words = iter(sum(value >= limit for limit in limits) for value in score)
    return [[next(words) for _ in page] for page in pages]
