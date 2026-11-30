#if defined(ARDUINO)
#pragma GCC optimize("O2")
#endif
// 3D props: boxes, standing cards, bowling pins, pixel sprites, blades,
// spinners, posts and glow rings, all projected through the table camera.
#include <string.h>
#include "render.h"

// ---------- convex polygon fill (screen space) ----------
static void fillPoly(Surface &s, const float *xs, const float *ys, int n, uint16_t c, int a) {
  float miny = 1e9f, maxy = -1e9f;
  for (int i = 0; i < n; i++) { if (ys[i] < miny) miny = ys[i]; if (ys[i] > maxy) maxy = ys[i]; }
  int y0 = (int)ceilf(miny - 0.5f), y1 = (int)floorf(maxy - 0.5f);
  if (y0 < s.y0) y0 = s.y0;
  if (y1 > s.y0 + s.h - 1) y1 = s.y0 + s.h - 1;
  for (int y = y0; y <= y1; y++) {
    float yc = y + 0.5f, xl = 1e9f, xr = -1e9f;
    for (int i = 0; i < n; i++) {
      int j = (i + 1) % n;
      float ya = ys[i], yb = ys[j];
      if ((yc < ya) == (yc < yb)) continue;
      float t = (yc - ya) / (yb - ya);
      float x = xs[i] + (xs[j] - xs[i]) * t;
      if (x < xl) xl = x;
      if (x > xr) xr = x;
    }
    if (xl > xr) continue;
    int xa = clampi((int)ceilf(xl - 0.5f), 0, SCR_W), xb = clampi((int)floorf(xr - 0.5f) + 1, 0, SCR_W);
    uint16_t *p = s.px + (y - s.y0) * SCR_W;
    if (a >= 256) for (int x = xa; x < xb; x++) p[x] = c;
    else for (int x = xa; x < xb; x++) p[x] = blend565(p[x], c, a);
  }
}
void fillQuad(Surface &s, const float *xs, const float *ys, uint16_t c, int a) { fillPoly(s, xs, ys, 4, c, a); }

static bool proj(const CameraRig &cam, float x, float y, float z, float &sx, float &sy, float &sc) {
  return cam.project(v3(x, y, z), sx, sy, sc);
}

// thick screen-space line with round caps
static void thickLine(Surface &s, float ax, float ay, float bx, float by, float r, uint16_t c) {
  float minx = fminf(ax, bx) - r - 1, maxx = fmaxf(ax, bx) + r + 1;
  float miny = fminf(ay, by) - r - 1, maxy = fmaxf(ay, by) + r + 1;
  int ya = clampi((int)miny, s.y0, s.y0 + s.h), yb = clampi((int)ceilf(maxy), s.y0, s.y0 + s.h);
  int xa = clampi((int)minx, 0, SCR_W), xb = clampi((int)ceilf(maxx), 0, SCR_W);
  float dx = bx - ax, dy = by - ay, l2 = dx * dx + dy * dy + 1e-6f;
  for (int y = ya; y < yb; y++) {
    uint16_t *p = s.px + (y - s.y0) * SCR_W;
    for (int x = xa; x < xb; x++) {
      float px = x + 0.5f - ax, py = y + 0.5f - ay;
      float t = clampf((px * dx + py * dy) / l2, 0, 1);
      float qx = px - dx * t, qy = py - dy * t;
      float d = sqrtf(qx * qx + qy * qy) - r;
      if (d < 0.5f) p[x] = blend565(p[x], c, (int)(clampf(0.5f - d, 0, 1) * 256));
    }
  }
}

