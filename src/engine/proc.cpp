#if defined(ARDUINO)
#pragma GCC optimize("O2")
#endif
#include "proc.h"
#include <string.h>
#include "plat.h"
#include "../gen/tiles.h"

static const int GW = 240 / PROC_CELL, GH = PROC_Y1 / PROC_CELL;

void ProcTable::load(App &app) {
  TableKit::load(app);   // base deck (shared, cached), physics shell, flippers
  deckBase = deck.deck;
  int W = def->W, H = def->H;
  if (!deckOwn) deckOwn = (uint16_t *)plat::bigAlloc((size_t)W * H * 2);
  if (!hgt) hgt = (int16_t *)plat::bigAlloc((size_t)W * PROC_Y1 * 2);
  if (!tl) tl = (uint8_t *)plat::bigAlloc((size_t)W * PROC_Y1);
  if (!kind) kind = (uint8_t *)plat::bigAlloc((size_t)W * PROC_Y1);
  if (!slope) slope = (float *)plat::bigAlloc((size_t)GW * GH * 3 * sizeof(float));
  if (deckOwn && deckBase) memcpy(deckOwn, deckBase, (size_t)W * H * 2);
  if (deckOwn) deck.deck = deckOwn;
  baseColl = app.phys.nColl;
  app.phys.field = fieldFn;
  app.phys.fieldCtx = this;
}

void ProcTable::fieldFn(void *ctx, float x, float y, float &ax, float &ay, float &fric) {
  ProcTable *t = (ProcTable *)ctx;
  if (!t->slope || y < 0 || y >= PROC_Y1 || x < 0 || x >= 240) return;
  int cx = (int)(x / PROC_CELL), cy = (int)(y / PROC_CELL);
  const float *c = t->slope + (cy * GW + cx) * 3;
  ax += c[0]; ay += c[1]; fric = c[2];
}

void ProcTable::courseBegin(App &app, uint8_t a, uint8_t b, bool st) {
  building = true;
  gA = a; gB = b; stripes = st;
  int n = def->W * PROC_Y1;
  if (hgt) memset(hgt, 0, (size_t)n * 2);
  if (tl) memset(tl, a, (size_t)n);
  if (kind) memset(kind, AK_GROUND, (size_t)n);
  app.phys.nColl = baseColl;   // drop the previous course's colliders
  nObs = 0;
}

static float ptSegDist(float px, float py, float ax, float ay, float bx, float by) {
  float dx = bx - ax, dy = by - ay, L2 = dx * dx + dy * dy;
  float t = L2 > 1e-6f ? clampf(((px - ax) * dx + (py - ay) * dy) / L2, 0, 1) : 0;
  float qx = ax + dx * t - px, qy = ay + dy * t - py;
  return sqrtf(qx * qx + qy * qy);
}

static float segSegDist(float ax, float ay, float bx, float by, float cx, float cy, float dx, float dy) {
  // distance between segments AB and CD (either may be a single point)
  float ux = bx - ax, uy = by - ay, vx = dx - cx, vy = dy - cy;
  // proper crossing?
  float d1 = ux * (cy - ay) - uy * (cx - ax), d2 = ux * (dy - ay) - uy * (dx - ax);
  float d3 = vx * (ay - cy) - vy * (ax - cx), d4 = vx * (by - cy) - vy * (bx - cx);
  if (((d1 > 0 && d2 < 0) || (d1 < 0 && d2 > 0)) && ((d3 > 0 && d4 < 0) || (d3 < 0 && d4 > 0))) return 0;
  float m = ptSegDist(ax, ay, cx, cy, dx, dy);
  m = fminf(m, ptSegDist(bx, by, cx, cy, dx, dy));
  m = fminf(m, ptSegDist(cx, cy, ax, ay, bx, by));
  m = fminf(m, ptSegDist(dx, dy, ax, ay, bx, by));
  return m;
}

bool ProcTable::inCourse(float x, float y, float margin) const {
  if (x < bX0 + margin || x > bX1 - margin || y < 0) return false;
  if (y < archCy && sqrtf(sqr(x - archCx) + sqr(y - archCy)) > archR - margin) return false;
  return true;
}

