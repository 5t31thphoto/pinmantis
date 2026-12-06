// ============================================================
//  BACK NINE - endless minigolf through a pinball machine.
//  * Every hole is a newly generated course (one of eight layouts, varied).
//  * The plunger is the tee shot (1 stroke). Every deliberate flipper hit is a
//    stroke: the flipper has to be swinging and actually strike the ball, and
//    only once per swing, so cradling and settling bounces never count.
//  * Water costs a stroke and re-tees the ball. Sand drags. Hills bend putts.
//  * You get 3 balls per hole (the drain between the flippers takes one); the
//    count resets on every hole. Rounds of 18, forever.
// ============================================================
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../engine/proc.h"
#include "../gen/backnine_table.h"
#include "../gen/tiles.h"

extern int forceVariant;   // PC harness: 77 = putt test

namespace {

#ifdef PINHOST
float getenv_f(const char *k, float d) { const char *v = getenv(k); return v ? (float)atof(v) : d; }
#else
inline float getenv_f(const char *, float d) { return d; }
#endif

enum Layout { L_OPEN = 0, L_ISLAND, L_CROWN, L_WINDMILL, L_PORTAL, L_GARDEN, L_GATE, L_SLALOM, L_BANK, L_COUNT };
const char *LNAME[L_COUNT] = {"OPEN GREEN", "ISLAND GREEN", "THE CROWN", "WINDMILL", "PORTAL", "ROCK GARDEN", "THE GATE", "SLALOM", "BANK SHOT"};

// Course rules (every generated hole obeys them; tools/host audits them with real shots):
//  1. Nothing is fixed to the side rails and nothing spans the table: every obstacle stands
//     free with at least 18 px (a ball and a half) of open green all round it.
//  2. Nothing is flat: bars lean at least 25 degrees, so a ball that lands on one rolls off.
//  3. The cup keeps a clear apron; only a deliberate gate of two posts may stand in front of it,
//     and its opening is wider than the ball.
//  4. The lower green (the ball's way home to the flippers) stays empty.
//  5. There is always a real line from the flippers into the cup: straight, through the
//     windmill or a gate, or banked off a side rail. Holes that fail are re-drawn.
//  6. Hills are gentle enough that the table's slope always wins: no hollow can hold a ball.
//     Water only costs a stroke; sand slows the ball but never stops it.
class BackNineTable : public ProcTable {
 public:
  BackNineTable() : ProcTable(&BACKNINE_DEF, BACKNINE_FLOOR) {}
  const char *name() const override { return "BACK NINE"; }

  void setup(App &app) override {
    app.synth.setTable(TV_GREEN);
    look.nLights = 2;
    look.lights[0] = {v3(60, 120, 220), 1.0f, 0.97f, 0.9f, 1.2f};
    look.lights[1] = {v3(108, 380, 160), 1.0f, 0.95f, 0.85f, 0.7f};
    look.ambient = 0.22f;
    look.floorR = 0.12f; look.floorG = 0.24f; look.floorB = 0.10f;
    look.skyR = 0.7f; look.skyG = 0.8f; look.skyB = 0.95f;
    look.wallR = 0.22f; look.wallG = 0.15f; look.wallB = 0.09f;
    look.neonR = 0.0f; look.neonG = 0.95f; look.neonB = 0.0f;
    look.flipBody = rgb565(250, 250, 246);
    look.flipRubber = rgb565(30, 110, 40);
    look.flipEdge = rgb565(255, 255, 255);
    camCfg = CameraRig();
    camCfg.vpTop = DMD_H; camCfg.vpBot = SCR_H; camCfg.worldW = 240;
    camCfg.f = 266.0f; camCfg.dist = 314.0f; camCfg.elev = 0.62f;
    camCfg.cx = 160.0f; camCfg.cy = 114.0f;
    camCfg.minFy = 170.0f; camCfg.maxFy = 330.0f; camCfg.lookAhead = -16.0f;
    dmdR = 1.0f; dmdG = 0.9f; dmdB = 0.55f;
    // carpet: a putt slows hard and dies, the slope brings a miss home slowly
    app.phys.rollDecel = getenv_f("GDEC", tune.golfRollDecel);
    sandFric = tune.golfSand; roughFric = tune.golfRough;
    minLean = tune.golfMinLean;               // bars lean 40 degrees or more on carpet
    // the flippers are putters here: a softer, slower swing, so where the ball sits on the
    // flipper and how long you hold it decide the power (a tap near the pivot is a putt)
    app.phys.flipAccUp = getenv_f("FACC", tune.golfPutAcc);
    app.phys.flipMaxUp = getenv_f("FMAX", tune.golfPutMax);
  }

