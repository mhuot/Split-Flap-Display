#!/usr/bin/env python3
"""Check the generated manufacturing files with a separate Gerber reader.

generate.py checks its own design data. This script ignores that data and
reads the zip the way a board house would, using gerbonara, then works out
which pads are joined by copper and compares that with the wiring the board
is meant to have.

    python3 -m venv /tmp/v && /tmp/v/bin/pip install gerbonara
    /tmp/v/bin/python verify.py [end-module-gerbers.zip] [--svg out.svg]
"""

import io
import math
import os
import re
import sys
import warnings
import zipfile

from gerbonara import LayerStack

warnings.simplefilter("ignore")

ZIP = next((a for a in sys.argv[1:] if a.endswith(".zip") and "splitflapv5.1" not in a), "end-module-gerbers.zip")
REFERENCE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "dowjames-v5.1", "splitflapv5.1-pcb.zip")
BOARD = (41.0, 30.0)

# What the board is meant to be, written out by hand and independently of
# generate.py: positions from the top-left corner of face A, Y down.
# The chain connector repeats the v5.1 order: GND, +5V, SCL, SDA at 2.54 mm.
ROWS = {"GND": 16.38, "+5V": 18.92, "SCL": 21.46, "SDA": 24.0}
SOCKET_X, HEADER_X = 9.65, 4.5  # distance of each chain column from the mating edge
EXPECTED = {}
for x in (HEADER_X, SOCKET_X, 22.0):  # header column, socket column, level shifter
    for net, y in ROWS.items():
        EXPECTED[(x, y)] = net
EXPECTED.update({
    (12.9, 21.46): "SCL", (12.9, 13.84): "+5V",  # R1
    (16.1, 24.0): "SDA", (16.1, 13.84): "+5V",  # R2
    (29.0, 18.92): "+5V", (29.0, 13.92): "GND",  # C1
    (37.0, 13.84): "VIN", (37.0, 18.92): "+5V",  # F1
    (31.92, 4.2): "GND", (37.0, 4.2): "VIN",  # J2
})
MIN_CLEARANCE = 0.3
MIN_RING = 0.25

problems = []


def seg_point(p, a, b):
    dx, dy = b[0] - a[0], b[1] - a[1]
    if dx == 0 and dy == 0:
        return math.hypot(p[0] - a[0], p[1] - a[1])
    t = max(0.0, min(1.0, ((p[0] - a[0]) * dx + (p[1] - a[1]) * dy) / (dx * dx + dy * dy)))
    return math.hypot(p[0] - a[0] - t * dx, p[1] - a[1] - t * dy)


def seg_seg(a, b, c, d):
    def orient(p, q, r):
        return (q[0] - p[0]) * (r[1] - p[1]) - (q[1] - p[1]) * (r[0] - p[0])

    if orient(a, b, c) * orient(a, b, d) < 0 and orient(c, d, a) * orient(c, d, b) < 0:
        return 0.0
    return min(seg_point(a, c, d), seg_point(b, c, d), seg_point(c, a, b), seg_point(d, a, b))


def edges(shape):
    kind, data, _ = shape
    if kind == "seg":
        return [data]
    x, y, half = data
    if half == 0:
        return [((x, y), (x, y))]
    c = [(x - half, y - half), (x + half, y - half), (x + half, y + half), (x - half, y + half)]
    return [(c[i], c[(i + 1) % 4]) for i in range(4)]


def distance(s1, s2):
    for a, b in ((s1, s2), (s2, s1)):
        if a[0] == "pad" and a[1][2] > 0:  # square pad: is the other shape's first point inside it?
            x, y, half = a[1]
            px, py = edges(b)[0][0]
            if abs(px - x) <= half and abs(py - y) <= half:
                return -1.0
    return min(seg_seg(p, q, r, s) for p, q in edges(s1) for r, s in edges(s2)) - s1[2] - s2[2]


