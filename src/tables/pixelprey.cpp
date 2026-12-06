// ============================================================
//  PIXEL PREY - a classic-arcade table. Each game it spawns as one of:
//    INVADERS  a marching formation; a saucer crosses now and then
//    BRICKS    a wall of neon bricks, the top rows take two hits
//    SEGMENT   a centipede winding down through a mushroom field
//    ROCKS     drifting asteroids that split when hit
//  The arena is the whole table, down to the ground line above the flippers; nothing
//  stands between the flippers and the game. Reaching the ground line costs a shield
//  (lamps), never a ball. Clearing a wave pays a growing bonus.
// ============================================================
#include <stdio.h>
#include <string.h>
#include "../engine/kit.h"
#include "../gen/pixelprey_table.h"

extern int forceVariant;
namespace {


enum Variant { V_INVADERS = 0, V_BRICKS, V_SEGMENT, V_ROCKS, V_COUNT };
const char *VNAME[V_COUNT] = {"INVADERS", "BRICKS", "SEGMENT", "ROCKS"};
enum Kind : uint8_t { K_NONE = 0, K_INV, K_SAUCER, K_BRICK, K_SEG, K_MUSH, K_ROCK, K_BOOM };
const int NOBJ = 64;

struct Obj {
  uint8_t kind, hp, size, flash;
  bool head;
  float x, y, vx, vy, t;
  uint16_t col;
  int coll;
};

const uint16_t NEON[6] = {0x07E0, 0xF81F, 0x07FF, 0xFFE0, 0xFD20, 0x3E7F};

class PixelPreyTable : public TableKit {
 public:
  PixelPreyTable() : TableKit(&PIXELPREY_DEF) {}
  const char *name() const override { return "PIXEL PREY"; }

  void setup(App &app) override {
    app.synth.setTable(TV_ARCADE);
    look.nLights = 2;
    look.lights[0] = {v3(108, 140, 170), 0.85f, 0.95f, 1.0f, 1.2f};
    look.lights[1] = {v3(108, 320, 170), 1.0f, 0.7f, 1.0f, 0.8f};
    look.ambient = 0.2f;
    look.floorR = 0.03f; look.floorG = 0.05f; look.floorB = 0.06f;
    look.skyR = 0.7f; look.skyG = 0.9f; look.skyB = 1.0f;
    look.wallR = 0.05f; look.wallG = 0.05f; look.wallB = 0.07f;
    look.neonR = 0.0f; look.neonG = 1.0f; look.neonB = 0.0f;
    look.flipBody = rgb565(20, 20, 24);
    look.flipRubber = rgb565(0, 255, 0);
    look.flipEdge = rgb565(255, 0, 200);
    camCfg = CameraRig();
    camCfg.vpTop = DMD_H; camCfg.vpBot = SCR_H; camCfg.worldW = 240;
    camCfg.f = 266.0f; camCfg.dist = 314.0f; camCfg.elev = 0.62f;
    camCfg.cx = 160.0f; camCfg.cy = 114.0f;
    camCfg.minFy = 170.0f; camCfg.maxFy = 330.0f; camCfg.lookAhead = -16.0f;
    dmdR = 0.25f; dmdG = 1.0f; dmdB = 0.3f;     // green phosphor DMD on this one
    // a pool of dynamic colliders for the arena's objects
    Physics &p = app.phys;
    for (int i = 0; i < NOBJ; i++) {
      ColliderDef c;
      memset(&c, 0, sizeof(c));
      c.ax = c.bx = -50; c.ay = c.by = -50; c.rad = 4; c.mat = M_TARGET; c.flags = F_DISABLED;
      c.tag = (uint8_t)(100 + i);
      obj[i].coll = p.addCollider(c);
      obj[i].kind = K_NONE;
    }
  }

  void newGame(App &app) override {
    Physics &p = app.phys;
    for (int i = 0; i < p.nBalls; i++) p.balls[i].alive = false;
    p.nBalls = 0;
    rng.s ^= app.now() * 2654435761u + 9u;
    variant = (int)(rng.next() % V_COUNT);
    if (forceVariant >= 0) variant = forceVariant % V_COUNT;
    wave = 0; shields = 4; power = 0;
    startWave(app);
    serveBall(app);
    char b[24];
    snprintf(b, sizeof(b), "TODAY: %s", VNAME[variant]);
    app.message("PIXEL PREY", b, 2600, 2);
  }