  void newGame(App &app) override {
    Physics &p = app.phys;
    for (int i = 0; i < p.nBalls; i++) p.balls[i].alive = false;
    p.nBalls = 0;
    rng.s ^= app.now() * 2654435761u + 91u;
    round = 1; hole = 0; totalStrokes = 0; totalPar = 0;
    planRound();
#ifdef PINHOST
    if (forceVariant == 88) { audit(app); exit(0); }
#endif
    nextHole(app);
  }

  // B dropped the ball onto the tee (the flippers): the next flip is the drive
  void onLaunch(App &app) override { app.message("ON THE TEE", "FLIP TO\nDRIVE", 1400, 0); }

  void onFlipperHit(App &app, int ball, int flipper, float imp, bool active) override {
    (void)ball; (void)flipper;
    // a stroke: a swinging flipper that really struck the ball, once per swing
    if (!active || imp < 90.0f) return;
    uint32_t now = app.now();
    if (now - lastStroke < 350) return;
    lastStroke = now;
    strokes++;
    if (strokes == 1) { app.message("DRIVE", "", 900, 0); app.sound(S_FLIP_HIT, 1.0f); }
  }

  void rules(App &app, float dt) override {
    Physics &p = app.phys;
    uint32_t now = app.now();
    if (windmill) {
      bladeAng += 2.1f * dt;
      // a blade pointing down blocks the gap under the windmill
      bool block = false;
      for (int k = 0; k < 4; k++) {
        float a = fmodf(bladeAng + k * 1.5707963f, 6.2831853f);
        if (fabsf(a - 4.712389f) < 0.42f) block = true;
      }
      Collider &c = p.coll[gateColl];
      if (block) c.flags &= (uint8_t)~F_DISABLED; else c.flags |= F_DISABLED;
    }
    for (int i = 0; i < p.nBalls; i++) {
      Ball &b = p.balls[i];
      if (!b.alive || b.frozen || !b.gravity) continue;
      b.kind = BS_GOLF;
      if (forceVariant == 77 && !puttTest && app.now() > 3000) {   // harness: a gentle putt at the cup
        puttTest = true; b.x = cupX; b.y = cupY + 10; b.vx = 0; b.vy = -110;
      }
      float sp = sqrtf(b.vx * b.vx + b.vy * b.vy);
      // the cup
      float dc = sqrtf(sqr(b.x - cupX) + sqr(b.y - cupY));
      if (dc < 9.6f && !sunkAt) {
        if (cupCatch(dc, sp)) { sink(app, i); continue; }
        // only a ball that is really flying lips out: once per pass, deflected and slowed,
        // never pushed faster
        if (now >= lipUntil) {
          lipUntil = now + 250;
          float ang = ((b.x - cupX) * b.vy - (b.y - cupY) * b.vx) > 0 ? 0.35f : -0.35f;
          float c = cosf(ang), sn = sinf(ang);
          float nvx = (b.vx * c - b.vy * sn) * 0.8f, nvy = (b.vx * sn + b.vy * c) * 0.8f;
          b.vx = nvx; b.vy = nvy;
          app.sound(S_METAL, 0.4f);
        }
      }
      // water: one stroke, back to the tee
      if (kindAt(b.x, b.y) == AK_WATER && b.y < PROC_Y1 && sp < 700.0f) {
        b.alive = false;
        if (i == mainBall) mainBall = -1;
        strokes++;
        app.message("SPLASH", "+1 STROKE", 1400, 1);
        app.sound(S_DRAIN, 0.5f);
        app.sound(S_CUSHION, 0.6f, 40);
        serveAt = now + 900;
      }
      // portals
      if (layout == L_PORTAL && now > portalCool) {
        if (b.vy < 0 && sqr(b.x - pAx) + sqr(b.y - pAy) < 36) {   // shot up into it, not rolled over
          float s2 = fmaxf(sp, 160.0f);
          b.x = pBx; b.y = pBy + 8; b.vx = 0; b.vy = s2 * 0.6f;
          portalCool = now + 700;
          app.sound(S_JINGLE_SHORT, 0.6f);
          app.shake(0, 0.6f);
        }
      }
    }
    if (sunkAt && now >= sunkAt) { sunkAt = 0; puttTest = false; nextHole(app); }
    for (int k = 0; k < 9; k++) setLamp(BACKNINE_L_HOLE0 + k, ((hole - 1) % 9) >= k ? 200 : 0);
    setLamp(BACKNINE_L_TEE, dropPending ? (((now / 250) & 1) ? 255 : 40) : 0);
    setLamp(BACKNINE_L_PAR, strokes < par ? 255 : (strokes == par ? 120 : 0));
  }

