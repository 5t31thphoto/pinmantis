// ============================================================
//  TWENTY-ONE - blackjack through a pinball table.
//  * Spinner lane = HIT (one card per pass). Centre scoop = STAND.
//  * DOUBLE target (two cards): one card, then stand.
//  * SPLIT target (a pair): two hands, and a second ball joins (multiball).
//  * Right ramp: the ball drops into a roulette wheel. The BET lane picks
//    red or black; the real ball decides where it lands.
//  * Consecutive wins build a streak multiplier (x1..x5).
// ============================================================
#include <stdio.h>
#include <string.h>
#include "../engine/kit.h"
#include "../engine/plat.h"
#include "../gen/twentyone_table.h"

namespace {

const int WHEEL = 37;
const uint8_t ORDER[WHEEL] = {0, 32, 15, 19, 4, 21, 2, 25, 17, 34, 6, 27, 13, 36, 11, 30, 8, 23, 10, 5, 24, 16, 33, 1, 20, 14, 31, 9, 22, 18, 29, 7, 28, 12, 35, 3, 26};
bool isRed(int n) {
  static const uint8_t R[18] = {1, 3, 5, 7, 9, 12, 14, 16, 18, 19, 21, 23, 25, 27, 30, 32, 34, 36};
  for (int i = 0; i < 18; i++) if (R[i] == n) return true;
  return false;
}
const int WI = 176;            // wheel image size
const float WR = 86.0f;        // wheel radius (world px)

struct RouletteSnap {
  uint8_t active, phase, result, bet;   // bet: 0 red 1 black
  float wheelAng, ballAng, ballR, ballZ;
  float rot[9];
};

class TwentyOneTable : public TableKit {
 public:
  TwentyOneTable() : TableKit(&TWENTYONE_DEF) {}
  const char *name() const override { return "TWENTY-ONE"; }

  void setup(App &app) override {
    app.synth.setTable(TV_CARDROOM);
    look.nLights = 3;
    look.lights[0] = {v3(108, 150, 170), 1.0f, 0.88f, 0.7f, 1.0f};
    look.lights[1] = {v3(108, 300, 170), 1.0f, 0.85f, 0.7f, 0.75f};
    look.lights[2] = {v3(108, 440, 140), 1.0f, 0.6f, 0.5f, 0.45f};
    look.ambient = 0.17f;
    look.floorR = 0.30f; look.floorG = 0.02f; look.floorB = 0.04f;
    look.wallR = 0.08f; look.wallG = 0.06f; look.wallB = 0.05f;
    look.neonR = 0.0f; look.neonG = 0.95f; look.neonB = 0.0f;
    look.flipBody = rgb565(246, 236, 210);
    look.flipRubber = rgb565(20, 18, 18);
    look.flipEdge = rgb565(255, 255, 255);
    camCfg = CameraRig();
    camCfg.vpTop = DMD_H; camCfg.vpBot = SCR_H; camCfg.worldW = 240;
    camCfg.f = 266.0f; camCfg.dist = 314.0f; camCfg.elev = 0.62f;
    camCfg.cx = 160.0f; camCfg.cy = 114.0f;
    camCfg.minFy = 170.0f; camCfg.maxFy = 330.0f; camCfg.lookAhead = -16.0f;
    dmdR = 1.0f; dmdG = 0.45f; dmdB = 0.1f;
    buildWheel();
    (void)app;
  }

  void newGame(App &app) override {
    Physics &p = app.phys;
    for (int i = 0; i < p.nBalls; i++) p.balls[i].alive = false;
    p.nBalls = 0;
    rng.s ^= app.now() * 2654435761u + 21u;
    streak = 0; betBlack = 0; rl.active = 0; nextDealAt = 0;
    shuffle();
    deal(app);
    serveBall(app);
    app.message("TWENTY-ONE", "SPIN TO HIT\nSCOOP STANDS", 2600, 0);
  }

