#!/usr/bin/env python3
"""BACK NINE - endless minigolf. Base deck: cabinet, tee lane, lower green.
Every hole's course (y < 292) is generated and lit on the device."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np  # noqa: E402

import bake  # noqa: E402
from tablekit import Kit  # noqa: E402

K = Kit("backnine", lane=False)
K.shell(top_y=118)
K.want_mask = True
cx = K.cx
# ball return chute down the right side: B drops the ball to the flippers (the tee)
from tablekit import M_METAL  # noqa: E402
CH_X = K.XR - 18
K.guide([(CH_X, 300), (CH_X, 360)], M_METAL)
K.serve = ((CH_X + K.XR) / 2, 306)
K.holes.append((K.serve[0], K.serve[1] - 6, 5.5))
K.lamp("TEE", K.serve[0], 330, 3.5, (0, 255, 0))
for k in range(9):
    K.lamp(f"HOLE{k}", cx - 48 + k * 12, 318, 2.8, (255, 255, 255))
K.lamp("PAR", cx, 340, 5.5, (0, 255, 0))


def art(cv, h, mat):
    floor = cv.mask_polys(K.floor)
    mat[floor] = bake.FELT
    # fringe band + mown stripes on the lower green
    stripe = floor & (np.mod((cv.X * 0.7 + cv.Y) / 18.0, 2.0) < 1.0)
    cv.pcol[stripe] = 0
    lower = floor & (cv.Y > 292)
    fringe = floor & (np.abs(cv.Y - 296) < 3)
    mat[fringe] = bake.PAINTC
    cv.pcol[fringe] = bake.srgb_to_lin((40, 70, 32))


K.text("BACK NINE", cx, 362, 8, (240, 240, 230))
K.text("TEE", K.serve[0], 344, 3.6, (240, 240, 230))
K.glyphs("⚐", cx, 380, 10, (200, 40, 40))
lights = [
    bake.Light((cx - 40, 140, 200), (1.0, 0.97, 0.9), 1.3, cone=(0.1, 0, -1), cone_pow=2.0),
    bake.Light((cx, 380, 160), (1.0, 0.95, 0.85), 0.8, cone=(0, -0.2, -1), cone_pow=2.5),
]
img = K.bake((60, 104, 50), (70, 52, 34), lights, ambient=0.16, extra=art, felt=(62, 108, 50), env=(0.6, 0.7, 0.8))
K.emit(img)