  void extra(App &app, FrameSnap &s) override {
    (void)app;
    // the flag
    if (s.nProps + 2 < SNAP_PROPS && !sunkAt) {
      PropDraw &pole = s.props[s.nProps++];
      memset(&pole, 0, sizeof(pole));
      pole.type = PR_POST; pole.x = cupX + 0.8f; pole.y = cupY - 6.5f; pole.w = 0.55f; pole.h = 30;   // at the back of the cup, out of the ball's way
      pole.col = rgb565(236, 236, 230); pole.col2 = rgb565(236, 236, 230);
      PropDraw &flag = s.props[s.nProps++];
      memset(&flag, 0, sizeof(flag));
      flag.type = PR_BOX; flag.x = cupX + 5.5f; flag.y = cupY - 6.5f; flag.z = 22; flag.w = 9; flag.d = 0.8f; flag.h = 7;
      flag.col = rgb565(210, 30, 36); flag.col2 = rgb565(150, 20, 26);
    }
    if (windmill && s.nProps < SNAP_PROPS) {
      PropDraw &bl = s.props[s.nProps++];
      memset(&bl, 0, sizeof(bl));
      bl.type = PR_BLADES; bl.x = millX; bl.y = millY - 6; bl.z = 22; bl.w = 20; bl.ang = bladeAng;
      bl.col = rgb565(236, 228, 210); bl.col2 = rgb565(120, 74, 40);
    }
    if (layout == L_PORTAL && s.nProps + 2 < SNAP_PROPS) {
      for (int k = 0; k < 2; k++) {
        PropDraw &r = s.props[s.nProps++];
        memset(&r, 0, sizeof(r));
        r.type = PR_RING; r.x = k ? pBx : pAx; r.y = k ? pBy : pAy; r.w = 7;
        r.h = 0.6f + 0.4f * sinf(app.now() * 0.006f + k);
        r.col = k ? rgb565(255, 120, 255) : rgb565(80, 200, 255);
      }
    }
    snprintf(s.info, sizeof(s.info), "HOLE %d  PAR %d", hole, par);
    int tot = totalStrokes - totalPar;
    snprintf(s.info2, sizeof(s.info2), "STROKE %d  %s%d", strokes, tot > 0 ? "+" : (tot == 0 ? "E" : ""), tot == 0 ? 0 : tot);
    if (tot == 0) snprintf(s.info2, sizeof(s.info2), "STROKE %d  EVEN", strokes);
  }

 private:
  int round = 1, hole = 0, par = 3, strokes = 0, totalStrokes = 0, totalPar = 0;
  int layout = 0;
  bool millHole[18];
  bool windmill = false;
  float cupX = 100, cupY = 100, millX = 108, millY = 170, bladeAng = 0;
  uint32_t lipUntil = 0;
  float pAx = 0, pAy = 0, pBx = 0, pBy = 0;
  int gateColl = -1;

  uint32_t sunkAt = 0, lastStroke = 0, portalCool = 0;
  int lastDirect = 0, lastBank = 0;
  bool puttTest = false;
  Rng rng;

  void planRound() {
    memset(millHole, 0, sizeof(millHole));
    int n = 1 + (int)(rng.next() % 2);                 // one or two windmills per round
    for (int k = 0; k < n; k++) millHole[2 + (rng.next() % 15)] = true;
  }