stack = LayerStack.open(ZIP)
layers = {}
for key in (("top", "copper"), ("bottom", "copper"), ("top", "mask"), ("bottom", "mask"),
            ("top", "silk"), ("bottom", "silk"), ("mechanical", "outline")):
    try:
        layers[key] = stack[key]
    except Exception:
        problems.append("layer %s %s was not recognized in the zip" % key)
if stack.drill_pth is None or stack.drill_npth is None:
    problems.append("plated or unplated drill file was not recognized")

# Board outline: closed, and the expected size. Gerber Y is up; flip it back.
out = layers[("mechanical", "outline")].objects
xs = [v for o in out for v in (o.x1, o.x2)]
ys = [v for o in out for v in (o.y1, o.y2)]
size = (round(max(xs) - min(xs), 3), round(max(ys) - min(ys), 3))
if size != BOARD:
    problems.append("outline is %s, expected %s" % (size, BOARD))
ends = {}
for o in out:
    for p in ((round(o.x1, 3), round(o.y1, 3)), (round(o.x2, 3), round(o.y2, 3))):
        ends[p] = ends.get(p, 0) + 1
if any(n != 2 for n in ends.values()):
    problems.append("outline is not one closed loop")
x0, ytop = min(xs), max(ys)


def to_design(x, y):
    return round(x - x0, 3), round(ytop - y, 3)


def shapes_of(layer):
    result = []
    for o in layer.objects:
        name = type(o).__name__
        if name == "Flash":
            ap = o.aperture
            x, y = to_design(o.x, o.y)
            if type(ap).__name__ == "CircleAperture":
                result.append(("pad", (x, y, 0.0), ap.diameter / 2.0))
            else:
                result.append(("pad", (x, y, ap.w / 2.0), 0.0))
        elif name == "Line":
            result.append(("seg", (to_design(o.x1, o.y1), to_design(o.x2, o.y2)), o.aperture.diameter / 2.0))
        else:
            problems.append("unexpected %s on a copper layer" % name)
    return result


copper = {side: shapes_of(layers[(side, "copper")]) for side in ("top", "bottom")}
drills = [(to_design(o.x, o.y), o.aperture.diameter) for o in stack.drill_pth.objects]
unplated = [(to_design(o.x, o.y), o.aperture.diameter) for o in stack.drill_npth.objects]

# Every plated hole needs a pad on both sides, a wide enough ring and a mask
# opening on both sides; every pad needs a hole.
for (x, y), d in drills:
    for side in ("top", "bottom"):
        hit = [s for s in copper[side] if s[0] == "pad" and abs(s[1][0] - x) < 1e-3 and abs(s[1][1] - y) < 1e-3]
        if not hit:
            problems.append("hole at (%.2f, %.2f) has no %s pad" % (x, y, side))
            continue
        size_ = 2 * (hit[0][1][2] or hit[0][2])
        if (size_ - d) / 2.0 < MIN_RING:
            problems.append("ring at (%.2f, %.2f) on %s is %.3f mm" % (x, y, side, (size_ - d) / 2.0))
        mask = [o for o in layers[(side, "mask")].objects if to_design(o.x, o.y) == (x, y)]
        if not mask:
            problems.append("no %s mask opening at (%.2f, %.2f)" % (side, x, y))
for side in ("top", "bottom"):
    for s in copper[side]:
        if s[0] == "pad" and not any(abs(s[1][0] - x) < 1e-3 and abs(s[1][1] - y) < 1e-3 for (x, y), _ in drills):
            problems.append("%s pad at (%.2f, %.2f) has no hole" % (side, s[1][0], s[1][1]))
if sorted(p for p, _ in drills) != sorted(EXPECTED):
    problems.append("plated hole positions differ from the expected part positions")

# Work out the nets from copper alone: shapes that overlap on a layer are
# joined, and a plated hole joins its two pads.
nodes = [(side, i) for side in ("top", "bottom") for i in range(len(copper[side]))]
parent = {n: n for n in nodes}


def find(n):
    while parent[n] != n:
        parent[n] = parent[parent[n]]
        n = parent[n]
    return n


