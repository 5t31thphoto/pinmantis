// ============================================================
//  TEST LAB - the tuning studio's measuring table (table id 8; not in the game menu).
//  A plain maple field on the standard cabinet with one of each kind of thing at a fixed,
//  known place, so a change in tuning shows up the same way every time:
//    * three pop bumpers in a triangle (top left)          * a 30 and a 60 degree wooden bank
//    * a pair of rubber posts with a gap (top right)       * a steel rail along the right
//    * a stone block to bounce off (centre top)            * a wide flat wall across the top
//  The DMD shows the ball's speed and the last flipper shot's exit speed.
// ============================================================
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "../engine/proc.h"
#include "../gen/tiles.h"

const KitDef *towerKitDef();
const uint8_t *towerFloorBits();

namespace {

class TestLab : public ProcTable {
 public:
  TestLab() : ProcTable(towerKitDef(), towerFloorBits()) {}
  const char *name() const override { return "TEST LAB"; }

  void setup(App &app) override {
    app.synth.setTable(TV_PLYWOOD);
    look.nLights = 2;
    look.lights[0] = {v3(120, 200, 190), 1.0f, 0.95f, 0.85f, 1.1f};
    look.lights[1] = {v3(120, 380, 150), 1.0f, 0.9f, 0.8f, 0.8f};
    look.ambient = 0.25f;
    look.floorR = 0.30f; look.floorG = 0.22f; look.floorB = 0.14f;
    look.wallR = 0.18f; look.wallG = 0.12f; look.wallB = 0.08f;
    look.neonR = 0.2f; look.neonG = 0.9f; look.neonB = 1.0f;
    look.flipBody = rgb565(240, 240, 240);
    look.flipRubber = rgb565(30, 30, 30);
    look.flipEdge = rgb565(255, 255, 255);
    camCfg = CameraRig();
    camCfg.vpTop = DMD_H; camCfg.vpBot = SCR_H; camCfg.worldW = 240;
    camCfg.f = 266.0f; camCfg.dist = 314.0f; camCfg.elev = 0.62f;
    camCfg.cx = 160.0f; camCfg.cy = 114.0f;
    camCfg.minFy = 170.0f; camCfg.maxFy = 330.0f; camCfg.lookAhead = -16.0f;
    dmdR = 0.5f; dmdG = 0.9f; dmdB = 1.0f;
    lightX = -0.3f; lightY = -0.6f; lightZ = 0.7f;
    ambientK = 0.45f;
    (void)app;
  }

  void newGame(App &app) override {
    Physics &p = app.phys;
    for (int i = 0; i < p.nBalls; i++) p.balls[i].alive = false;
    p.nBalls = 0;
    bX0 = 16; bX1 = 200; archCx = 123; archCy = 118; archR = 106;
    courseBegin(app, TILE_TIMBER, TILE_TIMBER, true);
    // bumpers
    cRock(app, 58, 112, 9, TILE_BRASS, true, 1);
    cRock(app, 86, 96, 9, TILE_BRASS, true, 2);
    cRock(app, 80, 132, 9, TILE_BRASS, true, 3);
    // rubber posts with a gap a ball fits through
    cRock(app, 156, 104, 4.5f, TILE_STONE, false, 4);
    cRock(app, 178, 104, 4.5f, TILE_STONE, false, 5);
    // a stone block
    cWall(app, 112, 70, 132, 70, 6, TILE_STONE, 10, M_STONE);
    // banks: 30 and 60 degrees, wood
    cWall(app, 30, 200, 62, 182, 3, TILE_TIMBER, 9, M_WOOD);
    cWall(app, 170, 220, 186, 192, 3, TILE_TIMBER, 9, M_WOOD);
    // a steel rail down the right
    cWall(app, 196, 130, 196, 230, 2, TILE_BRASS, 8, M_METAL);
    courseEnd(app);
    serveBall(app);
    app.message("TEST LAB", "SPEEDS ON\nTHE DMD", 2000, 0);
  }

  void rules(App &app, float dt) override {
    (void)dt;
    Physics &p = app.phys;
    if (mainBall < 0 || !p.balls[mainBall].alive) return;
    const Ball &b = p.balls[mainBall];
    sp = sqrtf(b.vx * b.vx + b.vy * b.vy);
    if (sp > peak) peak = sp;
    peak *= 0.999f;
    for (int i = 0; i < p.nEvents; i++)
      if (p.events[i].type == EV_FLIPPER && p.events[i].flipperActive) shotAt = app.now();
    if (shotAt && app.now() - shotAt < 120 && sp > shot) shot = sp;
    if (shotAt && app.now() - shotAt > 400) { lastShot = shot; shot = 0; shotAt = 0; }
  }

  void extra(App &app, FrameSnap &s) override {
    (void)app;
    const float bp[5][3] = {{58, 112, 9}, {86, 96, 9}, {80, 132, 9}, {156, 104, 4.5f}, {178, 104, 4.5f}};
    for (int k = 0; k < 5 && s.nProps < SNAP_PROPS; k++) {
      PropDraw &pr = s.props[s.nProps++];
      memset(&pr, 0, sizeof(pr));
      if (k < 3) { pr.type = PR_BUMPER; pr.w = bp[k][2]; pr.h = bp[k][2] * 1.25f; pr.col = rgb565(240, 60, 50); pr.col2 = rgb565(240, 240, 235); }
      else { pr.type = PR_POST; pr.w = bp[k][2] * 0.8f; pr.h = 10; pr.col = rgb565(30, 30, 30); pr.col2 = rgb565(220, 220, 220); }
      pr.x = bp[k][0]; pr.y = bp[k][1];
    }
    snprintf(s.info, sizeof(s.info), "SPEED %d", (int)sp);
    snprintf(s.info2, sizeof(s.info2), "SHOT %d PEAK %d", (int)lastShot, (int)peak);
  }

 private:
  float sp = 0, peak = 0, shot = 0, lastShot = 0;
  uint32_t shotAt = 0;
};

}  // namespace

Table *makeTestLabTable() { return new TestLab(); }