  void sink(App &app, int bi) {
    Ball &b = app.phys.balls[bi];
    b.alive = false;
    if (bi == mainBall) mainBall = -1;
    totalStrokes += strokes; totalPar += par;
    int d = strokes - par;
    const char *nm = strokes == 1 ? "HOLE IN ONE" : (d <= -2 ? "EAGLE" : (d == -1 ? "BIRDIE" : (d == 0 ? "PAR" : (d == 1 ? "BOGEY" : (d == 2 ? "DOUBLE BOGEY" : "IN THE CUP")))));
    uint32_t pts = (uint32_t)(par + 3 - strokes > 0 ? par + 3 - strokes : 0) * 1000u + (strokes == 1 ? 20000u : 0u);
    app.addScore(pts);
    char l2[24];
    snprintf(l2, sizeof(l2), "%d STROKE%s\n+%lu", strokes, strokes == 1 ? "" : "S", (unsigned long)pts);
    app.message(nm, l2, 2400, d < 0 ? 2 : 0);
    app.sound(S_POCKET, 0.9f);
    app.sound(d < 0 ? S_JINGLE_BIG : S_JINGLE_AWARD, 0.9f, 300);
    if (strokes == 1) app.sound(S_KNOCKER, 1.0f, 500);
    sunkAt = app.now() + 2600;
  }

  void nextHole(App &app) {
    hole++;
    if (hole > 18) {
      char l2[24];
      int tot = totalStrokes - totalPar;
      snprintf(l2, sizeof(l2), "ROUND %d  %+d", round, tot);
      app.message("ROUND COMPLETE", l2, 2600, 2);
      round++; hole = 1; totalStrokes = 0; totalPar = 0;
      planRound();
    }
    strokes = 0;
    app.ball = 1;            // three balls on every hole
    Physics &p = app.phys;
    for (int i = 0; i < p.nBalls; i++) if (p.balls[i].gravity) p.balls[i].alive = false;
    mainBall = -1;
    build(app);
    serveBall(app);
    char l1[24], l2[24];
    snprintf(l1, sizeof(l1), "HOLE %d", hole);
    snprintf(l2, sizeof(l2), "PAR %d\n%s", par, LNAME[layout]);
    if (hole > 1 || round > 1) app.message(l1, l2, 2200, 0);
    else app.message("BACK NINE", "B TO\nTEE UP", 2600, 0);
  }


#ifdef PINHOST
  // ---- PC harness: generate many holes and play them with real physics ----
  // trap test: balls dropped all over the course must come home or finish
  // shot test: real flipper shots (every contact point, incoming speed, tap length)
  enum { R_HOME = 0, R_CUP, R_WATER, R_STUCK };
  int simBall(App &app, float x, float y, float vx, float vy, int flipper, float hold, float maxT) {
    Physics &p = app.phys;
    for (int i = 0; i < p.nBalls; i++) p.balls[i].alive = false;
    p.nBalls = 0;
    for (int f = 0; f < p.nFlip; f++) { p.flip[f].ang = p.flip[f].rest; p.flip[f].omega = 0; p.flip[f].pressed = false; }
    int bi = p.addBall(x, y, ballR, true);
    Ball &b = p.balls[bi];
    b.vx = vx; b.vy = vy;
    const float DT = 1.0f / 600.0f;
    float t = 0, ang = bladeAng;
    uint32_t cool = 0;
    for (int n = 0; t < maxT; n++, t += DT) {
      if (flipper >= 0) p.flip[flipper].pressed = t < hold;
      if (windmill) {
        ang += 2.1f * DT;
        bool block = false;
        for (int k = 0; k < 4; k++) { float a = fmodf(ang + k * 1.5707963f, 6.2831853f); if (fabsf(a - 4.712389f) < 0.42f) block = true; }
        Collider &c = p.coll[gateColl];
        if (block) c.flags &= (uint8_t)~F_DISABLED; else c.flags |= F_DISABLED;
      }
      p.nEvents = 0;
      p.step(DT);
      if (!b.alive) return R_HOME;
      float sp = sqrtf(b.vx * b.vx + b.vy * b.vy);
      if (cupCatch(sqrtf(sqr(b.x - cupX) + sqr(b.y - cupY)), sp)) return R_CUP;
      if (b.y < PROC_Y1 && kindAt(b.x, b.y) == AK_WATER && sp < 700.0f) return R_WATER;
      if (layout == L_PORTAL && n > (int)cool && b.vy < 0 && sqr(b.x - pAx) + sqr(b.y - pAy) < 36) {
        float s2 = fmaxf(sp, 160.0f);
        b.x = pBx; b.y = pBy + 8; b.vx = 0; b.vy = s2 * 0.6f; cool = n + 420;
      }
      if (b.y > 445 || (t > 0.4f && b.y > 385 && flipper < 0)) return R_HOME;
      if (flipper >= 0 && t > 0.5f && b.y > 392 && b.vy > 0) return R_HOME;
    }
    return R_STUCK;
  }

