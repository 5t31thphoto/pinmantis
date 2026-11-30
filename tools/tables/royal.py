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

# Layout from tools/study/PLAYBOOK.md:
#  * DRAW is the table's main shot, so it sits where an average player makes it most: the
#    centre, low (83-90% measured), with nothing in front of it.
#  * The five cards sit on the measured cross-shot lines, each its own aimable target:
#    three on the right for the left flipper's cross shots, two on the left for the right's.
#  * Pop bumpers at the top: the safe, lively spot (most balls come back to a flipper).
#  * Top lanes raise the bet; the left spinner lane is an orbit for the right flipper.
def face(x, y, fx):
    """face normal pointing back at the shooting flipper's sweet spot"""
    return math.degrees(math.atan2(398 - y, fx - x))


# top lanes (raise the bet)
for i, x in enumerate((cx - 38, cx, cx + 38)):
    K.rollover(f"LANE{i}", x, 60, 7)
    K.lamp(f"LANE{i}", x, 76, 3.2, (255, 200, 60))
for x in (cx - 19, cx + 19):
    K.guide([(x, 48), (x, 74)], M_METAL)
    K.post(x, 74, 2.6)
# pop bumpers: a triangle under the lanes
K.bumper("B0", cx - 17, 100, 10, cap=(200, 20, 50), ring=(240, 230, 210))
K.bumper("B1", cx + 17, 100, 10, cap=(200, 20, 50), ring=(240, 230, 210))
K.bumper("B2", cx, 128, 10, cap=(20, 20, 24), ring=(240, 230, 210))
# the cards (left flipper sweet spot x~96, right ~120 on this lane table)
CARDS = [(64, 228, 120), (66, 168, 120), (150, 140, 96), (168, 184, 96), (178, 232, 96)]
for i, (x, y, fx) in enumerate(CARDS):
    K.standup(f"CARD{i}", x, y, 16, face(x, y, fx))
    a = math.radians(face(x, y, fx))
    K.lamp(f"HOLD{i}", x + math.cos(a) * 12, y + math.sin(a) * 12, 3.4, (0, 255, 80))
# DRAW: centre, low, wide open; kicks out toward the left wall (caught 100% in the lab)
K.scoop("DRAW", cx, 214, 118, 380, r=10)
K.lamp("DRAW", cx, 234, 5.0, (255, 60, 60))
# left spinner lane (an orbit for the right flipper)
K.guide([(36, 126), (36, 214)], M_METAL)
K.spinner("SPIN", 26, 172, 16, -90)
K.lamp("SPIN", 26, 200, 3.2, (60, 200, 255))
K.wall_kickers()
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


K.glyphs("\u2660", cx - 40, 196, 22, (96, 14, 98))
K.glyphs("\u2665", cx + 40, 232, 22, (96, 14, 98))
K.glyphs("\u2666", cx, 164, 16, (96, 14, 98))
K.glyphs("\u2663", cx, 280, 16, (96, 14, 98))


# printed pay table (gold, lower playfield)
pays = [("ROYAL FLUSH", "250"), ("STRAIGHT FLUSH", "50"), ("FOUR OF A KIND", "25"), ("FULL HOUSE", "9"),
        ("FLUSH", "6"), ("STRAIGHT", "4"), ("THREE OF A KIND", "3"), ("TWO PAIR", "2"), ("JACKS OR BETTER", "1")]
K.text("ROYAL DRAW", cx, 324, 9, GOLD)
K.text("JACKS OR BETTER", cx, 360, 4.5, GOLD)
K.text("HIT A CARD TO HOLD  SHOOT DRAW", cx, 252, 3.6, (230, 210, 170))

lights = [
    bake.Light((cx, 150, 170), (1.0, 0.88, 0.7), 1.1, cone=(0, 0, -1), cone_pow=4.0),
    bake.Light((cx, 300, 170), (1.0, 0.85, 0.7), 0.8, cone=(0, 0, -1), cone_pow=3.0),
    bake.Light((cx, 440, 140), (0.9, 0.5, 1.0), 0.45, cone=(0, -0.2, -1), cone_pow=3.0),
    bake.Light((cx, -60, 60), (0.2, 1.0, 0.3), 0.35),
]
img = K.bake((60, 0, 62), (18, 14, 16), lights, ambient=0.12, extra=art,
             env=(0.6, 0.45, 0.5), felt=(78, 4, 80))
K.emit(img)
