#!/usr/bin/env python3
"""THE TOWER - an endless wizard's tower. Base deck: cabinet + the landing
(lower playfield). Every floor (y < 292) is generated and lit on the device."""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np  # noqa: E402

import bake  # noqa: E402
from tablekit import Kit  # noqa: E402

K = Kit("tower", lane=True)
K.shell(top_y=118)
K.want_mask = True
cx = K.cx
for k in range(3):
    K.lamp(f"RUNE{k}", cx - 20 + k * 20, 318, 4.0, (120, 90, 255))
K.lamp("ASCEND", cx, 344, 6.0, (0, 255, 0))


def art(cv, h, mat):
    floor = cv.mask_polys(K.floor)
    mat[floor] = bake.STONE
    lower = floor & (cv.Y > 292)
    # the landing: dark slate with a brass-inlaid sigil
    mat[lower] = bake.PAINTC
    cv.pcol[lower] = bake.srgb_to_lin((40, 36, 52))
    for r in (24, 30):
        ring = lower & (np.abs(cv.radius(cx, 338) - r) < 0.6)
        mat[ring] = bake.GOLDPRINT
    ang = np.arctan2(cv.Y - 338, cv.X - cx)
    star = lower & (cv.radius(cx, 338) < 24) & (np.abs(np.mod(ang * 5 / (2 * math.pi), 1.0) - 0.5) < 0.04)
    mat[star] = bake.GOLDPRINT


K.text("THE TOWER", cx, 372, 7, (226, 190, 110))
lights = [
    bake.Light((cx, 200, 190), (0.85, 0.8, 1.0), 1.1, cone=(0, 0, -1), cone_pow=2.0),
    bake.Light((cx, 380, 150), (1.0, 0.75, 0.5), 0.9, cone=(0, -0.2, -1), cone_pow=3.0),
]
img = K.bake((60, 56, 70), (40, 30, 26), lights, ambient=0.12, extra=art, field_mat=bake.STONE, env=(0.5, 0.45, 0.7))
K.emit(img)
