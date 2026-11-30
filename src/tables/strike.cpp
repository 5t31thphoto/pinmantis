// ============================================================
//  STRIKE LANE - ten-frame bowling through a pinball table.
//  * B (or a drag down) drops the ball down the return chute to the flippers.
//  * Flip the ball up the lane into the pins as often as you like; the roll
//    ends when the ball goes off the back into the pit.
//  * The pinsetter then sweeps fallen pins and re-spots the standing ones.
//  * Real ten-frame scoring. Off the back never costs a ball; the drain
//    between the flippers does (3 balls).
// ============================================================
#include <stdio.h>
#include <string.h>
#include "../engine/kit.h"
#include "../gen/strike_table.h"

namespace {

const float PIN_R = 6.2f;   // a big, readable pin: the belly is about the ball's width

class StrikeTable : public TableKit {
 public:
  StrikeTable() : TableKit(&STRIKE_DEF) {}
  const char *name() const override { return "STRIKE LANE"; }

  void setup(App &app) override {
    app.synth.setTable(TV_LANE);
    look.nLights = 3;
    look.lights[0] = {v3(120, 130, 170), 1.0f, 0.9f, 0.75f, 1.0f};
    look.lights[1] = {v3(120, 280, 190), 1.0f, 0.85f, 0.7f, 0.6f};
    look.lights[2] = {v3(120, 430, 150), 0.8f, 0.5f, 1.0f, 0.6f};
    look.ambient = 0.18f;
    look.floorR = 0.32f; look.floorG = 0.22f; look.floorB = 0.14f;
    look.wallR = 0.22f; look.wallG = 0.10f; look.wallB = 0.07f;
    look.neonR = 0.0f; look.neonG = 0.95f; look.neonB = 0.0f;
    look.flipBody = rgb565(250, 250, 250);
    look.flipRubber = rgb565(200, 20, 40);
    look.flipEdge = rgb565(255, 255, 255);
    camCfg = CameraRig();
    camCfg.vpTop = DMD_H; camCfg.vpBot = SCR_H; camCfg.worldW = 240;
    camCfg.f = 266.0f; camCfg.dist = 314.0f; camCfg.elev = 0.62f;
    camCfg.cx = 160.0f; camCfg.cy = 114.0f;
    camCfg.minFy = 170.0f; camCfg.maxFy = 330.0f; camCfg.lookAhead = -16.0f;
    dmdR = 1.0f; dmdG = 0.45f; dmdB = 0.1f;
    app.phys.rollDecelFree = 240.0f;   // fallen pins skid to a stop
    app.phys.ballBallE = 0.80f;
  }

  void newGame(App &app) override {
    Physics &p = app.phys;
    for (int i = 0; i < p.nBalls; i++) p.balls[i].alive = false;
    p.nBalls = 0;
    nRolls = 0; frame = 0; rollInFrame = 0; gameDone = false;
    memset(rolls, 0, sizeof(rolls));
    memset(pinIdx, -1, sizeof(pinIdx));
    setPins(app, true);
    serveBall(app);
    p.balls[mainBall].kind = BS_BOWL;
    app.message("STRIKE LANE", "B DROPS\nTHE BALL", 2600, 0);
  }

  void rules(App &app, float dt) override {
    (void)dt;
    Physics &p = app.phys;
    // the ball we hand out is always the bowling ball
    if (mainBall >= 0 && p.balls[mainBall].alive) p.balls[mainBall].kind = BS_BOWL;
    // pins: knocked when moved off their spot
    for (int i = 0; i < 10; i++) {
      int bi = pinIdx[i];
      if (bi < 0 || !p.balls[bi].alive) continue;
      Ball &b = p.balls[bi];
      if (!down[i]) {
        float d2 = sqr(b.x - STRIKE_PINS[i][0]) + sqr(b.y - STRIKE_PINS[i][1]);
        if (d2 > 4.6f * 4.6f) {
          down[i] = true;
          fallAng[i] = atan2f(b.vy, b.vx);
          app.sound(S_WOOD, 0.8f);
          app.sound(S_CLACK, 0.5f, 25);
          app.rumble(0.35f);
        }
      } else if (b.vx * b.vx + b.vy * b.vy > 400) {
        fallAng[i] = atan2f(b.vy, b.vx);
      }
      if (b.y < STRIKE_PIT_Y - 2) { b.alive = false; down[i] = true; }  // into the pit
    }
    // the roll ends when the bowling ball goes off the back into the pit
    if (mainBall >= 0 && p.balls[mainBall].alive && !p.balls[mainBall].frozen && p.balls[mainBall].y < STRIKE_PIT_Y) {
      p.balls[mainBall].alive = false;
      mainBall = -1;
      app.sound(S_DRAIN, 0.45f);
      app.sound(S_WOOD, 0.5f, 120);
      endRoll(app);
    }
    app.score = (uint32_t)total();
    // lamps
    for (int i = 0; i < 10; i++) setLamp(STRIKE_L_PIN0 + i, pinIdx[i] >= 0 && !down[i] ? 230 : 0);
    for (int f = 0; f < 10; f++) setLamp(STRIKE_L_F0 + f, f < frame ? 200 : (f == frame ? (((app.now() / 300) & 1) ? 255 : 60) : 0));
    setLamp(STRIKE_L_DROP, dropPending ? (((app.now() / 250) & 1) ? 255 : 40) : 0);
  }

