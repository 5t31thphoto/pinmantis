#!/usr/bin/env python3
"""STRIKE LANE - bowling played through a pinball table.

The upper playfield is a maple lane with ten pins; behind them is the pit.
The ball going off the back into the pit ends a roll. No plunger: B drops the
ball down the return chute on the right to the flippers.
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bake  # noqa: E402
from tablekit import Kit, M_METAL, M_RAIL  # noqa: E402

K = Kit("strike", lane=False)
K.shell(top_y=118)
cx = K.cx
PIT_Y = 84
HEAD = (cx, 172)
SP, ROW = 26.0, 22.5   # big pins: about the ball's width across the belly
pins = []
for r in range(4):
    for j in range(r + 1):
        pins.append((cx + (j - r / 2) * SP, HEAD[1] - r * ROW))

# ball return chute down the right side: B drops the ball here
CH_X = K.XR - 18
K.guide([(CH_X, 236), (CH_X, 360)], M_METAL)
K.serve = ((CH_X + K.XR) / 2, 244)
K.holes.append((K.serve[0], K.serve[1] - 6, 5.5))

# lamps: standing-pin indicator triangle, frame ladder, strike/spare
for i, (px, py) in enumerate(pins):
    K.lamp(f"PIN{i}", cx + (px - cx) * 0.42, 322 - (HEAD[1] - py) * 0.42, 2.8, (255, 236, 200))
for f in range(10):
    K.lamp(f"F{f}", 59 + f * 12.2, 368, 2.6, (255, 90, 40))
K.lamp("STRIKE", cx - 30, 386, 5, (255, 40, 120))
K.lamp("SPARE", cx + 30, 386, 5, (40, 220, 255))
K.lamp("DROP", K.serve[0], 268, 3.5, (0, 255, 0))


def lane_art(cv, h, mat):
    # maple boards, darker pin deck, gutters, the pit, arrows and pin spots
    floor = cv.mask_polys(K.floor)
    lane = floor & (cv.Y < 290) & (cv.X > 34) & (cv.X < 206)
    boards = (np.floor((cv.X - 34) / 5.2).astype(int) % 2) == 0
    mat[lane] = bake.PAINTC
    base = np.array(bake.srgb_to_lin((214, 168, 112)))
    alt = np.array(bake.srgb_to_lin((200, 152, 98)))
    cv.pcol[lane & boards] = base
    cv.pcol[lane & ~boards] = alt
    cv.grain[lane] = 1.0
    seam = lane & (np.mod(cv.X - 34, 5.2) < 0.32)
    cv.pcol[seam] = cv.pcol[seam] * 0.72
    # lane oil: glossier down the middle, drier near the pins and the gutters
    deck = lane & (cv.Y < 190) & (cv.Y > PIT_Y)
    cv.pcol[deck] = cv.pcol[deck] * 0.82
    gut = floor & (cv.Y < 290) & (cv.Y > PIT_Y) & ((cv.X <= 34) | (cv.X >= 206)) & (cv.X < K.XR - 20)
    mat[gut] = bake.PAINTC
    cv.pcol[gut] = bake.srgb_to_lin((52, 48, 56))
    h[gut] = -1.2
    pit = floor & (cv.Y <= PIT_Y)
    mat[pit] = bake.HOLE
    h[pit] = -10.0 * np.clip((PIT_Y - cv.Y[pit]) / 20.0, 0.2, 1.0)
    for (px, py) in pins:
        m = cv.mask_circle(px, py, 2.4)
        mat[m] = bake.PEARL
    for k in range(7):
        ax = 50 + k * 23.3
        tri = [(ax, 228), (ax - 4, 238), (ax + 4, 238)]
        m = cv.mask_polys([tri])
        mat[m] = bake.PAINTC
        cv.pcol[m] = bake.srgb_to_lin((40, 30, 24))
    for k in range(10):
        m = cv.mask_circle(44 + k * 16, 262, 1.3)
        mat[m] = bake.PAINTC
        cv.pcol[m] = bake.srgb_to_lin((40, 30, 24))
    foul = floor & (np.abs(cv.Y - 290) < 0.8) & (cv.X > 34) & (cv.X < 206)
    mat[foul] = bake.PAINTC
    cv.pcol[foul] = bake.srgb_to_lin((200, 20, 30))


import numpy as np  # noqa: E402

# lower playfield art: retro starburst behind the logo
for k in range(12):
    a0 = math.radians(k * 30)
    a1 = math.radians(k * 30 + 12)
    K.art_poly([(cx, 340), (cx + 78 * math.cos(a0), 340 + 30 * math.sin(a0)), (cx + 78 * math.cos(a1), 340 + 30 * math.sin(a1))],
               (52, 26, 70))
K.text("STRIKE LANE", cx, 346, 7, (255, 240, 220))
K.text("PIN DECK", cx, 200, 4, (90, 60, 40))

lights = [
    bake.Light((cx, 130, 170), (1.0, 0.9, 0.75), 1.6, cone=(0, 0.2, -1), cone_pow=5.0),
    bake.Light((cx, 280, 190), (1.0, 0.85, 0.7), 1.0, cone=(0, 0, -1), cone_pow=3.0),
    bake.Light((cx, 430, 150), (0.8, 0.5, 1.0), 0.8, cone=(0, -0.2, -1), cone_pow=3.0),
    bake.Light((cx, -60, 60), (0.2, 1.0, 0.3), 0.5),
]
img = K.bake((24, 18, 40), (60, 28, 18), lights, ambient=0.1, extra=lane_art)
K.emit(img)
with open(os.path.join(bake.ROOT, "src", "gen", "strike_table.h"), "a") as f:
    f.write(f"#define STRIKE_PIT_Y {PIT_Y}.0f\n")
    f.write("static const float STRIKE_PINS[10][2] = {" + ",".join("{%.1ff,%.1ff}" % p for p in pins) + "};\n")
