// ============================================================
//  THE TOWER - an endless wizard's tower.
//  * Every floor is generated: cellar, library, alchemist's workshop,
//    observatory, then round again, harder, all the way up.
//  * Light the three runes, then shoot the ball into the open portal to
//    climb to the next floor (it's launched from the landing up there).
//  * Draining on an upper floor drops the ball to the floor below - it falls
//    in from the ceiling. Only the ground floor's drain costs a ball.
// ============================================================
#include <stdio.h>
#include <string.h>
#include "../engine/proc.h"
#include "../gen/tower_table.h"
#include "../gen/tiles.h"
#include <stdlib.h>

extern int forceVariant;   // PC harness: 88 = floor audit

namespace {

struct Theme { const char *name; uint8_t ground, ground2, wall, pillar; bool stripes; uint16_t rune; };
const Theme THEMES[4] = {
  {"THE CELLAR", TILE_FLAG, TILE_FLAG, TILE_STONE, TILE_STONE, false, 0x07FF},
  {"THE LIBRARY", TILE_CARPET, TILE_CARPET, TILE_TIMBER, TILE_TIMBER, false, 0xFFE0},
  {"THE WORKSHOP", TILE_FLAG, TILE_STONE, TILE_BRASS, TILE_BRICK, true, 0xFD20},
  {"THE OBSERVATORY", TILE_ARCANE, TILE_ARCANE, TILE_BRASS, TILE_STONE, false, 0xF81F},
};

class TowerTable : public ProcTable {
 public:
  TowerTable() : ProcTable(&TOWER_DEF, TOWER_FLOOR) {}
  const char *name() const override { return "THE TOWER"; }

  void setup(App &app) override {
    app.synth.setTable(TV_TOWER);
    look.nLights = 2;
    look.lights[0] = {v3(123, 200, 190), 0.85f, 0.8f, 1.0f, 1.1f};
    look.lights[1] = {v3(123, 380, 150), 1.0f, 0.75f, 0.5f, 0.85f};
    look.ambient = 0.2f;
    look.floorR = 0.10f; look.floorG = 0.08f; look.floorB = 0.16f;
    look.skyR = 0.7f; look.skyG = 0.6f; look.skyB = 1.0f;
    look.wallR = 0.16f; look.wallG = 0.12f; look.wallB = 0.10f;
    look.neonR = 0.0f; look.neonG = 0.95f; look.neonB = 0.0f;
    look.flipBody = rgb565(40, 30, 70);
    look.flipRubber = rgb565(200, 160, 60);
    look.flipEdge = rgb565(220, 200, 255);
    camCfg = CameraRig();
    camCfg.vpTop = DMD_H; camCfg.vpBot = SCR_H; camCfg.worldW = 240;
    camCfg.f = 266.0f; camCfg.dist = 314.0f; camCfg.elev = 0.62f;
    camCfg.cx = 160.0f; camCfg.cy = 114.0f;
    camCfg.minFy = 170.0f; camCfg.maxFy = 330.0f; camCfg.lookAhead = -16.0f;
    dmdR = 0.75f; dmdG = 0.55f; dmdB = 1.0f;
    lightX = 0.2f; lightY = -0.6f; lightZ = 0.7f;
    ambientK = 0.38f;
    skyR = 0.5f; skyG = 0.45f; skyB = 0.8f;
    (void)app;
  }

  void newGame(App &app) override {
    Physics &p = app.phys;
    for (int i = 0; i < p.nBalls; i++) p.balls[i].alive = false;
    p.nBalls = 0;
    seed = app.now() * 2654435761u + 7u;
    floorN = 0; best = 0;
#ifdef PINHOST
    if (forceVariant == 88) { audit(app); exit(0); }
#endif
    build(app);
    serveBall(app);
    app.message("THE TOWER", "LIGHT THE\nRUNES", 2600, 0);
  }

  void onTagHit(App &app, int tag, int ball, float imp) override {
    (void)ball; (void)imp;
    int k = tag - 100;
    if (k >= 0 && k < 3 && !runeLit[k]) {
      runeLit[k] = true;
      app.addScore(1000u * (uint32_t)(floorN + 1));
      app.sound(S_JINGLE_SHORT, 0.8f);
      int lit = runeLit[0] + runeLit[1] + runeLit[2];
      if (lit == 3) { app.message("THE WAY UP OPENS", "SHOOT THE\nPORTAL", 2000, 2); app.sound(S_JINGLE_AWARD, 0.9f); }
    } else if (tag == 110) {
      app.addScore(200);
    }
  }