  // ---------- table events ----------
  void onSpin(App &app, int e, int spins) override {
    (void)e; (void)spins;
    app.addScore(100);
    if (phase != 0) return;
    hit(app);
  }
  void onScoop(App &app, int e, int ball) override {
    (void)e; (void)ball;
    if (phase != 0) { holdScoop(600); return; }
    holdScoop(1500);
    standHand(app);
  }
  void onElem(App &app, int e, int ball, float strength) override {
    (void)ball; (void)strength;
    if (e == TWENTYONE_E_BET) { betBlack ^= 1; app.sound(S_UI_MOVE, 0.7f); app.addScore(250); return; }
    if (e == TWENTYONE_E_B0 || e == TWENTYONE_E_B1) { app.addScore(100); return; }
    if (phase != 0) return;
    if (e == TWENTYONE_E_DOUBLE && pn[act] == 2 && !doubled[act]) {
      doubled[act] = true;
      addCard(pc[act], pn[act]);
      app.message("DOUBLE DOWN", "", 1100, 1);
      app.sound(S_JINGLE_SHORT, 0.8f);
      if (value(pc[act], pn[act]) > 21) bustHand(app); else standHand(app);
    } else if (e == TWENTYONE_E_SPLIT && canSplit()) {
      hands = 2;
      pc[1][0] = pc[0][1]; pn[1] = 1; pn[0] = 1;
      addCard(pc[0], pn[0]);
      addCard(pc[1], pn[1]);
      app.message("SPLIT", "TWO HANDS\nTWO BALLS", 1600, 2);
      app.sound(S_JINGLE_AWARD, 0.9f);
      addMultiball(app, def->laneX, def->plungerY - 40.0f, -60.0f, -1500.0f);
      ballSave(app, 8000);
    }
  }
  void onRamp(App &app, int e, int ball, bool made) override {
    (void)e;
    if (!made || rl.active) return;
    // the ball drops into the wheel
    Ball &b = app.phys.balls[ball];
    b.frozen = true; b.tag = -1;
    rlBall = ball;
    rl.active = 1; rl.phase = 0; rl.bet = (uint8_t)betBlack;
    rl.wheelAng = rng.range(0, 6.28f);
    rl.ballAng = rng.range(0, 6.28f);
    rl.ballR = 79.0f; rl.ballZ = 6.0f;
    wheelW = 2.3f; ballW = -10.5f - rng.range(0, 2.0f); dropV = 0; tPhase = 0;
    memcpy(rl.rot, b.rot, sizeof(rl.rot));
    app.message("ROULETTE", betBlack ? "BET BLACK" : "BET RED", 1800, 2);
    app.sound(S_METAL, 0.9f);
  }

  void rules(App &app, float dt) override {
    uint32_t now = app.now();
    if (rl.active) rouletteTick(app, dt);
    if (phase == 1 && now >= nextDealAt) deal(app);
    // lamps
    setLamp(TWENTYONE_L_RED, betBlack ? 0 : 255);
    setLamp(TWENTYONE_L_BLACK, betBlack ? 255 : 0);
    bool live = phase == 0;
    setLamp(TWENTYONE_L_HIT, live ? (((now / 260) & 1) ? 255 : 80) : 0);
    setLamp(TWENTYONE_L_STAND, live ? 200 : 0);
    setLamp(TWENTYONE_L_DOUBLE, live && pn[act] == 2 && !doubled[act] ? 220 : 0);
    setLamp(TWENTYONE_L_SPLIT, live && canSplit() ? (((now / 200) & 1) ? 255 : 60) : 0);
    setLamp(TWENTYONE_L_ROULETTE, rl.active ? 255 : 120);
    for (int k = 0; k < 5; k++) setLamp(TWENTYONE_L_WIN0 + k, k < streak ? 230 : 0);
  }

