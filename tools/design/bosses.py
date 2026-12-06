#!/usr/bin/env python3
"""THE TOWER boss contact sheets: four bosses, three design directions each.

    python3 tools/design/bosses.py out_dir     (needs rsvg-convert for the PNGs)

Every figure is drawn from organic, hand-wobbled shapes (gnarled outlines, uneven eyes, twiggy
limbs, mossy earth palette with one sharp accent colour), then roughened by an SVG turbulence
displacement so no line is ruler-straight. Dashed numbered rings mark the hit boxes the ball
would play against on the table.
"""
import math
import os
import random
import subprocess
import sys

W, H = 1800, 1220
CARD_W, CARD_H = 560, 1000


def wob(rng, pts, amt):
    return [(x + rng.uniform(-amt, amt), y + rng.uniform(-amt, amt)) for x, y in pts]


def smooth(pts, closed=True):
    """Catmull-Rom through the points as cubic beziers."""
    n = len(pts)
    if n < 3:
        return "M" + " L".join(f"{x:.1f},{y:.1f}" for x, y in pts)
    d = f"M{pts[0][0]:.1f},{pts[0][1]:.1f}"
    rng_ = range(n) if closed else range(n - 1)
    for i in rng_:
        p0 = pts[(i - 1) % n] if closed or i > 0 else pts[0]
        p1 = pts[i]
        p2 = pts[(i + 1) % n]
        p3 = pts[(i + 2) % n] if closed or i + 2 < n else pts[-1]
        c1 = (p1[0] + (p2[0] - p0[0]) / 6, p1[1] + (p2[1] - p0[1]) / 6)
        c2 = (p2[0] - (p3[0] - p1[0]) / 6, p2[1] - (p3[1] - p1[1]) / 6)
        d += f" C{c1[0]:.1f},{c1[1]:.1f} {c2[0]:.1f},{c2[1]:.1f} {p2[0]:.1f},{p2[1]:.1f}"
    return d + (" Z" if closed else "")


def blob(rng, cx, cy, rx, ry, n=11, wobble=0.16, rot=0.0):
    pts = []
    for i in range(n):
        a = rot + i * 2 * math.pi / n
        k = 1 + rng.uniform(-wobble, wobble)
        pts.append((cx + math.cos(a) * rx * k, cy + math.sin(a) * ry * k))
    return smooth(pts)


def taper(rng, pts, w0, w1, wob_amt=1.5):
    """A tapering limb/tail/feather along a polyline: returns a closed path."""
    L, R = [], []
    n = len(pts)
    for i, (x, y) in enumerate(pts):
        a = pts[max(i - 1, 0)]
        b = pts[min(i + 1, n - 1)]
        dx, dy = b[0] - a[0], b[1] - a[1]
        l = math.hypot(dx, dy) or 1
        nx, ny = -dy / l, dx / l
        w = (w0 + (w1 - w0) * i / (n - 1)) * (1 + rng.uniform(-0.12, 0.12))
        L.append((x + nx * w + rng.uniform(-wob_amt, wob_amt), y + ny * w))
        R.append((x - nx * w, y - ny * w + rng.uniform(-wob_amt, wob_amt)))
    return smooth(L + R[::-1])


def curve(p0, p1, bend, n=8):
    (x0, y0), (x1, y1) = p0, p1
    mx, my = (x0 + x1) / 2, (y0 + y1) / 2
    dx, dy = x1 - x0, y1 - y0
    cx, cy = mx - dy * bend, my + dx * bend
    out = []
    for i in range(n):
        t = i / (n - 1)
        out.append(((1 - t) ** 2 * x0 + 2 * (1 - t) * t * cx + t * t * x1, (1 - t) ** 2 * y0 + 2 * (1 - t) * t * cy + t * t * y1))
    return out


class Fig:
    def __init__(self, seed):
        self.rng = random.Random(seed)
        self.parts = []
        self.hits = []

    def path(self, d, fill, stroke="#2a1a10", sw=2.2, extra=""):
        self.parts.append(f'<path d="{d}" fill="{fill}" stroke="{stroke}" stroke-width="{sw}" stroke-linejoin="round" {extra}/>')

    def blob(self, cx, cy, rx, ry, fill, n=11, wobble=0.16, rot=0, sw=2.2, extra=""):
        self.path(blob(self.rng, cx, cy, rx, ry, n, wobble, rot), fill, sw=sw, extra=extra)

    def limb(self, pts, w0, w1, fill, sw=2.0):
        self.path(taper(self.rng, pts, w0, w1), fill, sw=sw)

    def eye(self, cx, cy, r, iris, slit=False, lid=0.0, glow=False):
        rng = self.rng
        self.blob(cx, cy, r * 1.25, r * 1.05, "#3a2418", n=9, wobble=0.12, sw=1.5)
        self.blob(cx, cy, r, r * 0.86, "#f1e6c2", n=9, wobble=0.08, sw=1.2)
        ir = r * 0.62
        if glow:
            self.parts.append(f'<circle cx="{cx:.1f}" cy="{cy:.1f}" r="{ir * 1.9:.1f}" fill="{iris}" opacity="0.28" filter="url(#bloom)"/>')
        self.parts.append(f'<circle cx="{cx + rng.uniform(-1, 1):.1f}" cy="{cy:.1f}" r="{ir:.1f}" fill="{iris}" stroke="#2a1a10" stroke-width="1"/>')
        if slit:
            self.parts.append(f'<ellipse cx="{cx:.1f}" cy="{cy:.1f}" rx="{ir * 0.22:.1f}" ry="{ir * 0.85:.1f}" fill="#120a06"/>')
        else:
            self.parts.append(f'<circle cx="{cx:.1f}" cy="{cy:.1f}" r="{ir * 0.45:.1f}" fill="#120a06"/>')
        self.parts.append(f'<circle cx="{cx - ir * 0.35:.1f}" cy="{cy - ir * 0.35:.1f}" r="{ir * 0.2:.1f}" fill="#fff8e0"/>')
        if lid > 0:   # a heavy upper lid: a crescent from the lid line up over the eye
            ly = cy - r + 2 * r * lid
            self.path(f"M{cx - r * 1.2:.1f},{ly:.1f} Q{cx:.1f},{ly + r * 0.35:.1f} {cx + r * 1.2:.1f},{ly - r * 0.1:.1f} "
                      f"Q{cx:.1f},{cy - r * 1.7:.1f} {cx - r * 1.2:.1f},{ly:.1f} Z", "#6a3e28", sw=1.5)

    def hit(self, x, y, r, label):
        self.hits.append((x, y, r, label))

    def svg(self, rings=True):
        out = "".join(self.parts)
        if not rings:
            return out
        for i, (x, y, r, label) in enumerate(self.hits):
            out += (f'<circle cx="{x}" cy="{y}" r="{r}" fill="none" stroke="#ff3b6b" stroke-width="2.4" stroke-dasharray="7 5"/>'
                    f'<circle cx="{x + r * 0.72:.0f}" cy="{y - r * 0.72:.0f}" r="11" fill="#ff3b6b"/>'
                    f'<text x="{x + r * 0.72:.0f}" y="{y - r * 0.72 + 4.5:.0f}" font-size="13" font-weight="700" fill="#fff" text-anchor="middle">{i + 1}</text>')
        return out