  void audit(App &app) {
    int N = getenv("HOLES") ? atoi(getenv("HOLES")) : 200;
    int trapsTot = 0, noSol = 0, perLayout[L_COUNT] = {0}, solLayout[L_COUNT] = {0};
    long solTot = 0;
    int h0 = getenv("H0") ? atoi(getenv("H0")) : 0;
    for (int h = h0; h < h0 + N; h++) {
      hole = 1 + h % 18;
      millHole[hole - 1] = (h % 9) == 4;
      build(app);
      if (gateColl < 0) windmill = false;
      perLayout[layout]++;
      // traps
      int traps = 0;
      Rng tr; tr.s = 1234567u + h;
      for (int k = 0; k < 120; k++) {
        float x = tr.range(22, 218), y = tr.range(18, 285);
        if (!inCourse(x, y, 7) || gapAt(x, y, x, y, ballR, true) < 0.5f) continue;
        float a = tr.range(0, 6.283f), v = tr.range(0, 260);
        int r = simBall(app, x, y, cosf(a) * v, sinf(a) * v, -1, 0, 12.0f);
        if (r == R_STUCK) {
          traps++;
          Ball &b = app.phys.balls[0];
          if (traps <= 2) { for (int i = 0; i < nObs; i++) if (fabsf(obs[i].ax - b.x) < 30 && fabsf(obs[i].ay - b.y) < 30) printf("    obs (%.1f,%.1f)-(%.1f,%.1f) r%.1f w%d\n", obs[i].ax, obs[i].ay, obs[i].bx, obs[i].by, obs[i].r, obs[i].water); float fx = 0, fy = 0, fr = 1; fieldFn(this, b.x, b.y, fx, fy, fr); printf("    field (%.0f,%.0f) fric %.1f kind %d\n", fx, fy, fr, kindAt(b.x, b.y)); }
          if (traps <= 2) printf("  TRAP hole %d (%s) start (%.0f,%.0f) stuck at (%.0f,%.0f) v(%.0f,%.0f)\n", h, LNAME[layout], x, y, b.x, b.y, b.vx, b.vy);
        }
      }
      // shots off the flippers
      int sols = 0;
      Physics &p = app.phys;
      const float holds[4] = {0.025f, 0.04f, 0.06f, 0.30f};
      const float vin[3] = {0, 180, 360};
      for (int f = 0; f < 2; f++) {
        Flipper &fl = p.flip[f];
        float dx = cosf(fl.rest), dy = sinf(fl.rest);
        float nx = dy, ny = -dx;
        if (ny > 0) { nx = -nx; ny = -ny; }
        for (float sAl = 0.15f; sAl <= 0.95f; sAl += 0.05f)
          for (int v = 0; v < 3; v++)
            for (int hk = 0; hk < 4; hk++) {
              float rf = fl.r0 + (fl.r1 - fl.r0) * sAl;
              float x = fl.px + dx * fl.len * sAl + nx * (rf + ballR + 0.4f);
              float y = fl.py + dy * fl.len * sAl + ny * (rf + ballR + 0.4f);
              if (simBall(app, x, y, 0, vin[v], f, holds[hk], 7.0f) == R_CUP) sols++;
            }
      }
      if (sols == 0) {   // a finer search: is it just a hard hole?
        for (int f = 0; f < 2; f++) {
          Flipper &fl = p.flip[f];
          float dx = cosf(fl.rest), dy = sinf(fl.rest);
          float nx = dy, ny = -dx;
          if (ny > 0) { nx = -nx; ny = -ny; }
          for (float sAl = 0.1f; sAl <= 0.97f; sAl += 0.015f)
            for (float vv = 0; vv <= 480; vv += 60)
              for (float hd = 0.015f; hd < 0.2f; hd *= 1.35f) {
                float rf = fl.r0 + (fl.r1 - fl.r0) * sAl;
                float x = fl.px + dx * fl.len * sAl + nx * (rf + ballR + 0.4f);
                float y = fl.py + dy * fl.len * sAl + ny * (rf + ballR + 0.4f);
                if (simBall(app, x, y, 0, vv, f, hd, 7.0f) == R_CUP) sols++;
              }
        }
        if (sols) printf("  hard hole %d (%s): %d sinking shots in the fine search\n", h, LNAME[layout], sols);
      }
      solTot += sols;
      if (sols > 0) solLayout[layout]++;
      if (sols == 0) { noSol++; printf("  NO SHOT hole %d (%s) cup (%.0f,%.0f) par %d direct %d bank %d\n", h, LNAME[layout], cupX, cupY, par, lastDirect, lastBank); }
      trapsTot += traps > 0;
      if (h < 6 || traps) printf("hole %3d %-12s par %d cup (%3.0f,%3.0f) traps %d  sinking shots %d/408\n", h, LNAME[layout], par, cupX, cupY, traps, sols);
    }
    printf("\nholes %d  holes with a trap %d  holes with no sinking flipper shot %d  mean sinking shots %.1f\n", N, trapsTot, noSol, (float)solTot / N);
    for (int l = 0; l < L_COUNT; l++) printf("  %-12s %3d holes, %3d solvable\n", LNAME[l], perLayout[l], solLayout[l]);
  }
#endif

