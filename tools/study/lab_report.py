#!/usr/bin/env python3
"""Pictures for the test lab (tools/out/lab): the aim atlas and the entrance table."""
import csv
import math
import os
import sys
from collections import defaultdict

from PIL import Image, ImageDraw

D = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), "..", "out", "lab")
S = 2


def shell(d, ox=0):
    pts = [(120 + 104 * math.cos(math.pi + k * math.pi / 24), 118 + 104 * math.sin(math.pi + k * math.pi / 24)) for k in range(25)]
    pts += [(224, 372), (160, 408), (170, 428), (138, 486), (102, 486), (70, 428), (80, 408), (16, 372)]
    d.polygon([(ox + x * S, y * S) for x, y in pts], outline=(110, 110, 110))
    for (px, rest) in ((80, 30), (160, 150)):
        a = math.radians(rest)
        d.line([(ox + px * S, 418 * S), (ox + (px + 33 * math.cos(a)) * S, (418 + 33 * math.sin(a)) * S)], fill=(220, 220, 220), width=5)


def ramp(v):
    # 0 red -> 0.5 amber -> 1 green
    v = max(0.0, min(1.0, v))
    if v < 0.5:
        return (200, int(40 + 300 * v), 30)
    return (int(200 - 340 * (v - 0.5)), 190, int(30 + 60 * (v - 0.5)))


rows = list(csv.DictReader(open(os.path.join(D, "aim_atlas.csv"))))
W = 240 * S
img = Image.new("RGB", (W * 3 + 20, 480 * S + 30), (12, 12, 14))
d = ImageDraw.Draw(img)
titles = ["left flipper", "right flipper", "best of both"]
for i, t in enumerate(titles):
    ox = i * (W + 10)
    for r in rows:
        x, y = float(r["x"]), float(r["y"])
        pl, pr = float(r["pL_avg"]), float(r["pR_avg"])
        v = [pl, pr, max(pl, pr)][i]
        if v <= 0.02:
            continue
        d.rectangle([(ox + (x - 5) * S, (y - 5) * S), (ox + (x + 5) * S - 1, (y + 5) * S - 1)], fill=ramp(v))
    shell(d, ox)
    d.text((ox + 6, 480 * S + 8), t + ": chance an average player hits a 14 px target there", fill=(220, 220, 220))
img.save(os.path.join(D, "aim_atlas.png"))
print("wrote aim_atlas.png")
