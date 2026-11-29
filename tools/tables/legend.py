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

# the colossal head: a carved block, the scoop in its mouth
head = [(cx - 26, 72), (cx + 26, 72), (cx + 30, 86), (cx + 26, 110), (cx + 14, 118), (cx - 14, 118), (cx - 26, 110), (cx - 30, 86)]
K.wall_block(head, M_STONE, height=16, material=bake.STONE)
K.scoop("HEAD", cx, 130, 90, 680)
K.lamp("HEAD", cx, 146, 4.5, (255, 190, 60))
# glyph stones (drop targets)
for i in range(5):
    x = 52 + i * 24
    K.drop(f"GLYPH{i}", x, 206, 15, 90)
    K.lamp(f"GLYPH{i}", x, 220, 3.2, JADE)
# bridge ramp (left), labyrinth ramp (right)
bridge = [(46, 182, 0), (40, 150, 10), (40, 116, 18), (54, 86, 22), (78, 70, 22)]
K.ramp("BRIDGE", (48, 190), -90, bridge, (260, 360), color=(150, 120, 80), min_speed=400)
K.lamp("BRIDGE", 48, 236, 4.2, (255, 140, 40))
maze = [(172, 190, 0), (178, 156, 10), (180, 120, 18), (168, 88, 22), (146, 72, 22)]
K.ramp("MAZE", (172, 198), -90, maze, (-240, 380), color=(60, 210, 150), min_speed=400)
K.lamp("MAZE", 172, 236, 4.6, JADE)
K.bumper("B0", cx - 26, 168, 9, cap=JADE, ring=(200, 190, 160))
K.bumper("B1", cx + 26, 168, 9, cap=JADE, ring=(200, 190, 160))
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
    # the boulder's channel across the upper ruins
    ch = floor & (np.abs((cv.Y - 150) - (cv.X - 200) * -0.25) < 7) & (cv.X > 40) & (cv.X < 196)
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
    for (ex, ey) in ((cx - 10, 90), (cx + 10, 90)):
        m = cv.mask_circle(ex, ey, 3.5)
        h[m] -= 1.5
    lip = cv.mask_polys([[(cx - 12, 104), (cx + 12, 104), (cx + 9, 109), (cx - 9, 109)]])
    h[lip] -= 1.2
    # jade inlay: the tree of life medallion on the lower playfield
    ring = floor & (np.abs(cv.radius(cx, 330) - 30) < 1.0)
    mat[ring] = bake.GOLDPRINT


K.glyphs("☀", cx, 330, 26, (60, 150, 110))
K.text("LEGEND OF THE MANTIS", cx, 368, 5.4, GOLD)
K.text("SEEK THE PLATES", cx, 250, 4.0, (200, 180, 130))

lights = [
    bake.Light((cx - 40, 110, 180), (1.0, 0.92, 0.75), 1.5, cone=(0.2, 0.1, -1), cone_pow=3.0),   # shafts of sun
    bake.Light((cx + 50, 280, 170), (0.95, 0.9, 0.7), 1.0, cone=(-0.2, 0, -1), cone_pow=3.0),
    bake.Light((cx, 440, 140), (0.5, 0.9, 0.7), 0.6, cone=(0, -0.2, -1), cone_pow=3.0),
    bake.Light((cx, -60, 60), (0.2, 1.0, 0.3), 0.4),
]
img = K.bake((150, 140, 116), (54, 36, 22), lights, ambient=0.12, extra=art, field_mat=bake.STONE, env=(0.5, 0.55, 0.45))
K.emit(img)
