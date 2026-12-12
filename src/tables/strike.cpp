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
// Physics reuses a dead ball's slot for the next ball it adds, so a slot number on its own doesn't
// say what's in it. Every pin carries its own tag (negative: the table draws pins itself), and the
// ball on the return rail carries RET_TAG; a slot is only trusted if its tag still matches.
inline int16_t pinTag(int i) { return (int16_t)(-10 - i); }
const int16_t RET_TAG = 7;
// where the pins live: the lane is x 34..206; past that are the gutters, and the return chute
const float LANE_L = 34.0f, LANE_R = 206.0f;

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
    app.phys.rollDecelFree = tune.pinSkid;   // fallen pins skid to a stop (bowl.pinSkid)
    app.phys.ballBallE = 0.80f;
  }

  void newGame(App &app) override {
    Physics &p = app.phys;
    for (int i = 0; i < p.nBalls; i++) p.balls[i].alive = false;
    p.nBalls = 0;
    nRolls = 0; frame = 0; rollInFrame = 0; gameDone = false;
    memset(rolls, 0, sizeof(rolls));
    for (int i = 0; i < 10; i++) { pinIdx[i] = -1; down[i] = true; }
    sweepT = -1; retBall = -1;
    setPins(app, true);
    serveBall(app);
    p.balls[mainBall].kind = BS_BOWL;
    app.message("STRIKE LANE", "B DROPS\nTHE BALL", 2600, 0);
  }

  void rules(App &app, float dt) override {
    Physics &p = app.phys;
    // the ball we hand out is always the bowling ball
    if (mainBall >= 0 && p.balls[mainBall].alive) p.balls[mainBall].kind = BS_BOWL;
    if (sweepT >= 0) { pinsetter(app, dt); return; }
    // pins: knocked when moved off their spot
    for (int i = 0; i < 10; i++) {
      Ball *pb = pin(p, i);
      if (!pb) continue;
      Ball &b = *pb;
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
      if (b.y < STRIKE_PIT_Y - 2) { killPin(p, i); continue; }   // into the pit
      // off the side of the lane: it drops into the gutter and runs off into the pit. It never
      // reaches the return chute, so it can't jam the ball's way back.
      if (b.x < LANE_L - 2 || b.x > LANE_R + 2) { killPin(p, i); app.sound(S_WOOD, 0.3f, 40); continue; }
      // the pin deck's front edge: a pin never slides back down the lane at the player
      if (b.y > DECK_FRONT) { b.y = DECK_FRONT; if (b.vy > 0) b.vy = -b.vy * 0.15f; b.vx *= 0.5f; }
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
    for (int i = 0; i < 10; i++) setLamp(STRIKE_L_PIN0 + i, pin(p, i) && !down[i] ? 230 : 0);
    for (int f = 0; f < 10; f++) setLamp(STRIKE_L_F0 + f, f < frame ? 200 : (f == frame ? (((app.now() / 300) & 1) ? 255 : 60) : 0));
    setLamp(STRIKE_L_DROP, dropPending ? (((app.now() / 250) & 1) ? 255 : 40) : 0);
  }

  void extra(App &app, FrameSnap &s) override {
    Physics &p = app.phys;
    for (int i = 0; i < 10; i++) {
      const Ball *pb = pin(p, i);
      if (!pb || s.nProps >= SNAP_PROPS) continue;
      const Ball &b = *pb;
      PropDraw &pr = s.props[s.nProps++];
      memset(&pr, 0, sizeof(pr));
      pr.type = PR_PIN;
      pr.a = down[i] ? 1 : 0;
      pr.x = b.x; pr.y = b.y; pr.h = 31.0f; pr.ang = fallAng[i];
      pr.z = down[i] ? 0 : liftZ;
    }
    machinery(s);
    snprintf(s.info, sizeof(s.info), "FRAME %d", frame < 10 ? frame + 1 : 10);
    if (gameDone) snprintf(s.info2, sizeof(s.info2), "FINAL");
    else snprintf(s.info2, sizeof(s.info2), "ROLL %d  %d UP", rollInFrame + 1, standing(p));
  }

 private:
  int pinIdx[10];
  bool down[10];
  float fallAng[10];
  uint8_t rolls[21];
  int nRolls = 0, frame = 0, rollInFrame = 0, standingAtStart = 10;
  bool gameDone = false;
  // pinsetter + ball return animation
  static constexpr float DECK_FRONT = 204.0f;   // front edge of the pin deck
  static constexpr float RET_X = 215.0f, RET_Y0 = 92.0f;
  float sweepT = -1, liftZ = 0, sweepY = 204, sweepZ = 40, setterZ = 70, retT = 0;
  int retBall = -1;
  bool pendingReset = false;

  // pin i's ball, or null if it's gone (or its slot now holds something else)
  Ball *pin(Physics &p, int i) {
    int bi = pinIdx[i];
    if (bi < 0) return nullptr;
    if (!p.balls[bi].alive || p.balls[bi].tag != pinTag(i)) { pinIdx[i] = -1; down[i] = true; return nullptr; }
    return &p.balls[bi];
  }
  const Ball *pin(const Physics &p, int i) const {
    int bi = pinIdx[i];
    return bi >= 0 && p.balls[bi].alive && p.balls[bi].tag == pinTag(i) ? &p.balls[bi] : nullptr;
  }
  void killPin(Physics &p, int i) {
    Ball *b = pin(p, i);
    if (b) b->alive = false;
    pinIdx[i] = -1; down[i] = true;
  }
  int standing(const Physics &p) const {
    int n = 0;
    for (int i = 0; i < 10; i++) if (pin(p, i) && !down[i]) n++;
    return n;
  }

  // all = a fresh rack of ten; otherwise the ones still standing go back on their spots
  void setPins(App &app, bool all) {
    Physics &p = app.phys;
    bool keep[10];
    for (int i = 0; i < 10; i++) {
      keep[i] = all || (pin(p, i) && !down[i]);
      killPin(p, i);                       // only ever our own pin: never the ball that shares a slot number
    }
    for (int i = 0; i < 10; i++) {
      if (!keep[i]) continue;
      int bi = p.addBall(STRIKE_PINS[i][0], STRIKE_PINS[i][1], PIN_R, false);
      if (bi < 0) continue;
      Ball &b = p.balls[bi];
      b.mass = tune.pinMass; b.tag = pinTag(i); b.sleeping = true;
      pinIdx[i] = bi;
      down[i] = false;
      fallAng[i] = 0;
    }
    standingAtStart = standing(p);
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
    int knocked = standingAtStart - standing(app.phys);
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
        if (standing(app.phys) == 0) title = "SPARE!";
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
        } else if (standing(app.phys) == 0) { title = "SPARE!"; resetAll = true; rollInFrame = 2; }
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
    // the pinsetter and the ball return run now, visibly (see pinsetter())
    pendingReset = resetAll;
    sweepT = 0; liftZ = 0; sweepY = DECK_FRONT; sweepZ = 40; setterZ = 70;
    serveAt = 0; dropPending = false;
    if (!gameDone) {
      retBall = app.phys.addBall(RET_X, RET_Y0, ballR, true);
      if (retBall >= 0) { Ball &b = app.phys.balls[retBall]; b.frozen = true; b.kind = BS_BOWL; b.z = b.r + 7; b.tag = RET_TAG; }
      retT = 0;
    }
  }

  // ---- the machine behind the pins, played out where you can see it ----
  // 0.0-0.5 the setter comes down over the deck, 0.5-0.9 it lifts the standing pins,
  // 0.9-1.2 the sweep bar drops, 1.2-1.9 it sweeps the fallen wood into the pit,
  // 1.9-2.2 the bar lifts, 2.2-2.7 the setter sets the pins back down (or a fresh rack).
  // Meanwhile the ball rides the return rail down the right side to the catch.
  void pinsetter(App &app, float dt) {
    Physics &p = app.phys;
    float t0 = sweepT;
    sweepT += dt;
    float t = sweepT;
    auto seg = [](float t, float a, float b) { return clampf((t - a) / (b - a), 0, 1); };
    auto ease = [](float u) { return u * u * (3 - 2 * u); };
    if (t < 0.5f) setterZ = 70 - 37 * ease(seg(t, 0, 0.5f));
    else if (t < 2.2f) setterZ = 33 + 22 * ease(seg(t, 0.5f, 0.9f));
    else setterZ = 55 - 22 * ease(seg(t, 2.2f, 2.7f));
    if (t >= 2.7f) setterZ = 33 + 37 * ease(seg(t, 2.7f, 3.0f));
    liftZ = setterZ - 33;
    if (t < 0.5f || t >= 2.7f) liftZ = 0;
    sweepZ = t < 0.9f ? 40 : (t < 1.2f ? 40 - 40 * ease(seg(t, 0.9f, 1.2f)) : (t < 1.9f ? 0 : 40 * ease(seg(t, 1.9f, 2.2f))));
    sweepY = t < 1.2f ? DECK_FRONT : (t < 1.9f ? DECK_FRONT - (DECK_FRONT - STRIKE_PIT_Y + 6) * ease(seg(t, 1.2f, 1.9f)) : STRIKE_PIT_Y - 6);
    if (t0 < 0.5f && t >= 0.5f) app.sound(S_KICKOUT, 0.4f);
    if (t0 < 1.2f && t >= 1.2f) app.sound(S_WOOD, 0.5f);
    if (t > 1.2f && t < 1.9f) {   // the bar drags the fallen pins (gutters too) into the pit
      for (int i = 0; i < 10; i++) {
        Ball *pb = pin(p, i);
        if (!pb || !down[i]) continue;
        Ball &b = *pb;
        if (b.y > sweepY - 7) { b.y = sweepY - 7; b.vx = 0; b.vy = 0; }
        if (b.y < STRIKE_PIT_Y - 2) killPin(p, i);
      }
    }
    // while the machine works, anything still sliding off the side drops into the gutter too
    for (int i = 0; i < 10; i++) {
      Ball *pb = pin(p, i);
      if (pb && (pb->x < LANE_L - 2 || pb->x > LANE_R + 2)) killPin(p, i);
    }
    if (t > 1.2f && t < 1.9f) {
      if (((int)(t * 20)) != ((int)(t0 * 20)) && ((int)(t * 20) % 3) == 0) app.sound(S_CLACK, 0.25f);
    }
    if (t0 < 2.2f && t >= 2.2f) { setPins(app, pendingReset); app.sound(S_METAL, 0.4f); }
    if (t0 < 2.7f && t >= 2.7f) app.sound(S_WOOD, 0.45f);
    // the ball return (only ever the ball: the slot must still hold it)
    if (retBall >= 0 && (!p.balls[retBall].alive || p.balls[retBall].tag != RET_TAG)) retBall = -1;
    if (retBall >= 0 && retT < 1) {
      retT = fminf(1.0f, retT + dt / 1.7f);
      Ball &b = p.balls[retBall];
      float u = retT < 0.85f ? sqr(retT / 0.85f) * 0.97f : 0.97f + 0.03f * sinf((retT - 0.85f) / 0.15f * 3.1416f * 0.5f);
      b.x = RET_X; b.y = RET_Y0 + (def->serveY - RET_Y0) * u;
      b.z = b.r + 7 * (1 - seg(retT, 0.85f, 1.0f));
      app.synth.setRoll(retT < 0.85f ? 300 + 900 * retT : 0, 0, 1);
      if (retT >= 1) { b.x = def->serveX; b.y = def->serveY; b.z = b.r; app.sound(S_WOOD, 0.6f); app.sound(S_CLACK, 0.4f, 30); }
    }
    if (t >= 3.0f) {
      sweepT = -1;
      if (gameDone) { app.score = (uint32_t)total(); app.gameOver(); return; }
      if (retBall >= 0 && p.balls[retBall].alive && p.balls[retBall].tag == RET_TAG) {
        mainBall = retBall; retBall = -1;
        Ball &b = p.balls[mainBall];
        b.x = def->serveX; b.y = def->serveY; b.z = b.r; b.frozen = true; b.tag = 0;
        dropPending = true;
      } else serveAt = app.now() + 10;
    }
  }

  void machinery(FrameSnap &s) {
    // the ball return rail, always there along the right side
    if (s.nProps + 3 >= SNAP_PROPS) return;
    PropDraw &rail = s.props[s.nProps++];
    memset(&rail, 0, sizeof(rail));
    rail.type = PR_BOX; rail.x = RET_X; rail.y = (RET_Y0 + 236) * 0.5f; rail.z = 2;
    rail.w = 9; rail.d = 236 - RET_Y0; rail.h = 3.5f;
    rail.col = rgb565(200, 204, 212); rail.col2 = rgb565(120, 124, 132);
    if (sweepT < 0) return;
    PropDraw &st = s.props[s.nProps++];
    memset(&st, 0, sizeof(st));
    st.type = PR_BOX; st.x = 120; st.y = 138; st.z = setterZ; st.w = 104; st.d = 84; st.h = 7;
    st.col = rgb565(70, 74, 82); st.col2 = rgb565(40, 42, 48);
    PropDraw &sw = s.props[s.nProps++];
    memset(&sw, 0, sizeof(sw));
    sw.type = PR_BOX; sw.x = 120; sw.y = sweepY; sw.z = sweepZ; sw.w = 168; sw.d = 5; sw.h = 14;
    sw.col = rgb565(196, 160, 40); sw.col2 = rgb565(120, 96, 20);
  }
};

}  // namespace

Table *makeStrikeTable() { return new StrikeTable(); }
