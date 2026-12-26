#!/usr/bin/env python3
"""Generate the chain end module board for dowjames v5.1 split-flap boards.

This script is the design source. It holds the board as data, checks it
(connectivity, clearances, hole registration) and writes Gerber, drill, SVG
preview and OpenSCAD fit-dummy files. It needs only the Python standard
library (3.9 or newer).

    python3 generate.py            # check and write everything
    python3 generate.py --check    # check only

Coordinates are millimeters, seen from face A, origin at the top-left corner,
X to the right and Y down. The mating edge (toward the chain) is the left edge.
"""

import math
import os
import sys
import zipfile

NAME = "end-module"
VERSION = "V1"

W, H = 41.0, 30.0  # board size
CORNER = 1.5  # outline corner radius

# Design rules checked below (JLCPCB minimums are far smaller).
CLEARANCE = 0.35  # copper to copper, different nets
EDGE_CLEARANCE = 0.5  # copper to board edge
HOLE_CLEARANCE = 0.4  # unplated hole to copper
HOLE_TO_HOLE = 0.5  # wall to wall
MIN_RING = 0.3  # annular ring
MASK_EXPANSION = 0.05
SILK_TO_PAD = 0.12

# Row heights of the 4-pin chain bus, in the v5.1 pin order. On a v5.1 board
# the GND row is 20.75 mm below the top edge and the SDA row 6.63 mm above the
# bottom edge. These rows keep this board inside that 35 mm span when the two
# are plugged together: 16.38 mm above the GND row and 6.0 mm below SDA.
ROWS = [("GND", 16.38), ("+5V", 18.92), ("SCL", 21.46), ("SDA", 24.0)]
ROW = dict(ROWS)

# v5.1 puts its right-angle socket 9.65 mm and its right-angle pin header
# 4.5 mm in from the board edge. Using the same distances keeps the mating
# geometry identical to two v5.1 boards plugged together.
X_J1A = 9.65  # socket column (chain end that is pins)
X_J1B = 4.5  # pin header column (chain end that is a socket)
X_J3 = 22.0  # to the level shifter, 5 V side

pads = []  # dict(ref, pin, net, x, y, drill, size, square)
tracks = []  # dict(layer, net, width, pts)
npth = []  # (x, y, drill)
silk = {"F": [], "B": []}  # (width, [(x, y), ...]) in face-A coordinates


def pad(ref, pin, net, x, y, drill, size, square=False):
    pads.append(dict(ref=ref, pin=pin, net=net, x=x, y=y, drill=drill, size=size, square=square))


def track(layer, net, width, *pts):
    tracks.append(dict(layer=layer, net=net, width=width, pts=list(pts)))


# ---------------------------------------------------------------- parts ----

for ref, x in (("J1A", X_J1A), ("J1B", X_J1B), ("J3", X_J3)):
    for i, (net, y) in enumerate(ROWS):
        pad(ref, i + 1, net, x, y, 1.0, 1.7, square=(i == 0))

# Pull-ups, 4.7k axial. Both run upward from their signal row to a 5 V pad
# above the GND row: 7.62 mm lead spacing for R1, 10.16 mm for R2.
Y_PULLUP = ROW["SCL"] - 7.62
pad("R1", 1, "SCL", 12.9, ROW["SCL"], 0.8, 1.6)
pad("R1", 2, "+5V", 12.9, Y_PULLUP, 0.8, 1.6)
pad("R2", 1, "SDA", 16.1, ROW["SDA"], 0.8, 1.6)
pad("R2", 2, "+5V", 16.1, Y_PULLUP, 0.8, 1.6)

# Bulk capacitor, radial, 5.0 mm lead spacing, up to 10 mm diameter.
pad("C1", 1, "+5V", 29.0, ROW["+5V"], 0.9, 2.0, square=True)
pad("C1", 2, "GND", 29.0, ROW["+5V"] - 5.0, 0.9, 2.0)

# Fuse (radial resettable, 5.08 mm) or a wire link.
pad("F1", 1, "VIN", 37.0, ROW["+5V"] - 5.08, 1.3, 2.6)
pad("F1", 2, "+5V", 37.0, ROW["+5V"], 1.3, 2.6)

