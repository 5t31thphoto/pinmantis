// ============================================================
//  LEGEND OF THE MANTIS - the ruins of a lost kingdom.
//  * The colossal stone head: shoot its mouth (scoop) to take a relic.
//    Four relics start MANTIS MULTIBALL.
//  * The stone bridge (left ramp) cracks each time it's crossed; the third
//    crossing brings it down. It is rebuilt after a while.
//  * A boulder rolls across the ruins now and then. Hit it for a bonus.
//  * Drop all five glyph stones to open the labyrinth (right ramp).
//  * The labyrinth: tilt the device to roll the ball through the stone maze
//    to the golden plates before time runs out. A small brass compass points
//    the way. Falling in a pit just returns the ball to the table.
// ============================================================
#include <stdio.h>
#include <string.h>
#include "../engine/kit.h"
#include "../engine/plat.h"
#include "../gen/legend_table.h"

extern int forceVariant;   // PC harness hook (99 = labyrinth open)
extern bool g_mazeLeft, g_mazeRight;

namespace {

const int MW = 11, MH = 9, CELL = 16;
const int MIW = MW * CELL, MIH = MH * CELL;

struct MazeSnap {
  uint8_t active, phase;   // phase 0 play, 1 found the plates, 2 fell, 3 out of time
  uint8_t bridgeDown, pad;
  float bx, by, bz, tLeft, compass, tiltX, tiltY;
  float rot[9];
};

class LegendTable : public TableKit {
 public:
  LegendTable() : TableKit(&LEGEND_DEF) {}
  const char *name() const override { return "LEGEND OF THE MANTIS"; }

  void setup(App &app) override {
    app.synth.setTable(TV_STONE);
    look.nLights = 3;
    look.lights[0] = {v3(68, 110, 180), 1.0f, 0.92f, 0.75f, 1.2f};
    look.lights[1] = {v3(158, 280, 170), 0.95f, 0.9f, 0.7f, 0.85f};
    look.lights[2] = {v3(108, 440, 140), 0.5f, 0.9f, 0.7f, 0.5f};
    look.ambient = 0.18f;
    look.floorR = 0.30f; look.floorG = 0.28f; look.floorB = 0.20f;
    look.skyR = 0.9f; look.skyG = 0.95f; look.skyB = 0.8f;
    look.wallR = 0.16f; look.wallG = 0.10f; look.wallB = 0.06f;
    look.neonR = 0.0f; look.neonG = 0.95f; look.neonB = 0.0f;
    look.flipBody = rgb565(210, 196, 160);
    look.flipRubber = rgb565(30, 60, 40);
    look.flipEdge = rgb565(80, 200, 140);
    // 3D dressing: a rope-and-plank bridge, a carved jade channel, jade-capped stone bumpers
    rampStyle[0] = 1; rampCol[0] = rgb565(150, 104, 60);
    rampStyle[1] = 2; rampCol[1] = rgb565(60, 170, 120);
    bumperCap = rgb565(60, 210, 150); bumperSkirt = rgb565(196, 184, 150);
    camCfg = CameraRig();
    camCfg.vpTop = DMD_H; camCfg.vpBot = SCR_H; camCfg.worldW = 240;
    camCfg.f = 266.0f; camCfg.dist = 314.0f; camCfg.elev = 0.62f;
    camCfg.cx = 160.0f; camCfg.cy = 114.0f;
    camCfg.minFy = 170.0f; camCfg.maxFy = 330.0f; camCfg.lookAhead = -16.0f;
    dmdR = 1.0f; dmdG = 0.62f; dmdB = 0.18f;
    // boulder collider
    ColliderDef c;
    memset(&c, 0, sizeof(c));
    c.ax = c.bx = -60; c.ay = c.by = -60; c.rad = 10; c.mat = M_STONE; c.flags = F_DISABLED; c.tag = 100;
    boulderColl = app.phys.addCollider(c);
    if (!mazePx) mazePx = (uint16_t *)plat::bigAlloc(MIW * MIH * 2);
    mazeDeck.deck = mazePx; mazeDeck.W = MIW; mazeDeck.H = MIH;
    SceneLook ml = look;
    ml.wallH = 18; ml.wallR = 0.30f; ml.wallG = 0.27f; ml.wallB = 0.20f;
    ml.roomR = 0.02f; ml.roomG = 0.04f; ml.roomB = 0.02f;
    mazeDeck.prepare(ml);
  }