  void extra(App &app, FrameSnap &s) override {
    (void)app;
    // dealer's cards under the arch
    for (int i = 0; i < dn && s.nProps < SNAP_PROPS; i++) {
      PropDraw &pr = s.props[s.nProps++];
      memset(&pr, 0, sizeof(pr));
      pr.type = PR_CARD;
      pr.x = 76 - (dn - 1) * 9.0f + i * 18.0f; pr.y = 104; pr.w = 18; pr.h = 25; pr.ang = 0.35f;   // the dealer's side, left of the wheel
      pr.a = (uint8_t)(dc[i] % 13); pr.b = (uint8_t)(dc[i] / 13 % 4);
      pr.c = (i == 1 && phase == 0) ? 0 : 1;
      pr.col2 = rgb565(120, 10, 24);
    }
    // player's hand(s)
    for (int h = 0; h < hands; h++) {
      float base = hands == 1 ? 108.0f : (h == 0 ? 64.0f : 152.0f);
      for (int i = 0; i < pn[h] && s.nProps < SNAP_PROPS; i++) {
        PropDraw &pr = s.props[s.nProps++];
        memset(&pr, 0, sizeof(pr));
        pr.type = PR_CARD;
        pr.x = base - (pn[h] - 1) * 9.0f + i * 18.0f; pr.y = 262; pr.w = 18; pr.h = 25; pr.ang = 0.35f;
        pr.a = (uint8_t)(pc[h][i] % 13); pr.b = (uint8_t)(pc[h][i] / 13 % 4);
        pr.c = (uint8_t)(1 | (hands == 2 && h == act && phase == 0 ? 2 : 0));
      }
    }
    snprintf(s.info, sizeof(s.info), "YOU %d  DLR %d", value(pc[act], pn[act]) % 100, (phase == 0 ? value(dc, 1) : value(dc, dn)) % 100);
    // always say what the shots do right now
    if (rl.active) snprintf(s.info2, sizeof(s.info2), "ROULETTE %s", betBlack ? "BLACK" : "RED");
    else if (phase == 0 && hands == 2) snprintf(s.info2, sizeof(s.info2), "HAND %d  SPIN HIT", act + 1);
    else if (phase == 0) snprintf(s.info2, sizeof(s.info2), "SPIN HIT SCOOP STAND");
    else snprintf(s.info2, sizeof(s.info2), "DEALER PLAYS");
    // roulette state for the renderer
    RouletteSnap rs = rl;
    memcpy(s.blob, &rs, sizeof(rs));
  }

  // ---------- render thread: the roulette view ----------
  bool drawFull(Surface &sf, const FrameSnap &s) override {
    RouletteSnap rs;
    memcpy(&rs, s.blob, sizeof(rs));
    if (!rs.active || !wheelPx) return false;
    CameraRig cam;
    cam.vpTop = DMD_H; cam.vpBot = SCR_H;
    cam.f = 300; cam.dist = 250; cam.elev = 0.98f; cam.cx = 160; cam.cy = 136;
    cam.fx = 0; cam.fy = 6; cam.yaw = 0; cam.roll = 0;
    cam.build();
    float ca = cosf(-rs.wheelAng), sa = sinf(-rs.wheelAng);
    const V3 C = cam.C;
    const V3 step = cam.right * (1.0f / cam.f);
    int ya = sf.y0 > cam.vpTop ? sf.y0 : cam.vpTop, yb = sf.y0 + sf.h;
    uint16_t felt0 = rgb565(70, 6, 14), felt1 = rgb565(30, 2, 6);
    for (int y = ya; y < yb; y++) {
      uint16_t *row = sf.px + (y - sf.y0) * SCR_W;
      V3 d0 = cam.rayDir(0.5f, y + 0.5f);
      for (int x0 = 0; x0 < SCR_W; x0 += 16) {
        V3 da = d0 + step * (float)x0, db = d0 + step * (float)(x0 + 16);
        float ta = -C.z / da.z, tb = -C.z / db.z;
        float ax = C.x + ta * da.x, ay = C.y + ta * da.y, bx = C.x + tb * db.x, by = C.y + tb * db.y;
        // rotate the span ends into the wheel's frame (rotation is linear, so the span stays affine)
        float rax = ax * ca - ay * sa, ray = ax * sa + ay * ca, rbx = bx * ca - by * sa, rby = bx * sa + by * ca;
        int32_t fx = (int32_t)((rax + WI / 2) * 65536.0f), fy = (int32_t)((ray + WI / 2) * 65536.0f);
        int32_t sx = (int32_t)((rbx - rax) * 4096.0f), sy = (int32_t)((rby - ray) * 4096.0f);
        float wx = ax, wy = ay, swx = (bx - ax) / 16.0f, swy = (by - ay) / 16.0f;
        for (int x = x0; x < x0 + 16; x++) {
          int ix = fx >> 16, iy = fy >> 16;
          float r2 = wx * wx + wy * wy;
          if (r2 < WR * WR && (unsigned)ix < (unsigned)WI && (unsigned)iy < (unsigned)WI) row[x] = wheelPx[iy * WI + ix];
          else row[x] = blend565(felt0, felt1, (int)clampf((r2 - WR * WR) / 9000.0f * 256.0f, 0, 255));
          fx += sx; fy += sy; wx += swx; wy += swy;
        }
      }
    }
    // the ball
    BallDraw bd;
    memset(&bd, 0, sizeof(bd));
    bd.x = cosf(rs.ballAng) * rs.ballR; bd.y = sinf(rs.ballAng) * rs.ballR; bd.z = rs.ballZ; bd.r = 5.2f;
    memcpy(bd.rot, rs.rot, sizeof(bd.rot));
    bd.style = BS_CHROME; bd.fade = 255; bd.shrink = 255; bd.shadow = true;
    SceneLook L = look;
    L.nLights = 1;
    L.lights[0] = {v3(-40, -60, 220), 1.0f, 0.9f, 0.78f, 1.4f};
    L.floorR = 0.25f; L.floorG = 0.03f; L.floorB = 0.03f;
    drawBallShadow(sf, cam, bd, L);
    drawBall(sf, cam, bd, L);
    if (rs.phase >= 3) {
      char b[8];
      snprintf(b, sizeof(b), "%d", rs.result);
      uint16_t c = rs.result == 0 ? rgb565(0, 220, 60) : (isRed(rs.result) ? rgb565(230, 30, 40) : rgb565(240, 255, 255));
      gfx::roundRect(sf, 128, 48, 64, 44, 8, rgb565(18, 18, 18), 220);
      gfx::text(sf, F_BIG, 160, 50, b, c, 1);
    }
    return true;
  }