# 5 V supply in: 5.08 mm screw terminal, or 18 AWG wire soldered in.
Y_J2 = 4.2
pad("J2", 1, "GND", 31.92, Y_J2, 1.5, 3.0, square=True)
pad("J2", 2, "VIN", 37.0, Y_J2, 1.5, 3.0)

npth.append((5.5, 4.5, 3.2))
npth.append((37.5, 26.5, 3.2))

# --------------------------------------------------------------- copper ----

# Face A: 5 V and the two signals. Face B: ground. Nothing needs a via.
track("F", "+5V", 2.0, (X_J1B, ROW["+5V"]), (37.0, ROW["+5V"]))
track("F", "SCL", 0.5, (X_J1B, ROW["SCL"]), (X_J3, ROW["SCL"]))
track("F", "SDA", 0.5, (X_J1B, ROW["SDA"]), (X_J3, ROW["SDA"]))
track("F", "VIN", 2.0, (37.0, Y_J2), (37.0, ROW["+5V"] - 5.08))
# Pull-up supply, under each resistor: only a few milliamps, so it is thin.
track("F", "+5V", 0.6, (12.9, ROW["+5V"]), (12.9, Y_PULLUP))
track("F", "+5V", 0.6, (16.1, ROW["+5V"]), (16.1, Y_PULLUP))

track("B", "GND", 2.0, (X_J1B, ROW["GND"]), (31.92, ROW["GND"]), (31.92, Y_J2))
track("B", "GND", 1.5, (29.0, ROW["GND"]), (29.0, ROW["+5V"] - 5.0))

# ----------------------------------------------------------- silkscreen ----

FONT = {
    "A": [[(0, 0), (0, 4), (2, 6), (4, 4), (4, 0)], [(0, 2), (4, 2)]],
    "B": [[(0, 0), (0, 6), (3, 6), (4, 5), (4, 4), (3, 3), (0, 3)], [(3, 3), (4, 2), (4, 1), (3, 0), (0, 0)]],
    "C": [[(4, 5), (3, 6), (1, 6), (0, 5), (0, 1), (1, 0), (3, 0), (4, 1)]],
    "D": [[(0, 0), (0, 6), (3, 6), (4, 5), (4, 1), (3, 0), (0, 0)]],
    "E": [[(4, 6), (0, 6), (0, 0), (4, 0)], [(0, 3), (3, 3)]],
    "F": [[(4, 6), (0, 6), (0, 0)], [(0, 3), (3, 3)]],
    "G": [[(4, 5), (3, 6), (1, 6), (0, 5), (0, 1), (1, 0), (3, 0), (4, 1), (4, 3), (2, 3)]],
    "H": [[(0, 0), (0, 6)], [(4, 0), (4, 6)], [(0, 3), (4, 3)]],
    "I": [[(1, 0), (3, 0)], [(2, 0), (2, 6)], [(1, 6), (3, 6)]],
    "K": [[(0, 0), (0, 6)], [(4, 6), (0, 2)], [(1.5, 3.5), (4, 0)]],
    "L": [[(0, 6), (0, 0), (4, 0)]],
    "M": [[(0, 0), (0, 6), (2, 3), (4, 6), (4, 0)]],
    "N": [[(0, 0), (0, 6), (4, 0), (4, 6)]],
    "O": [[(1, 0), (0, 1), (0, 5), (1, 6), (3, 6), (4, 5), (4, 1), (3, 0), (1, 0)]],
    "P": [[(0, 0), (0, 6), (3, 6), (4, 5), (4, 4), (3, 3), (0, 3)]],
    "R": [[(0, 0), (0, 6), (3, 6), (4, 5), (4, 4), (3, 3), (0, 3)], [(2, 3), (4, 0)]],
    "S": [[(4, 5), (3, 6), (1, 6), (0, 5), (0, 4), (1, 3), (3, 3), (4, 2), (4, 1), (3, 0), (1, 0), (0, 1)]],
    "T": [[(0, 6), (4, 6)], [(2, 6), (2, 0)]],
    "U": [[(0, 6), (0, 1), (1, 0), (3, 0), (4, 1), (4, 6)]],
    "V": [[(0, 6), (2, 0), (4, 6)]],
    "W": [[(0, 6), (1, 0), (2, 4), (3, 0), (4, 6)]],
    "X": [[(0, 0), (4, 6)], [(0, 6), (4, 0)]],
    "Y": [[(0, 6), (2, 3), (4, 6)], [(2, 3), (2, 0)]],
    "0": [[(1, 0), (0, 1), (0, 5), (1, 6), (3, 6), (4, 5), (4, 1), (3, 0), (1, 0)], [(1, 1.5), (3, 4.5)]],
    "1": [[(1, 5), (2, 6), (2, 0)], [(1, 0), (3, 0)]],
    "2": [[(0, 5), (1, 6), (3, 6), (4, 5), (4, 4), (0, 0), (4, 0)]],
    "4": [[(3, 0), (3, 6), (0, 2), (4, 2)]],
    "5": [[(4, 6), (0, 6), (0, 3.5), (3, 3.5), (4, 2.5), (4, 1), (3, 0), (1, 0), (0, 1)]],
    "7": [[(0, 6), (4, 6), (1.5, 0)]],
    "+": [[(0.5, 3), (3.5, 3)], [(2, 1.5), (2, 4.5)]],
    "-": [[(0.5, 3), (3.5, 3)]],
    ":": [[(2, 1), (2, 1.6)], [(2, 4), (2, 4.6)]],
    ".": [[(2, 0), (2, 0.5)]],
    " ": [],
}
ADVANCE = 5.6  # font units per character