float ProcTable::gapAt(float ax, float ay, float bx, float by, float r, bool withWater) const {
  float g = 1e9f;
  for (int i = 0; i < nObs; i++) {
    const Obst &o = obs[i];
    if (o.water && !withWater) continue;
    if (o.sand && withWater) continue;          // a ball may roll through sand; a solid may not stand in it
    float d = segSegDist(ax, ay, bx, by, o.ax, o.ay, o.bx, o.by) - r - o.r;
    if (o.sand) d += minGap - 6.0f;             // solids keep 6 px off a bunker's edge
    if (d < g) g = d;
  }
  // the cabinet: side rails and the arch
  for (int k = 0; k <= 4; k++) {
    float x = ax + (bx - ax) * k * 0.25f, y = ay + (by - ay) * k * 0.25f;
    float d = fminf(x - bX0, bX1 - x) - r;
    if (y < archCy) d = fminf(d, archR - sqrtf(sqr(x - archCx) + sqr(y - archCy)) - r);
    if (d < g) g = d;
  }
  return g;
}

void ProcTable::noteSolid(float ax, float ay, float bx, float by, float r) {
  if (nObs >= 48) return;
  Obst &o = obs[nObs++];
  o.ax = ax; o.ay = ay; o.bx = bx; o.by = by; o.r = r; o.water = false; o.sand = false;
}

bool ProcTable::addRock(App &app, float x, float y, float r, uint8_t tile, bool bumper, float gap) {
  if (gap < 0) gap = minGap;
  if (nObs >= 48 || gapAt(x, y, x, y, r, false) < gap) return false;
  cRock(app, x, y, r, tile, bumper);
  noteSolid(x, y, x, y, r);
  return true;
}

bool ProcTable::addBar(App &app, float ax, float ay, float bx, float by, float r, uint8_t tile, float height, uint8_t pmat, float gap) {
  if (gap < 0) gap = minGap;
  // never flat: a ball must roll off the top of anything it lands on
  float dx = bx - ax, dy = by - ay;
  if (fabsf(dy) < fabsf(dx) * minLean) return false;   // never flat: it must shed a ball
  if (nObs >= 48 || gapAt(ax, ay, bx, by, r, false) < gap) return false;
  cWall(app, ax, ay, bx, by, r, tile, height, pmat);
  noteSolid(ax, ay, bx, by, r);
  return true;
}

void ProcTable::addWater(float x, float y, float r) {
  cArea(x, y, r, TILE_WATER, -1.5f, AK_WATER);
  if (nObs >= 48) return;
  Obst &o = obs[nObs++];
  o.ax = o.bx = x; o.ay = o.by = y; o.r = r - 2.0f; o.water = true; o.sand = false;
}

bool ProcTable::addSand(float x, float y, float r) {
  if (nObs >= 48 || gapAt(x, y, x, y, r, false) < 6.0f) return false;
  cArea(x, y, r, TILE_SAND, -0.25f, AK_SAND);
  Obst &o = obs[nObs++];
  o.ax = o.bx = x; o.ay = o.by = y; o.r = r; o.water = false; o.sand = true;
  return true;
}

bool ProcTable::corridor(float px, float py, float qx, float qy, float rad) const {
  for (int i = 0; i < nObs; i++) {
    const Obst &o = obs[i];
    if (o.sand) continue;
    if (segSegDist(px, py, qx, qy, o.ax, o.ay, o.bx, o.by) < rad + o.r) return false;
  }
  return true;
}

int ProcTable::dynSeg(App &app, float r, uint8_t pmat, uint8_t tag) {
  ColliderDef c;
  memset(&c, 0, sizeof(c));
  c.ax = c.bx = -80; c.ay = c.by = -80; c.rad = r; c.mat = pmat; c.tag = tag;
  return app.phys.addCollider(c);
}

static inline void bbox(float x0, float y0, float x1, float y1, int W, int &xa, int &xb, int &ya, int &yb) {
  xa = clampi((int)floorf(x0), 0, W - 1); xb = clampi((int)ceilf(x1), 0, W - 1);
  ya = clampi((int)floorf(y0), 0, PROC_Y1 - 1); yb = clampi((int)ceilf(y1), 0, PROC_Y1 - 1);
}