 private:
  uint8_t shoe[104];
  int shoeN = 0;
  uint8_t pc[2][10], dc[10];
  int pn[2] = {0, 0}, dn = 0, hands = 1, act = 0;
  bool doubled[2] = {false, false};
  int phase = 0;                // 0 playing, 1 showing the result
  uint32_t nextDealAt = 0;
  int streak = 0, betBlack = 0;
  int handResult[2];
  Rng rng;
  // roulette
  RouletteSnap rl;
  int rlBall = -1;
  float wheelW = 0, ballW = 0, dropV = 0, tPhase = 0;
  uint16_t *wheelPx = nullptr;

  void shuffle() {
    for (int i = 0; i < 104; i++) shoe[i] = (uint8_t)(i % 52);
    for (int i = 103; i > 0; i--) { int j = (int)(rng.next() % (uint32_t)(i + 1)); uint8_t t = shoe[i]; shoe[i] = shoe[j]; shoe[j] = t; }
    shoeN = 104;
  }
  // card encoding: rank = c % 13 (0 = '2' ... 12 = 'A'), suit = c / 13
  void addCard(uint8_t *h, int &n) { if (shoeN < 12) shuffle(); if (n < 10) h[n++] = shoe[--shoeN]; }
  static int value(const uint8_t *h, int n) {
    int v = 0, aces = 0;
    for (int i = 0; i < n; i++) {
      int r = h[i] % 13;
      if (r == 12) { v += 11; aces++; }
      else if (r >= 8) v += 10;
      else v += r + 2;
    }
    while (v > 21 && aces) { v -= 10; aces--; }
    return v;
  }
  bool canSplit() const { return hands == 1 && pn[0] == 2 && pc[0][0] % 13 == pc[0][1] % 13; }