// ---------- box: drop targets, bricks, blocks ----------
static void drawBox(Surface &s, const CameraRig &cam, const PropDraw &p) {
  float ca = cosf(p.ang), sa = sinf(p.ang);
  float hw = p.w * 0.5f, hd = p.d * 0.5f;
  float lx[4] = {-hw, hw, hw, -hw}, ly[4] = {-hd, -hd, hd, hd};
  float bx[4], by[4], tx[4], ty[4], sc;
  for (int i = 0; i < 4; i++) {
    float wx = p.x + lx[i] * ca - ly[i] * sa, wy = p.y + lx[i] * sa + ly[i] * ca;
    if (!proj(cam, wx, wy, p.z, bx[i], by[i], sc)) return;
    if (!proj(cam, wx, wy, p.z + p.h, tx[i], ty[i], sc)) return;
  }
  int r, g, b;
  unpack565(p.col2 ? p.col2 : p.col, r, g, b);
  // side faces whose outward normal points toward the camera (screen-space winding test)
  for (int i = 0; i < 4; i++) {
    int j = (i + 1) % 4;
    float qx[4] = {bx[i], bx[j], tx[j], tx[i]}, qy[4] = {by[i], by[j], ty[j], ty[i]};
    float area = 0;
    for (int k = 0; k < 4; k++) { int m = (k + 1) % 4; area += qx[k] * qy[m] - qx[m] * qy[k]; }
    if (area >= 0) continue;
    int shade = 150 + 50 * ((i & 1) ? 1 : 0);
    fillPoly(s, qx, qy, 4, pack565(r * shade >> 8, g * shade >> 8, b * shade >> 8), 256);
  }
  fillPoly(s, tx, ty, 4, p.col, 256);
  // lit top edge
  float hx = (tx[0] + tx[1]) * 0.5f, hy = (ty[0] + ty[1]) * 0.5f;
  (void)hx; (void)hy;
}

// ---------- playing card standing up, facing the player ----------
static const uint8_t SUIT7[4][7] = {
  {0x08, 0x1C, 0x3E, 0x7F, 0x7F, 0x08, 0x1C},  // spade
  {0x36, 0x7F, 0x7F, 0x7F, 0x3E, 0x1C, 0x08},  // heart
  {0x08, 0x1C, 0x3E, 0x7F, 0x3E, 0x1C, 0x08},  // diamond
  {0x1C, 0x1C, 0x6B, 0x7F, 0x6B, 0x08, 0x1C},  // club
};
static const char *RANKS[13] = {"2", "3", "4", "5", "6", "7", "8", "9", "10", "J", "Q", "K", "A"};

static void drawCard(Surface &s, const CameraRig &cam, const PropDraw &p) {
  float lean = p.ang;  // radians back from vertical
  float hw = p.w * 0.5f;
  float topY = p.y - p.h * sinf(lean), topZ = p.z + p.h * cosf(lean);
  float xs[4], ys[4], sc;
  if (!proj(cam, p.x - hw, p.y, p.z, xs[0], ys[0], sc)) return;
  if (!proj(cam, p.x + hw, p.y, p.z, xs[1], ys[1], sc)) return;
  if (!proj(cam, p.x + hw, topY, topZ, xs[2], ys[2], sc)) return;
  if (!proj(cam, p.x - hw, topY, topZ, xs[3], ys[3], sc)) return;
  // shadow strip behind
  float sx2[4] = {xs[0] - 1, xs[1] + 1, xs[1] + 2, xs[0] + 2}, sy2[4] = {ys[0], ys[1], ys[1] + 2, ys[0] + 2};
  fillPoly(s, sx2, sy2, 4, 0, 90);
  bool held = p.c & 2;
  if (!(p.c & 1)) {  // face down: card back
    fillPoly(s, xs, ys, 4, p.col2 ? p.col2 : rgb565(120, 20, 40), 256);
    float ix[4], iy[4];
    for (int i = 0; i < 4; i++) { ix[i] = lerpf(xs[i], (xs[0] + xs[2]) * 0.5f, 0.25f); iy[i] = lerpf(ys[i], (ys[0] + ys[2]) * 0.5f, 0.25f); }
    fillPoly(s, ix, iy, 4, rgb565(220, 190, 120), 120);
    return;
  }
  fillPoly(s, xs, ys, 4, held ? rgb565(255, 248, 200) : rgb565(246, 246, 240), 256);
  // outline
  for (int i = 0; i < 4; i++) {
    int j = (i + 1) % 4;
    thickLine(s, xs[i], ys[i], xs[j], ys[j], 0.4f, held ? rgb565(0, 220, 0) : rgb565(90, 90, 96));
  }
  bool red = p.b == 1 || p.b == 2;
  uint16_t ink = red ? rgb565(205, 20, 30) : rgb565(18, 18, 22);
  // rank in the top-left, suit pip in the centre (affine placement on the card face)
  float cw = fabsf(xs[1] - xs[0]);
  float ux = xs[3] + (xs[2] - xs[3]) * 0.10f, uy = ys[3] + (ys[0] - ys[3]) * 0.08f;
  if (p.a < 13) gfx::text(s, cw > 22 ? F_UI : F_SMALL, (int)ux, (int)uy - 2, RANKS[p.a], ink, 0);
  float cx = (xs[0] + xs[1] + xs[2] + xs[3]) * 0.25f, cy = (ys[0] + ys[1] + ys[2] + ys[3]) * 0.25f + cw * 0.12f;
  float px = fmaxf(1.0f, cw / 14.0f);
  const uint8_t *g = SUIT7[p.b & 3];
  for (int r = 0; r < 7; r++)
    for (int c = 0; c < 7; c++)
      if ((g[r] >> (6 - c)) & 1) gfx::fill(s, (int)(cx + (c - 3.5f) * px), (int)(cy + (r - 3.5f) * px), (int)ceilf(px), (int)ceilf(px), ink);
}