  void newGame(App &app) override {
    Physics &p = app.phys;
    for (int i = 0; i < p.nBalls; i++) p.balls[i].alive = false;
    p.nBalls = 0;
    rng.s ^= app.now() * 2654435761u + 33u;
    relics = 0; bridgeCracks = 0; bridgeDownUntil = 0; mazeLit = false;
    boulderAt = app.now() + 12000; boulderOn = false;
    ms.active = 0;
    dropBank(LEGEND_E_GLYPH0, 5);
    if (forceVariant == 99) mazeLit = true;   // PC harness: open the labyrinth
    serveBall(app);
    app.message("THE RUINS AWAIT", "SEEK THE\nPLATES", 2600, 0);
  }

  void onElem(App &app, int e, int ball, float strength) override {
    (void)ball; (void)strength;
    if (e >= LEGEND_E_GLYPH0 && e < LEGEND_E_GLYPH0 + 5) {
      app.addScore(500);
      int down = 0;
      for (int k = 0; k < 5; k++) if (dropDown(LEGEND_E_GLYPH0 + k)) down++;
      if (down == 5) {
        mazeLit = true;
        app.message("THE WAY IS OPEN", "SHOOT THE\nLABYRINTH", 2200, 2);
        app.sound(S_JINGLE_AWARD, 0.9f);
        glyphResetAt = app.now() + 1500;
      }
    } else if (e == LEGEND_E_B0 || e == LEGEND_E_B1 || e == LEGEND_E_B2) app.addScore(150);
  }

  void onScoop(App &app, int e, int ball) override {
    (void)e; (void)ball;
    holdScoop(1300);
    app.sound(S_NUDGE, 0.8f);
    relics++;
    char b[24];
    snprintf(b, sizeof(b), "RELIC %d OF 4", relics > 4 ? 4 : relics);
    app.addScore(5000u * (uint32_t)relics);
    if (relics >= 4) {
      relics = 0;
      app.message("MANTIS MULTIBALL", "", 2600, 2);
      app.sound(S_JINGLE_BIG, 1.0f);
      app.sound(S_KNOCKER, 1.0f, 300);
      for (int k = 0; k < 2; k++) addMultiball(app, def->laneX, def->plungerY - 40.0f - k * 14.0f, -60.0f, -1500.0f - k * 60.0f);
      ballSave(app, 10000);
    } else {
      app.message("THE STONE HEAD", b, 1600, 0);
    }
  }

  void onRamp(App &app, int e, int ball, bool made) override {
    if (!made) return;
    if (e == LEGEND_E_BRIDGE) {
      bridgeCracks++;
      app.addScore(3000u * (uint32_t)bridgeCracks);
      if (bridgeCracks >= 3) {
        bridgeCracks = 0;
        bridgeDownUntil = app.now() + 25000;
        elOff[LEGEND_E_BRIDGE] = true;
        app.message("THE BRIDGE FALLS", "+25000", 2200, 2);
        app.addScore(25000);
        app.sound(S_DRAIN, 1.0f); app.sound(S_WOOD, 1.0f, 80); app.sound(S_CLACK, 0.8f, 160);
        app.rumble(1.0f, 3.0f);
        app.shake(0, 2.0f);
      } else {
        app.message("THE BRIDGE CRACKS", bridgeCracks == 1 ? "ONCE" : "TWICE", 1400, 0);
        app.sound(S_WOOD, 0.9f);
      }
    } else if (e == LEGEND_E_MAZE) {
      if (mazeLit) { mazeLit = false; startMaze(app, ball); }
      else { app.addScore(2000); app.sound(S_JINGLE_SHORT, 0.6f); }
    }
  }

  void onTagHit(App &app, int tag, int ball, float imp) override {
    (void)ball; (void)imp;
    if (tag == 100 && app.now() - boulderHitAt > 500) {
      boulderHitAt = app.now();
      app.addScore(4000);
      app.message("BOULDER", "+4000", 1200, 1);
      app.sound(S_NUDGE, 1.0f);
      app.rumble(0.9f, 1.5f);
      app.shake(1.0f, 1.0f);
    }
  }

