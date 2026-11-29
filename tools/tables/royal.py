#!/usr/bin/env python3
"""ROYAL DRAW - video poker through a pinball table.

Five card targets: hit a card to hold it. Shoot the DRAW scoop to draw.
Top lanes raise the bet; a royal flush lights multiball.
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np  # noqa: E402

import bake  # noqa: E402
from tablekit import Kit, M_METAL  # noqa: E402

K = Kit("royal", lane=True)
K.shell(top_y=118)
cx = K.cx
GOLD = (226, 176, 70)

# top lanes (raise the bet)
for i, x in enumerate((cx - 38, cx, cx + 38)):
    K.rollover(f"LANE{i}", x, 74, 7)
    K.lamp(f"LANE{i}", x, 90, 3.2, (255, 200, 60))
for x in (cx - 19, cx + 19):
    K.guide([(x, 62), (x, 92)], M_METAL)
    K.post(x, 92, 2.6)
# pop bumpers
K.bumper("B0", cx - 32, 136, 11, cap=(200, 20, 50), ring=(240, 230, 210))
K.bumper("B1", cx + 32, 136, 11, cap=(200, 20, 50), ring=(240, 230, 210))
K.bumper("B2", cx, 170, 11, cap=(20, 20, 24), ring=(240, 230, 210))
# card targets
CARD_X = [cx - 64, cx - 32, cx, cx + 32, cx + 64]
CARD_Y = 246
for i, x in enumerate(CARD_X):
    K.standup(f"CARD{i}", x, CARD_Y, 14, 90)
    K.lamp(f"HOLD{i}", x, CARD_Y + 13, 3.4, (0, 255, 80))
# draw scoop on the right, kicks back to the left flipper side
K.scoop("DRAW", 176, 196, 140, 720)
K.lamp("DRAW", 166, 214, 4.5, (255, 60, 60))
# left spinner lane
K.guide([(36, 126), (36, 224)], M_METAL)
K.spinner("SPIN", 26, 178, 16, -90)
K.lamp("SPIN", 26, 206, 3.2, (60, 200, 255))
# bet multiplier ladder + royal lamp
for k in range(5):
    K.lamp(f"BET{k}", cx - 32 + k * 16, 300, 3.6, (255, 170, 40))
K.lamp("ROYAL", cx, 344, 6.5, (255, 40, 200))


def art(cv, h, mat):
    floor = cv.mask_polys(K.floor)
    # velvet field with gold pinstripe border and big faint suit pips
    mat[floor] = bake.FELT
    ac, ar = K.arch_c, K.arch_r
    gold_line = floor & (np.abs(cv.radius(ac[0], ac[1]) - (ar - 9)) < 0.6) & (cv.Y < ac[1])
    mat[gold_line] = bake.GOLDPRINT


K.glyphs("\u2660", cx - 52, 206, 30, (96, 14, 98))
K.glyphs("\u2665", cx + 52, 206, 30, (96, 14, 98))
K.glyphs("\u2666", cx, 104, 18, (96, 14, 98))
K.glyphs("\u2663", cx, 280, 16, (96, 14, 98))


# printed pay table (gold, lower playfield)
pays = [("ROYAL FLUSH", "250"), ("STRAIGHT FLUSH", "50"), ("FOUR OF A KIND", "25"), ("FULL HOUSE", "9"),
        ("FLUSH", "6"), ("STRAIGHT", "4"), ("THREE OF A KIND", "3"), ("TWO PAIR", "2"), ("JACKS OR BETTER", "1")]
K.text("ROYAL DRAW", cx, 324, 9, GOLD)
K.text("JACKS OR BETTER", cx, 360, 4.5, GOLD)
K.text("HIT A CARD TO HOLD  SHOOT DRAW", cx, 228, 3.6, (230, 210, 170))

lights = [
    bake.Light((cx, 150, 170), (1.0, 0.88, 0.7), 1.1, cone=(0, 0, -1), cone_pow=4.0),
    bake.Light((cx, 300, 170), (1.0, 0.85, 0.7), 0.8, cone=(0, 0, -1), cone_pow=3.0),
    bake.Light((cx, 440, 140), (0.9, 0.5, 1.0), 0.45, cone=(0, -0.2, -1), cone_pow=3.0),
    bake.Light((cx, -60, 60), (0.2, 1.0, 0.3), 0.35),
]
img = K.bake((60, 0, 62), (18, 14, 16), lights, ambient=0.12, extra=art,
             env=(0.6, 0.45, 0.5), felt=(78, 4, 80))
K.emit(img)