  void onTagHit(App &app, int tag, int ball, float imp) override {
    (void)imp;
    int i = tag - 100;
    if (i < 0 || i >= NOBJ) return;
    Obj &o = obj[i];
    if (o.kind == K_NONE || o.kind == K_BOOM) return;
    uint32_t now = app.now();
    if (now - lastHit[i] < 120) return;
    lastHit[i] = now;
    o.flash = 8;
    switch (o.kind) {
      case K_INV: kill(app, i, 150 + 50 * wave); break;
      case K_SAUCER: kill(app, i, 10000); app.message("SAUCER", "+10000", 1600, 2); app.sound(S_JINGLE_AWARD, 0.9f); break;
      case K_BRICK:
        if (o.hp > 1) { o.hp--; app.sound(S_CLACK, 0.6f); app.addScore(100); o.col = 0xFFFF; }
        else kill(app, i, 300);
        break;
      case K_MUSH:
        if (o.hp > 1) { o.hp--; app.addScore(10); app.sound(S_RUBBER, 0.4f); }
        else kill(app, i, 50);
        break;
      case K_SEG: {
        uint32_t pts = o.head ? 500 : 100;
        float x = o.x, y = o.y;
        kill(app, i, pts);
        // the segment sometimes leaves a mushroom: never in the low field, never a forest
        int nm = 0;
        for (int k = 0; k < NOBJ; k++) if (obj[k].kind == K_MUSH) nm++;
        if (nm < (int)tune.arcMushMax && y < tune.arcMushLowY && (rng.next() % 1000) < (uint32_t)(tune.arcMushChance * 1000)) {
          int m = spawn(K_MUSH, snapGrid(x), y, 4.0f);
          if (m >= 0) obj[m].hp = 2;
        }
        // the segment behind becomes a head
        for (int k = 0; k < NOBJ; k++)
          if (obj[k].kind == K_SEG && obj[k].t == obj[i].t + 1) { obj[k].head = true; break; }
        break;
      }
      case K_ROCK: {
        uint8_t sz = o.size;
        float x = o.x, y = o.y, vx = o.vx, vy = o.vy;
        // the halves fly off carrying some of the ball's momentum
        if (ball >= 0) {
          const Ball &bb = app.phys.balls[ball];
          float m = sz == 3 ? 0.12f : (sz == 2 ? 0.2f : 0.3f);
          vx += -bb.vx * m; vy += -bb.vy * m;
        }
        kill(app, i, sz == 3 ? 200 : (sz == 2 ? 400 : 800));
        if (sz > 1) {
          for (int s = -1; s <= 1; s += 2) {
            int r = spawn(K_ROCK, x, y, sz == 3 ? 7.0f : 4.5f);
            if (r < 0) continue;
            obj[r].size = (uint8_t)(sz - 1);
            obj[r].vx = -vy * 1.3f * s + vx * 0.4f + s * 20;
            obj[r].vy = vx * 1.3f * s + vy * 0.4f;
          }
        }
        break;
      }
      default: break;
    }
  }

  // every kill charges the smart bomb
  void charge(App &app, int n) {
    power += n;
    if (power >= 24) {                         // smart bomb: clears the lowest objects
      power = 0;
      app.message("SMART BOMB", "", 1500, 2);
      app.sound(S_KNOCKER, 1.0f);
      float lowest = -1;
      for (int k = 0; k < NOBJ; k++) if (obj[k].kind != K_NONE && obj[k].kind != K_BOOM && obj[k].kind != K_MUSH && obj[k].y > lowest) lowest = obj[k].y;
      for (int k = 0; k < NOBJ; k++) if (obj[k].kind != K_NONE && obj[k].kind != K_BOOM && obj[k].kind != K_MUSH && obj[k].y > lowest - 14) kill(app, k, 100);
    }
  }