  void rules(App &app, float dt) override {
    uint32_t now = app.now();
    Physics &p = app.phys;
    if (glyphResetAt && now >= glyphResetAt) { glyphResetAt = 0; dropBank(LEGEND_E_GLYPH0, 5); }
    if (bridgeDownUntil && now >= bridgeDownUntil) {
      bridgeDownUntil = 0; elOff[LEGEND_E_BRIDGE] = false;
      app.message("THE BRIDGE IS REBUILT", "", 1500, 0);
    }
    // the boulder rolls across the ruins along its channel
    if (!boulderOn && now >= boulderAt) { boulderOn = true; boulderT = 0; app.sound(S_DRAIN, 0.6f); }
    if (boulderOn) {
      boulderT += dt * 0.42f;
      float x = lerpf(186, 34, boulderT), y = 196 + (x - 186) * -0.06f;   // across the ruins, in front of the head
      float dist = 74.0f * dt * 0.42f / 0.42f;
      rollBoulder(x - boulderX, y - boulderY);
      boulderX = x; boulderY = y;
      p.setSeg(boulderColl, x, y, x, y);
      p.coll[boulderColl].flags &= (uint8_t)~F_DISABLED;
      (void)dist;
      if (boulderT >= 1.0f) {
        boulderOn = false; boulderAt = now + 18000 + rng.next() % 8000;
        p.coll[boulderColl].flags |= F_DISABLED;
      }
    }
    if (ms.active) mazeTick(app, dt);
    for (int k = 0; k < 5; k++) setLamp(LEGEND_L_GLYPH0 + k, dropDown(LEGEND_E_GLYPH0 + k) ? 230 : 0);
    for (int k = 0; k < 4; k++) setLamp(LEGEND_L_RELIC0 + k, k < relics ? 230 : 0);
    setLamp(LEGEND_L_MAZE, mazeLit ? (((now / 220) & 1) ? 255 : 60) : 0);
    setLamp(LEGEND_L_BRIDGE, bridgeDownUntil ? 0 : (uint8_t)(80 + bridgeCracks * 60));
    setLamp(LEGEND_L_HEAD, ((now / 500) & 1) ? 200 : 90);
  }

  void extra(App &app, FrameSnap &s) override {
    (void)app;
    if (boulderOn && s.nBalls < PHYS_MAX_BALLS + 4) {
      BallDraw &d = s.balls[s.nBalls++];
      d.x = boulderX; d.y = boulderY; d.z = 10; d.r = 10;
      memcpy(d.rot, bRot, sizeof(d.rot));
      d.style = BS_STONE; d.fade = 255; d.shrink = 255; d.shadow = true;
    }
    if (bridgeDownUntil && s.nProps < SNAP_PROPS) {   // rubble where the bridge stood
      PropDraw &pr = s.props[s.nProps++];
      memset(&pr, 0, sizeof(pr));
      pr.type = PR_BOX; pr.x = 40; pr.y = 176; pr.w = 14; pr.d = 10; pr.h = 6; pr.ang = 0.4f;
      pr.col = rgb565(150, 136, 110); pr.col2 = rgb565(90, 80, 64);
    }
    idol(app, s);
    snprintf(s.info, sizeof(s.info), "RELICS %d OF 4", relics);
    snprintf(s.info2, sizeof(s.info2), "%s", mazeLit ? "LABYRINTH OPEN" : (bridgeDownUntil ? "BRIDGE DOWN" : "THE RUINS"));
    MazeSnap m = ms;
    m.bridgeDown = bridgeDownUntil ? 1 : 0;
    memcpy(s.blob, &m, sizeof(m));
  }