  bool onDrain(App &app, int bi) override {
    Physics &p = app.phys;
    if (floorN > 0 && liveBalls(app) <= 1) {
      // fall through to the floor below; it drops in from the ceiling
      p.balls[bi].alive = false;
      floorN--;
      app.message("YOU FALL", floorLabel(), 1600, 1);
#ifdef PINHOST
      printf("FALL -> floor %d (ball %d)\n", floorN, app.ball);
#endif
      app.sound(S_DRAIN, 0.8f);
      app.rumble(0.8f, 1.5f);
      build(app);
      int nb = p.addBall(portalX + 34, 70, ballR, true);
      if (nb >= 0) { p.balls[nb].kind = BS_CHROME; p.balls[nb].vy = 80; mainBall = nb; }   // drops in from the ceiling
      return true;
    }
    return ProcTable::onDrain(app, bi);
  }

  void rules(App &app, float dt) override {
    Physics &p = app.phys;
    uint32_t now = app.now();
#ifdef PINHOST
    if (forceVariant == 71 && floorN == 0 && now > 4000 && mainBall >= 0 && p.balls[mainBall].alive && !p.balls[mainBall].frozen) {
      runeLit[0] = runeLit[1] = runeLit[2] = true;
      Ball &tb = p.balls[mainBall];
      tb.x = portalX; tb.y = portalY + 5; tb.vx = 0; tb.vy = -150;
    }
#endif
    bool open = runeLit[0] && runeLit[1] && runeLit[2];
    // the mover slides back and forth
    if (moverColl >= 0) {
      moverX += moverV * dt;
      if ((moverX < 52 && moverV < 0) || (moverX > 168 && moverV > 0)) moverV = -moverV;
      p.setSeg(moverColl, moverX - 11, moverY - 6, moverX + 11, moverY + 6);   // leans: nothing rides on it
      p.coll[moverColl].cvx = moverV;
    }
    for (int i = 0; i < p.nBalls; i++) {
      Ball &b = p.balls[i];
      if (!b.alive || b.frozen || !b.gravity) continue;
      if (open && sqr(b.x - portalX) + sqr(b.y - portalY) < 12 * 12) {
        b.alive = false;
        if (i == mainBall) mainBall = -1;
        floorN++;
        if (floorN > best) best = floorN;
        uint32_t pts = 10000u * (uint32_t)floorN;
        app.addScore(pts);
        char l2[24];
        snprintf(l2, sizeof(l2), "%s", floorLabel());
        app.message("ASCEND", l2, 2000, 2);
#ifdef PINHOST
        printf("ASCEND -> floor %d\n", floorN);
#endif
        app.sound(S_JINGLE_BIG, 0.9f);
        app.sound(S_KNOCKER, 0.8f, 200);
        app.rumble(1.0f, 2.0f);
        for (int k = 0; k < p.nBalls; k++) if (p.balls[k].alive && p.balls[k].gravity) p.balls[k].alive = false;
        build(app);
        serveAt = now + 900;
        break;
      }
    }
    for (int k = 0; k < 3; k++) setLamp(TOWER_L_RUNE0 + k, runeLit[k] ? 255 : 40);
    setLamp(TOWER_L_ASCEND, open ? (((now / 200) & 1) ? 255 : 60) : 0);
  }

