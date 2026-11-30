#!/usr/bin/env python3
"""PIXEL PREY - an arcade game played with a pinball.

The arcade game IS the table: the arena fills the whole playfield from under the arch down to
the ground line just above the flippers, with nothing between the flippers and the game.
Each game spawns as INVADERS, BRICKS, SEGMENT (centipede through mushrooms) or ROCKS.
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
AR = (22, 34, 194, 332)   # arena x0, y0, x1, y1: the whole playfield above the launch window

# nothing in the arena but the game; the cabinet's own pieces stay below the ground line
K.wall_kickers(y=296, length=28)
for k in range(4):
    K.lamp(f"LIFE{k}", cx - 24 + k * 16, 344, 3.0, (0, 255, 0))
K.lamp("POWER", cx - 52, 344, 3.0, (255, 220, 0))
K.lamp("BONUS", cx + 52, 344, 3.4, (255, 0, 200))
K.lamp("WAVE", cx, 26, 3.4, (0, 220, 255))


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
        trim = floor & (np.abs(cv.radius(cx, 372) - (64 - off)) < 0.5) & (cv.Y > 336)
        cv.pcol[trim] = bake.srgb_to_lin(col)


K.text("PIXEL PREY", cx, 360, 7, (0, 255, 0), font="/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf")

lights = [
    bake.Light((cx, 140, 170), (0.85, 0.95, 1.0), 1.4, cone=(0, 0, -1), cone_pow=3.5),
    bake.Light((cx, 320, 170), (1.0, 0.7, 1.0), 0.9, cone=(0, 0, -1), cone_pow=3.0),
    bake.Light((cx, -60, 60), (0.2, 1.0, 0.3), 0.6),
]
img = K.bake((12, 12, 16), (14, 14, 18), lights, ambient=0.10, extra=art, env=(0.5, 0.5, 0.6))
K.emit(img)
with open(os.path.join(bake.ROOT, "src", "gen", "pixelprey_table.h"), "a") as f:
    f.write(f"#define PP_AX0 {AR[0]}.0f\n#define PP_AY0 {AR[1]}.0f\n#define PP_AX1 {AR[2]}.0f\n#define PP_AY1 {AR[3]}.0f\n")