for side in ("top", "bottom"):
    sh = copper[side]
    for i in range(len(sh)):
        for j in range(i + 1, len(sh)):
            if distance(sh[i], sh[j]) < -0.01:
                parent[find((side, i))] = find((side, j))
pad_node = {}
for side in ("top", "bottom"):
    for i, s in enumerate(copper[side]):
        if s[0] == "pad":
            pad_node.setdefault((s[1][0], s[1][1]), []).append((side, i))
for members in pad_node.values():
    for m in members[1:]:
        parent[find(members[0])] = find(m)

groups = {}
for pos, members in pad_node.items():
    groups.setdefault(find(members[0]), []).append(pos)
found = sorted(sorted(g) for g in groups.values())
wanted = {}
for pos, net in EXPECTED.items():
    wanted.setdefault(net, []).append(pos)
wanted_sets = sorted(sorted(v) for v in wanted.values())
if found != wanted_sets:
    problems.append("copper joins the pads differently from the intended wiring")
    for g in found:
        problems.append("   joined: " + ", ".join("%s@(%.2f,%.2f)" % (EXPECTED.get(p, "?"), p[0], p[1]) for p in g))
if any(find(n) not in groups for n in nodes):
    problems.append("a track is not connected to any pad")

# Smallest gap between copper of different nets, and to holes and the edge.
smallest = 99.0
for side in ("top", "bottom"):
    sh = copper[side]
    for i in range(len(sh)):
        for j in range(i + 1, len(sh)):
            if find((side, i)) != find((side, j)):
                smallest = min(smallest, distance(sh[i], sh[j]))
if smallest < MIN_CLEARANCE:
    problems.append("copper of different nets comes within %.3f mm" % smallest)
hole_gap = 99.0
for (x, y), d in unplated:
    for side in ("top", "bottom"):
        for s in copper[side]:
            hole_gap = min(hole_gap, distance(("pad", (x, y, 0.0), d / 2.0), s))
if hole_gap < 0.3:
    problems.append("copper comes within %.3f mm of a mounting hole" % hole_gap)
edge_gap = 99.0
for side in ("top", "bottom"):
    for s in copper[side]:
        for (a, b) in edges(s):
            for px, py in (a, b):
                grow = s[2] + (0 if s[0] == "seg" else 0)
                edge_gap = min(edge_gap, px - grow, py - grow, BOARD[0] - px - grow, BOARD[1] - py - grow)
if edge_gap < 0.4:
    problems.append("copper comes within %.3f mm of the board edge" % edge_gap)