  void extra(App &app, FrameSnap &s) override {
    uint32_t now = app.now();
    const Theme &th = THEMES[(floorN / 5) % 4];
    for (int k = 0; k < 3 && s.nProps < SNAP_PROPS; k++) {
      PropDraw &pr = s.props[s.nProps++];
      memset(&pr, 0, sizeof(pr));
      pr.type = PR_BOX; pr.x = runeX[k]; pr.y = runeY[k]; pr.w = 9; pr.d = 9; pr.h = 11; pr.ang = runeA[k];
      pr.col = runeLit[k] ? th.rune : rgb565(70, 66, 80);
      pr.col2 = runeLit[k] ? mul565(th.rune, 170) : rgb565(44, 40, 52);
      if (runeLit[k] && s.nGlows < SNAP_GLOWS) {
        GlowDraw &g = s.glows[s.nGlows++];
        g.x = runeX[k]; g.y = runeY[k]; g.r = 5; g.ring = false;
        g.cr = (uint8_t)(((th.rune >> 11) & 31) * 8); g.cg = (uint8_t)(((th.rune >> 5) & 63) * 4); g.cb = (uint8_t)((th.rune & 31) * 8);
        g.inten = 200;
      }
    }
    // columns (stone) and warded bumpers (a glowing cap) standing on their footings
    for (int k = 0; k < nCol && s.nProps < SNAP_PROPS; k++) {
      PropDraw &c = s.props[s.nProps++];
      memset(&c, 0, sizeof(c));
      c.type = PR_POST; c.x = colX[k]; c.y = colY[k]; c.w = colR[k] * 0.82f; c.h = colB[k] ? 9 : 20;
      c.col = colB[k] ? rgb565(70, 60, 110) : mul565(rgb565(150, 140, 128), 230);
      c.col2 = colB[k] ? th.rune : rgb565(190, 180, 166);
      if (colB[k] && s.nGlows < SNAP_GLOWS) {
        GlowDraw &g = s.glows[s.nGlows++];
        g.x = colX[k]; g.y = colY[k]; g.r = colR[k] + 2; g.ring = true;
        g.cr = (uint8_t)(((th.rune >> 11) & 31) * 8); g.cg = (uint8_t)(((th.rune >> 5) & 63) * 4); g.cb = (uint8_t)((th.rune & 31) * 8);
        g.inten = 120;
      }
    }
    bool open = runeLit[0] && runeLit[1] && runeLit[2];
    // chevrons up the lane: dim until the runes are lit, then chasing toward the portal
    for (int k = 0; k < 4 && s.nGlows < SNAP_GLOWS; k++) {
      GlowDraw &g = s.glows[s.nGlows++];
      float d = laneLen - 12 - k * (laneLen - 20) / 3.0f;
      g.x = portalX + laneUx * d; g.y = portalY + laneUy * d; g.r = 4; g.ring = false;
      int ph = (int)((now / 140) % 4);
      bool hot = open && ph == k;
      g.cr = 120; g.cg = 255; g.cb = 140;
      g.inten = open ? (hot ? 255 : 90) : 25;
    }
    if (s.nProps < SNAP_PROPS) {
      PropDraw &r = s.props[s.nProps++];
      memset(&r, 0, sizeof(r));
      r.type = PR_RING; r.x = portalX; r.y = portalY; r.w = 9;
      r.h = open ? 0.7f + 0.3f * sinf(now * 0.008f) : 0.12f;
      r.col = open ? rgb565(120, 255, 140) : rgb565(120, 100, 200);
    }
    if (moverColl >= 0 && s.nProps < SNAP_PROPS) {
      PropDraw &m = s.props[s.nProps++];
      memset(&m, 0, sizeof(m));
      m.type = PR_BOX; m.x = moverX; m.y = moverY; m.w = 26; m.d = 7; m.h = 7; m.ang = 0.5f;
      m.col = rgb565(196, 150, 70); m.col2 = rgb565(120, 90, 40);
    }
    snprintf(s.info, sizeof(s.info), "FLOOR %d", floorN);
    snprintf(s.info2, sizeof(s.info2), "RUNES %d OF 3", runeLit[0] + runeLit[1] + runeLit[2]);
  }

 private:
  uint32_t seed = 1;
  int floorN = 0, best = 0;
  bool runeLit[3];
  float runeX[3], runeY[3], runeA[3];
  int moverColl = -1;
  float portalX = 123, portalY = 60;     // the way up, at the head of the ascend lane
  float laneUx = 0, laneUy = 1, laneLen = 80;
  int nCol = 0;
  float colX[8], colY[8], colR[8];
  bool colB[8];
  float moverX = 110, moverY = 200, moverV = 40;
  Rng rng;
  char label[24];