// ---------- bowling pin ----------
static void drawPin(Surface &s, const CameraRig &cam, const PropDraw &p) {
  float sx, sy, sc;
  if (p.a == 0) {
    // standing: profile along height, shaded like a turned maple pin
    float tx, ty, tsc;
    const float H = p.h > 0 ? p.h : 15.0f;
    if (!proj(cam, p.x, p.y, 0, sx, sy, sc)) return;
    if (!proj(cam, p.x, p.y, H, tx, ty, tsc)) return;
    float hgt = sy - ty;
    const float PS = H / 20.0f;   // the profile below is drawn for a 20 px pin
    // contact shadow
    gfx::glow(s, sx + 1, sy, 4.2f * sc * PS, 1.8f * sc * PS, -0.0f, 0, 0);
    int yA = (int)floorf(ty), yB = (int)ceilf(sy);
    for (int y = yA; y < yB; y++) {
      if (y < s.y0 || y >= s.y0 + s.h || y < cam.vpTop) continue;
      float u = (sy - (y + 0.5f)) / hgt;  // 0 base .. 1 top
      // radius profile (world px): belly at 0.25, neck at 0.68, head at 0.86
      float r = 2.0f + 1.6f * expf(-sqr((u - 0.27f) / 0.2f)) - 0.9f * expf(-sqr((u - 0.68f) / 0.08f)) + 0.5f * expf(-sqr((u - 0.86f) / 0.07f));
      if (u > 0.93f) r *= sqrtf(fmaxf(0, 1 - sqr((u - 0.93f) / 0.07f)));
      float rw = r * sc * PS;
      bool stripe = (u > 0.66f && u < 0.70f) || (u > 0.73f && u < 0.76f);
      float cxl = sx + (tx - sx) * u;
      int xa = clampi((int)floorf(cxl - rw), 0, SCR_W), xb = clampi((int)ceilf(cxl + rw), 0, SCR_W);
      uint16_t *row = s.px + (y - s.y0) * SCR_W;
      for (int x = xa; x < xb; x++) {
        float k = (x + 0.5f - cxl) / (rw + 1e-3f);
        if (k < -1 || k > 1) continue;
        float nz = sqrtf(1 - k * k);
        float lit = 0.45f + 0.55f * clampf(nz * 0.8f - k * 0.35f, 0, 1);
        float spec = powf(clampf(1 - fabsf(k + 0.35f) * 3.0f, 0, 1), 3) * 0.5f;
        float cr = stripe ? 0.85f : 0.96f, cg = stripe ? 0.05f : 0.95f, cb = stripe ? 0.08f : 0.92f;
        row[x] = rgbf(clampf(cr * lit + spec, 0, 1), clampf(cg * lit + spec, 0, 1), clampf(cb * lit + spec, 0, 1));
      }
    }
  } else {
    // fallen: lying along p.ang
    float ca = cosf(p.ang), sa = sinf(p.ang);
    float ax, ay, bx, by, sc2;
    const float PS = (p.h > 0 ? p.h : 20.0f) / 20.0f;
    if (!proj(cam, p.x - ca * 6 * PS, p.y - sa * 6 * PS, 2.5f * PS, ax, ay, sc)) return;
    if (!proj(cam, p.x + ca * 7 * PS, p.y + sa * 7 * PS, 2.5f * PS, bx, by, sc2)) return;
    thickLine(s, ax + 1, ay + 2, bx + 1, by + 2, 2.6f * sc * PS, 0x0000);
    thickLine(s, ax, ay, bx, by, 2.8f * sc * PS, rgb565(236, 232, 224));
    thickLine(s, lerpf(ax, bx, 0.62f), lerpf(ay, by, 0.62f), lerpf(ax, bx, 0.7f), lerpf(ay, by, 0.7f), 2.4f * sc * PS, rgb565(200, 20, 30));
    thickLine(s, ax, ay - 1, bx, by - 1, 0.8f * sc * PS, rgb565(255, 255, 255));
  }
}