  void build(App &app) {
    windmill = millHole[hole - 1];
    int want = windmill ? L_WINDMILL : (int)(rng.next() % L_COUNT);
    if (want == L_WINDMILL && !windmill) want = L_GARDEN;
    for (int attempt = 0; attempt < 40; attempt++) {
      layout = attempt < 30 ? want : L_OPEN;
      if (tryBuild(app) && approach(app)) { courseEnd(app); return; }
    }
    // the simplest green always passes
    layout = L_OPEN;
    tryBuild(app, true);
    approach(app);
    courseEnd(app);
  }

  // shot lines from the flippers to the cup: straight up the green or banked off a rail
  bool approach(App &app) {
    (void)app;
    const float rad = 6.3f + 1.2f;
    int direct = 0, bank = 0;
    for (float lx = 92; lx <= 148; lx += 4)
      if (corridor(lx, 398, cupX, cupY, rad)) direct++;
    for (int side = 0; side < 2; side++) {
      float rail = side ? bX1 - 6.3f : bX0 + 6.3f;
      float mx = 2 * rail - cupX;                       // cup mirrored in the rail
      for (float lx = 92; lx <= 148; lx += 8) {
        float t = (rail - lx) / (mx - lx);
        float by = 398 + (cupY - 398) * t;
        if (t <= 0 || t >= 1 || by < archCy || by > 285) continue;
        if (corridor(lx, 398, rail, by, rad) && corridor(rail, by, cupX, cupY, rad)) bank++;
      }
    }
    if (layout == L_WINDMILL && corridor(millX, 398, millX, millY - 30, 7.0f) && corridor(millX, millY - 12, cupX, cupY, rad)) direct++;
    if (layout == L_PORTAL)                             // the portal is a way in too
      for (float lx = 92; lx <= 148; lx += 4)
        if (corridor(lx, 398, pAx, pAy + 12, rad)) { bank++; break; }
    lastDirect = direct; lastBank = bank;
    if (direct + bank == 0) return false;
    par = direct >= 7 ? 2 : (direct >= 1 ? 3 : 4);
    if (layout == L_WINDMILL || layout == L_GATE) par = direct >= 7 ? 3 : 4;
    if (layout == L_CROWN && par < 3) par = 3;
    return true;
  }

  // a raised mound or a shallow hollow, never steep enough to hold a ball
  void mound(float x, float y, float r, float amp) {
    float lim = r * 0.16f;
    if (amp > lim) amp = lim;
    if (amp < -lim) amp = -lim;
    cHill(x, y, r, amp);
  }