  void rules(App &app, float dt) override {
    uint32_t now = app.now();
    Physics &p = app.phys;
    int alive = 0;
    switch (variant) {
      case V_INVADERS: alive = tickInvaders(app, dt); break;
      case V_BRICKS: alive = countKind(K_BRICK); break;
      case V_SEGMENT: alive = tickSegment(app, dt); break;
      case V_ROCKS: alive = tickRocks(dt); break;
    }
    for (int i = 0; i < NOBJ; i++) {
      Obj &o = obj[i];
      if (o.flash) o.flash--;
      if (o.kind == K_BOOM) { o.t += dt; if (o.t > 0.35f) o.kind = K_NONE; }
      // keep colliders in step with the sprites
      Collider &c = p.coll[o.coll];
      bool solid = o.kind != K_NONE && o.kind != K_BOOM;
      if (solid) {
        // big pieces: the arcade game is the table
        float hw = o.kind == K_BRICK ? 9.5f : (o.kind == K_INV || o.kind == K_SAUCER ? 7.0f : 0.0f);
        p.setSeg(o.coll, o.x - hw, o.y, o.x + hw, o.y);
        c.rad = o.kind == K_ROCK ? (o.size == 3 ? 17.0f : (o.size == 2 ? 11.0f : 7.0f)) : (o.kind == K_BRICK ? 5.5f : 7.5f);
        // each kind has its own feel
        c.mat = o.kind == K_BRICK ? M_BRICK : (o.kind == K_MUSH ? M_SOFT : (o.kind == K_ROCK ? M_STONE : M_METAL));
        c.cvx = o.vx; c.cvy = o.vy;     // drifting rocks, crawling segments and the saucer push the ball
        c.flags &= (uint8_t)~F_DISABLED;
      } else c.flags |= F_DISABLED;
    }
    if (alive == 0 && !waveClearAt) {
      waveClearAt = now + 1200;
      uint32_t bonus = 5000u * (uint32_t)(wave + 1);
      app.addScore(bonus);
      char b[24];
      snprintf(b, sizeof(b), "+%lu", (unsigned long)bonus);
      app.message("WAVE CLEAR", b, 2000, 2);
      app.sound(S_JINGLE_BIG, 0.9f);
      flashLamp(PIXELPREY_L_BONUS, 120);
    }
    if (waveClearAt && now >= waveClearAt) { waveClearAt = 0; wave++; startWave(app); }
    for (int k = 0; k < 4; k++) setLamp(PIXELPREY_L_LIFE0 + k, k < shields ? 230 : 0);
    setLamp(PIXELPREY_L_POWER, (uint8_t)clampi(power * 10, 0, 255));
    setLamp(PIXELPREY_L_WAVE, ((now / 400) & 1) ? 200 : 60);
  }

  void extra(App &app, FrameSnap &s) override {
    uint32_t now = app.now();
    for (int i = 0; i < NOBJ && s.nProps < SNAP_PROPS; i++) {
      const Obj &o = obj[i];
      if (o.kind == K_NONE) continue;
      PropDraw &pr = s.props[s.nProps++];
      memset(&pr, 0, sizeof(pr));
      pr.x = o.x; pr.y = o.y + 3; pr.z = 0;
      uint16_t col = o.flash ? 0xFFFF : o.col;
      if (o.kind == K_BRICK) {
        pr.type = PR_BOX; pr.w = 22; pr.d = 10; pr.h = 9; pr.y = o.y;
        pr.col = col; pr.col2 = mul565(col, 150);
        continue;
      }
      pr.type = PR_PIX; pr.col = col; pr.w = 3.2f;
      switch (o.kind) {
        case K_INV: pr.a = (uint8_t)(((o.size & 1) ? 2 : 0) + ((now / 400) & 1)); break;
        case K_SAUCER: pr.a = 4; pr.w = 3.6f; pr.z = 4; break;
        case K_SEG: pr.a = o.head ? 5 : 6; pr.w = 2.3f; break;
        case K_MUSH: pr.a = 9; pr.w = 1.8f + 0.3f * o.hp; break;
        case K_ROCK: pr.a = o.size >= 2 ? 7 : 8; pr.w = o.size == 3 ? 4.6f : (o.size == 2 ? 3.0f : 2.2f); pr.z = 0; break;
        case K_BOOM: pr.a = 10; pr.w = 2.0f + o.t * 5; break;
        default: break;
      }
    }
    snprintf(s.info, sizeof(s.info), "%s", VNAME[variant]);
    snprintf(s.info2, sizeof(s.info2), "WAVE %d", wave + 1);
  }