  const char *floorLabel() {
    snprintf(label, sizeof(label), "FLOOR %d\n%s", floorN, THEMES[(floorN / 5) % 4].name);
    return label;
  }


#ifdef PINHOST
  void audit(App &app) {
    Physics &p = app.phys;
    int N = getenv("FLOORS") ? atoi(getenv("FLOORS")) : 120, bad = 0, tests = 0;
    for (int f = 0; f < N; f++) {
      floorN = f;
      build(app);
      int traps = 0;
      Rng tr; tr.s = 99991u + f;
      for (int k = 0; k < 100; k++) {
        float x = tr.range(20, 196), y = tr.range(18, 285);
        if (!inCourse(x, y, 7) || gapAt(x, y, x, y, ballR, false) < 1.0f) continue;
        for (int i = 0; i < p.nBalls; i++) p.balls[i].alive = false;
        p.nBalls = 0;
        int bi = p.addBall(x, y, ballR, true);
        float a = tr.range(0, 6.283f), v = tr.range(0, 300);
        p.balls[bi].vx = cosf(a) * v; p.balls[bi].vy = sinf(a) * v;
        float t = 0;
        bool home = false;
        for (; t < 14.0f; t += 1.0f / 600) {
          if (moverColl >= 0) {
            moverX += moverV / 600.0f;
            if ((moverX < 52 && moverV < 0) || (moverX > 168 && moverV > 0)) moverV = -moverV;
            p.setSeg(moverColl, moverX - 11, moverY - 6, moverX + 11, moverY + 6);
            p.coll[moverColl].cvx = moverV;
          }
          p.nEvents = 0;
          p.step(1.0f / 600);
          Ball &b = p.balls[bi];
          if (!b.alive || b.y > 385 || (b.x > 204 && b.y > 160)) { home = true; break; }
        }
        tests++;
        if (!home) {
          traps++;
          if (traps <= 2) { for (int i = 0; i < nObs; i++) if (fabsf(obs[i].ax - p.balls[bi].x) < 30 && fabsf(obs[i].ay - p.balls[bi].y) < 30) printf("    obs (%.0f,%.0f)-(%.0f,%.0f) r%.1f\n", obs[i].ax, obs[i].ay, obs[i].bx, obs[i].by, obs[i].r); if (moverColl >= 0) printf("    mover y %.0f\n", moverY); }
          if (traps <= 2) printf("  TRAP floor %d start (%.0f,%.0f) at (%.0f,%.0f) v(%.0f,%.0f)\n", f, x, y, p.balls[bi].x, p.balls[bi].y, p.balls[bi].vx, p.balls[bi].vy);
        }
      }
      if (traps) bad++;
    }
    printf("floors %d  balls dropped %d  floors with a trap %d\n", N, tests, bad);
  }
#endif

  // Floor rules are the minigolf rules: everything stands free with room for the ball all
  // round, nothing is flat, the way down to the flippers stays open, and every rune and the
  // portal has a real shot line from the flippers (straight or off a rail).
  void build(App &app) {
    for (int attempt = 0; attempt < 30; attempt++) {
      rng.s = seed ^ ((uint32_t)floorN * 2246822519u + 1u) ^ ((uint32_t)attempt * 3266489917u);
      if (!rng.s) rng.s = 1;
      if (tryBuild(app, attempt >= 24)) break;
    }
    courseEnd(app);
  }

  int lines(float tx, float ty) const {
    const float rad = 6.3f + 1.0f;
    int n = 0;
    for (float lx = 78; lx <= 138; lx += 5) if (corridor(lx, 398, tx, ty + 9, rad)) n++;
    for (int side = 0; side < 2; side++) {
      float rail = side ? bX1 - 6.3f : bX0 + 6.3f, mx = 2 * rail - tx;
      for (float lx = 78; lx <= 138; lx += 10) {
        float t = (rail - lx) / (mx - lx), by = 398 + (ty + 9 - 398) * t;
        if (t <= 0 || t >= 1 || by < archCy || by > 285) continue;
        if (corridor(lx, 398, rail, by, rad) && corridor(rail, by, tx, ty + 9, rad)) n++;
      }
    }
    return n;
  }

