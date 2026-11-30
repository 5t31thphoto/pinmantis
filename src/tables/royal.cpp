// ============================================================
//  ROYAL DRAW - video poker through a pinball table.
//  * A hand is always dealt across the five card targets.
//  * Hit a card target to hold it (green lamp), hit it again to release.
//  * Shoot the DRAW scoop: unheld cards are replaced and the hand pays.
//  * Top lanes raise the bet (x1..x5). Spinner and bumpers score.
//  * Four of a kind / straight flush: 2-ball multiball.
//    Royal flush: 3-ball multiball + jackpot.
// ============================================================
#include <stdio.h>
#include <string.h>
#include "../engine/kit.h"
#include "../gen/royal_table.h"

namespace {

// the cards sit on the measured cross-shot lines (tools/tables/royal.py), each facing the
// flipper that shoots it: three on the right for the left flipper, two on the left for the right
const float CARD_X[5] = {64, 66, 150, 168, 178};
const float CARD_Y[5] = {228, 168, 140, 184, 232};
const float CARD_FX[5] = {120, 120, 96, 96, 96};

class RoyalTable : public TableKit {
 public:
  RoyalTable() : TableKit(&ROYAL_DEF) {}
  const char *name() const override { return "ROYAL DRAW"; }

  void setup(App &app) override {
    app.synth.setTable(TV_CASINO);
    look.nLights = 3;
    look.lights[0] = {v3(108, 150, 170), 1.0f, 0.88f, 0.7f, 1.0f};
    look.lights[1] = {v3(108, 300, 170), 1.0f, 0.85f, 0.7f, 0.75f};
    look.lights[2] = {v3(108, 440, 140), 0.9f, 0.5f, 1.0f, 0.45f};
    look.ambient = 0.17f;
    look.floorR = 0.22f; look.floorG = 0.0f; look.floorB = 0.24f;
    look.skyR = 1.0f; look.skyG = 0.85f; look.skyB = 0.75f;
    look.wallR = 0.07f; look.wallG = 0.055f; look.wallB = 0.065f;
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
    (void)app;
  }

  void newGame(App &app) override {
    Physics &p = app.phys;
    for (int i = 0; i < p.nBalls; i++) p.balls[i].alive = false;
    p.nBalls = 0;
    rng.s ^= app.now() * 2654435761u + 77u;
    bet = 1; lanes = 0; dealAt = 0; showResultUntil = 0;
    shuffle();
    deal();
    serveBall(app);
    app.message("ROYAL DRAW", "HIT CARDS\nTO HOLD", 2600, 0);
  }

  void onElem(App &app, int e, int ball, float strength) override {
    (void)ball; (void)strength;
    if (e >= ROYAL_E_CARD0 && e <= ROYAL_E_CARD0 + 4) {
      int i = e - ROYAL_E_CARD0;
      if (dealAt) return;   // between hands
      held[i] = !held[i];
      app.addScore(100);
      app.sound(held[i] ? S_UI_OK : S_UI_MOVE, 0.8f);
      flashLamp(ROYAL_L_HOLD0 + i, 30);
      return;
    }
    if (e == ROYAL_E_B0 || e == ROYAL_E_B1 || e == ROYAL_E_B2) { app.addScore(100 * bet); return; }
    for (int k = 0; k < 3; k++) {
      if (e == ROYAL_E_LANE0 + k) {
        lanes |= 1 << k;
        app.addScore(500);
        if (lanes == 7) {
          lanes = 0;
          if (bet < 5) bet++;
          char b[24];
          snprintf(b, sizeof(b), "BET x%d", bet);
          app.message("BET UP", b, 1600, 2);
          app.sound(S_JINGLE_AWARD, 0.8f);
          for (int j = 0; j < 3; j++) flashLamp(ROYAL_L_LANE0 + j, 60);
        }
      }
    }
  }

  void onSpin(App &app, int e, int spins) override { (void)e; app.addScore(50u * (uint32_t)spins); }

  void onScoop(App &app, int e, int ball) override {
    (void)e; (void)ball;
    if (dealAt) { holdScoop(700); return; }
    holdScoop(1600);
    draw(app);
  }

  // flipper buttons swap lane lamps (classic lane change)
  void rules(App &app, float dt) override {
    (void)dt;
    uint32_t now = app.now();
    if (dealAt && now >= dealAt) { dealAt = 0; deal(); app.sound(S_UI_MOVE, 0.7f); app.sound(S_UI_MOVE, 0.6f, 60); }
    for (int i = 0; i < 5; i++) setLamp(ROYAL_L_HOLD0 + i, held[i] ? 255 : 0);
    for (int k = 0; k < 3; k++) setLamp(ROYAL_L_LANE0 + k, (lanes >> k) & 1 ? 255 : 0);
    for (int k = 0; k < 5; k++) setLamp(ROYAL_L_BET0 + k, k < bet ? 230 : 0);
    setLamp(ROYAL_L_DRAW, dealAt ? 0 : (((now / 300) & 1) ? 255 : 60));
    setLamp(ROYAL_L_SPIN, 120);
    setLamp(ROYAL_L_ROYAL, royalGlow ? 255 : 0);
    if (royalGlow) royalGlow--;
  }

