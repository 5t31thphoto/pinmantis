#!/usr/bin/env python3
"""Turn the flow study's CSVs into pictures and numbers (tools/out/study)."""
import csv
import math
import os
import sys
from collections import defaultdict

from PIL import Image, ImageDraw

D = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), "..", "out", "study")
S = 2  # pixel scale


def rows(name):
    with open(os.path.join(D, name)) as f:
        return list(csv.DictReader(f))


def traces(name):
    t = defaultdict(list)
    with open(os.path.join(D, name)) as f:
        for line in f:
            i, x, y = line.strip().split(",")
            t[int(i)].append((float(x), float(y)))
    return t


def shell(img):
    d = ImageDraw.Draw(img)
    pts = []
    for k in range(25):
        a = math.pi + k * math.pi / 24
        pts.append((120 + 104 * math.cos(a), 118 + 104 * math.sin(a)))
    pts += [(224, 372), (166, 411), (170, 428), (138, 486), (102, 486), (70, 428), (74, 411), (16, 372)]
    d.polygon([(x * S, y * S) for x, y in pts], outline=(90, 90, 90))
    for (px, py, rest) in ((80, 418, 30), (160, 418, 150)):
        a = math.radians(rest)
        d.line([(px * S, py * S), ((px + 33 * math.cos(a)) * S, (py + 33 * math.sin(a)) * S)], fill=(200, 200, 200), width=5)
    for y in (100, 200, 300):
        d.line([(16 * S, y * S), (224 * S, y * S)], fill=(40, 40, 40))
        d.text((2, y * S - 6), str(y), fill=(120, 120, 120))
    return d


def canvas():
    return Image.new("RGB", (240 * S, 480 * S), (12, 12, 14))


def heat(color):
    def f(v):
        v = max(0.0, min(1.0, v))
        return tuple(int(c * v) for c in color)
    return f


shots = rows("shots.csv")
st = traces("shot_traces.csv")
rets = rows("returns.csv")
rt = traces("return_traces.csv")

# ---- 1. the shot fan (left flipper; the right flipper mirrors it) ----
img = canvas()
d = shell(img)
for s in shots:
    sid = int(s["id"])
    pts = st.get(sid, [])
    sp = float(s["speed"])
    k = min(1.0, sp / 1600.0)
    col = (int(60 + 195 * k), int(200 - 120 * k), int(255 - 200 * k)) if s["kind"] == "cradle" else (70, 110, 70)
    # only the way up: from the flipper to the highest point
    if not pts:
        continue
    k_ap = min(range(len(pts)), key=lambda i: pts[i][1])
    up = [(x * S, y * S) for (x, y) in pts[:k_ap + 1]]
    if len(up) > 1:
        d.line(up, fill=col, width=2 if s["kind"] == "cradle" else 1)
img.save(os.path.join(D, "1_shot_fan.png"))

# ---- 2. where the ball goes up vs comes down (density) ----
up = [[0] * 60 for _ in range(120)]
dn = [[0] * 60 for _ in range(120)]
for src in (st, rt):
    for pts in src.values():
        for i in range(1, len(pts)):
            x, y = pts[i]
            gx, gy = int(x / 4), int(y / 4)
            if 0 <= gx < 60 and 0 <= gy < 120:
                (up if pts[i][1] < pts[i - 1][1] else dn)[gy][gx] += 1
def pct(g, q):
    v = sorted(c for r in g for c in r if c > 0)
    return v[int(q * (len(v) - 1))] if v else 1
mu = pct(up, 0.97)
md = pct(dn, 0.97)
img = canvas()
px = img.load()
for gy in range(120):
    for gx in range(60):
        a = math.sqrt(up[gy][gx] / mu)
        b = math.sqrt(dn[gy][gx] / md)
        c = (int(255 * b), int(200 * a), int(255 * a))
        for yy in range(gy * 4 * S, (gy + 1) * 4 * S):
            for xx in range(gx * 4 * S, (gx + 1) * 4 * S):
                px[xx, yy] = c
shell(img)
img.save(os.path.join(D, "2_up_cyan_down_red.png"))

# ---- 3. obstacle sweeps ----
for name in ("sweep_post", "sweep_bumper", "sweep_bar_lean_l", "sweep_bar_lean_r"):
    r = rows(name + ".csv")
    if not r:
        continue
    base = float(r[0]["base_drain_rate"])
    img = Image.new("RGB", (240 * S * 2 + 10, 480 * S), (12, 12, 14))
    d = ImageDraw.Draw(img)
    for q in r:
        x, y = float(q["x"]), float(q["y"])
        hit = float(q["shot_hit_rate"])
        dd = float(q["return_drain_rate"]) - base   # <0 saves balls, >0 dooms them
        rr = 7 * S
        d.ellipse([(x * S - rr, y * S - rr), (x * S + rr, y * S + rr)], fill=heat((60, 255, 120))(hit * 2.5))
        c = (int(min(255, max(0, dd * 1200))), 40, int(min(255, max(0, -dd * 1200))))
        ox = 240 * S + 10
        d.ellipse([(ox + x * S - rr, y * S - rr), (ox + x * S + rr, y * S + rr)], fill=c)
    d.text((6, 6), name + ": how often shots hit it (green)", fill=(220, 220, 220))
    d.text((240 * S + 16, 6), "drain change: red dooms, blue saves", fill=(220, 220, 220))
    img.save(os.path.join(D, "3_" + name + ".png"))

# ---- numbers ----
lines = []
cr = [s for s in shots if s["kind"] == "cradle"]
lines.append("CRADLE SHOTS (left flipper; delay after dropping the flipper, then flip)")
lines.append(" delay  exit-x  angle(deg, 0=up, +=right)  speed  apex-y  x@200  x@100")
for s in cr:
    lines.append(" %.2f   %5.1f   %6.1f   %5.0f   %6.1f   %6s  %6s" % (float(s["param"]), float(s["exitx"]), float(s["angle_deg"]), float(s["speed"]),
                                                               float(s["apexy"]), s["x_at_200"], s["x_at_100"]))
lv = [s for s in shots if s["kind"] == "live"]
angs = sorted(float(s["angle_deg"]) for s in lv)
sps = sorted(float(s["speed"]) for s in lv)
if angs:
    q = lambda a, p: a[int(p * (len(a) - 1))]
    lines.append("")
    lines.append("LIVE SHOTS: %d; angle 10/50/90%%: %.1f / %.1f / %.1f deg; speed 10/50/90%%: %.0f / %.0f / %.0f px/s" % (
        len(lv), q(angs, .1), q(angs, .5), q(angs, .9), q(sps, .1), q(sps, .5), q(sps, .9)))
    reach = sum(1 for s in lv if float(s["apexy"]) < 60) / len(lv)
    lines.append("  reach the top arch (apex above y=60): %.0f%%" % (reach * 100))
drains = sum(1 for r in rets if r["end"] == "0")
lines.append("")
lines.append("RETURNS with nothing on the table: %d of %d go straight down the middle (%.0f%%)" % (drains, len(rets), 100.0 * drains / len(rets)))
xs = sorted(float(r["x_at_395"]) for r in rets if float(r["x_at_395"]) > 0)
if xs:
    bins = defaultdict(int)
    for x in xs:
        bins[int(x // 16) * 16] += 1
    lines.append("  where they arrive at the flippers (x bin: count): " + ", ".join("%d:%d" % (k, bins[k]) for k in sorted(bins)))
open(os.path.join(D, "numbers.txt"), "w").write("\n".join(lines) + "\n")
print("\n".join(lines))