  bool tryBuild(App &app, bool plain) {
    const Theme &th = THEMES[(floorN / 5) % 4];
    bX0 = 16; bX1 = 200; archCx = 123; archCy = 118; archR = 106;
    courseBegin(app, th.ground, th.ground2, th.stripes);
    auto rr = [&](float a, float b) { return rng.range(a, b); };
    int tier = floorN / 20;   // every lap of the themes gets busier
    Physics &p = app.phys;
    nCol = 0;
    // the way up: a brass-railed lane aimed back at the flippers, with the portal at its head.
    // Shoot it once the runes are lit; until then a ball just runs up it and back.
    {
      bool ok = false;
      for (int t = 0; t < 20 && !ok; t++) {
        portalX = rr(66, 180); portalY = rr(50, 66);
        ok = inCourse(portalX, portalY, 22);
      }
      if (!ok) { portalX = 123; portalY = 60; }
      float dx = 108 - portalX, dy = 400 - portalY, L = sqrtf(dx * dx + dy * dy);
      laneUx = dx / L; laneUy = dy / L; laneLen = rr(72, 96);
      float nx = -laneUy, ny = laneUx, hw = 14.0f;
      for (int side = -1; side <= 1; side += 2) {
        float ax = portalX + laneUx * 4 + nx * hw * side, ay = portalY + laneUy * 4 + ny * hw * side;
        float bx = portalX + laneUx * laneLen + nx * hw * side, by = portalY + laneUy * laneLen + ny * hw * side;
        if (!addBar(app, ax, ay, bx, by, 2.6f, TILE_BRASS, 9, M_METAL, side > 0 ? 16.0f : -1.0f)) return false;
      }
      // keep the lane and its approach clear while the rest is placed
      noteSolid(portalX, portalY, portalX + laneUx * (laneLen + 80), portalY + laneUy * (laneLen + 80), 11.0f);
    }
    int apron = nObs - 1;
    // a moving brass sweeper on busier floors; keep its band clear
    moverColl = -1;
    bool mover = floorN >= 3 && !plain;
    if (mover) { moverY = rr(150, 200); moverX = 110; moverV = 36 + tier * 10.0f; }
    auto clearOfMover = [&](float y, float r) { return !mover || fabsf(y - moverY) > r + 6.3f * 2 + 12; };
    // the runes: round stones that light when struck
    for (int k = 0; k < 3; k++) {
      runeLit[k] = false;
      bool ok = false;
      for (int t = 0; t < 30 && !ok; t++) {
        runeX[k] = 48 + k * 56 + rr(-10, 10);
        runeY[k] = rr(96, 236);
        runeA[k] = rr(-0.4f, 0.4f);
        if (clearOfMover(runeY[k], 6) && gapAt(runeX[k], runeY[k], runeX[k], runeY[k], 6, false) >= minGap) ok = true;
      }
      if (!ok) return false;
      int c = dynSeg(app, 6.0f, M_TARGET, (uint8_t)(100 + k));
      p.setSeg(c, runeX[k], runeY[k], runeX[k], runeY[k]);
      noteSolid(runeX[k], runeY[k], runeX[k], runeY[k], 6.0f);
    }
    if (!plain) {
      // pillars and bumpers
      int nb = 2 + (int)(rng.next() % 3) + tier;
      if (nb > 6) nb = 6;
      for (int k = 0, placed = 0; k < 30 && placed < nb; k++) {
        float x = rr(36, 182), y = rr(90, 236), r = rr(5.5f, 8.0f);
        if (!clearOfMover(y, r)) continue;
        bool bump = (k & 1) == 0;
        if (addRock(app, x, y, r, th.pillar, bump)) { placed++; if (nCol < 8) { colX[nCol] = x; colY[nCol] = y; colR[nCol] = r; colB[nCol] = bump; nCol++; } }
      }
      // leaning shelves / pipes / beams, free-standing
      int nbar = 1 + (int)(rng.next() % 2) + (tier > 0);
      for (int k = 0, placed = 0; k < 20 && placed < nbar; k++) {
        float cx = rr(44, 176), cy = rr(110, 236), len = rr(24, 38), ang = rr(0.5f, 0.9f) * (rng.f01() < 0.5f ? 1 : -1);
        float dx = cosf(ang) * len * 0.5f, dy = sinf(ang) * len * 0.5f;
        if (!clearOfMover(cy, fabsf(dy) + 3)) continue;
        if (addBar(app, cx - dx, cy - dy, cx + dx, cy + dy, 3.0f, th.wall, 7, M_WOOD)) placed++;
      }
    }
    // every rune and the portal must be shootable
    obs[apron] = obs[--nObs];   // the lane's apron is not an obstacle
    for (int k = 0; k < 3; k++) {
      // a rune is a target: leave it out while testing its own line
      Obst keep[48]; int nk = nObs; memcpy(keep, obs, sizeof(Obst) * nObs);
      for (int i = 0; i < nObs; i++)
        if (obs[i].ax == runeX[k] && obs[i].ay == runeY[k]) { obs[i] = obs[--nObs]; break; }
      int n = lines(runeX[k], runeY[k] - 9);
      memcpy(obs, keep, sizeof(Obst) * nk); nObs = nk;
      if (n == 0) return false;
    }
    if (!corridor(108, 398, portalX + laneUx * 10, portalY + laneUy * 10, 6.3f + 1.0f)) return false;
    // the portal's carved ring
    cRing(portalX, portalY, 10, 1.6f, TILE_BRASS);
    cArea(portalX, portalY, 7, TILE_ARCANE, -0.4f, AK_DECOR);
    if (mover) moverColl = dynSeg(app, 3.5f, M_METAL, 110);
    return true;
  }
};

}  // namespace

Table *makeTowerTable() { return new TowerTable(); }
