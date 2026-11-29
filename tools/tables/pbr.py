"""PINMANTIS physically based deck shading (offline).

Cook-Torrance GGX specular with Schlick Fresnel and Smith visibility, a
separate clear-coat lobe, felt sheen, per-material micro-detail (albedo,
roughness and bump maps), soft shadows with penumbra from heightfield
marching, and multi-scale ambient occlusion.
"""
import numpy as np
from scipy import ndimage

PI = np.float32(np.pi)


def vnoise(shape, sx, sy, seed):
    rng = np.random.default_rng(seed)
    gh, gw = int(shape[0] / sy) + 3, int(shape[1] / sx) + 3
    g = rng.random((gh, gw)).astype(np.float32)
    Y, X = np.meshgrid(np.arange(shape[0], dtype=np.float32) / sy, np.arange(shape[1], dtype=np.float32) / sx, indexing="ij")
    return ndimage.map_coordinates(g, [Y, X], order=3, mode="wrap").astype(np.float32)


def fbm(shape, base, octaves, seed, aniso=1.0):
    acc = np.zeros(shape, np.float32)
    amp, tot = 1.0, 0.0
    for o in range(octaves):
        s = base / (2 ** o)
        acc += amp * (vnoise(shape, max(s, 0.5), max(s * aniso, 0.5), seed + o) - 0.5)
        tot += amp
        amp *= 0.5
    return acc / tot


def ggx(ndh, a2):
    d = ndh * ndh * (a2 - 1) + 1
    return a2 / (PI * d * d + 1e-7)


def smith(ndl, ndv, a):
    k = a * 0.5
    return (ndl / (ndl * (1 - k) + k + 1e-6)) * (ndv / (ndv * (1 - k) + k + 1e-6))