  // the stone idol over the head scoop, temple columns with braziers on its shoulders
  void idol(App &app, FrameSnap &s) {
    if (s.nProps + 14 >= SNAP_PROPS) return;
    const float cx = 120;
    uint16_t st = rgb565(176, 162, 128), stD = rgb565(104, 94, 72), gold = rgb565(232, 182, 70), goldD = rgb565(150, 110, 30);
    uint16_t jade = rgb565(70, 230, 160), jadeD = rgb565(30, 120, 80);
    bool lit = ((app.now() / 400) & 1) != 0 && lamp[LEGEND_L_HEAD] > 0;
    auto box = [&](float x, float y, float z, float w, float d, float h, uint16_t c, uint16_t c2, float ang = 0) {
      PropDraw &pr = s.props[s.nProps++];
      memset(&pr, 0, sizeof(pr));
      pr.type = PR_BOX; pr.x = x; pr.y = y; pr.z = z; pr.w = w; pr.d = d; pr.h = h; pr.col = c; pr.col2 = c2; pr.ang = ang;
    };
    box(cx, 118, 17, 50, 36, 15, st, stD);              // the head on its plinth (the plinth is the wall block)
    box(cx, 104, 32, 58, 12, 6, gold, goldD);           // brow band
    box(cx - 19, 102, 38, 10, 8, 12, gold, goldD);      // headdress
    box(cx, 100, 38, 12, 8, 17, jade, jadeD);
    box(cx + 19, 102, 38, 10, 8, 12, gold, goldD);
    uint16_t eye = lit ? rgb565(200, 255, 220) : jade;
    box(cx - 11, 136, 24, 8, 2, 5, eye, jadeD);         // eyes on the face
    box(cx + 11, 136, 24, 8, 2, 5, eye, jadeD);
    box(cx, 137, 18, 6, 4, 6, st, stD);                 // nose
    for (int sd = -1; sd <= 1; sd += 2) {               // columns on the shoulders, braziers on top
      PropDraw &c = s.props[s.nProps++];
      memset(&c, 0, sizeof(c));
      c.type = PR_POST; c.x = cx + sd * 30; c.y = 110; c.z = 17; c.w = 3.6f; c.h = 30;
      c.col = st; c.col2 = stD;
      box(cx + sd * 30, 110, 47, 10, 10, 3, goldD, goldD);
      PropDraw &f = s.props[s.nProps++];
      memset(&f, 0, sizeof(f));
      float fl = 0.8f + 0.2f * sinf(app.now() * 0.02f + sd);
      f.type = PR_BOX; f.x = cx + sd * 30; f.y = 110; f.z = 50; f.w = 6 * fl; f.d = 6 * fl; f.h = 5 * fl;
      f.col = rgb565(255, 200, 80); f.col2 = rgb565(255, 110, 20);
    }
  }

  void drawUnder(Surface &sf, const FrameSnap &s, const CameraRig &cam) override {
    MazeSnap m;
    memcpy(&m, s.blob, sizeof(m));
    for (int r = 0; r < def->nRamp && r < 4; r++) {
      if (r == 0 && m.bridgeDown) continue;   // the bridge has fallen
      RampPath rp;
      memcpy(&rp, &def->ramps[r], sizeof(rp));
      drawRamp3D(sf, cam, rp.pts, rp.n, rampStyle[r], rampCol[r]);
    }
  }