  void extra(App &app, FrameSnap &s) override {
    Physics &p = app.phys;
    for (int i = 0; i < 10; i++) {
      int bi = pinIdx[i];
      if (bi < 0 || !p.balls[bi].alive || s.nProps >= SNAP_PROPS) continue;
      const Ball &b = p.balls[bi];
      PropDraw &pr = s.props[s.nProps++];
      memset(&pr, 0, sizeof(pr));
      pr.type = PR_PIN;
      pr.a = down[i] ? 1 : 0;
      pr.x = b.x; pr.y = b.y; pr.h = 31.0f; pr.ang = fallAng[i];
    }
    snprintf(s.info, sizeof(s.info), "FRAME %d", frame < 10 ? frame + 1 : 10);
    if (gameDone) snprintf(s.info2, sizeof(s.info2), "FINAL");
    else snprintf(s.info2, sizeof(s.info2), "ROLL %d  %d UP", rollInFrame + 1, standing());
  }

 private:
  int pinIdx[10];
  bool down[10];
  float fallAng[10];
  uint8_t rolls[21];
  int nRolls = 0, frame = 0, rollInFrame = 0, standingAtStart = 10;
  bool gameDone = false;

  int standing() const {
    int n = 0;
    for (int i = 0; i < 10; i++) if (pinIdx[i] >= 0 && !down[i]) n++;
    return n;
  }

  void setPins(App &app, bool all) {
    Physics &p = app.phys;
    for (int i = 0; i < 10; i++) {
      bool keep = !all && pinIdx[i] >= 0 && !down[i] && p.balls[pinIdx[i]].alive;
      if (pinIdx[i] >= 0) p.balls[pinIdx[i]].alive = false;
      pinIdx[i] = -1;
      if (!all && !keep) { down[i] = true; continue; }
      int bi = p.addBall(STRIKE_PINS[i][0], STRIKE_PINS[i][1], PIN_R, false);
      if (bi < 0) continue;
      Ball &b = p.balls[bi];
      b.mass = 0.55f; b.tag = -1; b.sleeping = true;
      pinIdx[i] = bi;
      down[i] = false;
      fallAng[i] = 0;
    }
    standingAtStart = standing();
  }

  int total() const {
    int t = 0, r = 0;
    for (int f = 0; f < 10 && r < nRolls; f++) {
      if (rolls[r] == 10) {               // strike
        t += 10 + (r + 1 < nRolls ? rolls[r + 1] : 0) + (r + 2 < nRolls ? rolls[r + 2] : 0);
        r += 1;
      } else if (r + 1 < nRolls && rolls[r] + rolls[r + 1] == 10) {   // spare
        t += 10 + (r + 2 < nRolls ? rolls[r + 2] : 0);
        r += 2;
      } else {
        t += rolls[r] + (r + 1 < nRolls ? rolls[r + 1] : 0);
        r += 2;
      }
    }
    return t;
  }

  void endRoll(App &app) {
    if (gameDone) return;
    int knocked = standingAtStart - standing();
    if (knocked < 0) knocked = 0;
    rolls[nRolls++] = (uint8_t)knocked;
    bool resetAll = false;
    const char *title = nullptr;
    char l2[24];
    snprintf(l2, sizeof(l2), "%d PIN%s", knocked, knocked == 1 ? "" : "S");
    if (frame < 9) {
      if (rollInFrame == 0) {
        if (knocked == 10) { title = "STRIKE!"; resetAll = true; frame++; }
        else rollInFrame = 1;
      } else {
        if (standing() == 0) title = "SPARE!";
        resetAll = true; frame++; rollInFrame = 0;
      }
    } else {  // tenth frame: up to three rolls
      int r0 = rolls[nRolls - 1 - rollInFrame];
      if (rollInFrame == 0) {
        if (knocked == 10) { title = "STRIKE!"; resetAll = true; }
        rollInFrame = 1;
      } else if (rollInFrame == 1) {
        if (r0 == 10) {                       // after a strike: fresh rack only if this was a strike too
          if (knocked == 10) { title = "STRIKE!"; resetAll = true; }
          rollInFrame = 2;
        } else if (standing() == 0) { title = "SPARE!"; resetAll = true; rollInFrame = 2; }
        else gameDone = true;
      } else {
        if (knocked == 10) title = "STRIKE!";
        gameDone = true;
      }
    }
    if (title) {
      app.message(title, l2, 2200, 2);
      app.sound(S_JINGLE_BIG, 0.9f, 100);
      app.sound(S_KNOCKER, 1.0f);
      app.rumble(1.0f, 2.0f);
      flashLamp(title[1] == 'T' ? STRIKE_L_STRIKE : STRIKE_L_SPARE, 120);
    } else if (knocked == 0) {
      app.message("GUTTER", "0 PINS", 1600, 0);
    } else {
      app.message(l2, "", 1400, 0);
      app.sound(S_JINGLE_SHORT, 0.6f, 60);
    }
    // pinsetter: sweep fallen pins, re-spot or re-rack
    setPins(app, resetAll);
    app.sound(S_METAL, 0.4f, 300);
    if (gameDone) {
      app.score = (uint32_t)total();
      app.gameOver();
      return;
    }
    serveAt = app.now() + 900;
  }
};

}  // namespace

Table *makeStrikeTable() { return new StrikeTable(); }
