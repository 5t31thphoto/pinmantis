#!/usr/bin/env python3
"""TWENTY-ONE - blackjack through a pinball table, with a roulette off-ramp.

Spinner lane = HIT (one card per pass). Centre scoop = STAND.
DOUBLE and SPLIT targets. The right ramp drops the ball into a roulette wheel.
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np  # noqa: E402

import bake  # noqa: E402
from tablekit import Kit, M_METAL  # noqa: E402

K = Kit("twentyone", lane=True)
K.shell(top_y=118)
cx = K.cx
GOLD = (228, 180, 74)

# dealer's rail of cards sits under the arch; player's cards across the middle
K.rollover("BET", cx, 70, 7)
K.lamp("RED", cx - 12, 86, 3.4, (255, 30, 40))
K.lamp("BLACK", cx + 12, 86, 3.4, (200, 200, 210))
K.bumper("B0", cx - 46, 150, 10, cap=(20, 20, 24), ring=(235, 220, 190))
K.bumper("B1", cx + 40, 150, 10, cap=(190, 16, 30), ring=(235, 220, 190))
K.scoop("STAND", cx, 170, 92, 700)
K.lamp("STAND", cx, 188, 4.5, (255, 200, 60))
K.standup("DOUBLE", 52, 214, 13, 60)
K.lamp("DOUBLE", 60, 230, 3.6, (60, 200, 255))
K.standup("SPLIT", 160, 214, 13, 120)
K.lamp("SPLIT", 152, 230, 3.6, (0, 255, 90))
# hit lane on the left with a spinner
K.guide([(36, 126), (36, 236)], M_METAL)
K.spinner("HIT", 26, 186, 16, -90)
K.lamp("HIT", 26, 214, 3.4, (255, 255, 255))
# roulette ramp on the right: a 97% shot for the left flipper (tools/study), rising up the right
# side and dropping straight into the roulette wheel at the top of the table
WHEEL = (150, 72, 21)
ramp_path = [(182, 214, 0), (186, 186, 8), (190, 150, 16), (190, 118, 22), (184, 98, 24), (168, 88, 24)]
K.ramp("ROULETTE", (182, 222), -90, ramp_path, (-280, 520), color=(255, 60, 60), min_speed=420)
K.lamp("ROULETTE", 182, 244, 4.6, (255, 40, 40))
for k in range(5):
    K.lamp(f"WIN{k}", cx - 32 + k * 16, 296, 3.4, (255, 170, 40))


def art(cv, h, mat):
    floor = cv.mask_polys(K.floor)
    mat[floor] = bake.FELT
    # the roulette wheel the ramp feeds: wooden bowl, red/black/green pockets, brass turret
    wx, wy, wr = WHEEL
    r = cv.radius(wx, wy)
    ang = np.arctan2(cv.Y - wy, cv.X - wx)
    bowl = r < wr
    mat[bowl] = bake.WOOD
    cv.pcol[bowl] = bake.srgb_to_lin((92, 50, 26))
    h[bowl] = h[bowl] - 2.0 * (1 - r[bowl] / wr)
    pockets = bowl & (r > wr * 0.55) & (r < wr * 0.82)
    k = np.floor((ang + np.pi) / (2 * np.pi) * 37).astype(int) % 37
    mat[pockets] = bake.PAINTC
    red = pockets & (k % 2 == 1) & (k != 0)
    blk = pockets & (k % 2 == 0) & (k != 0)
    grn = pockets & (k == 0)
    cv.pcol[red] = bake.srgb_to_lin((168, 16, 22))
    cv.pcol[blk] = bake.srgb_to_lin((20, 18, 20))
    cv.pcol[grn] = bake.srgb_to_lin((10, 110, 40))
    frets = pockets & (np.abs(np.mod((ang + np.pi) / (2 * np.pi) * 37, 1.0) - 0.5) > 0.44)
    mat[frets] = bake.BRASS
    rim = bowl & (r > wr * 0.86)
    mat[rim] = bake.WOOD
    cv.pcol[rim] = bake.srgb_to_lin((60, 30, 14))
    hub = r < wr * 0.3
    mat[hub] = bake.BRASS
    h[hub] = h[hub] + 3.0 * (1 - r[hub] / (wr * 0.3))
    # the classic table arc: gold "insurance" line and the betting circles
    arcm = floor & (np.abs(cv.radius(cx, 150) - 108) < 0.6) & (cv.Y > 150) & (cv.Y < 280)
    mat[arcm] = bake.GOLDPRINT
    for k in range(5):
        x = cx - 64 + k * 32
        ring = floor & (np.abs(cv.radius(x, 262) - 8) < 0.55)
        mat[ring] = bake.GOLDPRINT


K.text("BLACKJACK PAYS 3 TO 2", cx, 278, 4.6, GOLD)
K.text("DEALER STANDS ON 17", cx, 285, 3.6, (230, 210, 170))
K.text("TWENTY-ONE", cx, 322, 9, GOLD)
K.text("SPIN TO HIT   SCOOP TO STAND", cx, 338, 3.6, (230, 210, 170))
K.text("ROULETTE", 182, 252, 3.6, (255, 220, 180))
K.text("DEALER", 76, 126, 3.4, (230, 210, 170))
K.wall_kickers()
K.glyphs("♣", cx - 70, 152, 12, (110, 10, 20))

lights = [
    bake.Light((cx, 150, 170), (1.0, 0.88, 0.7), 1.05, cone=(0, 0, -1), cone_pow=4.0),
    bake.Light((cx, 300, 170), (1.0, 0.85, 0.7), 0.75, cone=(0, 0, -1), cone_pow=3.0),
    bake.Light((cx, 440, 140), (1.0, 0.6, 0.5), 0.45, cone=(0, -0.2, -1), cone_pow=3.0),
    bake.Light((cx, -60, 60), (0.2, 1.0, 0.3), 0.35),
]
img = K.bake((90, 10, 16), (20, 14, 12), lights, ambient=0.12, extra=art, env=(0.6, 0.45, 0.4), felt=(118, 12, 22))
K.emit(img)