  // ---------- render thread: the labyrinth ----------
  bool drawFull(Surface &sf, const FrameSnap &s) override {
    MazeSnap m;
    memcpy(&m, s.blob, sizeof(m));
    if (!m.active || !mazePx) return false;
    CameraRig cam;
    cam.vpTop = DMD_H; cam.vpBot = SCR_H; cam.worldW = MIW;
    cam.f = 260; cam.dist = 250; cam.elev = 1.02f; cam.cx = 160; cam.cy = 140;
    cam.fx = MIW * 0.5f + m.tiltX * 6.0f; cam.fy = MIH * 0.5f + 4 + m.tiltY * 6.0f;
    cam.yaw = -m.tiltX * 0.06f; cam.roll = m.tiltX * 0.05f; cam.elevOff = -m.tiltY * 0.05f;
    cam.build();
    mazeDeck.render(sf, cam);
    BallDraw bd;
    memset(&bd, 0, sizeof(bd));
    bd.x = m.bx; bd.y = m.by; bd.z = m.bz; bd.r = 4.6f;
    memcpy(bd.rot, m.rot, sizeof(bd.rot));
    bd.style = BS_JADE; bd.fade = m.bz < 0 ? (uint8_t)clampi((int)(255 + m.bz * 40), 0, 255) : 255; bd.shrink = 255; bd.shadow = m.bz > 0;
    SceneLook L = look;
    L.nLights = 1;
    L.lights[0] = {v3(MIW * 0.3f, -20, 200), 1.0f, 0.92f, 0.75f, 1.3f};
    drawBallShadow(sf, cam, bd, L);
    drawBall(sf, cam, bd, L);
    // brass compass in the corner: the needle points toward the plates
    float cxp = 290, cyp = 64;
    gfx::circle(sf, cxp, cyp, 17, rgb565(120, 86, 30));
    gfx::circle(sf, cxp, cyp, 14, rgb565(220, 190, 120));
    gfx::circle(sf, cxp, cyp, 12, rgb565(250, 236, 200));
    for (int k = 0; k < 10; k++) {
      float t = k / 10.0f;
      gfx::circle(sf, cxp + cosf(m.compass) * 10 * t, cyp + sinf(m.compass) * 10 * t, 1.4f, rgb565(160, 30, 30));
      gfx::circle(sf, cxp - cosf(m.compass) * 7 * t, cyp - sinf(m.compass) * 7 * t, 1.1f, rgb565(60, 60, 70));
    }
    gfx::circle(sf, cxp, cyp, 2, rgb565(90, 60, 20));
    // time bar
    int w = (int)(clampf(m.tLeft / 30.0f, 0, 1) * 300);
    gfx::fill(sf, 10, SCR_H - 8, 300, 4, rgb565(40, 30, 20));
    gfx::fill(sf, 10, SCR_H - 8, w, 4, m.tLeft < 8 ? rgb565(230, 60, 40) : rgb565(232, 182, 70));
    if (m.phase == 1) gfx::text(sf, F_TITLE, 160, 120, "THE PLATES", rgb565(232, 182, 70), 1);
    return true;
  }