 private:
  Obj obj[NOBJ];
  uint32_t lastHit[NOBJ] = {0};
  int variant = 0, wave = 0, shields = 4, power = 0;
  float marchT = 0, saucerT = 0;
  int marchDir = 1;
  uint32_t waveClearAt = 0;
  Rng rng;

  static float snapGrid(float x) { return PP_AX0 + 8 + floorf((x - PP_AX0 - 8) / 13.0f + 0.5f) * 13.0f; }
  int countKind(uint8_t k) const { int n = 0; for (int i = 0; i < NOBJ; i++) if (obj[i].kind == k) n++; return n; }
  int spawn(uint8_t kind, float x, float y, float r) {
    (void)r;
    for (int i = 0; i < NOBJ; i++) {
      if (obj[i].kind != K_NONE) continue;
      Obj &o = obj[i];
      int coll = o.coll;
      memset(&o, 0, sizeof(o));
      o.coll = coll;
      o.kind = kind; o.x = x; o.y = y; o.hp = 1; o.size = 3;
      o.col = NEON[i % 6];
      return i;
    }
    return -1;
  }
  void kill(App &app, int i, uint32_t pts) {
    Obj &o = obj[i];
    app.addScore(pts);
    if (o.kind != K_MUSH) charge(app, 1);
    o.kind = K_BOOM; o.t = 0; o.vx = o.vy = 0;
    app.sound(S_CLACK, 0.7f);
    app.sound(S_UI_MOVE, 0.6f, 30);
    app.rumble(0.35f);
  }
  void clearAll() { for (int i = 0; i < NOBJ; i++) obj[i].kind = K_NONE; }

  void startWave(App &app) {
    (void)app;
    clearAll();
    marchT = 0; saucerT = 0; marchDir = 1;
    if (variant == V_INVADERS) {
      for (int r = 0; r < 5; r++)
        for (int c = 0; c < 6; c++) {
          int k = spawn(K_INV, 40 + c * 27.0f, 74 + r * 25.0f, 4);
          if (k < 0) continue;
          obj[k].size = (uint8_t)r;
          obj[k].col = NEON[r % 3];
        }
      // the shield bunkers above your "cannon" (the flippers): chip them away, and they save
      // balls coming down the middle (tools/study: lower-field rebounds cut drains)
      for (int bk = 0; bk < 4; bk++)
        for (int row = 0; row < 2; row++) {
          int k = spawn(K_BRICK, 44 + bk * 43.0f, 258 + row * 11.0f, 4);
          if (k < 0) continue;
          obj[k].hp = 2; obj[k].col = 0x07E0;
        }
    } else if (variant == V_BRICKS) {
      for (int r = 0; r < 8; r++)
        for (int c = 0; c < 7; c++) {
          if (wave > 0 && (rng.next() % 6) == 0) continue;   // gaps in later walls
          int k = spawn(K_BRICK, 34 + c * 24.0f, 64 + r * 17.0f, 4);
          if (k < 0) continue;
          obj[k].hp = r < 3 ? 2 : 1;
          obj[k].col = NEON[r % 6];
        }
    } else if (variant == V_SEGMENT) {
      // a sparse field in the upper half only: open lanes for the ball to travel
      for (int m = 0; m < (int)tune.arcMushStart; m++) {
        int k = spawn(K_MUSH, snapGrid(rng.range(PP_AX0 + 14, PP_AX1 - 14)), 84 + (rng.next() % 11) * 11.0f, 4);
        if (k >= 0) { obj[k].hp = 2; obj[k].col = 0xF81F; }
      }
      int len = 10 + wave;
      if (len > 16) len = 16;
      for (int sgi = 0; sgi < len; sgi++) {
        int k = spawn(K_SEG, PP_AX0 + 8 + sgi * 13.0f, 50, 4.5f);
        if (k < 0) continue;
        obj[k].vx = -(38.0f + wave * 6);
        obj[k].head = sgi == 0;
        obj[k].t = (float)sgi;   // chain order
        obj[k].col = 0x07E0;
      }
    } else {
      int n = 3 + wave;
      if (n > 5) n = 5;
      for (int r = 0; r < n; r++) {
        int k = spawn(K_ROCK, rng.range(PP_AX0 + 22, PP_AX1 - 22), rng.range(PP_AY0 + 30, PP_AY0 + 200), 11);
        if (k < 0) continue;
        obj[k].size = 3;
        float a = rng.range(0, 6.28f), sp = rng.range(26, 44) + wave * 5;
        obj[k].vx = cosf(a) * sp; obj[k].vy = sinf(a) * sp;
        obj[k].col = 0xC618;
      }
    }
  }

