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
#include "../engine/bossart.h"
#include "../gen/tower_table.h"
#include "../gen/tiles.h"
#include <stdlib.h>

extern int forceVariant;   // PC harness: 88 = floor audit
#ifdef PINHOST
int g_studioFloor = -1;
#endif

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
    if (getenv("FLOOR")) floorN = atoi(getenv("FLOOR"));   // harness: start on this floor
    if (g_studioFloor >= 0) floorN = g_studioFloor;          // tuning studio: "see it on the table"
    if (forceVariant == 88) { audit(app); exit(0); }
#endif
    build(app);
    serveBall(app);
    if (bossOn) app.message("A BOSS BARS THE WAY", bossArt(bossId).name, 2600, 2);
    else app.message("THE TOWER", "LIGHT THE\nRUNES", 2600, 0);
  }

  void onTagHit(App &app, int tag, int ball, float imp) override {
    (void)ball; (void)imp;
    if (tag >= 120 && tag < 128) { bossHit(app, tag - 120); return; }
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
    if (bossOn) bossTick(app, dt);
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
        if (bossOn) app.message("A BOSS BARS THE WAY", bossArt(bossId).name, 2600, 2);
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
      if (runeX[k] < 0) continue;   // boss floors have no runes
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
    dress(app, s, th, open);
    bossDraw(app, s);
    snprintf(s.info, sizeof(s.info), "FLOOR %d", floorN);
    if (bossOn && !bossBeaten) {
      const BossArt &a = bossArt(bossId);
      int left = 0;
      for (int k = 0; k < a.nHit; k++) if (a.hit[k].role == BR_CORE || a.hit[k].role == BR_GUARD) left += bossHp[k] > 0 ? bossHp[k] : 0;
      snprintf(s.info2, sizeof(s.info2), "BOSS %d HITS", left);
    } else snprintf(s.info2, sizeof(s.info2), "RUNES %d OF 3", runeLit[0] + runeLit[1] + runeLit[2]);
  }

  // 80s dressing: a gilded arch over the portal, banners on the back wall, torches on the rails
  void dress(App &app, FrameSnap &s, const Theme &th, bool open) {
    if (s.nProps + 16 >= SNAP_PROPS) return;
    uint32_t now = app.now();
    uint16_t gold = rgb565(226, 180, 70), goldD = rgb565(140, 100, 30);
    auto add = [&](uint8_t type, float x, float y, float z, float w, float d, float h, uint16_t c, uint16_t c2) {
      PropDraw &pr = s.props[s.nProps++];
      memset(&pr, 0, sizeof(pr));
      pr.type = type; pr.x = x; pr.y = y; pr.z = z; pr.w = w; pr.d = d; pr.h = h; pr.col = c; pr.col2 = c2;
    };
    // the arch
    add(PR_POST, portalX - 12, portalY - 3, 0, 2.2f, 0, 22, gold, goldD);
    add(PR_POST, portalX + 12, portalY - 3, 0, 2.2f, 0, 22, gold, goldD);
    add(PR_BOX, portalX, portalY - 3, 22, 30, 5, 5, gold, goldD);
    uint16_t gem = open ? rgb565(150, 255, 170) : th.rune;
    add(PR_BOX, portalX, portalY - 3, 27, 6, 5, 6, gem, mul565(gem, 150));
    // banners hanging on the back wall, in the floor's colours
    const float bx[2] = {portalX < 120 ? 170.0f : 60.0f, portalX < 120 ? 200.0f : 30.0f};
    for (int k = 0; k < 2; k++) {
      add(PR_BOX, bx[k], 62, 6, 13, 1.2f, 20, k ? th.rune : rgb565(120, 30, 60), k ? mul565(th.rune, 140) : rgb565(70, 16, 34));
      add(PR_BOX, bx[k], 62, 26, 16, 2.0f, 2, gold, goldD);   // the rod
    }
    // torches along the rails: a bracket and a flickering flame
    for (int k = 0; k < 4; k++) {
      float x = (k & 1) ? 221.0f : 19.0f, y = 150.0f + (k >> 1) * 90.0f;
      add(PR_POST, x, y, 12, 1.4f, 0, 8, rgb565(60, 56, 64), rgb565(40, 36, 44));
      float fl = 0.75f + 0.25f * sinf(now * 0.023f + k * 1.7f);
      add(PR_BOX, x, y, 20, 4.5f * fl, 4.5f * fl, 5.5f * fl, rgb565(255, 210, 90), rgb565(255, 120, 20));
    }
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
  // ---- bosses: every third floor ----
  bool bossOn = false, bossBeaten = false;
  int bossId = 0, bossCycle = 0;
  float bossX0 = 120, bossX = 120, bossY = 170, bossV = 0, bossW = 60, bossH = 80, bossD = 40, stunT = 0, flashT = 0, beatT = 0;
  int bossHp[8], bossColl[8];
  uint32_t bossLastHit[8];
  bool isBossFloor() const { return floorN > 0 && floorN % 3 == 0; }

  void bossPlace(App &app) {
    const BossArt &a = bossArt(bossId);
    bossOn = true; bossBeaten = false; stunT = 0; flashT = 0; beatT = 0;
    // big and near: it stands across the middle of the floor, in front of the portal lane
    // (which it blocks until it falls)
    bossH = a.height * 1.5f; bossW = bossH * a.w / (float)a.h; bossD = bossH * 0.4f;
    if (bossW > 150) { bossH *= 150 / bossW; bossD *= 150 / bossW; bossW = 150; }
    bossX0 = bossX = 112.0f;
    bossY = 212.0f;   // the foot line; the art leans back up the table by bossD
    bossV = a.move * (1.0f + 0.25f * bossCycle);
    for (int k = 0; k < 8; k++) { bossColl[k] = -1; bossHp[k] = 0; bossLastHit[k] = 0; }
    for (int k = 0; k < a.nHit; k++) {
      bossHp[k] = a.hit[k].hp * (a.hit[k].role == BR_CORE ? 1 + bossCycle : 1);
      float r = a.hit[k].r * bossW * 0.8f;   // a little inside the drawn ring: room to pass between
      bossColl[k] = dynSeg(app, r < 4.5f ? 4.5f : r, M_BUMPER, (uint8_t)(120 + k));   // kicks: a ball never rests against the boss
    }
    bossMove(app);
  }

  void bossHitPos(int k, float &x, float &y) const {
    const BossArt &a = bossArt(bossId);
    float u = a.hit[k].u;
    if (bossV < 0) u = 1 - u;   // faces the way it walks
    x = bossX + (u - 0.5f) * bossW;
    y = bossY - (1.0f - a.hit[k].v) * bossD;
  }

  void bossMove(App &app) {
    const BossArt &a = bossArt(bossId);
    for (int k = 0; k < a.nHit; k++) {
      if (bossColl[k] < 0) continue;
      float x, y;
      bossHitPos(k, x, y);
      app.phys.setSeg(bossColl[k], x, y, x, y);
      if (bossHp[k] <= 0 || bossBeaten) app.phys.coll[bossColl[k]].flags |= F_DISABLED;
    }
  }

  bool guardsUp() const {
    const BossArt &a = bossArt(bossId);
    for (int k = 0; k < a.nHit; k++) if (a.hit[k].role == BR_GUARD && bossHp[k] > 0) return true;
    return false;
  }

  void bossHit(App &app, int k) {
    const BossArt &a = bossArt(bossId);
    if (!bossOn || bossBeaten || k >= a.nHit || bossHp[k] <= 0) return;
    uint32_t now = app.now();
    if (now - bossLastHit[k] < 250) return;
    bossLastHit[k] = now;
    const BossHit &h = a.hit[k];
    switch (h.role) {
      case BR_STUN:
        stunT = 2.5f; flashT = 0.15f;
        app.sound(S_POP, 1.0f); app.addScore(2000);
        app.message(a.name, "STUNNED!", 900, 1);
        break;
      case BR_BONUS:
        bossHp[k] = 0; flashT = 0.15f;
        app.addScore(25000); app.sound(S_JINGLE_SHORT, 0.9f);
        break;
      case BR_GUARD:
        bossHp[k]--; flashT = 0.15f;
        app.addScore(3000); app.sound(S_TARGET, 1.0f);
        if (bossHp[k] <= 0) { app.sound(S_DROP, 1.0f); if (!guardsUp()) app.message(a.name, "SHIELD DOWN", 1100, 2); }
        break;
      default:   // core
        if (guardsUp()) { app.sound(S_METAL, 0.8f); app.message(a.name, "SHIELDED", 700, 0); break; }
        if (h.whileStunned && stunT <= 0) { app.sound(S_RUBBER, 0.8f); app.message(a.name, "STUN IT FIRST", 700, 0); break; }
        bossHp[k]--; flashT = 0.2f;
        app.addScore(5000u * (uint32_t)(bossCycle + 1)); app.sound(S_KNOCKER, 0.7f); app.rumble(0.8f, 1.2f); app.shake(0, 1.0f);
        if (a.teleport) { bossX0 = bossX = 84.0f + (float)(rng.next() % 56); }
        bool any = false;
        for (int j = 0; j < a.nHit; j++) if (a.hit[j].role == BR_CORE && bossHp[j] > 0) any = true;
        if (!any) {
          bossBeaten = true; beatT = 0;
          runeLit[0] = runeLit[1] = runeLit[2] = true;
          app.addScore(100000u * (uint32_t)(bossCycle + 1));
          app.message(a.name, "DEFEATED\nSHOOT THE PORTAL", 2600, 2);
          app.sound(S_JINGLE_BIG, 1.0f); app.sound(S_KNOCKER, 1.0f, 300);
          app.rumble(1.0f, 2.0f);
        }
        break;
    }
    bossMove(app);
  }

  void bossTick(App &app, float dt) {
    if (flashT > 0) flashT -= dt;
    if (bossBeaten) { beatT += dt; return; }
    if (stunT > 0) stunT -= dt;
    else if (bossV != 0) {
      bossX += bossV * dt;
      if ((bossX > bossX0 + 22 && bossV > 0) || (bossX < bossX0 - 22 && bossV < 0)) bossV = -bossV;
    }
    bossMove(app);
  }

  void bossDraw(App &app, FrameSnap &s) {
    if (!bossOn || (bossBeaten && beatT > 1.2f) || s.nProps >= SNAP_PROPS) return;
    const BossArt &a = bossArt(bossId);
    float sink = bossBeaten ? beatT / 1.2f : 0;   // sinks into the floor when beaten
    PropDraw &pr = s.props[s.nProps++];
    memset(&pr, 0, sizeof(pr));
    pr.type = PR_SPRITE; pr.a = (uint8_t)bossId;
    pr.b = flashT > 0 ? 200 : (stunT > 0 && ((app.now() / 120) & 1) ? 90 : 0);
    pr.c = bossV < 0 ? 1 : 0;
    pr.x = bossX; pr.y = bossY - bossD; pr.d = bossD * (1 - sink); pr.w = bossW; pr.h = bossH * (1 - sink);
    if (bossBeaten) return;
    // the live hit boxes glow on the floor under the art
    bool shielded = guardsUp();
    for (int k = 0; k < a.nHit && s.nGlows < SNAP_GLOWS; k++) {
      if (bossHp[k] <= 0) continue;
      float x, y;
      bossHitPos(k, x, y);
      GlowDraw &g = s.glows[s.nGlows++];
      g.x = x; g.y = y; g.r = a.hit[k].r * bossW + 2; g.ring = true;
      bool live = a.hit[k].role != BR_CORE || (!shielded && (!a.hit[k].whileStunned || stunT > 0));
      g.cr = live ? 255 : 120; g.cg = live ? 80 : 120; g.cb = live ? 110 : 140;
      g.inten = (uint8_t)(live ? 150 + 100 * (((app.now() / 200) & 1)) : 70);
    }
  }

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
    bool boss = isBossFloor();
    if (boss) plain = true;
    bool mover = floorN >= 3 && !plain;
    if (mover) { moverY = rr(150, 200); moverX = 110; moverV = 36 + tier * 10.0f; }
    auto clearOfMover = [&](float y, float r) { return !mover || fabsf(y - moverY) > r + 6.3f * 2 + 12; };
    // the runes: round stones that light when struck
    for (int k = 0; k < 3 && boss; k++) { runeLit[k] = false; runeX[k] = runeY[k] = -100; }
    for (int k = 0; k < 3 && !boss; k++) {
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
    for (int k = 0; k < 3 && !boss; k++) {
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
    bossOn = false;
    if (boss) {
      bossId = (floorN / 3 - 1) % BOSS_COUNT;
      bossCycle = (floorN / 3 - 1) / BOSS_COUNT;
      bossPlace(app);
    }
    return true;
  }
};

}  // namespace

Table *makeTowerTable() { return new TowerTable(); }
// the test lab borrows the tower's cabinet (one copy of the deck in flash)
const KitDef *towerKitDef() { return &TOWER_DEF; }
const uint8_t *towerFloorBits() { return TOWER_FLOOR; }