  void deal(App &app) {
    phase = 0; hands = 1; act = 0; dn = 0;
    pn[0] = pn[1] = 0; doubled[0] = doubled[1] = false;
    addCard(pc[0], pn[0]); addCard(dc, dn); addCard(pc[0], pn[0]); addCard(dc, dn);
    app.sound(S_UI_MOVE, 0.7f); app.sound(S_UI_MOVE, 0.6f, 70);
    if (value(pc[0], 2) == 21) {
      bool push = value(dc, 2) == 21;
      handResult[0] = push ? 0 : 3;
      settle(app);
    }
  }
  void hit(App &app) {
    addCard(pc[act], pn[act]);
    app.sound(S_UI_MOVE, 0.8f);
    int v = value(pc[act], pn[act]);
    if (v > 21) bustHand(app);
    else if (v == 21) standHand(app);
  }
  void bustHand(App &app) {
    handResult[act] = -2;
    app.message("BUST", "", 1200, 1);
    app.sound(S_DRAIN, 0.5f);
    nextHand(app);
  }
  void standHand(App &app) { handResult[act] = 1; nextHand(app); }
  void nextHand(App &app) {
    if (act + 1 < hands) { act++; app.message("HAND 2", "", 1000, 0); return; }
    // dealer plays (only if some hand is still standing)
    bool any = false;
    for (int h = 0; h < hands; h++) if (handResult[h] == 1) any = true;
    if (any) while (value(dc, dn) < 17 && dn < 10) addCard(dc, dn);
    int d = value(dc, dn);
    for (int h = 0; h < hands; h++) {
      if (handResult[h] != 1) continue;
      int v = value(pc[h], pn[h]);
      handResult[h] = (d > 21 || v > d) ? 2 : (v == d ? 0 : -1);
    }
    settle(app);
  }
  void settle(App &app) {
    uint32_t won = 0;
    bool anyWin = false, anyLoss = false;
    int mult = streak < 1 ? 1 : streak;
    for (int h = 0; h < hands; h++) {
      uint32_t bet = 2000u * (doubled[h] ? 2u : 1u);
      if (handResult[h] == 3) { won += bet * 3 / 2 * mult; anyWin = true; }
      else if (handResult[h] == 2) { won += bet * mult; anyWin = true; }
      else if (handResult[h] < 0) anyLoss = true;
    }
    if (anyWin) { if (streak < 5) streak++; } else if (anyLoss) streak = 0;
    char l2[24];
    if (won) {
      app.addScore(won);
      snprintf(l2, sizeof(l2), "+%lu", (unsigned long)won);
      app.message(handResult[0] == 3 ? "BLACKJACK" : "YOU WIN", l2, 1800, handResult[0] == 3 ? 2 : 0);
      app.sound(handResult[0] == 3 ? S_JINGLE_BIG : S_JINGLE_AWARD, 0.9f, 100);
    } else if (!anyLoss) {
      app.message("PUSH", "", 1400, 0);
    } else {
      snprintf(l2, sizeof(l2), "DEALER %d", value(dc, dn));
      app.message("DEALER WINS", l2, 1600, 0);
    }
    phase = 1;
    nextDealAt = app.now() + 2200;
  }

  // ---------- roulette ----------
  void rouletteTick(App &app, float dt) {
    tPhase += dt;
    rl.wheelAng += wheelW * dt;
    wheelW *= (1.0f - 0.05f * dt);
    if (rl.phase == 0) {               // racing round the track
      rl.ballAng += ballW * dt;
      ballW *= (1.0f - 0.32f * dt);
      if (fabsf(ballW) < 4.2f) { rl.phase = 1; app.sound(S_METAL, 0.5f); }
    } else if (rl.phase == 1) {        // falling in, clipping the deflectors
      rl.ballAng += ballW * dt;
      dropV += 140.0f * dt;
      float pr = rl.ballR;
      rl.ballR -= dropV * dt;
      rl.ballZ = 3.0f + clampf((rl.ballR - 62) / 17.0f, 0, 1) * 3.0f;
      if ((pr > 51 && rl.ballR <= 51) || (pr > 47 && rl.ballR <= 47 && rng.f01() < 0.5f)) {
        ballW += rng.range(-3.0f, 3.0f);
        dropV = -dropV * 0.4f;
        app.sound(S_CLACK, 0.6f);
        app.rumble(0.3f);
      }
      if (rl.ballR < 62) { rl.ballR = 62; rl.phase = 2; tPhase = 0; app.sound(S_CLACK, 0.8f); }
    } else if (rl.phase == 2) {        // rattling between frets, then caught by the wheel
      float rel = ballW - wheelW;
      rel *= (1.0f - 5.0f * dt);
      ballW = wheelW + rel;
      rl.ballAng += ballW * dt;
      rl.ballZ = 2.5f;
      if (fabsf(rel) > 0.6f && rng.f01() < dt * 8.0f) app.sound(S_CLACK, 0.35f);
      if (tPhase > 1.6f) {
        float relA = fmodf(rl.ballAng - rl.wheelAng, 6.2831853f);
        if (relA < 0) relA += 6.2831853f;
        int idx = (int)(relA / (6.2831853f / WHEEL)) % WHEEL;
        rl.result = ORDER[idx];
        rl.phase = 3; tPhase = 0;
        pay(app);
      }
    } else {                           // showing the number, then back to the table
      ballW = wheelW;
      rl.ballAng += ballW * dt;
      if (tPhase > 2.0f) {
        rl.active = 0;
        if (rlBall >= 0 && app.phys.balls[rlBall].alive) {
          Ball &b = app.phys.balls[rlBall];
          b.frozen = false; b.tag = 0;
          b.x = 150; b.y = 98; b.z = b.r; b.vx = -200; b.vy = 380;   // out of the wheel, down toward the left wall
        }
        rlBall = -1;
      }
    }
  }
  void pay(App &app) {
    int n = rl.result;
    char l1[24];
    snprintf(l1, sizeof(l1), "%d %s", n, n == 0 ? "GREEN" : (isRed(n) ? "RED" : "BLACK"));
    if (n == 0) {
      app.addScore(100000);
      app.message(l1, "JACKPOT\n+100000", 2200, 2);
      app.sound(S_JINGLE_BIG, 1.0f); app.sound(S_KNOCKER, 1.0f, 200);
    } else if (isRed(n) == (rl.bet == 0)) {
      app.addScore(20000);
      app.message(l1, "WIN\n+20000", 2000, 2);
      app.sound(S_JINGLE_AWARD, 0.9f);
    } else {
      app.message(l1, "NO WIN", 1600, 0);
    }
  }