void ProcTable::cWall(App &app, float ax, float ay, float bx, float by, float r, uint8_t tile, float height, uint8_t pmat, bool collide) {
  int W = def->W;
  int xa, xb, ya, yb;
  bbox(fminf(ax, bx) - r - 1, fminf(ay, by) - r - 1, fmaxf(ax, bx) + r + 1, fmaxf(ay, by) + r + 1, W, xa, xb, ya, yb);
  float dx = bx - ax, dy = by - ay, l2 = dx * dx + dy * dy + 1e-6f;
  for (int y = ya; y <= yb; y++)
    for (int x = xa; x <= xb; x++) {
      float px = x + 0.5f - ax, py = y + 0.5f - ay;
      float t = clampf((px * dx + py * dy) / l2, 0, 1);
      float qx = px - dx * t, qy = py - dy * t;
      float d = sqrtf(qx * qx + qy * qy);
      if (d >= r) continue;
      float k = d / r;
      // squared-off top with rounded shoulders (a laid wall, not a tube)
      float prof = k < 0.6f ? 1.0f : sqrtf(fmaxf(0, 1 - sqr((k - 0.6f) / 0.4f)));
      int16_t hv = (int16_t)(height * 16 * prof);
      int i = y * W + x;
      if (hv > hgt[i]) { hgt[i] = hv; tl[i] = tile; kind[i] = AK_WALL; }
    }
  if (collide) {
    ColliderDef c;
    memset(&c, 0, sizeof(c));
    c.ax = ax; c.ay = ay; c.bx = bx; c.by = by; c.rad = r * 0.9f; c.mat = pmat;
    app.phys.addCollider(c);
  }
}

void ProcTable::cArea(float x, float y, float r, uint8_t tile, float dh, uint8_t k) {
  int W = def->W;
  int xa, xb, ya, yb;
  bbox(x - r - 1, y - r - 1, x + r + 1, y + r + 1, W, xa, xb, ya, yb);
  for (int yy = ya; yy <= yb; yy++)
    for (int xx = xa; xx <= xb; xx++) {
      int i = yy * W + xx;
      if (kind[i] == AK_WALL) continue;
      float d = sqrtf(sqr(xx + 0.5f - x) + sqr(yy + 0.5f - y));
      if (d >= r) continue;
      float edge = clampf((r - d) / 3.0f, 0, 1);
      tl[i] = tile; kind[i] = k;
      hgt[i] = (int16_t)(hgt[i] + dh * 16 * edge);
    }
}

void ProcTable::cHill(float x, float y, float r, float amp) {
  int W = def->W;
  int xa, xb, ya, yb;
  bbox(x - r * 2.2f, y - r * 2.2f, x + r * 2.2f, y + r * 2.2f, W, xa, xb, ya, yb);
  for (int yy = ya; yy <= yb; yy++)
    for (int xx = xa; xx <= xb; xx++) {
      float d2 = (sqr(xx + 0.5f - x) + sqr(yy + 0.5f - y)) / (r * r);
      hgt[yy * W + xx] = (int16_t)(hgt[yy * W + xx] + amp * 16 * expf(-d2));
    }
}

void ProcTable::cRock(App &app, float x, float y, float r, uint8_t tile, bool bumper, uint8_t tag) {
  int W = def->W;
  int xa, xb, ya, yb;
  bbox(x - r - 1, y - r - 1, x + r + 1, y + r + 1, W, xa, xb, ya, yb);
  for (int yy = ya; yy <= yb; yy++)
    for (int xx = xa; xx <= xb; xx++) {
      float d = sqrtf(sqr(xx + 0.5f - x) + sqr(yy + 0.5f - y)) / r;
      if (d >= 1) continue;
      int i = yy * W + xx;
      int16_t hv = (int16_t)(r * 0.9f * 16 * sqrtf(1 - d * d));
      if (hv > hgt[i]) { hgt[i] = hv; tl[i] = tile; kind[i] = AK_WALL; }
    }
  ColliderDef c;
  memset(&c, 0, sizeof(c));
  c.ax = c.bx = x; c.ay = c.by = y; c.rad = r; c.mat = bumper ? M_BUMPER : M_STONE; c.tag = tag;
  app.phys.addCollider(c);
}