# Mate test against the real v5.1 files. Its copper file names each pad's
# part, pin and net, so the chain connectors can be read from it directly.
# Plugged on either way up, each pin of this board must meet the same net on
# the v5.1 board, or 5 V lands on a signal line.
mate = "not run: %s is missing" % os.path.relpath(REFERENCE)
if os.path.exists(REFERENCE):
    outer = zipfile.ZipFile(REFERENCE)
    inner = zipfile.ZipFile(io.BytesIO(outer.read(next(n for n in outer.namelist() if n.endswith("gerber.zip")))))
    cu = inner.read(next(n for n in inner.namelist() if n.endswith("F_Cu.gtl"))).decode("utf-8", "replace")
    edge = inner.read(next(n for n in inner.namelist() if "Edge_Cuts" in n)).decode("utf-8", "replace")
    ref_pads, part, net = {}, None, None
    for line in cu.splitlines():
        m = re.match(r"G04 #@! TO\.P,([^,*]+),([^,*]+)(?:,([^*]*))?\*", line)
        if m:
            part = m.groups()
            continue
        m = re.match(r"G04 #@! TO\.N,(.*)\*", line)
        if m:
            net = m.group(1)
            continue
        m = re.match(r"X(-?\d+)Y(-?\d+)D03\*", line)
        if m and part:
            ref_pads[(part[0], part[1])] = (int(m.group(1)) / 1e6, int(m.group(2)) / 1e6, net, part[2] or "")
    ex = [int(v) / 1e6 for v in re.findall(r"X(-?\d+)Y-?\d+D0[12]", edge)]
    ey = [int(v) / 1e6 for v in re.findall(r"X-?\d+Y(-?\d+)D0[12]", edge)]
    # Name the v5.1 nets by what its expander chip calls them.
    names = {"+5V": "+5V", "GND": "GND"}
    for (ref, pin), (_, _, n, function) in ref_pads.items():
        if ref == "U1" and function in ("SCL", "SDA"):
            names[n] = function

    def column(ref):
        pins = sorted((v for (r, _), v in ref_pads.items() if r == ref), key=lambda v: -v[1])  # Gerber Y is up
        return [names.get(v[2], v[2]) for v in pins], [v[1] for v in pins], pins[0][0]

    mine = {}
    for x in (SOCKET_X, HEADER_X):
        col = sorted((pos for pos in EXPECTED if pos[0] == x), key=lambda pos: pos[1])
        mine[x] = ([EXPECTED[pos] for pos in col], [pos[1] for pos in col])
    # Face A: this board's socket column meets the v5.1 pins (PREV).
    # Face B: turned over, its header column meets the v5.1 socket (NEXT).
    # Turning the board over swaps left and right but keeps top and bottom,
    # so both cases compare the columns top to bottom.
    for label, ref, x, v51_inset in (("face A socket to v5.1 PREV pins", "PREV", SOCKET_X, 9.65),
                                     ("face B pins to v5.1 NEXT socket", "NEXT", HEADER_X, 4.5)):
        order, ys, px = column(ref)
        if order != mine[x][0]:
            problems.append("%s: v5.1 has %s, this board has %s" % (label, order, mine[x][0]))
        pitch = [round(a - b, 3) for a, b in zip(ys, ys[1:])]
        if any(abs(v - 2.54) > 0.001 for v in pitch):
            problems.append("%s: v5.1 pitch is %s" % (label, pitch))
    # This board copies the insets v5.1 uses for the same two connectors.
    next_inset = round(column("NEXT")[2] - min(ex), 3)
    prev_inset = round(max(ex) - column("PREV")[2], 3)
    if (next_inset, prev_inset) != (SOCKET_X, HEADER_X):
        problems.append("v5.1 socket and header insets are %s and %s" % (next_inset, prev_inset))
    # Plugged together, this board must stay within the v5.1 board's height.
    above = round(max(ey) - column("PREV")[1][0], 3)  # v5.1 edge above its GND row
    below = round(column("PREV")[1][-1] - min(ey), 3)  # v5.1 edge below its SDA row
    if ROWS["GND"] > above or BOARD[1] - ROWS["SDA"] > below:
        problems.append("board reaches past the v5.1 board: it has %.2f above and %.2f below, v5.1 has %.2f and %.2f"
                        % (ROWS["GND"], BOARD[1] - ROWS["SDA"], above, below))
    mate = ("pin order %s on both ends, insets %.2f and %.2f mm, v5.1 has %.2f mm above and %.2f mm below the rows"
            % ("/".join(column("PREV")[0]), next_inset, prev_inset, above, below))

print("Read %s with gerbonara" % ZIP)
print("  layers recognized: %d Gerber, plated drill (%d holes), unplated drill (%d holes)"
      % (len(layers), len(drills), len(unplated)))
print("  outline %s mm, closed" % (size,))
print("  nets found from copper: %d" % len(found))
for net, pos in sorted(wanted.items()):
    print("    %-4s %d pads" % (net, len(pos)))
print("  smallest gap between nets %.3f mm, to a mounting hole %.3f mm, to the edge %.3f mm"
      % (smallest, hole_gap, edge_gap))
print("  mate test against v5.1: %s" % mate)
if "--svg" in sys.argv:
    path = sys.argv[sys.argv.index("--svg") + 1]
    for side in ("top", "bottom"):
        with open(path.replace(".svg", "-%s.svg" % side), "w") as f:
            f.write(str(stack.to_pretty_svg(side=side)))
if problems:
    print("%d problem(s):" % len(problems))
    for p in problems:
        print("  - " + p)
    sys.exit(1)
print("Manufacturing files match the intended wiring.")
