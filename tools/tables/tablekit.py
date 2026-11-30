"""PINMANTIS table kit (offline side).

A table script builds geometry, elements, lamps and art with this API; the kit
emits both the physics/element data (src/gen/<name>_table.h) and the baked 3D
deck (JPEG in flash). Rules live in src/tables/<name>.cpp (TableKit subclass).

Conventions (world px): W=240, H=480, +y toward the player. Every table uses
the standard lower section: two flippers whose side walls slope straight into
the pivots. No outlanes: the gap between the flippers is the only drain.
"""
import math
import os

import numpy as np

import bake

# physics materials (engine/physics.h)
M_CUSHION, M_RAIL, M_METAL, M_RUBBER, M_SLING, M_GATE, M_POST, M_BUMPER, M_TARGET, M_STONE, M_WOOD = range(11)
F_ONEWAY = 1
# element types (engine/kit.h)
EL_BUMPER, EL_DROP, EL_STANDUP, EL_ROLLOVER, EL_SCOOP, EL_SPINNER, EL_RAMP, EL_SENSOR = range(1, 9)


def lin(c):
    return bake.srgb_to_lin(c)


def arc(c, r, a0, a1, n):
    return [(c[0] + r * math.cos(math.radians(a0 + (a1 - a0) * i / n)),
             c[1] + r * math.sin(math.radians(a0 + (a1 - a0) * i / n))) for i in range(n + 1)]