  bool tryBuild(App &app, bool plain = false) {
    courseBegin(app, TILE_GRASS_A, TILE_GRASS_B, true);
    auto rr = [&](float a, float b) { return rng.range(a, b); };
    windmill = false;
    gateColl = -1;
    // the cup first, inside the arch with room round it
    for (int k = 0; k < 20; k++) {
      cupX = rr(48, 192); cupY = rr(layout == L_WINDMILL ? 70 : 48, layout == L_ISLAND || layout == L_CROWN ? 150 : 170);
      if (inCourse(cupX, cupY, 30)) break;
    }
    if (!inCourse(cupX, cupY, 30)) { cupX = 120; cupY = 110; }
    // the cup's apron counts as a solid while things are placed (rule 3)
    noteSolid(cupX, cupY, cupX, cupY, 9.0f);
    const float LOW = 246;     // rule 4: nothing below this
    int hills = 1 + (int)(rng.next() % 2);
    for (int k = 0; k < hills; k++) {
      float hx = rr(40, 200), hy = rr(70, 250);
      if (sqr(hx - cupX) + sqr(hy - cupY) > 34 * 34) mound(hx, hy, rr(16, 30), rr(1.0f, 4.0f));
    }
    if (plain) { cupX = 120; cupY = 110; obs[0].ax = obs[0].bx = cupX; obs[0].ay = obs[0].by = cupY; }
    switch (plain ? L_OPEN : layout) {
      case L_OPEN: {
        if (rng.f01() < 0.5f) mound(cupX, cupY, 22, -3.2f);    // a gentle saucer round the cup
        int n = (int)(rng.next() % 3);
        for (int k = 0; k < n && !plain; k++) addRock(app, rr(40, 200), rr(80, LOW - 8), rr(5, 7), TILE_STONE, true);
        break;
      }
      case L_ISLAND: {
        // water on both flanks; the green is open from below and from above
        float R = rr(26, 30);
        cArea(cupX, cupY, 19, TILE_GRASS_A, 0.5f, AK_GROUND);
        for (int side = 0; side < 2; side++)
          for (int k = 0; k < 3; k++) {
            float a = (side ? 0.0f : 3.14159f) + (k - 1) * 0.42f;
            float wx = cupX + cosf(a) * R, wy = cupY + sinf(a) * R * 0.9f;
            if (inCourse(wx, wy, 12)) addWater(wx, wy, 10.5f);
          }
        // a timber footbridge up to the green
        for (float y = cupY + 20; y < cupY + 46; y += 3) cArea(cupX, y, 7.0f, TILE_TIMBER, 0.3f, AK_DECOR);
        break;
      }
      case L_CROWN: {
        mound(cupX, cupY, 26, 5.5f);
        for (int side = -1; side <= 1; side += 2) {
          float sx = cupX + side * 38, sy = cupY + rr(-8, 14);
          if (inCourse(sx, sy, 14)) addSand(sx, sy, 12);
        }
        addRock(app, cupX + rr(-34, 34), cupY + rr(46, 70), 6, TILE_STONE, true);
        break;
      }
      case L_WINDMILL: {
        millX = rr(84, 156); millY = rr(168, 214);
        cupX = millX + rr(-14, 14); cupY = millY - rr(52, 84);
        obs[0].ax = obs[0].bx = cupX; obs[0].ay = obs[0].by = cupY;
        if (!inCourse(cupX, cupY, 28)) return false;
        // two rounded brick piers; the tunnel between them is 17 px, the ball 12.6
        float half = 15.5f;
        for (int side = -1; side <= 1; side += 2) {
          float x = millX + side * half;
          if (!addBar(app, x, millY - 7, x, millY + 7, 7.0f, TILE_BRICK, 14, M_BRICK, side > 0 ? 16.0f : -1.0f)) return false;   // the tunnel itself is 17
        }
        for (float y = millY - 9; y <= millY + 9; y += 3) cArea(millX, y, 9.0f, TILE_TIMBER, 0.2f, AK_DECOR);
        ColliderDef g;
        memset(&g, 0, sizeof(g));
        g.ax = millX - 8.5f; g.ay = millY - 7; g.bx = millX + 8.5f; g.by = millY - 7; g.rad = 2.0f; g.mat = M_WOOD; g.flags = F_DISABLED;
        gateColl = app.phys.addCollider(g);
        windmill = true;
        break;
      }
      case L_PORTAL: {
        if (cupY > 130) cupY = rr(56, 120);
        obs[0].ax = obs[0].bx = cupX; obs[0].ay = obs[0].by = cupY;
        // the pad sits off the cup's line; whatever drops in is set down above the cup
        pAx = cupX < 120 ? rr(150, 196) : rr(44, 90);
        pAy = rr(170, 232);
        pBx = cupX + rr(-14, 14); pBy = cupY - 26;
        if (!inCourse(pBx, pBy, 12)) pBy = cupY - 18;
        cRing(pAx, pAy, 7, 1.4f, TILE_ARCANE);
        cRing(pBx, pBy, 7, 1.4f, TILE_ARCANE);
        noteSolid(pAx, pAy, pAx, pAy, 4.0f);            // the pad: rocks keep off it, and a straight shot over it is teleported
        addRock(app, cupX + rr(-10, 10), cupY + rr(44, 62), rr(6, 8), TILE_STONE, true);
        break;
      }
      case L_GARDEN: {
        int n = 4 + (int)(rng.next() % 4), placed = 0;
        for (int k = 0; k < 40 && placed < n; k++)
          if (addRock(app, rr(36, 204), rr(70, LOW - 8), rr(5, 8.5f), TILE_STONE, (k & 1) == 0)) placed++;
        if (rng.f01() < 0.6f) {
          float sx = rr(40, 200), sy = rr(150, 236);
          if (sqr(sx - cupX) + sqr(sy - cupY) > 36 * 36) addSand(sx, sy, rr(11, 15));
        }
        break;
      }
      case L_GATE: {
        // two brass posts in front of the cup, an opening a little wider than the ball
        float open = rr(19, 23), off = rr(16, 22), skew = rr(-6, 6);
        for (int side = -1; side <= 1; side += 2)
          if (!addRock(app, cupX + skew + side * (open * 0.5f + 3.5f), cupY + off, 3.5f, TILE_BRASS, false, 9.0f)) return false;
        // a leaning backboard behind the cup turns a long shot back toward it
        if (rng.f01() < 0.6f) {
          float lean = rng.f01() < 0.5f ? -1.0f : 1.0f;
          addBar(app, cupX - 14, cupY - 22 - 8 * lean, cupX + 14, cupY - 22 + 8 * lean + lean * 8, 2.6f, TILE_TIMBER, 6, M_WOOD, 12.0f);
        }
        break;
      }
      case L_SLALOM: {
        // free-standing leaning rails, alternating, never touching the cabinet
        float y = rr(150, 170);
        bool left = rng.f01() < 0.5f;
        int placed = 0;
        for (int k = 0; k < 6 && y < LOW; k++) {
          float cx = left ? rr(64, 92) : rr(148, 176), len = rr(28, 40), ang = rr(0.72f, 0.98f);
          float dx = cosf(ang) * len * 0.5f * (left ? 1 : -1), dy = sinf(ang) * len * 0.5f;
          if (addBar(app, cx - dx, y - dy, cx + dx, y + dy, 2.8f, TILE_TIMBER, 6, M_WOOD)) { placed++; left = !left; y += rr(34, 46); }
          else y += 6;
        }
        if (placed == 0) return false;
        break;
      }
      default: {  // L_BANK: a boulder line under the cup; go round it off the rails, or thread a gap
        float by = cupY + rr(48, 70);
        int n = 3 + (int)(rng.next() % 2);
        float x0 = cupX - (n - 1) * 15.0f;
        for (int k = 0; k < n; k++) addRock(app, x0 + k * 30 + rr(-3, 3), by + rr(-4, 4), rr(7, 9), TILE_STONE, true, 15.0f);
        break;
      }
    }
    // extra dressing: a bunker, and on some holes a pond off to one side (never on the way home)
    if (!plain && layout != L_ISLAND && rng.f01() < 0.45f) {
      float x = rr(40, 200), y = rr(90, 236);
      if (sqr(x - cupX) + sqr(y - cupY) > 36 * 36) addSand(x, y, rr(10, 15));
    }
    if (!plain && layout != L_ISLAND && rng.f01() < 0.3f) {
      float x = rng.f01() < 0.5f ? rr(34, 58) : rr(182, 206), y = rr(100, 220);
      if (sqr(x - cupX) + sqr(y - cupY) > 44 * 44 && inCourse(x, y, 12)) addWater(x, y, rr(9, 12));
    }
    // the apron placeholder is not an obstacle for shots
    obs[0] = obs[--nObs];
    cCup(cupX, cupY);
    return true;
  }

};

}  // namespace

Table *makeBackNineTable() { return new BackNineTable(); }