def text_width(s, h):
    return (len(s) * ADVANCE - (ADVANCE - 4)) * h / 6.0


def text(face, x_left, y_base, s, h=1.0, stroke=0.15):
    """Place text reading left to right as seen from its own face.

    x_left and y_base are in face-A coordinates and give the left end of the
    area the text occupies, so the same call puts a label over the same
    copper on either face. Face B text is mirrored in the files so that it
    reads correctly from the back.
    """
    u = h / 6.0
    width = text_width(s, h)
    for i, ch in enumerate(s):
        for stroke_pts in FONT[ch]:
            pts = []
            for gx, gy in stroke_pts:
                along = (i * ADVANCE + gx) * u
                x = x_left + along if face == "F" else x_left + width - along
                pts.append((x, y_base - gy * u))
            silk[face].append((stroke, pts))


def outline(face, pts, stroke=0.15, closed=True):
    silk[face].append((stroke, list(pts) + ([pts[0]] if closed else [])))


def circle_pts(cx, cy, r, n=48):
    return [(cx + r * math.cos(2 * math.pi * i / n), cy + r * math.sin(2 * math.pi * i / n)) for i in range(n)]


def rect_pts(x0, y0, x1, y1):
    return [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]


for face in ("F", "B"):
    text(face, 10.0, 3.6, "END MODULE " + VERSION, h=1.2, stroke=0.18)
    for net, y in ROWS:
        label = "5V" if net == "+5V" else net
        text(face, 5.75, y + 0.5, label)  # chain side, between the two columns
        text(face, 18.2, y + 0.5, label)  # level shifter side
    text(face, 1.3, 27.2, "TO CHAIN")
    text(face, 18.2, 12.2, "SHIFTER")
    text(face, 18.2, 13.8, "5V SIDE")
    text(face, 11.5, 12.2, "2X 4K7")
    outline(face, rect_pts(11.7, 14.95, 14.1, 20.35))  # R1 body
    outline(face, rect_pts(14.9, 15.77, 17.3, 22.07))  # R2 body
    outline(face, circle_pts(29.0, ROW["+5V"] - 2.5, 5.0), closed=True)  # C1 body
    text(face, 30.5, ROW["+5V"] + 0.7, "+", h=1.4, stroke=0.18)  # beside the square, positive pad
    text(face, 26.4, 23.6, "470UF")
    outline(face, rect_pts(35.5, 15.45, 38.5, 17.31))  # F1 body
    text(face, 33.2, 22.9, "F1")
    outline(face, rect_pts(29.38, 0.4, 39.6, 8.05))  # J2 body
    text(face, 30.65, 7.7, "GND")
    text(face, 35.75, 7.7, "+5V")
text("F", 1.3, 29.2, "A: FIT SOCKET")
text("B", 1.3, 29.2, "B: FIT PINS")
# A bracket marks the column each face uses: the inner one for the socket on
# face A, the outer one for the pin header on face B.
Y_TOP, Y_BOTTOM = ROW["GND"] - 1.25, ROW["SDA"] + 1.25
outline("F", [(9.0, Y_TOP), (10.9, Y_TOP), (10.9, Y_BOTTOM), (9.0, Y_BOTTOM)], closed=False)
outline("B", [(5.15, Y_TOP), (3.25, Y_TOP), (3.25, Y_BOTTOM), (5.15, Y_BOTTOM)], closed=False)


