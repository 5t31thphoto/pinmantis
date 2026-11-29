#!/usr/bin/env python3
"""PIXEL PREY - a classic-arcade table that spawns as a different arcade game.

The arena under the arch hosts the game of the day: INVADERS, BRICKS,
SEGMENT (centipede through mushrooms) or ROCKS (splitting asteroids).
Black glass playfield, neon trim, printed CRT grid.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np  # noqa: E402

import bake  # noqa: E402
from tablekit import Kit, M_METAL  # noqa: E402

K = Kit("pixelprey", lane=True)
K.shell(top_y=118)
cx = K.cx
AR = (38, 50, 188, 232)   # arena x0, y0, x1, y1

K.guide([(AR[0], 150), (AR[0], AR[3])], M_METAL)          # arena left rail
K.guide([(AR[2], 168), (AR[2], AR[3] - 30)], M_METAL)     # arena right rail
K.spinner("POWER", 26, 196, 14, -90)
K.lamp("POWER", 26, 222, 3.2, (0, 255, 0))
K.bumper("B0", 62, 266, 9, cap=(0, 255, 0), ring=(20, 20, 24))
K.bumper("B1", 154, 266, 9, cap=(255, 0, 200), ring=(20, 20, 24))
for k in range(4):
    K.lamp(f"LIFE{k}", cx - 24 + k * 16, 300, 3.2, (0, 255, 0))
K.lamp("BONUS", cx, 322, 6.5, (255, 0, 200))
K.lamp("WAVE", cx, 246, 4.0, (0, 220, 255))


def art(cv, h, mat):
    floor = cv.mask_polys(K.floor)
    mat[floor] = bake.PAINTC
    cv.pcol[floor] = bake.srgb_to_lin((10, 10, 14))
    # printed CRT grid in the arena + scanline sheen
    inside = floor & (cv.X > AR[0]) & (cv.X < AR[2]) & (cv.Y > AR[1] - 30) & (cv.Y < AR[3])
    grid = inside & ((np.mod(cv.X - AR[0], 12) < 0.45) | (np.mod(cv.Y - AR[1], 12) < 0.45))
    cv.pcol[grid] = bake.srgb_to_lin((0, 70, 30))
    ground = floor & (np.abs(cv.Y - AR[3]) < 0.8) & (cv.X > AR[0]) & (cv.X < AR[2])
    cv.pcol[ground] = bake.srgb_to_lin((0, 255, 0))
    # neon trim around the lower playfield
    for off, col in ((0.0, (0, 255, 0)), (2.2, (255, 0, 200))):
        trim = floor & (np.abs(cv.radius(cx, 330) - (64 - off)) < 0.5) & (cv.Y > 300)
        cv.pcol[trim] = bake.srgb_to_lin(col)


K.text("PIXEL PREY", cx, 344, 10, (0, 255, 0), font="/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf")
K.text("INSERT COIN", cx, 358, 4.5, (255, 0, 200), font="/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf")
K.text("1UP", 40, 248, 4.5, (0, 220, 255), font="/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf")

lights = [
    bake.Light((cx, 140, 170), (0.85, 0.95, 1.0), 1.4, cone=(0, 0, -1), cone_pow=3.5),
    bake.Light((cx, 320, 170), (1.0, 0.7, 1.0), 0.9, cone=(0, 0, -1), cone_pow=3.0),
    bake.Light((cx, -60, 60), (0.2, 1.0, 0.3), 0.6),
]
img = K.bake((12, 12, 16), (14, 14, 18), lights, ambient=0.10, extra=art, env=(0.5, 0.5, 0.6))
K.emit(img)
with open(os.path.join(bake.ROOT, "src", "gen", "pixelprey_table.h"), "a") as f:
    f.write(f"#define PP_AX0 {AR[0]}.0f\n#define PP_AY0 {AR[1]}.0f\n#define PP_AX1 {AR[2]}.0f\n#define PP_AY1 {AR[3]}.0f\n")