// ---------- pixel sprites (arcade table): upright glowing voxel art ----------
static const uint16_t SPR[][8] = {
  // 0,1 invader A frames (11 wide used as 8 here)
  {0x18, 0x3C, 0x7E, 0xDB, 0xFF, 0x24, 0x5A, 0xA5}, {0x18, 0x3C, 0x7E, 0xDB, 0xFF, 0x5A, 0x81, 0x42},
  // 2,3 invader B
  {0x24, 0x7E, 0xFF, 0xDB, 0xFF, 0x7E, 0x24, 0x42}, {0x24, 0x7E, 0xFF, 0xDB, 0xFF, 0x7E, 0x42, 0x24},
  // 4 saucer
  {0x00, 0x3C, 0x7E, 0xDB, 0xFF, 0x66, 0x00, 0x00},
  // 5 centipede head, 6 body
  {0x3C, 0x7E, 0xDB, 0xFF, 0xFF, 0x7E, 0xA5, 0x00}, {0x3C, 0x7E, 0xFF, 0xFF, 0xFF, 0x7E, 0xA5, 0x00},
  // 7 rock big, 8 rock small, 9 mushroom
  {0x3C, 0x7E, 0xF7, 0xFF, 0xEF, 0xFF, 0x7E, 0x3C}, {0x00, 0x18, 0x3C, 0x7E, 0x7E, 0x3C, 0x18, 0x00},
  {0x3C, 0x7E, 0xFF, 0xFF, 0x18, 0x18, 0x18, 0x00},
  // 10 explosion
  {0x91, 0x42, 0x24, 0x18, 0x18, 0x24, 0x42, 0x91},
};
static void drawPix(Surface &s, const CameraRig &cam, const PropDraw &p) {
  float sx, sy, sc;
  int id = p.a;
  if (id < 0 || id > 10) return;
  if (!proj(cam, p.x, p.y, p.z, sx, sy, sc)) return;
  float px = p.w * sc;  // world size of one sprite pixel
  float H = 8 * px;
  int r, g, b;
  unpack565(p.col, r, g, b);
  // halo
  gfx::glow(s, sx, sy - H * 0.5f, H * 0.9f, H * 0.75f, r / 31.0f * 0.35f, g / 63.0f * 0.35f, b / 31.0f * 0.35f);
  for (int row = 0; row < 8; row++) {
    uint16_t bits = SPR[id][row];
    for (int c = 0; c < 8; c++) {
      if (!((bits >> (7 - c)) & 1)) continue;
      float x0 = sx + (c - 4) * px, y0 = sy - H + row * px;
      int w = (int)ceilf(px) - (px > 2.5f ? 1 : 0);
      gfx::fill(s, (int)x0, (int)y0, w < 1 ? 1 : w, w < 1 ? 1 : w, p.col);
    }
  }
}