void ProcTable::cRing(float x, float y, float r, float w, uint8_t tile) {
  int W = def->W;
  int xa, xb, ya, yb;
  bbox(x - r - w, y - r - w, x + r + w, y + r + w, W, xa, xb, ya, yb);
  for (int yy = ya; yy <= yb; yy++)
    for (int xx = xa; xx <= xb; xx++) {
      float d = sqrtf(sqr(xx + 0.5f - x) + sqr(yy + 0.5f - y));
      if (fabsf(d - r) > w) continue;
      int i = yy * W + xx;
      if (kind[i] == AK_WALL) continue;
      tl[i] = tile; kind[i] = AK_DECOR;
      hgt[i] = (int16_t)(hgt[i] + 8);
    }
}

void ProcTable::cCup(float x, float y) {
  int W = def->W;
  int xa, xb, ya, yb;
  bbox(x - 11, y - 11, x + 11, y + 11, W, xa, xb, ya, yb);
  for (int yy = ya; yy <= yb; yy++)
    for (int xx = xa; xx <= xb; xx++) {
      float d = sqrtf(sqr(xx + 0.5f - x) + sqr(yy + 0.5f - y));
      int i = yy * W + xx;
      if (d < CUP_R) { kind[i] = AK_CUP; hgt[i] = (int16_t)(-160 * (1 - sqr(d / CUP_R)) - 16); }
      else if (d < CUP_R + 1.0f) { kind[i] = AK_CUP; }   // no raised lip: a slow ball must never be turned away
    }
}

uint8_t ProcTable::kindAt(float x, float y) const {
  int xi = (int)x, yi = (int)y;
  if (!kind || (unsigned)xi >= (unsigned)def->W || (unsigned)yi >= PROC_Y1) return AK_GROUND;
  return kind[yi * def->W + xi];
}

