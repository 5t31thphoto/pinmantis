#!/usr/bin/env python3
"""LEGEND OF THE MANTIS - jungle ruins of a lost kingdom (Mayan / Olmec).

A colossal stone head (its mouth is the scoop), a stone bridge ramp that
cracks and falls, a boulder that rolls across the ruins, a bank of five
glyph stones, and the labyrinth ramp: tilt the device to roll the ball
through a stone maze to the golden plates.
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np  # noqa: E402

import bake  # noqa: E402
from tablekit import Kit, M_METAL, M_STONE  # noqa: E402

bake.PBR[bake.STONE] = ((166, 154, 126), 0, 0.84, 0, 0.1, "stone", 0)
K = Kit("legend", lane=True)
K.shell(top_y=118)
cx = K.cx
JADE = (40, 200, 140)
GOLD = (232, 182, 70)

# Layout from tools/study/PLAYBOOK.md (every shot sits on a measured shot line):
#  * the stone head's mouth (the scoop) is the centre shot, open and in front of everything
#  * BRIDGE: a left ramp mouth on the right flipper's cross line (76-82% avg). It climbs the left
#    side, crosses the top of the ruins as a stone bridge and comes down the right side onto the
#    right inlane, slow enough to trap (a repeatable ramp loop)
#  * MAZE: the right ramp mouth on the left flipper's cross line; it drops the ball into the
#    jungle bumpers, or into the labyrinth when the glyphs have opened it
#  * glyph stones: a 3-bank low left (right flipper) and a 2-bank low right (left flipper), side
#    banks being the safe ones to hit (9% drain after a hit, measured)
#  * jungle pop bumpers up top left: the safe, lively spot, fed by the MAZE ramp
#  * the boulder rolls across the ruins in front of the head: a timed shot
#  * wall kickers save the balls that come down the walls


def face(x, y, fx):
    return math.degrees(math.atan2(398 - y, fx - x))


def toward(x, y, fx):
    """entry direction (deg) of a mouth at x,y for a shot from the flipper sweet spot at fx"""
    return math.degrees(math.atan2(y - 398, x - fx))


head = [(cx - 26, 94), (cx + 26, 94), (cx + 31, 110), (cx + 27, 138), (cx + 14, 148), (cx - 14, 148), (cx - 27, 138), (cx - 31, 110)]
K.wall_block(head, M_STONE, height=17, material=bake.STONE)
K.scoop("HEAD", cx, 160, 62, 380, r=10)
K.lamp("HEAD", cx, 178, 4.5, (255, 190, 60))
# glyph stones: 3-bank low left, 2-bank low right, each stone facing its flipper
GLY = [(50, 246, 120), (60, 228, 120), (70, 210, 120), (152, 214, 96), (164, 232, 96)]
for i, (x, y, fx) in enumerate(GLY):
    K.drop(f"GLYPH{i}", x, y, 14, face(x, y, fx))
    a = math.radians(face(x, y, fx))
    K.lamp(f"GLYPH{i}", x + math.cos(a) * 11, y + math.sin(a) * 11, 3.0, JADE)
# the bridge ramp: up the left, over the top, down the right to the right inlane
bridge = [(40, 172, 0), (32, 140, 10), (36, 104, 18), (56, 74, 24), (90, 56, 28), (130, 54, 28), (166, 70, 24),
          (186, 104, 18), (193, 170, 10), (191, 342, 4)]
K.ramp("BRIDGE", (42, 178), toward(42, 178, 120), bridge, (-50, 220), color=(150, 120, 80), min_speed=360)
K.lamp("BRIDGE", 52, 204, 4.2, (255, 140, 40))
# the labyrinth ramp: up the right side, then into the jungle (or the maze when it's open)
maze = [(176, 172, 0), (184, 140, 10), (180, 112, 16), (164, 92, 20), (140, 84, 20)]
K.ramp("MAZE", (174, 178), toward(174, 178, 96), maze, (-260, 120), color=(60, 210, 150), min_speed=360)
K.lamp("MAZE", 164, 204, 4.6, JADE)
# jungle pop bumpers, top left
K.bumper("B0", 52, 102, 9, cap=JADE, ring=(200, 190, 160))
K.bumper("B1", 82, 84, 9, cap=JADE, ring=(200, 190, 160))
K.bumper("B2", 70, 126, 9, cap=JADE, ring=(200, 190, 160))
K.wall_kickers()
for k in range(4):
    K.lamp(f"RELIC{k}", cx - 24 + k * 16, 300, 3.4, GOLD)


def art(cv, h, mat):
    floor = cv.mask_polys(K.floor)
    mat[floor] = bake.STONE
    # flagstones: grout lines on a staggered grid
    row = np.floor(cv.Y / 22).astype(int)
    xs = cv.X + (row % 2) * 13
    grout = floor & ((np.mod(cv.Y, 22) < 0.9) | (np.mod(xs, 26) < 0.9))
    h[grout] -= 0.9
    cv.pcol[grout] = bake.srgb_to_lin((70, 64, 52))
    mat[grout] = bake.PAINTC
    # the boulder's channel across the ruins, in front of the head
    ch = floor & (np.abs((cv.Y - 196) - (cv.X - 186) * -0.06) < 7) & (cv.X > 34) & (cv.X < 190)
    h[ch] -= 1.6
    # vines creeping in from the walls
    rng = np.random.default_rng(5)
    for v in range(9):
        x0 = 18 if v % 2 == 0 else 198
        y0 = 130 + v * 22
        pts = [(x0, y0)]
        for k in range(10):
            x0 += (6 if v % 2 == 0 else -6) + rng.uniform(-3, 3)
            y0 += rng.uniform(-4, 6)
            pts.append((x0, y0))
        for a, b in zip(pts, pts[1:]):
            d = cv.seg_dist(a, b)
            m = floor & (d < 1.1)
            mat[m] = bake.PAINTC
            cv.pcol[m] = bake.srgb_to_lin((40, 86, 30))
            h[m] += 0.6
            for leaf in range(2):
                lx, ly = b[0] + rng.uniform(-4, 4), b[1] + rng.uniform(-4, 4)
                lm = floor & (cv.radius(lx, ly) < 2.0)
                mat[lm] = bake.JADE
                cv.pcol[lm] = bake.srgb_to_lin((50, 120, 40))
    # carved face on the stone head
    for (ex, ey) in ((cx - 11, 112), (cx + 11, 112)):
        m = cv.mask_circle(ex, ey, 3.8)
        h[m] -= 1.5
    lip = cv.mask_polys([[(cx - 13, 132), (cx + 13, 132), (cx + 10, 138), (cx - 10, 138)]])
    h[lip] -= 1.2
    # jade inlay: the tree of life medallion on the lower playfield
    ring = floor & (np.abs(cv.radius(cx, 330) - 30) < 1.0)
    mat[ring] = bake.GOLDPRINT


K.glyphs("☀", cx, 330, 26, (60, 150, 110))
K.text("LEGEND OF THE MANTIS", cx, 368, 5.4, GOLD)
K.text("SEEK THE PLATES", cx, 268, 4.0, (200, 180, 130))

lights = [
    bake.Light((cx - 40, 110, 180), (1.0, 0.92, 0.75), 1.5, cone=(0.2, 0.1, -1), cone_pow=3.0),   # shafts of sun
    bake.Light((cx + 50, 280, 170), (0.95, 0.9, 0.7), 1.0, cone=(-0.2, 0, -1), cone_pow=3.0),
    bake.Light((cx, 440, 140), (0.5, 0.9, 0.7), 0.6, cone=(0, -0.2, -1), cone_pow=3.0),
    bake.Light((cx, -60, 60), (0.2, 1.0, 0.3), 0.4),
]
img = K.bake((150, 140, 116), (54, 36, 22), lights, ambient=0.12, extra=art, field_mat=bake.STONE, env=(0.5, 0.55, 0.45))
K.emit(img)