void drawProp(Surface &s, const CameraRig &cam, const PropDraw &p) {
  switch (p.type) {
    case PR_BOX: drawBox(s, cam, p); break;
    case PR_CARD: drawCard(s, cam, p); break;
    case PR_PIN: drawPin(s, cam, p); break;
    case PR_PIX: drawPix(s, cam, p); break;
    case PR_BLADES: {
      float hx, hy, sc;
      if (!proj(cam, p.x, p.y, p.z, hx, hy, sc)) return;
      for (int k = 0; k < 4; k++) {
        float a = p.ang + k * (float)M_PI * 0.5f;
        float ex, ey, sc2;
        if (!proj(cam, p.x + cosf(a) * p.w, p.y, p.z + sinf(a) * p.w, ex, ey, sc2)) continue;
        thickLine(s, hx, hy, ex, ey, 2.2f * sc, p.col2);
        thickLine(s, lerpf(hx, ex, 0.25f), lerpf(hy, ey, 0.25f), ex, ey, 1.4f * sc, p.col);
      }
      gfx::circle(s, hx, hy, 2.2f * sc, rgb565(60, 40, 30));
      break;
    }
    case PR_SPIN: {
      // flat plate on a horizontal axis across the lane; apparent height = |cos(phase)|
      float ca = cosf(p.d), sa = sinf(p.d);
      float hw = p.w * 0.5f, k = cosf(p.ang);
      float xs[4], ys[4], sc;
      float zt = 6 + 4 * k, zb = 6 - 4 * k;
      if (!proj(cam, p.x - ca * hw, p.y - sa * hw, zb, xs[0], ys[0], sc)) return;
      if (!proj(cam, p.x + ca * hw, p.y + sa * hw, zb, xs[1], ys[1], sc)) return;
      if (!proj(cam, p.x + ca * hw, p.y + sa * hw, zt, xs[2], ys[2], sc)) return;
      if (!proj(cam, p.x - ca * hw, p.y - sa * hw, zt, xs[3], ys[3], sc)) return;
      fillPoly(s, xs, ys, 4, k > 0 ? p.col : p.col2, 256);
      break;
    }
    case PR_RING: drawRingGlow(s, cam, p.x, p.y, p.w, ((p.col >> 11) & 31) / 31.0f, ((p.col >> 5) & 63) / 63.0f, (p.col & 31) / 31.0f, p.h); break;
    case PR_GLOW: drawLampGlow(s, cam, p.x, p.y, p.w, ((p.col >> 11) & 31) / 31.0f, ((p.col >> 5) & 63) / 63.0f, (p.col & 31) / 31.0f, p.h); break;
    case PR_POST: {
      float ax, ay, bx, by, sc, sc2;
      if (!proj(cam, p.x, p.y, 0, ax, ay, sc)) return;
      if (!proj(cam, p.x, p.y, p.h, bx, by, sc2)) return;
      // a shaded cylinder: body, a soft key-light band on the left, the shadow side on the right
      float w0 = p.w * sc, w1 = p.w * sc2;
      thickLine(s, ax, ay, bx, by, (w0 + w1) * 0.5f, mul565(p.col, 150));
      thickLine(s, ax - w0 * 0.18f, ay, bx - w1 * 0.18f, by, (w0 + w1) * 0.36f, p.col);
      thickLine(s, ax - w0 * 0.42f, ay, bx - w1 * 0.42f, by, (w0 + w1) * 0.12f, blend565(p.col, 0xFFFF, 70));
      gfx::circle(s, bx, by, w1, p.col2);
      if (w1 > 2.5f) gfx::circle(s, bx - w1 * 0.3f, by - w1 * 0.25f, w1 * 0.35f, blend565(p.col2, 0xFFFF, 90));
      break;
    }
    default: break;
  }
}