void ProcTable::courseEnd(App &app) {
  (void)app;
  int W = def->W;
  if (!deckOwn || !hgt) { building = false; return; }
  // blurred height for ambient occlusion (two box passes, radius 4)
  int16_t *blur = (int16_t *)plat::bigAlloc((size_t)W * PROC_Y1 * 2);
  if (blur) {
    for (int y = 0; y < PROC_Y1; y++) {
      int32_t acc = 0;
      const int16_t *row = hgt + y * W;
      for (int x = -4; x <= 4; x++) acc += row[clampi(x, 0, W - 1)];
      for (int x = 0; x < W; x++) {
        blur[y * W + x] = (int16_t)(acc / 9);
        acc += row[clampi(x + 5, 0, W - 1)] - row[clampi(x - 4, 0, W - 1)];
      }
    }
    for (int x = 0; x < W; x++) {
      int32_t acc = 0;
      int16_t col[PROC_Y1];
      for (int y = 0; y < PROC_Y1; y++) col[y] = blur[y * W + x];
      for (int y = -4; y <= 4; y++) acc += col[clampi(y, 0, PROC_Y1 - 1)];
      for (int y = 0; y < PROC_Y1; y++) {
        blur[y * W + x] = (int16_t)(acc / 9);
        acc += col[clampi(y + 5, 0, PROC_Y1 - 1)] - col[clampi(y - 4, 0, PROC_Y1 - 1)];
      }
    }
  }
  float ll = sqrtf(lightX * lightX + lightY * lightY + lightZ * lightZ);
  float Lx = lightX / ll, Ly = lightY / ll, Lz = lightZ / ll;
  float lxy = sqrtf(Lx * Lx + Ly * Ly) + 1e-6f;
  float sdx = -Lx / lxy, sdy = -Ly / lxy;          // march toward the light
  float tanEl = Lz / lxy * 16.0f;                   // height (1/16 px) gained per px
  for (int y = 0; y < PROC_Y1; y++) {
    for (int x = 0; x < W; x++) {
      if (!onFloor(x, y)) continue;
      int i = y * W + x;
      int t = tl[i];
      if (stripes && kind[i] == AK_GROUND) t = (((int)((x * 0.7f + y) / 18.0f)) & 1) ? gB : gA;
      uint16_t tc = TILES[t][(y & (TILE_N - 1)) * TILE_N + (x & (TILE_N - 1))];
      float r = ((tc >> 11) & 31) / 31.0f, g = ((tc >> 5) & 63) / 63.0f, b = (tc & 31) / 31.0f;
      int16_t h = hgt[i];
      int16_t hl = hgt[y * W + clampi(x - 1, 0, W - 1)], hr = hgt[y * W + clampi(x + 1, 0, W - 1)];
      int16_t hu = hgt[clampi(y - 1, 0, PROC_Y1 - 1) * W + x], hd = hgt[clampi(y + 1, 0, PROC_Y1 - 1) * W + x];
      float nx = -(hr - hl) / 32.0f, ny = -(hd - hu) / 32.0f;
      float nl = 1.0f / sqrtf(nx * nx + ny * ny + 1.0f);
      float ndl = (nx * Lx + ny * Ly + Lz) * nl;
      // soft shadow: march toward the light, keep the closest miss
      float sh = 1.0f;
      for (int k = 2; k <= 14; k += 2) {
        int sx = (int)(x + sdx * k), sy = (int)(y + sdy * k);
        if ((unsigned)sx >= (unsigned)W || (unsigned)sy >= PROC_Y1) break;
        float over = hgt[sy * W + sx] - (h + tanEl * k);
        if (over > 0) sh = fminf(sh, clampf(1.0f - over / 40.0f, 0.45f, 1.0f));
      }
      float ao = blur ? clampf(1.0f - (blur[i] - h) / 16.0f * 0.09f, 0.5f, 1.0f) : 1.0f;
      float lit = (ambientK + (1 - ambientK) * clampf(ndl, 0, 1) * sh) * ao;
      r *= lit; g *= lit; b *= lit;
      uint8_t kd = kind[i];
      if (kd == AK_WATER) {
        // sky reflection, stronger toward the far end (grazing view), and a soft sun glint
        float fres = 0.25f + 0.35f * (1.0f - y / (float)PROC_Y1);
        r = lerpf(r, skyR, fres); g = lerpf(g, skyG, fres); b = lerpf(b, skyB, fres);
        float glint = clampf((nx * 0.5f + ny * 0.8f) * nl * 3.0f, 0, 1);
        r += glint * 0.25f; g += glint * 0.25f; b += glint * 0.22f;
      } else if (kd == AK_CUP) {
        if (h < 0) { float k = clampf(-h / 160.0f, 0, 1); r = g = b = 0.05f + 0.3f * (1 - k); }
        else { r = g = b = 0.92f * lit; }
      } else if (t == TILE_BRASS) {
        float sp = clampf(ndl * nl, 0, 1);
        sp = sp * sp * sp * sp;
        r += sp * 0.35f; g += sp * 0.3f; b += sp * 0.2f;
      }
      uint16_t c = rgbf(clampf(r, 0, 1), clampf(g, 0, 1), clampf(b, 0, 1));
      if (y >= PROC_Y1 - 10) c = blend565(deckBase[i], c, (PROC_Y1 - y) * 256 / 10);   // blend into the landing
      deckOwn[i] = c;
    }
  }
  // terrain field: slope from the smoothed height, friction from the surface
  if (slope) {
    for (int cy = 0; cy < GH; cy++)
      for (int cx = 0; cx < GW; cx++) {
        int x = cx * PROC_CELL + 2, y = cy * PROC_CELL + 2;
        const int16_t *src = blur ? blur : hgt;
        int xl = clampi(x - 3, 0, W - 1), xr = clampi(x + 3, 0, W - 1);
        int yu = clampi(y - 3, 0, PROC_Y1 - 1), yd = clampi(y + 3, 0, PROC_Y1 - 1);
        float gx = (src[y * W + xr] - src[y * W + xl]) / (16.0f * (xr - xl + 1e-3f));
        float gy = (src[yd * W + x] - src[yu * W + x]) / (16.0f * (yd - yu + 1e-3f));
        uint8_t kd = kind[y * W + x];
        float *c = slope + (cy * GW + cx) * 3;
        bool wall = kd == AK_WALL;
        c[0] = wall ? 0 : -gx * 900.0f;
        c[1] = wall ? 0 : -gy * 900.0f;
        c[2] = kd == AK_SAND ? sandFric : (kd == AK_ROUGH ? roughFric : 1.0f);
        // the table's slope always wins on open ground: no hollow, rim or bunker can hold a
        // ball still (water and the cup are meant to take it, so they keep their pull)
        if (kd != AK_WATER && kd != AK_CUP) {
          float lim = app.phys.gravity - app.phys.rollDecel * c[2] - 60.0f;
          if (c[1] < -lim) c[1] = -lim;
          float lat = lim * 0.8f;
          if (c[0] > lat) c[0] = lat;
          if (c[0] < -lat) c[0] = -lat;
        }
      }
  }
  free(blur);
  building = false;
}
