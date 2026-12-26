"""Prints a dump of the ways.c map, with every cell's height as a digit, # for a wall and . for no ground, and its area.

Run: botmap.py <bot_map.bin>, from a battle 10 seconds into the drive:
  dolphin_test.py <card> <iso> <out> --course D19 --players 1 --dump 10:bot_map:89668   (MAP_SIZE)
"""
import struct
import sys
from pathlib import Path

CELLS = 6400
LAYERS = 2                              # the top layer and what lies under it
NODES = LAYERS * CELLS
HEADER = 68                             # of Map in ways.c
MAP_SIZE = HEADER + 7 * NODES           # sizeof(Map): height (2 bytes), slope (2), ways, under and cost per node
NONE, WALLED = -32768, -32767           # NAV_NONE and NAV_WALLED
STEPS = [(1, 0), (-1, 0), (0, 1), (0, -1), (1, 1), (-1, -1), (1, -1), (-1, 1)]


def areas(open_nodes, ways, step_to):
    area = [-1] * NODES
    count = 0
    for start in open_nodes:
        if area[start] >= 0:
            continue
        area[start], stack = count, [start]
        while stack:
            i = stack.pop()
            for way in range(8):
                if ways[i] >> way & 1:
                    j = step_to(i, way)
                    if j >= 0 and area[j] < 0:
                        area[j] = count
                        stack.append(j)
        count += 1
    return area, count


def show(dump):
    data = dump.read_bytes()
    x, z, cell, top = struct.unpack(">4f", data[0:16])
    width, depth, built, linked = struct.unpack(">4h", data[16:24])
    height = struct.unpack(f">{NODES}h", data[HEADER:HEADER + 2 * NODES])
    ways = data[HEADER + 4 * NODES:HEADER + 5 * NODES]
    cost = data[HEADER + 6 * NODES:HEADER + 7 * NODES]
    print(f"map {width} x {depth} cells of {cell:.0f} at {x:.0f} {z:.0f}, top {top:.0f}, built {built} linked {linked}")
    cells = width * depth
    open_nodes = [n for n in range(NODES) if n % CELLS < cells and cost[n]]
    low = min(height[n] for n in open_nodes)

    def step_to(node, way):
        """ways.c step_to"""
        sx, sz = STEPS[way]
        c = node % CELLS
        col, row = c % width + sx, c // width + sz
        if not (0 <= col < width and 0 <= row < depth):
            return -1
        to = row * width + col
        best = -1
        for layer in range(LAYERS):
            n = layer * CELLS + to
            if height[n] > WALLED and (best < 0 or abs(height[n] - height[node]) < abs(height[best] - height[node])):
                best = n
        return best

    area, count = areas(open_nodes, ways, step_to)
    sizes = {}
    for k in area:
        if k >= 0:
            sizes[k] = sizes.get(k, 0) + 1
    order = sorted(sizes.items(), key=lambda kv: -kv[1])
    letters = {k: "ABCDEFGHIJKLMNOP"[j] if j < 16 else "x" for j, (k, _) in enumerate(order)}
    print("areas (nodes):", [size for _, size in order[:12]], "of", count)
    for k, size in order[:8]:
        heights = [height[i] for i in range(NODES) if area[i] == k]
        print(f"  {letters[k]} {size} nodes, height {min(heights)} to {max(heights)}")
    for layer in range(LAYERS):
        heights = height[layer * CELLS:layer * CELLS + cells]
        print(f"layer {layer}: walled {heights.count(WALLED)}, no ground {heights.count(NONE)}, "
              f"open {sum(1 for h in heights if h > WALLED)}")

    def drawn(i, ground):
        return "." if height[i] == NONE else "#" if height[i] == WALLED else ground(i)

    for layer in range(LAYERS):
        print("layer", layer)
        for row in range(depth):
            nodes = range(layer * CELLS + row * width, layer * CELLS + row * width + width)
            print("".join(drawn(i, lambda i: f"{max(0, min(15, (height[i] - low) // 100)):x}") for i in nodes),
                  "".join(drawn(i, lambda i: letters[area[i]]) for i in nodes))


if __name__ == "__main__":
    show(Path(sys.argv[1]))