 private:
  int relics = 0, bridgeCracks = 0;
  uint32_t bridgeDownUntil = 0, glyphResetAt = 0, boulderAt = 0, boulderHitAt = 0;
  bool mazeLit = false, boulderOn = false;
  float boulderT = 0, boulderX = 196, boulderY = 138;
  float bRot[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
  int boulderColl = -1;
  Rng rng;
  // labyrinth
  MazeSnap ms;
  Physics mp;                 // the maze has its own little world
  int mazeBall = -1, tableBall = -1;
  uint8_t walls[MH][MW];      // bit0 east wall, bit1 south wall
  float pitX[4], pitY[4];
  int nPits = 0;
  float phaseT = 0;
  uint16_t *mazePx = nullptr;
  DeckRenderer mazeDeck;

  void rollBoulder(float dx, float dy) {
    float d = sqrtf(dx * dx + dy * dy);
    if (d < 1e-4f) return;
    float ang = d / 10.0f, ax = -dy / d, ay = dx / d;
    float c = cosf(ang), s = sinf(ang), t = 1 - c;
    float R[9] = {t * ax * ax + c, t * ax * ay, s * ay, t * ax * ay, t * ay * ay + c, -s * ax, -s * ay, s * ax, c};
    float o[9];
    for (int r = 0; r < 3; r++)
      for (int k = 0; k < 3; k++) o[r * 3 + k] = R[r * 3] * bRot[k] + R[r * 3 + 1] * bRot[3 + k] + R[r * 3 + 2] * bRot[6 + k];
    memcpy(bRot, o, sizeof(o));
  }

  // ---------- labyrinth ----------
  void genMaze() {
    for (int y = 0; y < MH; y++) for (int x = 0; x < MW; x++) walls[y][x] = 3;
    bool seen[MH][MW];
    memset(seen, 0, sizeof(seen));
    int sx[MW * MH], sy[MW * MH], n = 0;
    sx[0] = 0; sy[0] = 0; n = 1; seen[0][0] = true;
    while (n) {
      int x = sx[n - 1], y = sy[n - 1];
      int opts[4], no = 0;
      if (x + 1 < MW && !seen[y][x + 1]) opts[no++] = 0;
      if (y + 1 < MH && !seen[y + 1][x]) opts[no++] = 1;
      if (x > 0 && !seen[y][x - 1]) opts[no++] = 2;
      if (y > 0 && !seen[y - 1][x]) opts[no++] = 3;
      if (!no) { n--; continue; }
      int d = opts[rng.next() % (uint32_t)no];
      int nx = x + (d == 0) - (d == 2), ny = y + (d == 1) - (d == 3);
      if (d == 0) walls[y][x] &= (uint8_t)~1;
      if (d == 1) walls[y][x] &= (uint8_t)~2;
      if (d == 2) walls[y][nx] &= (uint8_t)~1;
      if (d == 3) walls[ny][x] &= (uint8_t)~2;
      seen[ny][nx] = true;
      sx[n] = nx; sy[n] = ny; n++;
    }
    // pits in a few cells away from start and goal
    nPits = 0;
    for (int tries = 0; tries < 60 && nPits < 3; tries++) {
      int x = 2 + (int)(rng.next() % (MW - 3)), y = 1 + (int)(rng.next() % (MH - 2));
      if ((x >= MW - 2 && y >= MH - 2)) continue;
      bool ok = true;
      for (int k = 0; k < nPits; k++) if (fabsf(pitX[k] - (x + 0.5f) * CELL) < CELL * 2) ok = false;
      if (!ok) continue;
      pitX[nPits] = (x + 0.5f) * CELL + (rng.f01() - 0.5f) * 4;
      pitY[nPits] = (y + 0.5f) * CELL + (rng.f01() - 0.5f) * 4;
      nPits++;
    }
  }

  void buildMazeWorld() {
    mp.reset(MIW, MIH);
    auto seg = [&](float ax, float ay, float bx, float by) {
      ColliderDef c;
      memset(&c, 0, sizeof(c));
      c.ax = ax; c.ay = ay; c.bx = bx; c.by = by; c.rad = 1.8f; c.mat = M_STONE;
      mp.addCollider(c);
    };
    seg(0, 0, MIW, 0); seg(0, 0, 0, MIH); seg(MIW, 0, MIW, MIH); seg(0, MIH, MIW, MIH);
    for (int y = 0; y < MH; y++)
      for (int x = 0; x < MW; x++) {
        if ((walls[y][x] & 1) && x < MW - 1) seg((x + 1) * CELL, y * CELL, (x + 1) * CELL, (y + 1) * CELL);
        if ((walls[y][x] & 2) && y < MH - 1) seg(x * CELL, (y + 1) * CELL, (x + 1) * CELL, (y + 1) * CELL);
      }
    mp.buildGrid();
    // the tilt is a continuous force applied inside every physics sub-step (a field), so even a
    // gentle lean keeps the marble rolling; before, it was one kick per frame on a ball that
    // the solver put to sleep a sub-step later, so it never rolled
    mp.gravity = 0;
    mp.rollDecel = tune.mazeRollDecel;
    mp.field = mazeField; mp.fieldCtx = this;
    mazeBall = mp.addBall(CELL * 0.5f, CELL * 0.5f, 4.6f, true);
  }

  static float wallDist(const uint8_t (*w)[MW], float px, float py) {
    int cx = (int)(px / CELL), cy = (int)(py / CELL);
    float best = 1e9f;
    for (int y = cy - 1; y <= cy + 1; y++)
      for (int x = cx - 1; x <= cx + 1; x++) {
        if (x < -1 || y < -1 || x > MW || y > MH) continue;
        bool east = (x >= 0 && y >= 0 && x < MW && y < MH) ? ((w[y][x] & 1) || x == MW - 1) : (x == -1 && y >= 0 && y < MH);
        bool south = (x >= 0 && y >= 0 && x < MW && y < MH) ? ((w[y][x] & 2) || y == MH - 1) : (y == -1 && x >= 0 && x < MW);
        if (east) {
          float ex = (x + 1) * CELL, y0 = y * CELL - 1.8f, y1 = (y + 1) * CELL + 1.8f;
          float d = fabsf(px - ex);
          if (py < y0) d = sqrtf(d * d + sqr(py - y0)); else if (py > y1) d = sqrtf(d * d + sqr(py - y1));
          if (d < best) best = d;
        }
        if (south) {
          float ey = (y + 1) * CELL, x0 = x * CELL - 1.8f, x1 = (x + 1) * CELL + 1.8f;
          float d = fabsf(py - ey);
          if (px < x0) d = sqrtf(d * d + sqr(px - x0)); else if (px > x1) d = sqrtf(d * d + sqr(px - x1));
          if (d < best) best = d;
        }
      }
    return best;
  }

  void paintMaze() {
    if (!mazePx) return;
    float gx = (MW - 0.5f) * CELL, gy = (MH - 0.5f) * CELL;
    for (int y = 0; y < MIH; y++)
      for (int x = 0; x < MIW; x++) {
        float px = x + 0.5f, py = y + 0.5f;
        uint32_t hsh = (uint32_t)(x * 73856093u ^ y * 19349663u);
        hsh ^= hsh >> 13; hsh *= 0x5bd1e995u; hsh ^= hsh >> 15;
        float n = (hsh & 255) / 255.0f;
        float d = wallDist(walls, px, py);
        float ds = wallDist(walls, px - 2.2f, py - 2.6f);   // shadow from the upper-left light
        float R, G, B;
        if (d < 1.9f) {            // wall top: carved limestone, lit edge
          float k = 1.0f - d / 1.9f;
          R = 0.62f + 0.12f * k; G = 0.57f + 0.11f * k; B = 0.46f + 0.08f * k;
        } else {
          R = 0.36f; G = 0.33f; B = 0.26f;
          // flagstone grout
          if (fmodf(px, 8.0f) < 0.6f || fmodf(py + (((int)(px / 8)) & 1) * 4, 8.0f) < 0.6f) { R *= 0.75f; G *= 0.75f; B *= 0.75f; }
          if (ds < 1.9f) { R *= 0.55f; G *= 0.55f; B *= 0.55f; }
          else if (d < 3.4f) { float a = (3.4f - d) / 1.5f; R *= 1 - 0.3f * a; G *= 1 - 0.3f * a; B *= 1 - 0.3f * a; }
        }
        R *= 0.9f + 0.2f * n; G *= 0.9f + 0.2f * n; B *= 0.9f + 0.2f * n;
        for (int k = 0; k < nPits; k++) {
          float r = sqrtf(sqr(px - pitX[k]) + sqr(py - pitY[k]));
          if (r < 5.5f) { float t = r / 5.5f; R = G = B = 0.02f + 0.18f * t * t; }
        }
        // the golden plates, bound by three rings
        float gxr = fabsf(px - gx), gyr = fabsf(py - gy);
        if (gxr < 5 && gyr < 6) {
          R = 0.86f; G = 0.66f; B = 0.24f;
          if (fmodf(py, 2.0f) < 0.6f) { R *= 0.8f; G *= 0.8f; B *= 0.8f; }
          if (fabsf(py - gy + 3) < 0.6f || fabsf(py - gy) < 0.6f || fabsf(py - gy - 3) < 0.6f) { R = 0.5f; G = 0.36f; B = 0.12f; }
        }
        // start: a carved mantis-eye circle
        float sr = sqrtf(sqr(px - CELL * 0.5f) + sqr(py - CELL * 0.5f));
        if (fabsf(sr - 6) < 0.6f) { R = 0.25f; G = 0.55f; B = 0.40f; }
        mazePx[y * MIW + x] = rgbf(clampf(R, 0, 1), clampf(G, 0, 1), clampf(B, 0, 1));
      }
  }

  void startMaze(App &app, int ball) {
    tableBall = ball;
    Ball &b = app.phys.balls[ball];
    b.frozen = true; b.tag = -1;
    genMaze();
    buildMazeWorld();
    paintMaze();
    ms.active = 1; ms.phase = 0; ms.tLeft = 30.0f; ms.bz = 4.6f;
    phaseT = 0;
    // however the player is holding the device right now is "level"
    neutralX = lastIn.tiltValid ? lastIn.tiltX : 0; neutralY = lastIn.tiltValid ? lastIn.tiltY : 0;
    app.message("THE LABYRINTH", "TILT TO ROLL", 2000, 2);
    app.sound(S_JINGLE_START, 0.8f);
  }

  void mazeTick(App &app, float dt) {
    // tilt drives the maze's gravity; without an accelerometer the flippers tilt it
    float gx = 0, gy = 0;
    PlayIn pi = lastIn;
    if (pi.tiltValid) {
      // tilt from where the player held it when the labyrinth opened, in g; a small dead
      // zone so a steady hand rests, then a strong, linear response (a real marble on a tray)
      float tx = (pi.tiltX - neutralX) * tune.mazeSignX, ty = (pi.tiltY - neutralY) * tune.mazeSignY;
      float dzv = tune.mazeDeadZone;
      auto dz = [dzv](float v) { return v > dzv ? v - dzv : (v < -dzv ? v + dzv : 0.0f); };
      gx = clampf(dz(tx), -0.5f, 0.5f) * tune.mazeTiltAccel;
      gy = clampf(dz(ty), -0.5f, 0.5f) * tune.mazeTiltAccel;
    } else { gx = (pi.right ? 420.0f : 0) - (pi.left ? 420.0f : 0); gy = (pi.left && pi.right) ? -360.0f : 200.0f; }
    ms.tiltX = clampf(gx / 765.0f, -1, 1); ms.tiltY = clampf(gy / 765.0f, -1, 1);
    if (ms.phase == 0) {
      Ball &b = mp.balls[mazeBall];
      mgx = gx; mgy = gy;
      b.sleeping = false;
      mp.step(dt);
      for (int i = 0; i < mp.nEvents; i++)
        if (mp.events[i].type == EV_WALL && mp.events[i].impulse > 60) app.sound(S_WOOD, clampf(mp.events[i].impulse / 500, 0.1f, 0.6f));
      ms.bx = b.x; ms.by = b.y;
      memcpy(ms.rot, b.rot, sizeof(ms.rot));
      float gxp = (MW - 0.5f) * CELL, gyp = (MH - 0.5f) * CELL;
      ms.compass = atan2f(gyp - b.y, gxp - b.x);
      ms.tLeft -= dt;
      for (int k = 0; k < nPits; k++)
        if (sqr(b.x - pitX[k]) + sqr(b.y - pitY[k]) < 16) { ms.phase = 2; phaseT = 0; app.message("LOST IN THE DARK", "", 1600, 1); app.sound(S_DRAIN, 0.8f); }
      if (ms.phase == 0 && sqr(b.x - gxp) + sqr(b.y - gyp) < 36) {
        ms.phase = 1; phaseT = 0;
        app.addScore(50000);
        app.message("THE PLATES", "+50000", 2600, 2);
        app.sound(S_JINGLE_BIG, 1.0f); app.sound(S_KNOCKER, 1.0f, 300);
        app.rumble(1.0f, 2.0f);
      }
      if (ms.phase == 0 && ms.tLeft <= 0) { ms.phase = 3; phaseT = 0; app.message("TIME RUNS OUT", "", 1600, 1); }
    } else {
      phaseT += dt;
      if (ms.phase == 2) ms.bz -= dt * 14.0f;
      if (phaseT > 2.0f) {
        ms.active = 0;
        if (tableBall >= 0 && app.phys.balls[tableBall].alive) {
          Ball &b = app.phys.balls[tableBall];
          b.frozen = false; b.tag = 0;
          b.x = 120; b.y = 76; b.z = b.r; b.vx = -220; b.vy = 160;   // out into the jungle bumpers
        }
        tableBall = -1;
      }
    }
  }

 public:
  PlayIn lastIn;
  float neutralX = 0, neutralY = 0;
  float mgx = 0, mgy = 0;
  static void mazeField(void *ctx, float, float, float &ax, float &ay, float &) {
    ax = ((LegendTable *)ctx)->mgx; ay = ((LegendTable *)ctx)->mgy;
  }
  void tick(App &app, float dt, const PlayIn &in) override {
    lastIn = in;
    PlayIn pass = in;
    if (ms.active) { pass.left = pass.right = false; }   // flippers belong to the maze while it's up
    TableKit::tick(app, dt, pass);
  }
};

}  // namespace

bool g_mazeLeft = false, g_mazeRight = false;
Table *makeLegendTable() { return new LegendTable(); }