  void buildWheel() {
    if (wheelPx) return;
    wheelPx = (uint16_t *)plat::bigAlloc(WI * WI * 2);
    if (!wheelPx) return;
    const float c = WI / 2.0f, sect = 6.2831853f / WHEEL;
    for (int y = 0; y < WI; y++)
      for (int x = 0; x < WI; x++) {
        float dx = x + 0.5f - c, dy = y + 0.5f - c;
        float r = sqrtf(dx * dx + dy * dy), a = atan2f(dy, dx);
        if (a < 0) a += 6.2831853f;
        float lit = 0.78f + 0.22f * cosf(a - 3.9f);   // light from the upper left
        float R = 0, G = 0, B = 0;
        if (r > 83) { R = 0.20f; G = 0.08f; B = 0.04f; lit *= 0.7f + 0.3f * (r - 83) / 3.0f; }
        else if (r > 73) {            // polished ball track
          float k = (r - 73) / 10.0f;
          R = 0.42f; G = 0.20f; B = 0.10f;
          float grain = 0.92f + 0.08f * sinf(a * 90.0f + r * 0.7f);
          R *= grain; G *= grain; B *= grain;
          float spec = expf(-sqr((k - 0.55f) / 0.18f)) * 0.35f * (0.6f + 0.4f * cosf(a - 3.9f));
          R += spec; G += spec; B += spec;
        } else if (r > 70) { R = 0.12f; G = 0.06f; B = 0.03f; }
        else if (r > 54) {            // numbered pockets
          int s = (int)(a / sect) % WHEEL;
          int n = ORDER[s];
          float fa = fmodf(a, sect) / sect;
          if (n == 0) { R = 0.02f; G = 0.45f; B = 0.14f; }
          else if (isRed(n)) { R = 0.62f; G = 0.04f; B = 0.05f; }
          else { R = 0.05f; G = 0.05f; B = 0.06f; }
          float depth = 0.65f + 0.35f * (r - 54) / 16.0f;
          R *= depth; G *= depth; B *= depth;
          if (fa < 0.07f || fa > 0.93f) { R = G = B = 0.8f; }   // frets
          if (r > 66 && fa > 0.25f && fa < 0.75f) { R = G = B = 0.85f; } // number plate
        } else if (r > 40) {          // cone with deflector diamonds
          R = 0.30f; G = 0.14f; B = 0.07f;
          float da = fmodf(a + 0.2f, 0.785f) - 0.39f;
          if (fabsf(r - 48) + fabsf(da) * 30 < 3.0f) { R = 0.85f; G = 0.68f; B = 0.30f; }
          lit *= 0.8f + 0.2f * (54 - r) / 14.0f;
        } else {                      // turret
          float k = r / 40.0f;
          R = G = B = 0.75f - 0.35f * k;
          B += 0.04f;
          if (r < 26 && (fabsf(dx) < 2.2f || fabsf(dy) < 2.2f)) { R = 0.9f; G = 0.75f; B = 0.4f; }
        }
        wheelPx[y * WI + x] = rgbf(clampf(R * lit, 0, 1), clampf(G * lit, 0, 1), clampf(B * lit, 0, 1));
      }
  }
};

}  // namespace

Table *makeTwentyOneTable() { return new TwentyOneTable(); }