class Kit:
    def __init__(self, name, W=240, H=480, lane=True):
        self.name, self.W, self.H, self.lane = name, W, H, lane
        self.coll, self.elems, self.lamps, self.ramps = [], [], [], []
        self.flips = []
        self.floor = []          # floor polygons
        self.holes = []          # (x, y, r) dark holes (scoops)
        self.ops = []            # deferred bake operations
        self.texts = []
        self.lamp_names = {}
        self.elem_names = {}
        self.XL = 16
        self.XR = 200 if lane else 224
        self.LI, self.LO = 208, 230
        self.cx = (self.XL + self.XR) / 2
        self.drainY = H - 22
        self.plungerY = H - 28
        self.serve = (self.XR - 14, 70)

    # ---------- colliders ----------
    def seg(self, a, b, mat=M_RAIL, rad=0.0, flags=0, tag=0):
        self.coll.append((a[0], a[1], b[0], b[1], rad, mat, flags, tag))

    def poly(self, pts, mat=M_RAIL, rad=0.0, closed=False):
        for i in range(len(pts) - 1):
            self.seg(pts[i], pts[i + 1], mat, rad)
        if closed:
            self.seg(pts[-1], pts[0], mat, rad)

    # ---------- shell: walls, arch, lane, lower section ----------
    def shell(self, top_y=118):
        W, H, XL, XR = self.W, self.H, self.XL, self.XR
        outer_r = (self.LO if self.lane else XR)
        cxa = (XL + outer_r) / 2
        ra = (outer_r - XL) / 2
        self.arch_c, self.arch_r, self.top_y = (cxa, top_y), ra, top_y
        archpts = arc((cxa, top_y), ra, 180, 360, 24)
        self.poly(archpts, M_METAL)
        # side walls down to the inlane slope
        py = H - 62
        pl, pr = (self.cx - 40, py), (self.cx + 40, py)
        self.flips = [(pl[0], pl[1], 33, 6.0, 3.0, 30, -28), (pr[0], pr[1], 33, 6.0, 3.0, 150, 208)]
        slope_y = H - 108
        self.seg((XL, top_y), (XL, slope_y), M_RAIL)
        # the inlane guide ends right above the flipper pivot: a held flipper cradles the ball on
        # its rubber 5 px out from the pivot, so dropping it rolls the ball down the flipper
        # (measured: mid-flipper in ~0.4 s) for drop-and-flip aiming. Ending it short of the pivot
        # perched the ball on the pivot cap, where it stayed when the flipper dropped.
        self.seg((XL, slope_y), (pl[0], pl[1] - 10), M_METAL, 1.2)
        self.seg((pl[0], pl[1] - 10), (pl[0] - 6, pl[1] - 6), M_RAIL)
        self.seg((pl[0] - 6, pl[1] - 6), (pl[0] - 10, pl[1] + 10), M_RAIL)
        self.seg((pl[0] - 10, pl[1] + 10), (pl[0] + 22, H + 6), M_RAIL)
        if self.lane:
            LI, LO = self.LI, self.LO
            self.seg((XR, top_y + 40), (XR, slope_y), M_RAIL)
            # cap between field right wall and lane inner wall: it leans back toward the
            # playfield so a ball can never come to rest on top of the lane divider
            self.seg((XR, top_y + 40), (LI, top_y + 32), M_RAIL)
            self.seg((LI, H + 6), (LI, top_y + 32), M_RAIL)
            self.seg((LO, H + 6), (LO, top_y), M_METAL)
            # one-way gate across the lane mouth (balls can leave, not re-enter).
            # Angled so a ball dropping onto it from above rolls off into the field.
            self.seg((LI, top_y + 14), (LO, top_y - 4), M_GATE, 0, F_ONEWAY)
            self.laneX = (LI + LO) / 2
        else:
            self.seg((XR, top_y), (XR, slope_y), M_RAIL)
            self.laneX = -1
        self.seg((XR, slope_y), (pr[0], pr[1] - 10), M_METAL, 1.2)
        self.seg((pr[0], pr[1] - 10), (pr[0] + 6, pr[1] - 6), M_RAIL)
        self.seg((pr[0] + 6, pr[1] - 6), (pr[0] + 10, pr[1] + 10), M_RAIL)
        self.seg((pr[0] + 10, pr[1] + 10), (pr[0] - 22, H + 6), M_RAIL)
        # floor polygons
        top = [(x, y) for (x, y) in arc((cxa, top_y), ra, 180, 360, 48)]
        right_x = outer_r
        main = top + [(right_x, top_y)]
        if self.lane:
            main += [(self.LO, H + 4), (self.LI, H + 4), (self.LI, top_y + 32), (XR, top_y + 40)]
        main += [(XR, slope_y), (pr[0], pr[1] - 10), (pr[0] + 6, pr[1] - 6), (pr[0] + 10, pr[1] + 10), (pr[0] - 22, H + 4),
                 (pl[0] + 22, H + 4), (pl[0] - 10, pl[1] + 10), (pl[0] - 6, pl[1] - 6), (pl[0], pl[1] - 10), (XL, slope_y)]
        self.floor.append(main)
        self.pivots = (pl, pr)

    # ---------- elements ----------
    def _elem(self, name, typ, x, y, r=0, w=0, ang=0, p0=0, p1=0):
        idx = len(self.elems)
        self.elems.append((typ, idx + 1, x, y, r, w, ang, p0, p1))
        if name:
            self.elem_names[name] = idx
        return idx

    def bumper(self, name, x, y, r=11, cap=(230, 40, 60), ring=(250, 250, 250)):
        self.ops.append(("bumper", x, y, r, cap, ring))
        return self._elem(name, EL_BUMPER, x, y, r)

    def drop(self, name, x, y, w=14, ang=90):
        self.ops.append(("slot", x, y, w, ang))
        return self._elem(name, EL_DROP, x, y, 0, w, ang)

    def standup(self, name, x, y, w=12, ang=90):
        return self._elem(name, EL_STANDUP, x, y, 0, w, ang)

    def rollover(self, name, x, y, r=7):
        self.ops.append(("rollover", x, y))
        return self._elem(name, EL_ROLLOVER, x, y, r)

    def sensor(self, name, x, y, r):
        return self._elem(name, EL_SENSOR, x, y, r)

    def scoop(self, name, x, y, kick_ang, kick_speed=900, r=8):
        self.holes.append((x, y, 7.5))
        return self._elem(name, EL_SCOOP, x, y, r, 0, kick_ang, kick_speed)

    def spinner(self, name, x, y, w=18, lane_ang=-90):
        self.ops.append(("spinner", x, y, w, lane_ang))
        return self._elem(name, EL_SPINNER, x, y, 0, w, lane_ang)

    def ramp(self, name, entry, entry_ang, path, exit_v, color=(80, 200, 255), min_speed=380):
        pi = len(self.ramps)
        self.ramps.append((path, exit_v))
        self.ops.append(("ramp", path, color))
        return self._elem(name, EL_RAMP, entry[0], entry[1], 10, 0, entry_ang, pi, min_speed)

    def lamp(self, name, x, y, r, col, baked=True):
        self.lamp_names[name] = len(self.lamps)
        self.lamps.append((x, y, r, col))
        if baked:
            self.ops.append(("insert", x, y, r, col))
        return len(self.lamps) - 1

    def guide(self, pts, mat=M_METAL, rad=1.3, height=5.0):
        self.poly(pts, mat, rad)
        self.ops.append(("guide", pts, rad, height))

    def kicker(self, a, b):
        """A short rubber kicker (it fires, like a slingshot band)."""
        self.seg(a, b, M_SLING, 2.4)
        self.ops.append(("kicker", a, b))

    def wall_kickers(self, y=300, length=30):
        """The measured ball-saver (tools/study): a short kicker leaning off each side wall,
        high enough above the flippers to block no aimed shot. Cuts loose-ball drains ~12 points."""
        # steep (70 degrees), so it kicks a ball coming down the wall across toward the middle
        # rather than back up the wall (a shallow kicker under a wall lane can loop the ball)
        dx, dy = length * 0.34, length * 0.94
        xl, xr = self.XL + 13, self.XR - 13
        self.kicker((xl, y), (xl + dx, y + dy))
        self.kicker((xr, y), (xr - dx, y + dy))

    def post(self, x, y, r=3.0, mat=M_POST):
        self.seg((x, y), (x, y), mat, r)
        self.ops.append(("post", x, y, r))

    def wall_block(self, pts, mat=M_RAIL, height=8.0, material=None, color=None):
        """Solid raised island (collider outline + baked block)."""
        self.poly(pts, mat, 0.0, closed=True)
        self.ops.append(("block", pts, height, material, color))

    # ---------- art ----------
    def art_poly(self, pts, color, material=bake.PAINTC):
        self.ops.append(("art", pts, color, material))

    def art_circle(self, x, y, r, color, ring=0):
        self.ops.append(("artc", x, y, r, color, ring))

    def glyphs(self, s, x, y, size, color):
        self.texts.append((s, (x, y), size, color, "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"))

    def text(self, s, x, y, size, color, font="Poppins-Bold"):
        self.texts.append((s, (x, y), size, color, font))

    # ---------- bake ----------
    def bake(self, field_rgb, wood_rgb, lights, ambient=0.1, extra=None, field_mat=bake.FIELD, env=None, felt=None):
        W, H = self.W, self.H
        S = 3
        cv = bake.Canvas(W, H, S)
        if env:
            cv.env_color = env
        floor = cv.mask_polys(self.floor)
        holes = np.zeros_like(floor)
        for (hx, hy, hr) in self.holes:
            holes |= cv.mask_circle(hx, hy, hr)
        solid = ~(floor | holes)
        d_floor = cv.dist_to(floor | holes)
        h = np.zeros(cv.shape, np.float32)
        mat = np.full(cv.shape, field_mat, np.uint8)
        hw = 2.0 + 6.6 * (1 - (1 - np.clip(d_floor / 3.0, 0, 1)) ** 2)
        h = np.where(solid, hw, h)
        mat[solid] = bake.WOOD
        mat[solid & (d_floor < 1.6)] = bake.CHROME
        if extra:
            extra(cv, h, mat)
        # printed text and glyph art go INTO the surface (lit, under the clear coat)
        from PIL import Image as _I, ImageDraw as _D, ImageFont as _F
        for (txt, (x, y), size, col, font) in self.texts:
            path = font if font.startswith("/") else f"{bake.GF}/{font}.ttf"
            f = _F.truetype(path, int(size * S * 1.25))
            im = _I.new("L", (W * S, H * S), 0)
            d = _D.Draw(im)
            bb = d.textbbox((0, 0), txt, font=f)
            d.text((x * S - (bb[2] - bb[0]) / 2 - bb[0], y * S - (bb[3] - bb[1]) / 2 - bb[1]), txt, font=f, fill=255)
            m = (np.array(im) > 110) & ~solid
            mat[m] = bake.PAINTC
            cv.pcol[m] = lin(col)
        self.texts = []
        for op in self.ops:
            k = op[0]
            if k == "art":
                m = cv.mask_polys([op[1]]) & ~solid
                mat[m] = op[3]
                cv.pcol[m] = lin(op[2])
            elif k == "artc":
                _, x, y, r, col, ring = op
                d = cv.radius(x, y)
                m = (d < r) & ~solid
                if ring:
                    m &= d > r - ring
                mat[m] = bake.PAINTC
                cv.pcol[m] = lin(col)
        for op in self.ops:
            k = op[0]
            if k == "insert":
                _, x, y, r, col = op
                cv.stamp_insert(h, mat, x, y, r, col)
            elif k == "rollover":
                _, x, y = op
                cv.stamp_capsule(h, mat, (x, y - 4), (x, y + 4), 0.9, 1.2, bake.CHROME)
            elif k == "bumper":
                _, x, y, r, cap, ring = op
                d = cv.radius(x, y)
                skirt = d < r + 1.5
                h[skirt] = np.maximum(h[skirt], 3.0)
                mat[skirt] = bake.RUBBER
                body = d < r - 0.5
                h[body] = np.maximum(h[body], 10.0 + 2.0 * np.sqrt(np.clip(1 - (d[body] / r) ** 2, 0, 1)))
                mat[body] = bake.GLASS
                cv.pcol[body] = lin(ring)
                capm = d < r * 0.72
                mat[capm] = bake.GLASS
                cv.pcol[capm] = lin(cap)
                star = d < r * 0.3
                cv.pcol[star] = lin((255, 255, 255))
            elif k == "slot":
                _, x, y, w, ang = op
                a = math.radians(ang)
                tx, ty = -math.sin(a), math.cos(a)
                p0 = (x - tx * w * 0.55, y - ty * w * 0.55)
                p1 = (x + tx * w * 0.55, y + ty * w * 0.55)
                d = cv.seg_dist(p0, p1)
                m = d < 2.4
                h[m] = h[m] - 0.8
                mat[m] = bake.RUBBER
            elif k == "spinner":
                _, x, y, w, la = op
                a = math.radians(la + 90)
                for sgn in (-1, 1):
                    cv.stamp_post(h, mat, (x + math.cos(a) * sgn * (w / 2 + 2), y + math.sin(a) * sgn * (w / 2 + 2)), 1.6, 13, bake.CHROME)
            elif k == "guide":
                _, pts, rad, height = op
                for i in range(len(pts) - 1):
                    cv.stamp_capsule(h, mat, pts[i], pts[i + 1], rad + 0.2, height, bake.CHROME)
            elif k == "kicker":
                _, a, b = op
                cv.stamp_capsule(h, mat, a, b, 2.7, 6.0, bake.RUBBER)
                for q in (a, b):
                    cv.stamp_post(h, mat, q, 1.5, 10, bake.BRASS)
            elif k == "post":
                _, x, y, r = op
                cv.stamp_capsule(h, mat, (x, y), (x, y), r, 5.5, bake.RUBBER)
                cv.stamp_post(h, mat, (x, y), r * 0.6, 10, bake.BRASS)
            elif k == "block":
                _, pts, height, material, color = op
                cv.stamp_poly(h, mat, pts, height, material if material is not None else bake.WOOD, bevel=2.0)
                if color is not None:
                    m = cv.mask_polys([pts])
                    cv.pcol[m & (mat == bake.PAINTC)] = lin(color)
            elif k == "ramp":
                _, path, col = op
                for i in range(len(path) - 1):
                    a, b = path[i], path[i + 1]
                    z = max(a[2], b[2])
                    d = cv.seg_dist(a[:2], b[:2])
                    m = d < 7.5
                    edge = (d > 5.5) & m
                    hv = np.full(cv.shape, 3.0 + z * 0.35, np.float32)
                    upd = m & (hv >= h)
                    h[upd] = hv[upd] + np.where(edge[upd], 1.2, 0.0)
                    mat[upd] = bake.RAMP
                    cv.pcol[upd] = lin(col)
        for (hx, hy, hr) in self.holes:
            r = cv.radius(hx, hy)
            m = r < hr
            h[m] = -8.0 * np.clip(1 - (r[m] / hr) ** 2, 0, 1) - 1
            mat[m] = bake.HOLE
            rim = (r >= hr) & (r < hr + 1.8)
            h[rim] = h[rim] + 0.8
            mat[rim] = bake.CHROME
        apron = (cv.Y > self.drainY - 2) & ~solid
        h[apron] = 3.5
        mat[apron] = bake.APRON
        rgb = cv.render(h, mat, lights, ambient=ambient, view=(self.cx, H + 200.0, 230.0), felt_rgb=felt,
                        overrides={bake.FIELD: (field_rgb, 0.38, 60, 0, 0.06), bake.WOOD: (wood_rgb, 0.55, 70, 0, 0.1)})
        for (s, (x, y), size, col, font) in self.texts:
            rgb = cv.text_on(rgb, s, (x, y), size, col, font=font)
        rgb = cv.text_on(rgb, "PINMANTIS", (self.cx, self.drainY + 9), 6, (30, 24, 18))  # apron decal
        return cv.downsample(rgb)

    # ---------- emit ----------
    def emit(self, img):
        n = self.name
        N = n.upper()
        jpg = bake.save_outputs(img, n)
        out = [f"// generated by tools/tables/{n}.py - do not edit\n#pragma once\n",
               "#include \"../engine/kit.h\"\n\n", bake.bytes_array(f"{N}_DECK_JPG", jpg)]
        out.append(f"static const ColliderDef {N}_COLL[{len(self.coll)}] PROGMEM = {{\n")
        for c in self.coll:
            out.append("  {%.2ff,%.2ff,%.2ff,%.2ff,%.2ff,%d,%d,%d},\n" % c)
        out.append("};\n")
        out.append(f"static const FlipperDef {N}_FLIP[{len(self.flips)}] PROGMEM = {{\n")
        for f in self.flips:
            out.append("  {%.1ff,%.1ff,%.1ff,%.1ff,%.1ff,%.1ff,%.1ff},\n" % f)
        out.append("};\n")
        ne = max(1, len(self.elems))
        out.append(f"static const ElemDef {N}_ELEM[{ne}] PROGMEM = {{\n")
        for e in self.elems:
            out.append("  {%d,%d,%.2ff,%.2ff,%.2ff,%.2ff,%.2ff,%.2ff,%.2ff},\n" % e)
        if not self.elems:
            out.append("  {0,0,0,0,0,0,0,0,0},\n")
        out.append("};\n")
        nl = max(1, len(self.lamps))
        out.append(f"static const LampDef {N}_LAMPS[{nl}] PROGMEM = {{\n")
        for (x, y, r, c) in self.lamps:
            out.append("  {%.1ff,%.1ff,%.1ff,%d,%d,%d},\n" % (x, y, r, c[0], c[1], c[2]))
        if not self.lamps:
            out.append("  {0,0,0,0,0,0},\n")
        out.append("};\n")
        nr = max(1, len(self.ramps))
        out.append(f"static const RampPath {N}_RAMPS[{nr}] PROGMEM = {{\n")
        for (path, ev) in self.ramps:
            pts = ",".join("{%.1ff,%.1ff,%.1ff}" % p for p in path)
            out.append("  {%d,{%s},%.1ff,%.1ff},\n" % (len(path), pts, ev[0], ev[1]))
        if not self.ramps:
            out.append("  {0,{{0,0,0}},0,0},\n")
        out.append("};\n")
        for k, v in self.lamp_names.items():
            out.append(f"#define {N}_L_{k} {v}\n")
        for k, v in self.elem_names.items():
            out.append(f"#define {N}_E_{k} {v}\n")
        lane_x = self.laneX if self.lane else -1
        pl, pr = self.pivots
        out.append(f"""
static const KitDef {N}_DEF = {{
  "{n}", {self.W}, {self.H}, {N}_DECK_JPG, {N}_DECK_JPG_LEN,
  {N}_COLL, {len(self.coll)}, {N}_FLIP, {len(self.flips)},
  {N}_ELEM, {len(self.elems)}, {N}_LAMPS, {len(self.lamps)}, {N}_RAMPS, {len(self.ramps)},
  {lane_x:.1f}f, {self.LI:.1f}f, {self.plungerY:.1f}f, {self.drainY:.1f}f,
  {self.serve[0]:.1f}f, {self.serve[1]:.1f}f, {pl[0]:.1f}f, {pr[0]:.1f}f
}};
""")
        if getattr(self, "want_mask", False):
            from PIL import Image as _I, ImageDraw as _D
            im = _I.new("1", (self.W, self.H), 0)
            d = _D.Draw(im)
            for poly in self.floor:
                d.polygon(poly, fill=1)
            bits = np.packbits(np.array(im, np.uint8).reshape(-1))
            out.append(bake.bytes_array(f"{N}_FLOOR", bytes(bits)))
        with open(os.path.join(bake.ROOT, "src", "gen", f"{n}_table.h"), "w") as f:
            f.write("".join(out))
        print(f"{n}: {len(self.coll)} colliders, {len(self.elems)} elements, {len(self.lamps)} lamps, deck {len(jpg)} bytes")
