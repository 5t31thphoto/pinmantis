#if defined(ARDUINO)
#pragma GCC optimize("O2")
#endif
// 3D props: boxes, standing cards, bowling pins, pixel sprites, blades,
// spinners, posts and glow rings, all projected through the table camera.
#include <string.h>
#include "render.h"
#include "bossart.h"

// ---------- convex polygon fill (screen space) ----------
static int s_vpTop = 0;   // rows above this belong to the DMD: props never draw there
static void fillPoly(Surface &s, const float *xs, const float *ys, int n, uint16_t c, int a) {
  float miny = 1e9f, maxy = -1e9f;
  for (int i = 0; i < n; i++) { if (ys[i] < miny) miny = ys[i]; if (ys[i] > maxy) maxy = ys[i]; }
  int y0 = (int)ceilf(miny - 0.5f), y1 = (int)floorf(maxy - 0.5f);
  if (y0 < s.y0) y0 = s.y0;
  if (y0 < s_vpTop) y0 = s_vpTop;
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
  if (ya < s_vpTop) ya = s_vpTop;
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
// ---------- pop bumper: chrome base, white skirt, coloured cap that flashes ----------
// a vertical cylinder seen from above: its outline is the near half of the bottom rim joined
// to the far half of the top rim; shading bands run down the near face
static bool cylRing(const CameraRig &cam, float x, float y, float z, float r, float a0, float a1, int n, float *xs, float *ys) {
  float sc;
  for (int i = 0; i < n; i++) {
    float a = a0 + (a1 - a0) * i / (n - 1);
    if (!proj(cam, x + cosf(a) * r, y + sinf(a) * r, z, xs[i], ys[i], sc)) return false;
  }
  return true;
}
static void drawCyl(Surface &s, const CameraRig &cam, float x, float y, float z0, float z1, float r, uint16_t col, bool top) {
  const float PI = 3.14159265f;
  float xs[20], ys[20];
  // body: near half of the bottom rim (angles 0..pi run along +y, toward the player) + far half of the top
  if (!cylRing(cam, x, y, z0, r, 0, PI, 10, xs, ys)) return;
  if (!cylRing(cam, x, y, z1, r, PI, 2 * PI, 10, xs + 10, ys + 10)) return;
  fillPoly(s, xs, ys, 20, mul565(col, 120), 256);
  // lit band (key light from the upper left) and a highlight
  float bx[8], by[8];
  const float bands[2][3] = {{0.52f, 0.92f, 215}, {0.66f, 0.76f, 300}};
  for (int b = 0; b < 2; b++) {
    float a0 = PI * bands[b][0], a1 = PI * bands[b][1];
    if (!cylRing(cam, x, y, z0, r * 1.001f, a0, a1, 4, bx, by)) return;
    if (!cylRing(cam, x, y, z1, r * 1.001f, a1, a0, 4, bx + 4, by + 4)) return;
    uint16_t c = bands[b][2] > 256 ? blend565(col, 0xFFFF, 90) : mul565(col, (int)bands[b][2]);
    fillPoly(s, bx, by, 8, c, 256);
  }
  if (top) {
    if (!cylRing(cam, x, y, z1, r, 0, 2 * PI, 16, xs, ys)) return;
    fillPoly(s, xs, ys, 16, col, 256);
  }
}
static void drawBumper(Surface &s, const CameraRig &cam, const PropDraw &p) {
  float r = p.w, H = p.h, sx, sy, sc;
  if (!proj(cam, p.x, p.y, 0, sx, sy, sc)) return;
  gfx::glow(s, sx + 1.5f * sc, sy + 1.0f * sc, r * 1.5f * sc, r * 0.8f * sc, -0.0f, 0, 0);   // contact shadow
  float fl = p.a / 255.0f;
  uint16_t cap = fl > 0 ? blend565(p.col, 0xFFFF, (int)(fl * 200)) : p.col;
  drawCyl(s, cam, p.x, p.y, 0, 1.6f, r * 1.22f, rgb565(150, 152, 160), true);          // chrome base
  drawCyl(s, cam, p.x, p.y, 1.6f, H * 0.58f, r * 0.96f, p.col2, false);                 // skirt
  drawCyl(s, cam, p.x, p.y, H * 0.58f, H * 0.70f, r * 1.08f, rgb565(205, 208, 214), true);   // wafer ring
  drawCyl(s, cam, p.x, p.y, H * 0.70f, H, r * 0.92f, cap, true);                         // cap
  float hx, hy, hs;
  if (proj(cam, p.x - r * 0.35f, p.y - r * 0.3f, H + 0.2f, hx, hy, hs)) gfx::circle(s, hx, hy, r * 0.28f * hs, blend565(cap, 0xFFFF, 150));
}

// ---------- raised ramps ----------
void drawRamp3D(Surface &s, const CameraRig &cam, const float (*pts)[3], int n, uint8_t style, uint16_t col) {
  s_vpTop = cam.vpTop;
  if (n < 2) return;
  const int SUB = 4, MAXS = 40;
  float px[MAXS], py[MAXS], pz[MAXS], nx[MAXS], ny[MAXS];
  int m = 0;
  for (int k = 0; k < n - 1 && m < MAXS - 1; k++)
    for (int j = 0; j < SUB && m < MAXS - 1; j++) {
      float u = (float)j / SUB;
      px[m] = pts[k][0] + (pts[k + 1][0] - pts[k][0]) * u;
      py[m] = pts[k][1] + (pts[k + 1][1] - pts[k][1]) * u;
      pz[m] = pts[k][2] + (pts[k + 1][2] - pts[k][2]) * u;
      m++;
    }
  px[m] = pts[n - 1][0]; py[m] = pts[n - 1][1]; pz[m] = pts[n - 1][2]; m++;
  for (int i = 0; i < m; i++) {
    int a = i > 0 ? i - 1 : 0, b = i < m - 1 ? i + 1 : m - 1;
    float dx = px[b] - px[a], dy = py[b] - py[a], l = sqrtf(dx * dx + dy * dy) + 1e-4f;
    nx[i] = -dy / l; ny[i] = dx / l;
  }
  auto P = [&](int i, float off, float dz, float &x, float &y, float &sc) {
    return proj(cam, px[i] + nx[i] * off, py[i] + ny[i] * off, pz[i] + dz, x, y, sc);
  };
  float ax, ay, bx, by, sa, sb;
  // supports: posts from the playfield up to the track where it is off the deck
  uint16_t postCol = style == 1 ? rgb565(92, 64, 36) : rgb565(70, 72, 80);
  for (int i = 2; i < m; i += 4) {
    if (pz[i] < 7) continue;
    if (!proj(cam, px[i], py[i], 0, ax, ay, sa) || !proj(cam, px[i], py[i], pz[i] - 0.5f, bx, by, sb)) continue;
    thickLine(s, ax, ay, bx, by, fmaxf(0.6f, 0.9f * sb), postCol);
  }
  if (style == 1 || style == 2) {
    // deck: planks (bridge) or a solid channel
    const float W = 8.0f;
    for (int i = 0; i < m - 1; i++) {
      float xs[4], ys[4], sc;
      if (!P(i, -W, 0, xs[0], ys[0], sc) || !P(i, W, 0, xs[1], ys[1], sc) || !P(i + 1, W, 0, xs[2], ys[2], sc) || !P(i + 1, -W, 0, xs[3], ys[3], sc)) continue;
      float slope = (pz[i + 1] - pz[i]);
      int sh = 200 + (int)clampf(slope * 10.0f, -60, 50);
      uint16_t c = style == 1 ? mul565(col, (i & 1) ? sh : sh - 34) : mul565(col, sh);
      fillPoly(s, xs, ys, 4, c, style == 2 ? 215 : 256);
      if (style == 1) {   // gap between planks
        float gx, gy, hx, hy;
        if (P(i + 1, -W, 0.05f, gx, gy, sc) && P(i + 1, W, 0.05f, hx, hy, sc)) thickLine(s, gx, gy, hx, hy, 0.35f, mul565(col, 90));
      } else {            // side walls
        float wx[4], wy[4];
        for (int sd = -1; sd <= 1; sd += 2) {
          if (!P(i, W * sd, 0, wx[0], wy[0], sc) || !P(i + 1, W * sd, 0, wx[1], wy[1], sc) || !P(i + 1, W * sd, 5, wx[2], wy[2], sc) || !P(i, W * sd, 5, wx[3], wy[3], sc)) continue;
          fillPoly(s, wx, wy, 4, mul565(col, sd < 0 ? 170 : 120), 230);
        }
      }
    }
    // rails: rope on the bridge, a lit rim on the channel
    uint16_t rc = style == 1 ? rgb565(196, 170, 120) : blend565(col, 0xFFFF, 110);
    for (int sd = -1; sd <= 1; sd += 2)
      for (int i = 0; i < m - 1; i++) {
        if (!P(i, (W + 0.5f) * sd, style == 1 ? 6.0f : 5.0f, ax, ay, sa) || !P(i + 1, (W + 0.5f) * sd, style == 1 ? 6.0f : 5.0f, bx, by, sb)) continue;
        thickLine(s, ax, ay, bx, by, fmaxf(0.45f, 0.5f * sa), rc);
        if (style == 1 && (i % 3) == 0) {   // rail posts
          float cx2, cy2, sc2;
          if (P(i, (W + 0.5f) * sd, 0, cx2, cy2, sc2)) thickLine(s, cx2, cy2, ax, ay, fmaxf(0.5f, 0.6f * sa), postCol);
        }
      }
    return;
  }
  // wireform: two bottom rails the ball rides on, two upper side rails, hoops tying them together
  uint16_t steel = rgb565(176, 182, 194), steelHi = rgb565(236, 240, 248), steelLo = rgb565(96, 100, 110);
  const float rails[4][2] = {{-3.6f, 0}, {3.6f, 0}, {-7.2f, 5.5f}, {7.2f, 5.5f}};
  for (int i = 0; i < m - 1; i++) {
    for (int k = 0; k < 4; k++) {
      if (!P(i, rails[k][0], rails[k][1], ax, ay, sa) || !P(i + 1, rails[k][0], rails[k][1], bx, by, sb)) continue;
      float rr = fmaxf(0.5f, 0.55f * sa);
      thickLine(s, ax, ay + rr * 0.4f, bx, by + rr * 0.4f, rr, steelLo);
      thickLine(s, ax, ay, bx, by, rr * 0.75f, steel);
      thickLine(s, ax, ay - rr * 0.35f, bx, by - rr * 0.35f, rr * 0.3f, steelHi);
    }
    if ((i % 2) == 0) {   // a hoop
      float hx[4], hy[4], hs;
      bool ok = P(i, -7.2f, 5.5f, hx[0], hy[0], hs) && P(i, -3.6f, -0.6f, hx[1], hy[1], hs) && P(i, 3.6f, -0.6f, hx[2], hy[2], hs) && P(i, 7.2f, 5.5f, hx[3], hy[3], hs);
      if (ok) for (int k = 0; k < 3; k++) thickLine(s, hx[k], hy[k], hx[k + 1], hy[k + 1], fmaxf(0.4f, 0.4f * hs), steel);
    }
  }
}

// ---------- boss artwork: an image standing on the table, leaning back a little ----------
// a = which boss, b = hit flash (0..255), c = 1 mirrored; x,y = foot of the image (centre),
// w = width, h = height (world px), d = how far the top leans back up the table
static void drawSprite(Surface &s, const CameraRig &cam, const PropDraw &p) {
  const BossArt &art = bossArt(p.a);
  float bl[2], br[2], tl[2], tr[2], sc;
  float hw = p.w * 0.5f;
  if (!proj(cam, p.x - hw, p.y, 0, bl[0], bl[1], sc) || !proj(cam, p.x + hw, p.y, 0, br[0], br[1], sc)) return;
  if (!proj(cam, p.x - hw, p.y - p.d, p.h, tl[0], tl[1], sc) || !proj(cam, p.x + hw, p.y - p.d, p.h, tr[0], tr[1], sc)) return;
  float fx, fy, fs;
  if (proj(cam, p.x, p.y - p.d * 0.3f, 0, fx, fy, fs)) gfx::glow(s, fx, fy, hw * 1.1f * fs, hw * 0.45f * fs, -0.0f, 0, 0);
  float top = fminf(tl[1], tr[1]), bot = fmaxf(bl[1], br[1]);
  int y0 = (int)ceilf(top), y1 = (int)floorf(bot);
  if (y0 < s.y0) y0 = s.y0;
  if (y0 < cam.vpTop) y0 = cam.vpTop;
  if (y1 > s.y0 + s.h - 1) y1 = s.y0 + s.h - 1;
  const int W = art.w, H = art.h;
  for (int y = y0; y <= y1; y++) {
    float fl = (y + 0.5f - tl[1]) / (bl[1] - tl[1] + 1e-4f), fr = (y + 0.5f - tr[1]) / (br[1] - tr[1] + 1e-4f);
    if (fl < 0 || fl > 1 || fr < 0 || fr > 1) continue;
    float xl = tl[0] + (bl[0] - tl[0]) * fl, xr = tr[0] + (br[0] - tr[0]) * fr;
    int iy = (int)(((fl + fr) * 0.5f) * (H - 1) + 0.5f);
    if (iy < 0 || iy >= H) continue;
    const uint8_t *row = art.px + iy * W;
    uint16_t *dst = s.px + (y - s.y0) * SCR_W;
    int xa = clampi((int)ceilf(xl), 0, SCR_W - 1), xb = clampi((int)floorf(xr), 0, SCR_W - 1);
    float du = (W - 1) / (xr - xl + 1e-4f);
    for (int x = xa; x <= xb; x++) {
      int ix = (int)((x + 0.5f - xl) * du + 0.5f);
      if (p.c) ix = W - 1 - ix;
      if (ix < 0 || ix >= W) continue;
      uint8_t k = row[ix];
      if (!k) continue;
      uint16_t c = art.pal[k];
      dst[x] = p.b ? blend565(c, 0xFFFF, p.b) : c;
    }
  }
}

static void drawPin(Surface &s, const CameraRig &cam, const PropDraw &p) {
  float sx, sy, sc;
  if (p.a == 0) {
    // standing: profile along height, shaded like a turned maple pin
    float tx, ty, tsc;
    const float H = p.h > 0 ? p.h : 15.0f;
    if (!proj(cam, p.x, p.y, p.z, sx, sy, sc)) return;
    if (!proj(cam, p.x, p.y, H + p.z, tx, ty, tsc)) return;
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
  s_vpTop = cam.vpTop;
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
    case PR_BUMPER: drawBumper(s, cam, p); break;
    case PR_SPRITE: drawSprite(s, cam, p); break;
    case PR_POST: {
      float ax, ay, bx, by, sc, sc2;
      if (!proj(cam, p.x, p.y, p.z, ax, ay, sc)) return;
      if (!proj(cam, p.x, p.y, p.z + p.h, bx, by, sc2)) return;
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