  void extra(App &app, FrameSnap &s) override {
    (void)app;
    for (int i = 0; i < 5 && s.nProps < SNAP_PROPS; i++) {
      PropDraw &pr = s.props[s.nProps++];
      memset(&pr, 0, sizeof(pr));
      pr.type = PR_CARD;
      float a = atan2f(398 - CARD_Y[i], CARD_FX[i] - CARD_X[i]);
      pr.x = CARD_X[i] - cosf(a) * 6; pr.y = CARD_Y[i] - sinf(a) * 6; pr.z = 0;
      pr.w = 23; pr.h = 32; pr.ang = 0.32f;   // big, readable cards: the hand is the table
      pr.a = (uint8_t)(hand[i] >> 2); pr.b = (uint8_t)(hand[i] & 3);
      pr.c = (uint8_t)((dealAt ? 0 : 1) | (held[i] ? 2 : 0));
      pr.col2 = rgb565(93, 0, 93);
    }
    int m = payout();
    snprintf(s.info, sizeof(s.info), "%s", m ? handName(m) : "NO PAIR");
    snprintf(s.info2, sizeof(s.info2), "BET x%d", bet);
  }

 private:
  uint8_t deckC[52];
  int deckN = 0;
  uint8_t hand[5];
  bool held[5];
  int bet = 1;
  uint8_t lanes = 0;
  uint32_t dealAt = 0, showResultUntil = 0;
  uint16_t royalGlow = 0;
  Rng rng;

  void shuffle() {
    for (int i = 0; i < 52; i++) deckC[i] = (uint8_t)i;
    for (int i = 51; i > 0; i--) { int j = (int)(rng.next() % (uint32_t)(i + 1)); uint8_t t = deckC[i]; deckC[i] = deckC[j]; deckC[j] = t; }
    deckN = 52;
  }
  uint8_t card() { if (deckN < 6) shuffle(); return deckC[--deckN]; }
  void deal() { shuffle(); for (int i = 0; i < 5; i++) { hand[i] = card(); held[i] = false; } }

  int payout() const {
    int cnt[13] = {0}, sc[4] = {0};
    for (int i = 0; i < 5; i++) { cnt[hand[i] >> 2]++; sc[hand[i] & 3]++; }
    bool flush = false;
    for (int s = 0; s < 4; s++) if (sc[s] == 5) flush = true;
    int mask = 0;
    for (int r = 0; r < 13; r++) if (cnt[r]) mask |= 1 << r;
    bool straight = false;
    for (int r = 0; r <= 8; r++) if ((mask & (0x1F << r)) == (0x1F << r)) straight = true;
    bool wheel = (mask & 0x100F) == 0x100F;
    if (wheel) straight = true;
    int pairs = 0, trips = 0, quads = 0, hiPair = 0;
    for (int r = 0; r < 13; r++) {
      if (cnt[r] == 2) { pairs++; if (r >= 9) hiPair = 1; }
      if (cnt[r] == 3) trips++;
      if (cnt[r] == 4) quads++;
    }
    if (straight && flush) return (!wheel && (mask & 0x1F00) == 0x1F00) ? 250 : 50;
    if (quads) return 25;
    if (trips && pairs) return 9;
    if (flush) return 6;
    if (straight) return 4;
    if (trips) return 3;
    if (pairs == 2) return 2;
    if (pairs == 1 && hiPair) return 1;
    return 0;
  }
  static const char *handName(int m) {
    switch (m) {
      case 250: return "ROYAL FLUSH";
      case 50: return "STRAIGHT FLUSH";
      case 25: return "FOUR OF A KIND";
      case 9: return "FULL HOUSE";
      case 6: return "FLUSH";
      case 4: return "STRAIGHT";
      case 3: return "THREE OF A KIND";
      case 2: return "TWO PAIR";
      case 1: return "JACKS OR BETTER";
      default: return "NO WIN";
    }
  }

  void draw(App &app) {
    for (int i = 0; i < 5; i++) if (!held[i]) hand[i] = card();
    int m = payout();
    uint32_t pts = (uint32_t)m * 1000u * (uint32_t)bet;
    char l2[24];
    if (m) {
      app.addScore(pts);
      snprintf(l2, sizeof(l2), "+%lu", (unsigned long)pts);
      app.message(handName(m), l2, 2200, m >= 9 ? 2 : 0);
      app.sound(m >= 25 ? S_JINGLE_BIG : (m >= 3 ? S_JINGLE_AWARD : S_JINGLE_SHORT), 0.9f, 120);
    } else {
      app.message("NO WIN", "DEALING", 1400, 0);
    }
    for (int i = 0; i < 5; i++) held[i] = false;
    if (m >= 25) {
      int extra = m == 250 ? 2 : 1;
      for (int k = 0; k < extra; k++) addMultiball(app, def->laneX, def->plungerY - 40.0f - k * 14.0f, -60.0f, -1500.0f - k * 80.0f);
      app.sound(S_KNOCKER, 1.0f, 300);
      ballSave(app, 9000);
      if (m == 250) { app.addScore(250000u * (uint32_t)bet); royalGlow = 400; }
    }
    dealAt = app.now() + 1700;   // show the result, then deal face down -> up
  }
};

}  // namespace

Table *makeRoyalTable() { return new RoyalTable(); }