# ------------------------------------------------------------------------------------------
# I. THE COCKATRICE - a mean rooster with a serpent's tail. Easy.
def cockatrice(v, seed):
    f = Fig(seed)
    rng = f.rng
    cx, cy = 280, 520
    red, rust, ochre, moss, scale = "#b8452a", "#8a3a22", "#d9a441", "#5d6b2f", "#7d8a3a"
    if v == 0:   # Barnyard Brute: fat, low, a coiled serpent tail
        tail = [(cx + 60, cy + 40), (cx + 170, cy + 10), (cx + 210, cy - 90), (cx + 150, cy - 160), (cx + 90, cy - 120), (cx + 120, cy - 70)]
        f.limb(tail, 26, 4, scale)
        for i in range(10):
            p = tail[min(i // 2, len(tail) - 1)]
            f.blob(p[0] + rng.uniform(-10, 10), p[1] + rng.uniform(-10, 10), 7, 5, moss, n=6, sw=1.2)
        f.blob(cx, cy + 20, 120, 105, rust, n=13, wobble=0.12)
        for i in range(9):   # chest feather scallops
            a = math.pi * (0.25 + 0.06 * i)
            f.blob(cx - 30 + math.cos(a) * 60, cy + 40 + math.sin(a) * 40, 26, 18, red if i % 2 else rust, n=8, wobble=0.1)
        f.limb([(cx - 40, cy + 110), (cx - 50, cy + 170), (cx - 70, cy + 200)], 9, 5, ochre)
        f.limb([(cx + 30, cy + 110), (cx + 34, cy + 175), (cx + 54, cy + 200)], 9, 5, ochre)
        for s in (-1, 1):   # spurs and toes
            bx = cx - 60 if s < 0 else cx + 50
            for t in range(3):
                f.limb([(bx, cy + 200), (bx + (t - 1) * 22, cy + 218)], 5, 1.5, ochre, sw=1.5)
        neck = [(cx - 50, cy - 30), (cx - 80, cy - 110), (cx - 70, cy - 170)]
        f.limb(neck, 46, 34, red)
        hx, hy = cx - 70, cy - 200
        f.blob(hx, hy, 52, 44, red, n=11)
        for i in range(5):   # ragged comb
            f.blob(hx - 30 + i * 14, hy - 48 - (6 if i % 2 else 14), 11, 18, "#d23a2c", n=7, wobble=0.2)
        f.path(f"M{hx - 50},{hy + 4} L{hx - 98},{hy + 20} L{hx - 52},{hy + 26} Z", ochre)
        f.path(f"M{hx - 52},{hy + 26} L{hx - 84},{hy + 30} L{hx - 50},{hy + 36} Z", "#b88a2a")
        f.blob(hx - 30, hy + 50, 14, 20, "#d23a2c", n=7, wobble=0.25)   # wattle
        f.eye(hx - 6, hy - 6, 13, "#e8c020", slit=True, lid=0.35)
        f.hit(hx - 10, hy - 50, 30, "comb")
        f.hit(cx + 10, cy + 40, 70, "belly")
        f.hit(tail[-2][0], tail[-2][1], 28, "tail")
        notes = ["Struts left and right across the floor;", "a shot to the comb staggers it, three", "to the belly knock it over. Tail sweeps", "the lower lanes."]
    elif v == 1:   # Gutter Cock: scrawny, all neck and spite, rattlesnake tail
        tail = [(cx + 40, cy + 70), (cx + 150, cy + 120), (cx + 230, cy + 70), (cx + 220, cy - 10)]
        f.limb(tail, 18, 6, scale)
        for i in range(4):
            f.blob(cx + 222, cy - 14 - i * 12, 10, 7, "#c9b27a", n=7)
        f.blob(cx + 10, cy + 60, 80, 70, rust, n=11, wobble=0.22)
        for i in range(6):   # bald patches and stray quills
            f.blob(cx - 40 + rng.uniform(0, 90), cy + 30 + rng.uniform(0, 60), 10, 7, "#e2b49a", n=6, wobble=0.3, sw=1.2)
            f.limb([(cx - 20 + i * 18, cy), (cx - 30 + i * 22, cy - 40 - rng.uniform(0, 20))], 3, 1, rust, sw=1.2)
        f.limb([(cx - 10, cy + 120), (cx - 14, cy + 200)], 6, 4, ochre)
        f.limb([(cx + 30, cy + 120), (cx + 40, cy + 200)], 6, 4, ochre)
        neck = curve((cx - 20, cy + 10), (cx - 60, cy - 220), 0.35, 9)
        f.limb(neck, 24, 16, "#e2b49a")
        hx, hy = cx - 60, cy - 250
        f.blob(hx, hy, 40, 34, red, n=10, wobble=0.2)
        f.blob(hx + 6, hy - 40, 16, 20, "#d23a2c", n=6, wobble=0.3)
        f.path(f"M{hx - 34},{hy + 2} Q{hx - 90},{hy + 4} {hx - 80},{hy + 30} Q{hx - 60},{hy + 14} {hx - 32},{hy + 16} Z", ochre)   # crooked beak
        f.eye(hx - 6, hy - 6, 12, "#f0a020", slit=True, lid=0.5)
        f.eye(hx + 18, hy - 2, 7, "#f0a020", slit=True, lid=0.2)
        f.hit(hx, hy, 34, "head")
        f.hit(cx + 222, cy - 30, 22, "rattle")
        f.hit(cx + 10, cy + 60, 52, "body")
        notes = ["Fast and twitchy: pecks at the ball", "(knocks it back down the table).", "Hit the rattle to make it turn", "and expose its head."]
    else:   # Basilisk Hen-King: crowned, puffed up, a petrifying stare
        f.parts.append(f'<path d="M{cx - 120},{cy - 160} L{cx - 380},{cy - 40} L{cx - 380},{cy - 260} Z" fill="#b8f070" opacity="0.18" filter="url(#bloom)"/>')
        tail = [(cx + 80, cy + 60), (cx + 190, cy - 20), (cx + 160, cy - 120), (cx + 220, cy - 200)]
        f.limb(tail, 30, 3, scale)
        for i in range(7):   # proud tail plumes over the serpent tail
            a = -math.pi * 0.5 + i * 0.22
            f.limb([(cx + 60, cy - 10), (cx + 60 + math.cos(a) * 160, cy - 10 + math.sin(a) * 160)], 14, 3, "#2f5a4a" if i % 2 else "#3f7a5a", sw=1.6)
        f.blob(cx, cy + 10, 130, 125, "#c25b2a", n=14, wobble=0.1)
        for r in range(3):
            for i in range(7):
                a = math.pi * (0.15 + 0.1 * i)
                f.blob(cx - 40 + math.cos(a) * (80 - r * 24), cy + 10 + math.sin(a) * (60 - r * 18), 22, 15, ["#e07a3a", "#c25b2a", "#f0a050"][r], n=8, wobble=0.12, sw=1.3)
        f.limb([(cx - 30, cy + 120), (cx - 36, cy + 200)], 10, 6, ochre)
        f.limb([(cx + 40, cy + 120), (cx + 46, cy + 200)], 10, 6, ochre)
        hx, hy = cx - 80, cy - 150
        f.limb([(cx - 40, cy - 40), (hx, hy + 20)], 50, 40, "#c25b2a")
        f.blob(hx, hy, 56, 48, "#d0602e", n=11)
        f.path(f"M{hx - 34},{hy - 42} L{hx - 30},{hy - 86} L{hx - 12},{hy - 58} L{hx},{hy - 96} L{hx + 12},{hy - 58} L{hx + 30},{hy - 86} L{hx + 34},{hy - 42} Z", "#c9a43a", sw=2.4)   # tin crown
        for i, c in enumerate(("#7fd0ff", "#ff5050", "#7fff9a")):
            f.parts.append(f'<circle cx="{hx - 20 + i * 20}" cy="{hy - 54}" r="5" fill="{c}" stroke="#2a1a10"/>')
        f.path(f"M{hx - 54},{hy + 6} L{hx - 104},{hy + 18} L{hx - 54},{hy + 28} Z", ochre)
        f.eye(hx - 14, hy - 8, 15, "#b8f070", slit=True, glow=True)
        f.hit(hx - 14, hy - 8, 26, "eye (gaze)")
        f.hit(hx, hy - 60, 30, "crown")
        f.hit(cx, cy + 20, 80, "breast")
        notes = ["Its stare freezes the ball for a", "second (a stone grey ball on the", "table). Knock the crown off to", "end the stares, then the breast."]
    names = ["BARNYARD BRUTE", "GUTTER COCK", "HEN-KING BASILISK"]
    return f, names[v], notes, [red, rust, ochre, moss]


# II. THE BONE TINKERER - skeleton mage who made the cockatrice
def skelmage(v, seed):
    f = Fig(seed)
    rng = f.rng
    cx, cy = 280, 500
    bone, boneD, robe, robeD, glow = "#e8dcc0", "#b8a886", "#3e3550", "#2a2238", "#9cf0ff"
    if v == 0:   # hunched, staff with an egg crystal, a chick in the ribcage
        f.path(smooth(wob(rng, [(cx - 120, cy + 300), (cx - 90, cy + 40), (cx - 40, cy - 60), (cx + 50, cy - 70), (cx + 110, cy + 30), (cx + 140, cy + 300)], 6)), robe)
        for i in range(6):   # tattered hem
            f.path(f"M{cx - 120 + i * 45},{cy + 290} l20,{rng.uniform(30, 60):.0f} l20,{-rng.uniform(20, 50):.0f} Z", robeD, sw=1.5)
        f.blob(cx, cy + 10, 62, 72, "#1c1626", n=10, wobble=0.1)   # open robe, ribcage
        for i in range(5):
            y = cy - 30 + i * 18
            f.path(f"M{cx - 4},{y} Q{cx - 50},{y + 4} {cx - 44},{y + 18}", "none", stroke=bone, sw=5)
            f.path(f"M{cx + 4},{y} Q{cx + 50},{y + 4} {cx + 44},{y + 18}", "none", stroke=bone, sw=5)
        f.path(f"M{cx},{cy - 40} L{cx},{cy + 80}", "none", stroke=bone, sw=6)
        f.blob(cx + 6, cy + 40, 14, 12, "#f0d040", n=8)    # the chick
        f.eye(cx + 2, cy + 36, 3, "#202020")
        f.path(f"M{cx + 16},{cy + 40} l10,2 l-10,4 Z", "#e08020", sw=1)
        hx, hy = cx - 10, cy - 120   # skull, hood
        f.path(smooth(wob(rng, [(hx - 80, hy + 40), (hx - 60, hy - 60), (hx, hy - 100), (hx + 70, hy - 50), (hx + 80, hy + 50)], 5)), robeD)
        f.blob(hx, hy, 46, 52, bone, n=10, wobble=0.1)
        f.blob(hx - 16, hy - 4, 13, 15, "#1a1010", n=7)
        f.blob(hx + 18, hy - 2, 10, 12, "#1a1010", n=7)
        f.parts.append(f'<circle cx="{hx - 16}" cy="{hy - 4}" r="4" fill="{glow}" filter="url(#bloom)"/><circle cx="{hx + 18}" cy="{hy - 2}" r="3" fill="{glow}"/>')
        f.path(f"M{hx - 22},{hy + 30} L{hx + 22},{hy + 30}", "none", stroke="#1a1010", sw=2)
        for i in range(6):
            f.path(f"M{hx - 18 + i * 7},{hy + 26} l0,9", "none", stroke="#1a1010", sw=1.5)
        sx = cx - 150   # staff and its egg crystal
        f.limb([(sx, cy + 300), (sx + 10, cy), (sx - 6, cy - 200), (sx + 4, cy - 260)], 6, 5, "#6a4a2a")
        f.parts.append(f'<ellipse cx="{sx + 4}" cy="{cy - 300}" rx="40" ry="52" fill="{glow}" opacity="0.25" filter="url(#bloom)"/>')
        f.blob(sx + 4, cy - 300, 24, 32, "#c8f8ff", n=9, wobble=0.06)
        f.limb([(cx - 60, cy - 30), (sx + 40, cy - 60), (sx + 8, cy - 110)], 9, 6, bone)   # arm
        for t in range(4):
            f.limb([(sx + 8, cy - 110), (sx - 4 + t * 7, cy - 135)], 3, 1.5, bone, sw=1.4)
        f.hit(sx + 4, cy - 300, 36, "egg crystal")
        f.hit(hx, hy, 50, "skull")
        f.hit(cx + 6, cy + 30, 40, "cage")
        notes = ["Hovers behind its staff. The egg", "crystal hatches cockatrice chicks", "(small walking targets) until it", "breaks. Free the chick: big bonus."]
    elif v == 1:   # tall and gaunt, antler crown, lantern, bird skulls on its belt
        f.path(smooth(wob(rng, [(cx - 70, cy + 300), (cx - 50, cy - 60), (cx, cy - 110), (cx + 50, cy - 60), (cx + 80, cy + 300)], 5)), "#2d3a2e")
        for i in range(5):
            bx = cx - 50 + i * 26
            f.blob(bx, cy + 40, 10, 9, bone, n=7)
            f.path(f"M{bx - 8},{cy + 44} l-12,4 l12,2 Z", boneD, sw=1)
        f.path(f"M{cx - 60},{cy + 30} L{cx + 70},{cy + 30}", "none", stroke="#5a3a24", sw=6)
        hx, hy = cx, cy - 160
        for s in (-1, 1):   # antlers
            base = (hx + s * 20, hy - 30)
            f.limb(curve(base, (hx + s * 110, hy - 150), -0.3 * s, 8), 7, 2, "#cdb990")
            for t in (0.4, 0.7):
                p = (hx + s * (20 + 90 * t), hy - 30 - 120 * t)
                f.limb([p, (p[0] + s * 40, p[1] - 10)], 4, 1.5, "#cdb990", sw=1.5)
        f.blob(hx, hy, 34, 56, bone, n=10, wobble=0.08)   # long horse-like skull
        f.eye(hx - 12, hy - 14, 8, "#ffb040", glow=True)
        f.eye(hx + 12, hy - 12, 8, "#ffb040", glow=True)
        f.path(f"M{hx - 14},{hy + 34} Q{hx},{hy + 44} {hx + 14},{hy + 34}", "none", stroke="#1a1010", sw=2)
        lx, ly = cx + 150, cy - 40   # lantern on a crook
        f.limb([(cx + 40, cy - 70), (cx + 120, cy - 120), (lx, ly - 70)], 7, 5, bone)
        f.path(f"M{lx},{ly - 70} L{lx},{ly - 30}", "none", stroke="#3a2a20", sw=2)
        f.parts.append(f'<circle cx="{lx}" cy="{ly}" r="46" fill="#ffb040" opacity="0.25" filter="url(#bloom)"/>')
        f.path(f"M{lx - 22},{ly - 30} L{lx + 22},{ly - 30} L{lx + 16},{ly + 30} L{lx - 16},{ly + 30} Z", "#ffd080", sw=2.4)
        f.hit(lx, ly, 34, "lantern")
        f.hit(hx, hy - 10, 46, "skull")
        f.hit(cx, cy + 40, 50, "skull belt")
        notes = ["Stalks the back row. Its lantern", "lights the table dark: break it and", "the lights come back. Each bird", "skull on the belt is a drop target."]
    else:   # the mad tinkerer: goggles, tool arms, a cauldron of eggs
        f.path(smooth(wob(rng, [(cx - 90, cy + 150), (cx - 70, cy - 40), (cx, cy - 80), (cx + 70, cy - 40), (cx + 90, cy + 150)], 5)), "#5a3a5a")
        f.blob(cx, cy + 210, 140, 70, "#3a3a3a", n=12, wobble=0.06)   # cauldron
        f.blob(cx, cy + 160, 130, 26, "#6a5a3a", n=12, wobble=0.04)
        for i in range(4):
            f.blob(cx - 60 + i * 40, cy + 150, 16, 20, "#e8e0d0", n=8, wobble=0.08, sw=1.5)
        f.parts.append(f'<ellipse cx="{cx}" cy="{cy + 150}" rx="140" ry="40" fill="#7cff9a" opacity="0.18" filter="url(#bloom)"/>')
        hx, hy = cx, cy - 130
        f.blob(hx, hy, 54, 50, bone, n=10)
        for s in (-1, 1):   # goggles
            f.parts.append(f'<circle cx="{hx + s * 22}" cy="{hy - 8}" r="20" fill="#b07a30" stroke="#2a1a10" stroke-width="2.2"/>'
                           f'<circle cx="{hx + s * 22}" cy="{hy - 8}" r="13" fill="#7cff9a" opacity="0.9"/>'
                           f'<circle cx="{hx + s * 22 - 4}" cy="{hy - 12}" r="4" fill="#fff"/>')
        f.path(f"M{hx - 70},{hy - 14} L{hx + 70},{hy - 14}", "none", stroke="#5a3a24", sw=4)
        for i in range(7):
            f.path(f"M{hx - 21 + i * 7},{hy + 28} l0,10", "none", stroke="#1a1010", sw=2)
        tools = [((cx - 70, cy - 20), (cx - 190, cy - 80), "wrench"), ((cx + 70, cy - 20), (cx + 190, cy - 120), "ladle")]
        for (a, b, kind) in tools:
            f.limb([a, ((a[0] + b[0]) / 2, a[1] + 30), b], 9, 6, bone)
            if kind == "wrench":
                f.path(f"M{b[0] - 20},{b[1] - 22} a22,22 0 1,0 30,-6 l-12,10 l-8,-12 Z", "#8a8a90")
            else:
                f.blob(b[0] + 10, b[1] - 20, 22, 16, "#8a8a90", n=9, wobble=0.05)
        f.hit(hx + 22, hy - 8, 26, "goggle")
        f.hit(hx - 22, hy - 8, 26, "goggle")
        f.hit(cx, cy + 190, 80, "cauldron")
        notes = ["Stirs a cauldron that spits", "eggs onto the table (multiball).", "Smash both goggle lenses to", "blind it, then sink the cauldron."]
    names = ["THE BONE TINKERER", "THE ANTLERED WARDEN", "THE MAD MENDER"]
    return f, names[v], notes, [bone, robe, glow, "#6a4a2a"]


# III. THE ADEPT SORCERER
def sorcerer(v, seed):
    f = Fig(seed)
    rng = f.rng
    cx, cy = 280, 520
    if v == 0:   # long-nosed, braided beard of charms, runes orbiting
        robe, trim, skin, rune = "#2c4a6a", "#c9a43a", "#c9a07a", "#ffb0ff"
        f.path(smooth(wob(rng, [(cx - 150, cy + 290), (cx - 70, cy - 60), (cx, cy - 90), (cx + 70, cy - 60), (cx + 150, cy + 290)], 6)), robe)
        f.path(f"M{cx - 150},{cy + 290} Q{cx},{cy + 250} {cx + 150},{cy + 290}", "none", stroke=trim, sw=6)
        for i in range(5):
            f.path(f"M{cx - 50 + i * 25},{cy - 40} L{cx - 60 + i * 30},{cy + 260}", "none", stroke="#3a6a90", sw=2)
        hx, hy = cx, cy - 140
        f.path(smooth(wob(rng, [(hx - 70, hy + 10), (hx - 20, hy - 190), (hx + 30, hy - 250), (hx + 20, hy - 170), (hx + 70, hy + 10)], 4)), robe)   # crooked hat
        f.blob(hx, hy + 6, 82, 16, "#22405a", n=12, wobble=0.05)
        f.blob(hx, hy + 40, 40, 46, skin, n=10)
        f.limb([(hx - 4, hy + 34), (hx - 30, hy + 70), (hx - 46, hy + 80)], 9, 4, "#b88a66")   # long nose
        f.eye(hx - 14, hy + 26, 7, "#7a40c0", lid=0.4)
        f.eye(hx + 16, hy + 24, 9, "#7a40c0", lid=0.25)
        beard = [(hx, hy + 80), (hx + 6, hy + 150), (hx - 4, hy + 230)]
        f.limb(beard, 26, 5, "#d8d0c0")
        for i, y in enumerate((hy + 130, hy + 180, hy + 215)):
            f.blob(hx + rng.uniform(-4, 4), y, 9, 7, ["#c9a43a", "#7fd0a0", "#d06060"][i], n=7)
        for i in range(5):   # orbiting runes
            a = i * 2 * math.pi / 5 + 0.3
            rx, ry = cx + math.cos(a) * 200, cy - 80 + math.sin(a) * 70
            f.parts.append(f'<circle cx="{rx:.0f}" cy="{ry:.0f}" r="26" fill="{rune}" opacity="0.22" filter="url(#bloom)"/>')
            f.path(f"M{rx - 12:.0f},{ry + 12:.0f} L{rx:.0f},{ry - 14:.0f} L{rx + 12:.0f},{ry + 12:.0f} M{rx - 14:.0f},{ry:.0f} L{rx + 14:.0f},{ry:.0f}", "none", stroke=rune, sw=3)
            if i < 3:
                f.hit(int(rx), int(ry), 24, "rune")
        f.hit(hx, hy + 40, 44, "face")
        notes = ["Five runes circle it and shield it;", "each rune hit dims one. With the", "shield down, three shots to the", "face. It teleports between rounds."]
        pal = [robe, trim, skin, rune]
    elif v == 1:   # moth-winged sorceress in a bark mask
        wing, wingD, mask, robe = "#b99a6a", "#7a5f3e", "#6a4a2e", "#4a2a3a"
        for s in (-1, 1):   # moth wings with eye spots
            f.path(smooth(wob(rng, [(cx, cy - 60), (cx + s * 120, cy - 230), (cx + s * 250, cy - 200), (cx + s * 230, cy - 40), (cx + s * 90, cy)], 6)), wing)
            f.path(smooth(wob(rng, [(cx, cy - 10), (cx + s * 160, cy + 30), (cx + s * 200, cy + 150), (cx + s * 90, cy + 140)], 6)), wingD)
            f.eye(cx + s * 160, cy - 130, 22, "#e0a020", glow=True)
            f.hit(cx + s * 160, cy - 130, 34, "wing eye")
        f.path(smooth(wob(rng, [(cx - 70, cy + 290), (cx - 40, cy - 60), (cx + 40, cy - 60), (cx + 70, cy + 290)], 5)), robe)
        hx, hy = cx, cy - 110
        f.blob(hx, hy, 42, 52, "#d8c0a0", n=10)
        f.path(smooth(wob(rng, [(hx - 46, hy - 10), (hx - 30, hy - 50), (hx, hy - 60), (hx + 30, hy - 50), (hx + 46, hy - 10), (hx + 30, hy + 20), (hx - 30, hy + 20)], 3)), mask)
        f.eye(hx - 16, hy - 16, 8, "#ffe080", slit=True)
        f.eye(hx + 16, hy - 16, 8, "#ffe080", slit=True)
        for s in (-1, 1):   # feathered antennae
            f.limb(curve((hx + s * 14, hy - 56), (hx + s * 60, hy - 150), -0.2 * s, 7), 3, 1.5, "#3a2a20", sw=1.5)
            for k in range(6):
                p = (hx + s * (14 + k * 8), hy - 56 - k * 16)
                f.path(f"M{p[0]},{p[1]} l{s * 12},-4", "none", stroke="#3a2a20", sw=1.2)
        f.hit(hx, hy - 16, 36, "mask")
        notes = ["Flutters across the top. The eye", "spots on its wings dazzle (the", "flippers stutter); hit both, then", "crack the bark mask."]
        pal = [wing, wingD, mask, robe]
    else:   # the bark warlock: a face in a gnarled trunk, sigils glowing in the cracks
        bark, barkD, moss, sig = "#6a4a30", "#4a3220", "#6a8a3a", "#ff8a3a"
        f.path(smooth(wob(rng, [(cx - 130, cy + 300), (cx - 90, cy + 60), (cx - 110, cy - 140), (cx - 40, cy - 260), (cx + 50, cy - 250), (cx + 120, cy - 120), (cx + 90, cy + 60), (cx + 140, cy + 300)], 8)), bark)
        for i in range(9):   # bark furrows
            x = cx - 90 + i * 22
            f.path(smooth(wob(rng, [(x, cy + 290), (x + rng.uniform(-10, 10), cy + 100), (x + rng.uniform(-20, 20), cy - 100)], 4), closed=False), "none", stroke=barkD, sw=3)
        for s in (-1, 1):   # root arms
            f.limb([(cx + s * 90, cy + 20), (cx + s * 170, cy - 10), (cx + s * 230, cy + 60), (cx + s * 260, cy + 40)], 22, 5, bark)
        for i in range(7):
            f.blob(cx - 110 + rng.uniform(0, 220), cy - 230 + rng.uniform(0, 120), 22, 12, moss, n=8, wobble=0.3, sw=1.2)
        hx, hy = cx, cy - 90
        f.blob(hx - 30, hy, 20, 14, "#1a0e08", n=8, wobble=0.2)
        f.blob(hx + 30, hy - 4, 16, 12, "#1a0e08", n=8, wobble=0.2)
        f.parts.append(f'<circle cx="{hx - 30}" cy="{hy}" r="7" fill="{sig}" filter="url(#bloom)"/><circle cx="{hx + 30}" cy="{hy - 4}" r="6" fill="{sig}" filter="url(#bloom)"/>')
        f.path(f"M{hx - 34},{hy + 60} Q{hx},{hy + 40} {hx + 30},{hy + 64} Q{hx},{hy + 80} {hx - 34},{hy + 60} Z", "#1a0e08")
        for (sx, sy) in ((cx - 50, cy + 110), (cx + 40, cy + 160), (cx - 10, cy + 230)):
            f.parts.append(f'<path d="M{sx - 12},{sy} L{sx},{sy - 16} L{sx + 12},{sy} L{sx},{sy + 16} Z" fill="none" stroke="{sig}" stroke-width="3" filter="url(#bloom)"/>')
            f.hit(sx, sy, 22, "sigil")
        f.hit(hx, hy + 30, 50, "face")
        notes = ["Rooted in the floor; its root arms", "slap balls back at the flippers.", "Burn out the three sigils in its", "trunk, then the face."]
        pal = [bark, barkD, moss, sig]
    names = ["THE RUNE ADEPT", "THE MOTH WITCH", "THE BARK WARLOCK"]
    return f, names[v], notes, pal


# IV. THE BIG MONSTER
def monster(v, seed):
    f = Fig(seed)
    rng = f.rng
    cx, cy = 280, 520
    if v == 0:   # the tower wyrm: a huge gnarled head through the floor, many eyes
        sc, scD, horn, eye = "#4a6a4a", "#2e4a30", "#d8c8a0", "#ffd030"
        f.blob(cx, cy + 260, 250, 60, "#3a3028", n=14, wobble=0.2)   # broken floor
        for i in range(8):
            f.blob(cx - 220 + i * 62, cy + 250 + rng.uniform(-20, 20), 26, 14, "#6a6058", n=6, wobble=0.3, sw=1.5)
        f.path(smooth(wob(rng, [(cx - 200, cy + 260), (cx - 220, cy + 40), (cx - 160, cy - 160), (cx, cy - 230), (cx + 160, cy - 160), (cx + 220, cy + 40), (cx + 200, cy + 260)], 10)), sc)
        for s in (-1, 1):   # horns
            f.limb(curve((cx + s * 120, cy - 150), (cx + s * 250, cy - 330), 0.3 * s, 9), 30, 4, horn)
            f.limb(curve((cx + s * 60, cy - 210), (cx + s * 110, cy - 330), 0.2 * s, 7), 16, 3, horn)
        for r in range(4):   # scales
            for i in range(7):
                f.blob(cx - 150 + i * 50 + (r % 2) * 25, cy - 100 + r * 60, 24, 16, scD, n=7, wobble=0.15, sw=1.2)
        f.path(f"M{cx - 150},{cy + 120} Q{cx},{cy + 210} {cx + 150},{cy + 120} Q{cx},{cy + 160} {cx - 150},{cy + 120} Z", "#1a0e08")   # maw
        for i in range(9):
            x = cx - 130 + i * 32
            f.path(f"M{x - 9},{cy + 128 + abs(i - 4) * 5} L{x},{cy + 160 + abs(i - 4) * 3} L{x + 9},{cy + 130 + abs(i - 4) * 5} Z", horn, sw=1.2)
        for (ex, ey, r) in ((cx - 70, cy - 40, 26), (cx + 70, cy - 46, 26), (cx - 130, cy + 10, 14), (cx + 130, cy + 6, 14), (cx, cy - 110, 18)):
            f.eye(ex, ey, r, eye, slit=True, glow=True)
            f.hit(ex, ey, r + 12, "eye")
        notes = ["Fills the top of the floor. Five", "eyes, each a target; its breath", "sweeps a lane every few seconds.", "Shut every eye to win the tower."]
        pal = [sc, scD, horn, eye]
    elif v == 1:   # the gloam: a shaggy giant, lantern eyes, root hands gripping the table
        fur, furD, eye, root = "#4a4a3a", "#2e2e24", "#ffe070", "#5a4030"
        f.path(smooth(wob(rng, [(cx - 240, cy + 280), (cx - 230, cy - 40), (cx - 120, cy - 240), (cx + 120, cy - 240), (cx + 230, cy - 40), (cx + 240, cy + 280)], 14)), fur)
        for i in range(28):   # shag
            x = cx - 220 + rng.uniform(0, 440)
            y = cy - 200 + rng.uniform(0, 460)
            f.limb([(x, y), (x + rng.uniform(-10, 10), y + rng.uniform(30, 60))], 7, 1, furD, sw=1)
        for s in (-1, 1):   # root hands gripping the table edges
            f.limb([(cx + s * 200, cy + 100), (cx + s * 260, cy + 180), (cx + s * 250, cy + 260)], 34, 14, root)
            for t in range(4):
                f.limb([(cx + s * 250, cy + 260), (cx + s * (220 + t * 16), cy + 300)], 8, 2, root, sw=1.5)
        for (ex, ey) in ((cx - 60, cy - 90), (cx + 60, cy - 96)):
            f.parts.append(f'<circle cx="{ex}" cy="{ey}" r="48" fill="{eye}" opacity="0.3" filter="url(#bloom)"/>')
            f.blob(ex, ey, 26, 22, eye, n=9, wobble=0.08)
            f.parts.append(f'<circle cx="{ex}" cy="{ey}" r="8" fill="#3a2a10"/>')
            f.hit(ex, ey, 36, "lantern eye")
        f.blob(cx, cy - 20, 30, 40, "#6a5a48", n=8, wobble=0.15)   # nose
        f.path(f"M{cx - 90},{cy + 70} Q{cx},{cy + 110} {cx + 90},{cy + 70}", "none", stroke="#1a1408", sw=5)
        f.hit(cx, cy + 80, 60, "mouth")
        notes = ["Too big for the floor: it leans in", "over the table. Its hands grab the", "outlanes shut. Dim both lantern", "eyes, then feed it the ball."]
        pal = [fur, furD, eye, root]
    else:   # the toad king: a crowned giant toad, tongue lashes
        skin, skinD, belly, crown = "#6a8a3a", "#4a6a2a", "#d8c88a", "#c9a43a"
        f.blob(cx, cy + 60, 240, 190, skin, n=16, wobble=0.08)
        f.blob(cx, cy + 120, 170, 120, belly, n=14, wobble=0.06)
        for i in range(16):   # warts
            a = rng.uniform(0, 2 * math.pi)
            f.blob(cx + math.cos(a) * rng.uniform(120, 220), cy + 30 + math.sin(a) * rng.uniform(60, 150), rng.uniform(8, 16), rng.uniform(6, 12), skinD, n=7, wobble=0.2, sw=1.2)
        for s in (-1, 1):
            f.blob(cx + s * 110, cy - 110, 56, 50, skin, n=11)
            f.eye(cx + s * 110, cy - 116, 30, "#e0a020", slit=False, lid=0.35)
            f.hit(cx + s * 110, cy - 116, 40, "eye")
        f.path(f"M{cx - 60},{cy - 150} L{cx - 50},{cy - 210} L{cx - 20},{cy - 170} L{cx},{cy - 220} L{cx + 20},{cy - 170} L{cx + 50},{cy - 210} L{cx + 60},{cy - 150} Z", crown, sw=2.4)
        f.path(f"M{cx - 200},{cy + 10} Q{cx},{cy + 80} {cx + 200},{cy + 10}", "none", stroke="#2a1a10", sw=5)
        f.limb([(cx + 40, cy + 40), (cx + 120, cy + 160), (cx + 60, cy + 260), (cx - 20, cy + 300)], 22, 14, "#d05060")   # tongue
        f.blob(cx - 26, cy + 300, 26, 20, "#d05060", n=8)
        f.hit(cx, cy - 190, 34, "crown")
        f.hit(cx - 20, cy + 290, 34, "tongue tip")
        notes = ["Sits on the drain end of the floor.", "Its tongue snatches the ball and", "spits it back. Hit the tongue tip", "while it's out, the eyes, the crown."]
        pal = [skin, skinD, belly, crown]
    names = ["THE TOWER WYRM", "THE GLOAM", "THE TOAD KING"]
    return f, names[v], notes, pal


BOSSES = [
    ("I", "THE COCKATRICE", "Floor 3: easy. A mean rooster with a serpent's tail.", cockatrice),
    ("II", "THE SKELETON MAGE", "Floor 6: the one who made the cockatrice.", skelmage),
    ("III", "THE ADEPT SORCERER", "Floor 9: a true master of the tower's magic.", sorcerer),
    ("IV", "THE BIG MONSTER", "Floor 12: the thing the tower was built to hold.", monster),
]


def sheet(idx):
    num, title, sub, fn = BOSSES[idx]
    cards = ""
    for v in range(3):
        f, name, notes, pal = fn(v, 1000 * idx + 17 * v + 3)
        x0 = 40 + v * (CARD_W + 30)
        sw = "".join(f'<rect x="{x0 + 24 + i * 34}" y="{150 + CARD_H - 70}" width="28" height="28" rx="4" fill="{c}" stroke="#2a1a10"/>' for i, c in enumerate(pal))
        lines = "".join(f'<text x="{x0 + 24}" y="{150 + 640 + 22 * i + 60}" font-size="19" fill="#3a2a1a">{t}</text>' for i, t in enumerate(notes))
        cards += (f'<g><rect x="{x0}" y="150" width="{CARD_W}" height="{CARD_H}" rx="14" fill="#efe4c8" stroke="#6a5030" stroke-width="2"/>'
                  f'<rect x="{x0 + 14}" y="164" width="{CARD_W - 28}" height="620" rx="8" fill="url(#bg{idx})"/>'
                  f'<clipPath id="c{idx}{v}"><rect x="{x0 + 14}" y="164" width="{CARD_W - 28}" height="620" rx="8"/></clipPath>'
                  f'<g clip-path="url(#c{idx}{v})"><g transform="translate({x0 + 14},164) scale({0.8 if idx == 3 else 0.95}) translate({60 if idx == 3 else 14},{-90 if idx == 3 else -150})" filter="url(#rough)">{f.svg()}</g></g>'
                  f'<text x="{x0 + 24}" y="{150 + 640 + 30}" font-size="28" font-weight="700" fill="#2a1a10" letter-spacing="1">{chr(65 + v)}  {name}</text>'
                  f'{lines}{sw}'
                  f'<text x="{x0 + CARD_W - 24}" y="{150 + CARD_H - 48}" font-size="15" fill="#7a6040" text-anchor="end">dashed rings: hit boxes</text></g>')
    bgs = ["#d8c9a0", "#b9b3c4", "#a9b8c0", "#b4a890"]
    return f'''<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}" font-family="Georgia, 'DejaVu Serif', serif">
<defs>
  <filter id="rough" x="-5%" y="-5%" width="110%" height="110%"><feTurbulence type="fractalNoise" baseFrequency="0.035" numOctaves="2" seed="{idx + 4}"/><feDisplacementMap in="SourceGraphic" scale="5"/></filter>
  <filter id="bloom" x="-50%" y="-50%" width="200%" height="200%"><feGaussianBlur stdDeviation="8"/></filter>
  <radialGradient id="bg{idx}" cx="50%" cy="40%" r="75%"><stop offset="0" stop-color="#fbf4df"/><stop offset="1" stop-color="{bgs[idx]}"/></radialGradient>
</defs>
<rect width="{W}" height="{H}" fill="#2a2018"/>
<text x="40" y="72" font-size="46" font-weight="700" fill="#f0e2bc" letter-spacing="2">THE TOWER  ·  BOSS {num}: {title}</text>
<text x="40" y="112" font-size="22" fill="#c9b48a">{sub}  Three directions to choose from: pick one, or mix parts.</text>
{cards}
</svg>'''


def figures(out):
    """The chosen designs (variant A of each boss) as transparent PNGs plus their hit boxes,
    the starting art for tools/art/make_boss_art.py."""
    import json
    from PIL import Image
    os.makedirs(out, exist_ok=True)
    slugs = ["cockatrice", "skeleton_mage", "sorcerer", "wyrm"]
    for i, (num, title, sub, fn) in enumerate(BOSSES):
        f, name, notes, pal = fn(0, 1000 * i + 3)
        svg = (f'<svg xmlns="http://www.w3.org/2000/svg" width="1120" height="1600" viewBox="0 60 560 800">'
               f'<defs><filter id="rough" x="-5%" y="-5%" width="110%" height="110%"><feTurbulence type="fractalNoise" baseFrequency="0.035" numOctaves="2" seed="{i + 4}"/>'
               f'<feDisplacementMap in="SourceGraphic" scale="5"/></filter><filter id="bloom" x="-50%" y="-50%" width="200%" height="200%"><feGaussianBlur stdDeviation="8"/></filter></defs>'
               f'<g filter="url(#rough)">{f.svg(rings=False)}</g></svg>')
        base = os.path.join(out, f"boss{i + 1}_{slugs[i]}")
        with open(base + ".svg", "w") as fh:
            fh.write(svg)
        subprocess.run(["rsvg-convert", "-o", base + "_full.png", base + ".svg"], check=True)
        im = Image.open(base + "_full.png").convert("RGBA")
        x0, y0, x1, y1 = im.getbbox()
        pad = 8
        x0, y0, x1, y1 = max(0, x0 - pad), max(0, y0 - pad), min(im.width, x1 + pad), min(im.height, y1 + pad)
        im.crop((x0, y0, x1, y1)).save(base + ".png")
        os.remove(base + "_full.png")
        os.remove(base + ".svg")
        hits = [{"x": round((hx * 2) - x0, 1), "y": round((hy - 60) * 2 - y0, 1), "r": round(hr * 2, 1), "label": lab}
                for hx, hy, hr, lab in f.hits]
        with open(base + ".json", "w") as fh:
            json.dump({"name": name, "hits": hits, "notes": " ".join(notes)}, fh, indent=2)
        print(base + ".png")


def main():
    if len(sys.argv) > 2 and sys.argv[1] == "--figures":
        figures(sys.argv[2])
        return
    out = sys.argv[1] if len(sys.argv) > 1 else "boss_sheets"
    os.makedirs(out, exist_ok=True)
    for i in range(4):
        svg = os.path.join(out, f"tower_boss_{i + 1}.svg")
        with open(svg, "w") as f:
            f.write(sheet(i))
        png = svg[:-4] + ".png"
        try:
            subprocess.run(["rsvg-convert", "-o", png, svg], check=True)
            print(png)
        except Exception as e:  # noqa: BLE001
            print("svg only:", svg, e)


if __name__ == "__main__":
    main()