def shade(cv, h, mat, lights, mats, ambient, view, grunge=1.0, env_color=(0.55, 0.45, 0.35)):
    """mats: id -> dict(albedo=lin rgb or None (per-pixel), metal, rough, cc, ccr, detail, sheen)"""
    S = cv.S
    shape = cv.shape
    sh3 = shape + (3,)
    alb = np.zeros(sh3, np.float32)
    metal = np.zeros(shape, np.float32)
    rough = np.ones(shape, np.float32)
    cc = np.zeros(shape, np.float32)
    ccr = np.full(shape, 0.06, np.float32)
    sheen = np.zeros(shape, np.float32)
    bump = np.zeros(shape, np.float32)
    det = {}
    for m, p in mats.items():
        sel = mat == m
        if not sel.any():
            continue
        if p["albedo"] is None:
            src = cv.pcol if p.get("src", "pcol") == "pcol" else cv.insert_col
            alb[sel] = src[sel] * p.get("tint", 1.0) + p.get("lift", 0.0)
        else:
            alb[sel] = p["albedo"]
        metal[sel] = p["metal"]
        rough[sel] = p["rough"]
        cc[sel] = p["cc"]
        ccr[sel] = p["ccr"]
        sheen[sel] = p.get("sheen", 0.0)
        det.setdefault(p.get("detail", "none"), np.zeros(shape, bool))
        det[p.get("detail", "none")] |= sel
    # board/plank grain on painted wood (cv.grain) counts as wood detail
    if (cv.grain > 0).any():
        det.setdefault("wood", np.zeros(shape, bool))
        det["wood"] |= cv.grain > 0

    # ---------------- micro detail ----------------
    if "wood" in det:
        m = det["wood"]
        fib = vnoise(shape, 0.8 * S, 28 * S, 11) - 0.5
        fib2 = vnoise(shape, 2.4 * S, 70 * S, 12) - 0.5
        warp = vnoise(shape, 34 * S, 34 * S, 13)
        rings = np.sin((cv.X + warp * 16.0) * 1.7 + fib2 * 6.0)
        pores = (vnoise(shape, 0.45 * S, 4.0 * S, 14) > 0.80) & m
        gw = np.where(mat == 2, 1.0, np.maximum(cv.grain, 0.0)) * m
        alb *= (1 + gw * (0.20 * fib + 0.12 * fib2 + 0.07 * rings))[..., None]
        alb[pores] *= 0.72
        rough += gw * (0.10 * fib + 0.25 * pores)
        bump += gw * (0.30 * fib + 0.10 * rings) - 0.25 * pores
    if "felt" in det:
        m = det["felt"]
        fz = vnoise(shape, 0.5 * S, 0.5 * S, 31) - 0.5
        fz2 = vnoise(shape, 1.6 * S, 1.6 * S, 32) - 0.5
        nap = vnoise(shape, 1.0 * S, 9 * S, 33) - 0.5          # brushed nap along the table
        alb[m] *= (1 + 0.10 * fz[m] + 0.06 * fz2[m] + 0.05 * nap[m])[:, None]
        bump[m] += 0.25 * fz[m] + 0.12 * nap[m]
        # faint chalk dust: tiny, rare, barely there
        chalk = (vnoise(shape, 0.6 * S, 0.6 * S, 34) > 0.965) & m
        alb[chalk] = alb[chalk] * 0.9 + np.array([0.004, 0.010, 0.022], np.float32)
    if "paint" in det:
        m = det["paint"]
        peel = vnoise(shape, 2.2 * S, 2.2 * S, 41) - 0.5
        bump[m] += 0.10 * peel[m]
        swirl = np.abs(vnoise(shape, 26 * S, 1.6 * S, 42) - 0.5) < 0.010
        swirl |= np.abs(vnoise(shape, 1.6 * S, 24 * S, 43) - 0.5) < 0.008
        ccr[m & swirl] += 0.18
    if "metal" in det:
        m = det["metal"]
        brush = vnoise(shape, 14 * S, 0.35 * S, 51) - 0.5
        bump[m] += 0.05 * brush[m]
        rough[m] += 0.05 * np.abs(brush[m])
        scr = (np.abs(vnoise(shape, 18 * S, 0.9 * S, 52) - 0.5) < 0.012) | (np.abs(vnoise(shape, 0.9 * S, 16 * S, 53) - 0.5) < 0.012)
        rough[m & scr] += 0.18
        prints = vnoise(shape, 5 * S, 5 * S, 54) > 0.74
        rough[m & prints] += 0.12
    if "brass" in det:
        m = det["brass"]
        tarn = vnoise(shape, 6 * S, 6 * S, 61)
        t = np.clip((tarn - 0.5) * 2.5, 0, 1) * m
        alb *= (1 - 0.35 * t)[..., None]
        alb[..., 1] *= (1 + 0.06 * t)
        rough += 0.25 * t
    if "rubber" in det:
        m = det["rubber"]
        dust = vnoise(shape, 0.7 * S, 0.7 * S, 71)
        d = (dust > 0.78) & m
        alb[d] += 0.05
        bump[m] += 0.08 * (dust[m] - 0.5)
    if "stone" in det:
        m = det["stone"]
        st = fbm(shape, 24 * S, 5, 81)
        alb[m] *= (1 + 0.45 * st[m])[:, None]
        bump[m] += 2.2 * st[m]
        crack = (np.abs(vnoise(shape, 14 * S, 14 * S, 82) - 0.5) < 0.016) & m
        bump[crack] -= 1.4
        alb[crack] *= 0.45
        moss = (vnoise(shape, 9 * S, 9 * S, 83) > 0.72) & m & (bump < 0)
        alb[moss] = alb[moss] * 0.5 + np.array([0.02, 0.08, 0.02], np.float32)
        rough[m] += 0.1 * st[m]

    # ---------------- grunge everywhere ----------------
    if grunge > 0:
        blot = vnoise(shape, 22 * S, 22 * S, 91) * 0.6 + vnoise(shape, 7 * S, 7 * S, 92) * 0.4
        dirt = np.clip((blot - 0.46) * 1.7, 0, 1) * grunge
        nm = (metal < 0.5) & (mat != 4)
        alb[nm] *= (1 - 0.14 * dirt[nm])[:, None]
        rough[nm] += 0.20 * dirt[nm]
        ccr += 0.10 * dirt
        speck = vnoise(shape, 0.6 * S, 0.6 * S, 93) > 0.93
        alb[speck & nm] *= 0.86
    rough = np.clip(rough, 0.04, 1.0)
    ccr = np.clip(ccr, 0.03, 0.6)

    # ---------------- geometry ----------------
    H = h + bump * 0.35
    gy, gx = np.gradient(H.astype(np.float32))
    gx *= S
    gy *= S
    n = np.stack([-gx, -gy, np.ones_like(H)], -1)
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    # clear coat follows the smooth geometry, not the micro bump
    gy0, gx0 = np.gradient(h.astype(np.float32))
    nc = np.stack([-gx0 * S, -gy0 * S, np.ones_like(h)], -1)
    nc /= np.linalg.norm(nc, axis=-1, keepdims=True)

    ao = np.ones(shape, np.float32)
    for sig, k in ((1.0, 0.14), (3.0, 0.10), (9.0, 0.05)):
        hb = ndimage.gaussian_filter(h, sig * S)
        ao *= np.clip(1 - k * np.maximum(hb - h, 0), 0.25, 1)

    # view: a direction (|v| ~ 1) or the player's eye position in world px
    view = np.array(view, np.float32)
    if np.linalg.norm(view) > 4:
        V = view[None, None, :] - np.stack([cv.X, cv.Y, h], -1)
        V /= np.linalg.norm(V, axis=-1, keepdims=True)
    else:
        V = (view / np.linalg.norm(view))[None, None, :]
    ndv = np.clip((n * V).sum(-1), 1e-3, 1)
    ndvc = np.clip((nc * V).sum(-1), 1e-3, 1)
    F0 = np.where(metal[..., None] > 0.5, alb, 0.04)
    a = rough * rough
    a2 = a * a
    ac = ccr * ccr
    ac2 = ac * ac
    col = np.zeros(sh3, np.float32)
    P = np.stack([cv.X, cv.Y, h], -1)
    for li in lights:
        Lv = li.pos[None, None, :] - P
        dist = np.linalg.norm(Lv, axis=-1)
        L = Lv / dist[..., None]
        att = li.intensity / (1 + (dist / 260.0) ** 2)
        if li.cone is not None:
            att = att * np.clip((-L * li.cone).sum(-1), 0, 1) ** li.cone_pow
        shd = soft_shadow(cv, h, li)
        ndl = np.clip((n * L).sum(-1), 0, 1)
        # area light: widen the lobe by the lamp's angular size (Karis) and keep energy
        size = getattr(li, "size", 22.0)
        aL = np.clip(a + size / (2.0 * dist), 0, 1)
        acL = np.clip(ac + size / (2.0 * dist), 0, 1)
        norm_b = (a / (aL + 1e-6)) ** 2
        norm_c = (ac / (acL + 1e-6)) ** 2
        Hh = L + V
        Hh /= np.linalg.norm(Hh, axis=-1, keepdims=True)
        ndh = np.clip((n * Hh).sum(-1), 0, 1)
        vdh = np.clip((V * Hh).sum(-1), 0, 1)
        F = F0 + (1 - F0) * ((1 - vdh) ** 5)[..., None]
        spec = (ggx(ndh, aL * aL) * norm_b * smith(ndl, ndv, a) / (4 * ndl * ndv + 1e-4))[..., None] * F
        kd = (1 - F) * (1 - metal)[..., None]
        diff = kd * alb / PI
        # felt sheen: velvety brightening toward grazing view
        sh = sheen[..., None] * alb * ((1 - ndv) ** 2)[..., None] * 0.9
        # clear coat lobe
        ndlc = np.clip((nc * L).sum(-1), 0, 1)
        ndhc = np.clip((nc * Hh).sum(-1), 0, 1)
        Fc = 0.04 + 0.96 * (1 - vdh) ** 5
        ccs = cc * ggx(ndhc, acL * acL) * norm_c * smith(ndlc, ndvc, ac) / (4 * ndlc * ndvc + 1e-4) * Fc
        base = (diff + spec + sh) * (1 - cc * Fc)[..., None]
        radiance = (att * shd)[..., None] * li.color[None, None, :] * PI
        col += (base * ndl[..., None] + (ccs * ndlc)[..., None]) * radiance
    # ambient + environment reflection (soft room light, warm from above)
    envc = np.array(env_color, np.float32)
    R = 2 * ndv[..., None] * n - V
    sky = np.clip(R[..., 2], 0, 1) ** 1.5
    Fa = F0 + (1 - F0) * ((1 - ndv) ** 5)[..., None]
    gloss = (1 - rough) ** 2
    env = envc * (0.15 + 0.85 * sky)[..., None]
    col += alb * (1 - metal)[..., None] * ambient * ao[..., None]
    col += Fa * env * (gloss * ao)[..., None] * 0.55
    ccF = cc * (0.04 + 0.96 * (1 - ndvc) ** 5) * (1 - ccr) ** 2
    col += (ccF * ao)[..., None] * env * 0.6
    hole = mat == 4
    depth = np.clip(-h / 10.0, 0, 1)
    col[hole] *= (1 - 0.92 * depth[hole])[:, None]
    return col


def soft_shadow(cv, h, li):
    S = cv.S
    P = np.stack([cv.X, cv.Y], -1)
    d = li.pos[None, None, :2] - P
    dl = np.linalg.norm(d, axis=-1) + 1e-6
    dx, dy = d[..., 0] / dl, d[..., 1] / dl
    tan_el = (li.pos[2] - h) / dl
    rows, cols = np.indices(cv.shape).astype(np.float32)
    res = np.ones(cv.shape, np.float32)
    k = 5.0  # penumbra hardness: lower = softer
    for s in np.concatenate([np.arange(0.6, 6, 0.8), np.arange(6, 40, 2.4)]):
        hs = ndimage.map_coordinates(h, [rows + dy * s * S, cols + dx * s * S], order=1, mode="nearest")
        ray = h + tan_el * s
        res = np.minimum(res, np.clip(0.5 + k * (ray - hs) / s, 0, 1))
    return ndimage.gaussian_filter(res, 0.6 * S)