# --------------------------------------------------------------- checks ----

def seg_point_dist(p, a, b):
    ax, ay = a
    bx, by = b
    px, py = p
    dx, dy = bx - ax, by - ay
    if dx == 0 and dy == 0:
        return math.hypot(px - ax, py - ay)
    t = max(0.0, min(1.0, ((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy)))
    return math.hypot(px - (ax + t * dx), py - (ay + t * dy))


def segs_cross(a, b, c, d):
    def orient(p, q, r):
        return (q[0] - p[0]) * (r[1] - p[1]) - (q[1] - p[1]) * (r[0] - p[0])

    o1, o2, o3, o4 = orient(a, b, c), orient(a, b, d), orient(c, d, a), orient(c, d, b)
    return (o1 * o2 < 0) and (o3 * o4 < 0)


def seg_seg_dist(a, b, c, d):
    if segs_cross(a, b, c, d):
        return 0.0
    return min(seg_point_dist(a, c, d), seg_point_dist(b, c, d), seg_point_dist(c, a, b), seg_point_dist(d, a, b))


def point_in_poly(p, poly):
    inside = False
    n = len(poly)
    for i in range(n):
        (x1, y1), (x2, y2) = poly[i], poly[(i + 1) % n]
        if (y1 > p[1]) != (y2 > p[1]) and p[0] < (x2 - x1) * (p[1] - y1) / (y2 - y1) + x1:
            inside = not inside
    return inside


class Shape:
    """A core (point, segment or polygon) grown by a radius."""

    def __init__(self, kind, core, radius, net, label):
        self.kind, self.core, self.radius, self.net, self.label = kind, core, radius, net, label

    def edges(self):
        if self.kind == "point":
            return [(self.core[0], self.core[0])]
        if self.kind == "seg":
            return [(self.core[0], self.core[1])]
        return [(self.core[i], self.core[(i + 1) % len(self.core)]) for i in range(len(self.core))]

    def distance(self, other):
        for s, o in ((self, other), (other, self)):
            if s.kind == "poly" and point_in_poly(o.edges()[0][0], s.core):
                return -1.0
        best = min(seg_seg_dist(a, b, c, d) for a, b in self.edges() for c, d in other.edges())
        return best - self.radius - other.radius

    def bbox(self):
        xs = [p[0] for e in self.edges() for p in e]
        ys = [p[1] for e in self.edges() for p in e]
        return min(xs) - self.radius, min(ys) - self.radius, max(xs) + self.radius, max(ys) + self.radius


def pad_shape(p, grow=0.0):
    label = "%s.%s" % (p["ref"], p["pin"])
    if p["square"]:
        h = p["size"] / 2.0 + grow
        return Shape("poly", rect_pts(p["x"] - h, p["y"] - h, p["x"] + h, p["y"] + h), 0.0, p["net"], label)
    return Shape("point", [(p["x"], p["y"])], p["size"] / 2.0 + grow, p["net"], label)


def copper(layer):
    shapes = [pad_shape(p) for p in pads]  # through-hole pads are on both layers
    for t in tracks:
        if t["layer"] == layer:
            for a, b in zip(t["pts"], t["pts"][1:]):
                shapes.append(Shape("seg", [a, b], t["width"] / 2.0, t["net"], "%s track %s" % (layer, t["net"])))
    return shapes


def check():
    errors = []
    worst = {}

    # 1. Different nets must stay apart on each layer.
    for layer in ("F", "B"):
        shapes = copper(layer)
        for i, a in enumerate(shapes):
            for b in shapes[i + 1:]:
                if a.net == b.net:
                    continue
                d = a.distance(b)
                worst["copper clearance"] = min(worst.get("copper clearance", 99), d)
                if d < CLEARANCE:
                    errors.append("%s: %s (%s) to %s (%s) is %.3f mm" % (layer, a.label, a.net, b.label, b.net, d))

    # 2. Every net must be one connected piece.
    parent = {}

    def find(k):
        parent.setdefault(k, k)
        while parent[k] != k:
            parent[k] = parent[parent[k]]
            k = parent[k]
        return k

    for layer in ("F", "B"):
        shapes = copper(layer)
        keys = []
        for idx, s in enumerate(shapes):
            # Pads share one key across both layers; tracks are per layer.
            keys.append(("pad", s.label) if idx < len(pads) else (layer, idx))
        for i, a in enumerate(shapes):
            find(keys[i])
            for j in range(i + 1, len(shapes)):
                b = shapes[j]
                if a.net == b.net and a.distance(b) <= -0.05:  # real overlap, not a touch
                    parent[find(keys[i])] = find(keys[j])
    by_net = {}
    for p in pads:
        by_net.setdefault(p["net"], set()).add(find(("pad", "%s.%s" % (p["ref"], p["pin"]))))
    for net, groups in sorted(by_net.items()):
        if len(groups) != 1:
            errors.append("net %s is in %d separate pieces" % (net, len(groups)))
    for layer in ("F", "B"):
        shapes = copper(layer)
        for idx in range(len(pads), len(shapes)):
            net = shapes[idx].net
            pad_groups = by_net.get(net, set())
            if find((layer, idx)) not in pad_groups:
                errors.append("%s is not connected to any %s pad" % (shapes[idx].label, net))

    # 3. Copper to board edge and to unplated holes.
    for layer in ("F", "B"):
        for s in copper(layer):
            x0, y0, x1, y1 = s.bbox()
            d = min(x0, y0, W - x1, H - y1)
            worst["edge clearance"] = min(worst.get("edge clearance", 99), d)
            if d < EDGE_CLEARANCE:
                errors.append("%s: %s is %.3f mm from the board edge" % (layer, s.label, d))
            for hx, hy, hd in npth:
                hole = Shape("point", [(hx, hy)], hd / 2.0, None, "hole")
                d = s.distance(hole)
                worst["unplated hole to copper"] = min(worst.get("unplated hole to copper", 99), d)
                if d < HOLE_CLEARANCE:
                    errors.append("%s: %s is %.3f mm from an unplated hole" % (layer, s.label, d))

    # 4. Holes: ring width, spacing, distance to edge.
    holes = [(p["x"], p["y"], p["drill"], "%s.%s" % (p["ref"], p["pin"])) for p in pads]
    holes += [(x, y, d, "mounting hole") for x, y, d in npth]
    for p in pads:
        ring = (p["size"] - p["drill"]) / 2.0
        worst["annular ring"] = min(worst.get("annular ring", 99), ring)
        if ring < MIN_RING:
            errors.append("%s.%s ring is %.3f mm" % (p["ref"], p["pin"], ring))
    for i, (x1, y1, d1, l1) in enumerate(holes):
        if min(x1 - d1 / 2, y1 - d1 / 2, W - x1 - d1 / 2, H - y1 - d1 / 2) < 1.0:
            errors.append("%s hole is under 1 mm from the board edge" % l1)
        for x2, y2, d2, l2 in holes[i + 1:]:
            gap = math.hypot(x1 - x2, y1 - y2) - d1 / 2 - d2 / 2
            worst["hole to hole"] = min(worst.get("hole to hole", 99), gap)
            if gap < HOLE_TO_HOLE:
                errors.append("holes %s and %s are %.3f mm apart" % (l1, l2, gap))

    # 5. Silkscreen must stay off bare pads and holes, and on the board.
    openings = [pad_shape(p, MASK_EXPANSION) for p in pads]
    openings += [Shape("point", [(x, y)], d / 2.0, None, "mounting hole") for x, y, d in npth]
    for face in ("F", "B"):
        for stroke, pts in silk[face]:
            for a, b in zip(pts, pts[1:]):
                s = Shape("seg", [a, b], stroke / 2.0, None, "silk")
                x0, y0, x1, y1 = s.bbox()
                if min(x0, y0, W - x1, H - y1) < 0.2:
                    errors.append("%s silkscreen runs off the board near (%.1f, %.1f)" % (face, a[0], a[1]))
                for o in openings:
                    d = s.distance(o)
                    if d < SILK_TO_PAD:
                        errors.append("%s silkscreen near (%.1f, %.1f) is %.3f mm from %s" % (face, a[0], a[1], d, o.label))

    # 6. The chain pin order must match v5.1: pin 1 GND, then +5V, SCL, SDA.
    for ref in ("J1A", "J1B"):
        order = [p["net"] for p in sorted((p for p in pads if p["ref"] == ref), key=lambda p: p["y"])]
        if order != ["GND", "+5V", "SCL", "SDA"]:
            errors.append("%s pin order is %s" % (ref, order))
        ys = sorted(p["y"] for p in pads if p["ref"] == ref)
        if any(abs((b - a) - 2.54) > 1e-6 for a, b in zip(ys, ys[1:])):
            errors.append("%s pitch is not 2.54 mm" % ref)
    # 7. Plugged together, this board must stay inside the v5.1 board's
    #    height: 20.75 mm above the GND row and 6.63 mm below the SDA row.
    if ROW["GND"] > 20.75 or H - ROW["SDA"] > 6.63:
        errors.append("board sticks out past the v5.1 board's top or bottom edge")
    return errors, worst


# -------------------------------------------------------------- outputs ----

def gy(y):
    """Gerber Y: up, with the board in positive coordinates."""
    return H - y


def fmt(v):
    return "%d" % round(v * 1e6)


class Gerber:
    def __init__(self, function, polarity=None):
        self.head = ["%TF.GenerationSoftware,split-flap-end-module,generate.py," + VERSION + "*%",
                     "%TF.FileFunction," + function + "*%"]
        if polarity:
            self.head.append("%TF.FilePolarity," + polarity + "*%")
        self.head += ["%FSLAX46Y46*%", "%MOMM*%", "%LPD*%", "G01*"]
        self.apertures = {}
        self.body = []
        self.current = None

    def aperture(self, kind, *dims):
        key = (kind,) + tuple(round(d, 4) for d in dims)
        if key not in self.apertures:
            self.apertures[key] = 10 + len(self.apertures)
        code = self.apertures[key]
        if code != self.current:
            self.body.append("D%d*" % code)
            self.current = code

    def flash_circle(self, x, y, d):
        self.aperture("C", d)
        self.body.append("X%sY%sD03*" % (fmt(x), fmt(gy(y))))

    def flash_square(self, x, y, size):
        self.aperture("R", size, size)
        self.body.append("X%sY%sD03*" % (fmt(x), fmt(gy(y))))

    def polyline(self, pts, width):
        self.aperture("C", width)
        self.body.append("X%sY%sD02*" % (fmt(pts[0][0]), fmt(gy(pts[0][1]))))
        for x, y in pts[1:]:
            self.body.append("X%sY%sD01*" % (fmt(x), fmt(gy(y))))

    def text(self):
        ap = []
        for key, code in sorted(self.apertures.items(), key=lambda kv: kv[1]):
            if key[0] == "C":
                ap.append("%%ADD%dC,%.4f*%%" % (code, key[1]))
            else:
                ap.append("%%ADD%dR,%.4fX%.4f*%%" % (code, key[1], key[2]))
        return "\n".join(self.head + ap + self.body + ["M02*"]) + "\n"


def outline_pts():
    r = CORNER
    pts = []
    corners = [(W - r, r, -90), (W - r, H - r, 0), (r, H - r, 90), (r, r, 180)]
    for cx, cy, start in corners:
        for i in range(0, 9):
            a = math.radians(start + i * 90 / 8.0)
            pts.append((cx + r * math.cos(a), cy + r * math.sin(a)))
    return pts + [pts[0]]


def copper_gerber(layer):
    g = Gerber("Copper,L%d,%s" % ((1, "Top") if layer == "F" else (2, "Bot")), "Positive")
    for t in tracks:
        if t["layer"] == layer:
            g.polyline(t["pts"], t["width"])
    for p in pads:
        (g.flash_square if p["square"] else g.flash_circle)(p["x"], p["y"], p["size"])
    return g.text()


def mask_gerber(layer):
    g = Gerber("Soldermask,%s" % ("Top" if layer == "F" else "Bot"), "Negative")
    for p in pads:
        (g.flash_square if p["square"] else g.flash_circle)(p["x"], p["y"], p["size"] + 2 * MASK_EXPANSION)
    for x, y, d in npth:
        g.flash_circle(x, y, d + 0.2)
    return g.text()


def silk_gerber(face):
    g = Gerber("Legend,%s" % ("Top" if face == "F" else "Bot"), "Positive")
    for stroke, pts in silk[face]:
        g.polyline(pts, stroke)
    return g.text()


def edge_gerber():
    g = Gerber("Profile,NP")
    g.polyline(outline_pts(), 0.05)
    return g.text()


def drill_file(plated):
    kind = "Plated,1,2,PTH" if plated else "NonPlated,1,2,NPTH"
    hits = {}
    if plated:
        for p in pads:
            hits.setdefault(p["drill"], []).append((p["x"], p["y"]))
    else:
        for x, y, d in npth:
            hits.setdefault(d, []).append((x, y))
    lines = ["M48", "; DRILL file {split-flap end module %s}" % VERSION,
             "; FORMAT={-:-/ absolute / metric / decimal}", "; #@! TF.FileFunction,%s" % kind, "FMAT,2", "METRIC"]
    sizes = sorted(hits)
    for i, d in enumerate(sizes):
        lines.append("T%dC%.3f" % (i + 1, d))
    lines += ["%", "G90", "G05"]
    for i, d in enumerate(sizes):
        lines.append("T%d" % (i + 1))
        for x, y in hits[d]:
            lines.append("X%.3fY%.3f" % (x, gy(y)))
    lines += ["T0", "M30"]
    return "\n".join(lines) + "\n"


def svg(view):
    """Preview seen from face A ("front") or from face B ("back", mirrored)."""
    layer = "F" if view == "front" else "B"
    scale = 24
    margin = 1.5

    def X(x):
        return (x if view == "front" else W - x) + margin

    def Y(y):
        return y + margin

    out = ['<svg xmlns="http://www.w3.org/2000/svg" width="%d" height="%d" viewBox="0 0 %.2f %.2f">'
           % ((W + 2 * margin) * scale, (H + 2 * margin) * scale, W + 2 * margin, H + 2 * margin),
           '<rect width="100%" height="100%" fill="#e9eaee"/>']
    d = "M" + " L".join("%.3f %.3f" % (X(x), Y(y)) for x, y in outline_pts()) + " Z"
    out.append('<path d="%s" fill="#14532d"/>' % d)
    other = "B" if layer == "F" else "F"
    for lay, color, opacity in ((other, "#0f3d22", 1.0), (layer, "#2f8f4e", 1.0)):
        for t in tracks:
            if t["layer"] == lay:
                pts = " ".join("%.3f,%.3f" % (X(x), Y(y)) for x, y in t["pts"])
                out.append('<polyline points="%s" fill="none" stroke="%s" stroke-width="%.3f" '
                           'stroke-linecap="round" stroke-linejoin="round" opacity="%.2f"/>'
                           % (pts, color, t["width"], opacity))
    for p in pads:
        s = p["size"]
        if p["square"]:
            out.append('<rect x="%.3f" y="%.3f" width="%.3f" height="%.3f" fill="#d9b44a"/>'
                       % (X(p["x"]) - s / 2, Y(p["y"]) - s / 2, s, s))
        else:
            out.append('<circle cx="%.3f" cy="%.3f" r="%.3f" fill="#d9b44a"/>' % (X(p["x"]), Y(p["y"]), s / 2))
        out.append('<circle cx="%.3f" cy="%.3f" r="%.3f" fill="#e9eaee"/>' % (X(p["x"]), Y(p["y"]), p["drill"] / 2))
    for x, y, dia in npth:
        out.append('<circle cx="%.3f" cy="%.3f" r="%.3f" fill="#e9eaee"/>' % (X(x), Y(y), dia / 2))
    for stroke, pts in silk[layer]:
        p = " ".join("%.3f,%.3f" % (X(x), Y(y)) for x, y in pts)
        out.append('<polyline points="%s" fill="none" stroke="#ffffff" stroke-width="%.3f" '
                   'stroke-linecap="round" stroke-linejoin="round"/>' % (p, stroke))
    out.append("</svg>")
    return "\n".join(out) + "\n"


def scad():
    holes = "".join("    translate([%.2f, %.2f, -1]) cylinder(d=%.2f, h=5, $fn=32);\n" % (x, H - y, d)
                    for x, y, d in npth)
    return """// Fit dummy for the split-flap chain end module (%s).
// Print it and check the room at the chain end before ordering boards.
// Part heights are typical values; measure your own parts.
board = [%.1f, %.1f, 1.6];
show_parts = true;
// A plain 35 x 35 mm stand-in for the last v5.1 board, placed as if this
// module were plugged onto it (face A, the end with pins). It shows how far
// the module reaches past the chain. Set to false to print the module alone.
show_neighbor = true;
gap = 1.0;  // between the two boards when plugged together; measure yours

difference() {
    cube(board);
%s}
if (show_parts) {
    // right-angle socket at the mating edge
    color("dimgray") translate([0, %.2f, board[2]]) cube([%.2f, 10.2, 2.6]);
    // capacitor, upright
    color("navy") translate([29, %.2f, board[2]]) cylinder(d=10, h=13, $fn=48);
    // screw terminal
    color("green") translate([29.38, %.2f, board[2]]) cube([10.2, 7.65, 10]);
    // resettable fuse, 2.5 A hold: 12.0 x 18.3 x 3.0 mm at most (Bourns MF-R250)
    color("orange") translate([35.5, %.2f, board[2]]) cube([3, 12.0, 18.3]);
}
if (show_neighbor) {
    // v5.1: GND row 20.75 mm below its top edge; this module: %.2f mm.
    color("gray") translate([-gap - 35, %.2f, 0]) cube([35, 35, 1.6]);
    color("gray") translate([-gap - 0.01, %.2f, 0]) cube([gap + 0.02, 8, 0.6]);  // joins the two for printing
}
""" % (VERSION, W, H, holes, H - ROW["SDA"] - 1.3, X_J1A - 1.2, H - (ROW["+5V"] - 2.5), H - 8.05,
       H - (ROW["+5V"] - 2.54) - 6.0, ROW["GND"], (H - ROW["GND"]) + 20.75 - 35, H - ROW["SDA"] - 1.3)


FILES = {
    NAME + "-F_Cu.gtl": lambda: copper_gerber("F"),
    NAME + "-B_Cu.gbl": lambda: copper_gerber("B"),
    NAME + "-F_Mask.gts": lambda: mask_gerber("F"),
    NAME + "-B_Mask.gbs": lambda: mask_gerber("B"),
    NAME + "-F_Silkscreen.gto": lambda: silk_gerber("F"),
    NAME + "-B_Silkscreen.gbo": lambda: silk_gerber("B"),
    NAME + "-Edge_Cuts.gm1": edge_gerber,
    NAME + "-PTH.drl": lambda: drill_file(True),
    NAME + "-NPTH.drl": lambda: drill_file(False),
}


def main():
    errors, worst = check()
    print("Board %.1f x %.1f mm, %d plated holes, %d mounting holes" % (W, H, len(pads), len(npth)))
    for name, value in sorted(worst.items()):
        print("  smallest %-24s %.3f mm" % (name, value))
    if errors:
        print("%d problem(s):" % len(errors))
        for e in errors:
            print("  - " + e)
        return 1
    print("Design checks passed.")
    if "--check" in sys.argv:
        return 0

    here = os.path.dirname(os.path.abspath(__file__))
    gerber_dir = os.path.join(here, "gerber")
    image_dir = os.path.join(here, "images")
    os.makedirs(gerber_dir, exist_ok=True)
    os.makedirs(image_dir, exist_ok=True)
    for name, make in FILES.items():
        with open(os.path.join(gerber_dir, name), "w") as f:
            f.write(make())
    zip_path = os.path.join(here, NAME + "-gerbers.zip")
    with zipfile.ZipFile(zip_path, "w", zipfile.ZIP_DEFLATED) as z:
        for name in sorted(FILES):
            info = zipfile.ZipInfo(name, date_time=(2026, 12, 25, 0, 0, 0))  # fixed, so the zip is reproducible
            info.compress_type = zipfile.ZIP_DEFLATED
            with open(os.path.join(gerber_dir, name), "rb") as f:
                z.writestr(info, f.read())
    for view in ("front", "back"):
        with open(os.path.join(image_dir, "%s-%s.svg" % (NAME, view)), "w") as f:
            f.write(svg(view))
    with open(os.path.join(here, "fit-dummy.scad"), "w") as f:
        f.write(scad())
    print("Wrote %d manufacturing files, %s, two previews and fit-dummy.scad" % (len(FILES), os.path.basename(zip_path)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