  void invasion(App &app) {
    shields--;
    app.message("INVASION", shields > 0 ? "SHIELD LOST" : "SHIELDS DOWN", 1800, 1);
    app.sound(S_TILT, 0.5f);
    if (shields <= 0) { shields = 4; wave = 0; }   // the arena starts over; never costs a ball
    startWave(app);
  }

  int tickInvaders(App &app, float dt) {
    int n = countKind(K_INV);
    marchT += dt;
    float stepT = 0.08f + 0.5f * n / 24.0f - wave * 0.02f;
    if (stepT < 0.06f) stepT = 0.06f;
    if (marchT >= stepT && n) {
      marchT = 0;
      bool edge = false;
      for (int i = 0; i < NOBJ; i++) if (obj[i].kind == K_INV) {
        obj[i].x += marchDir * 4.0f;
        obj[i].vx = marchDir * 4.0f / stepT;
        if (obj[i].x < PP_AX0 + 12 || obj[i].x > PP_AX1 - 12) edge = true;
      }
      if (edge) {
        marchDir = -marchDir;
        for (int i = 0; i < NOBJ; i++) if (obj[i].kind == K_INV) { obj[i].y += 9.0f; if (obj[i].y > PP_AY1 - 14) { invasion(app); return 1; } }
      }
      app.sound(S_UI_MOVE, 0.18f);
    }
    // saucer
    saucerT += dt;
    if (saucerT > 22.0f && countKind(K_SAUCER) == 0) {
      saucerT = 0;
      int k = spawn(K_SAUCER, PP_AX0 + 6, PP_AY0 + 2, 4);
      if (k >= 0) { obj[k].vx = 34; obj[k].col = 0xF800; }
    }
    for (int i = 0; i < NOBJ; i++) if (obj[i].kind == K_SAUCER) {
      obj[i].x += obj[i].vx * dt;
      if (obj[i].x > PP_AX1 - 4) obj[i].kind = K_NONE;
    }
    return n;
  }

  bool blocked(float x, float y, int self) const {
    if (x < PP_AX0 + 5 || x > PP_AX1 - 5) return true;
    for (int i = 0; i < NOBJ; i++)
      if (i != self && obj[i].kind == K_MUSH && fabsf(obj[i].x - x) < 10 && fabsf(obj[i].y - y) < 8) return true;
    return false;
  }
  int tickSegment(App &app, float dt) {
    int n = 0;
    for (int i = 0; i < NOBJ; i++) {
      Obj &o = obj[i];
      if (o.kind != K_SEG) continue;
      n++;
      float nx = o.x + o.vx * dt;
      if (blocked(nx, o.y, i)) {
        o.vx = -o.vx;
        o.y += 13.0f;
        if (o.y > PP_AY1 - 10) { invasion(app); return 1; }
      } else o.x = nx;
    }
    return n;
  }
  int tickRocks(float dt) {
    int n = 0;
    for (int i = 0; i < NOBJ; i++) {
      Obj &o = obj[i];
      if (o.kind != K_ROCK) continue;
      n++;
      float r = o.size == 3 ? 17.0f : (o.size == 2 ? 11.0f : 7.0f);
      o.x += o.vx * dt; o.y += o.vy * dt;
      if (o.x < PP_AX0 + r) { o.x = PP_AX0 + r; o.vx = fabsf(o.vx); }
      if (o.x > PP_AX1 - r) { o.x = PP_AX1 - r; o.vx = -fabsf(o.vx); }
      if (o.y < PP_AY0 + r) { o.y = PP_AY0 + r; o.vy = fabsf(o.vy); }
      if (o.y > PP_AY1 - 60 - r) { o.y = PP_AY1 - 60 - r; o.vy = -fabsf(o.vy); }
    }
    return n;
  }
};

}  // namespace

int forceVariant = -1;   // test hook (PC harness)
Table *makePixelPreyTable() { return new PixelPreyTable(); }
