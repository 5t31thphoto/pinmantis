#if defined(ARDUINO)
#pragma GCC optimize("O2")
#endif
#include "kit.h"
#include <string.h>
#include "plat.h"

extern bool g_plungerReady;
static const float DEG2RAD = (float)M_PI / 180.0f;

static uint16_t *deckCache[12];
static const char *deckNames[12];

void TableKit::load(App &app) {
  // deck image: decoded once, kept
  uint16_t *px = nullptr;
  for (int i = 0; i < 12; i++) if (deckNames[i] == def->asset) { px = deckCache[i]; break; }
  if (!px) {
    px = (uint16_t *)plat::bigAlloc((size_t)def->W * def->H * 2);
    if (def->jpg) plat::loadImage(def->asset, def->jpg, def->jpgLen, px, def->W, def->H);
    for (int i = 0; i < 12; i++) if (!deckNames[i]) { deckNames[i] = def->asset; deckCache[i] = px; break; }
  }
  deck.deck = px;
  deck.W = def->W; deck.H = def->H;

  Physics &p = app.phys;
  p.reset(def->W, def->H);
  p.loadColliders(def->coll, def->nColl);
  p.buildGrid();
  for (int i = 0; i < def->nFlip; i++) {
    FlipperDef fd;
    memcpy(&fd, &def->flips[i], sizeof(fd));
    p.addFlipper(fd);
  }
  // a steel ball on a 6.5 degree playfield at this scale (1 px = 2.1 mm): real weight,
  // real rolling drag, so it slows on the way up and can be read and aimed
  p.gravity = tune.gravity;
  p.rollDecel = tune.rollDecel;
  memset(elDown, 0, sizeof(elDown));
  memset(elOff, 0, sizeof(elOff));
  memset(elFlash, 0, sizeof(elFlash));
  memset(elLastHit, 0, sizeof(elLastHit));
  memset(lamp, 0, sizeof(lamp));
  memset(lampFlash, 0, sizeof(lampFlash));
  memset(insideMask, 0, sizeof(insideMask));
  memset(spinPhase, 0, sizeof(spinPhase));
  memset(spinRate, 0, sizeof(spinRate));
  memset(stillT, 0, sizeof(stillT));
  // element colliders (dynamic: after the grid)
  for (int e = 0; e < def->nElem && e < KIT_MAX_ELEM; e++) {
    ElemDef ed;
    memcpy(&ed, &def->elems[e], sizeof(ed));
    elColl[e] = -1;
    ColliderDef c;
    memset(&c, 0, sizeof(c));
    c.tag = (uint8_t)(e + 1);
    if (ed.type == EL_BUMPER) {
      c.ax = c.bx = ed.x; c.ay = c.by = ed.y; c.rad = ed.r; c.mat = M_BUMPER;
      elColl[e] = p.addCollider(c);
    } else if (ed.type == EL_DROP || ed.type == EL_STANDUP) {
      float a = ed.ang * DEG2RAD;
      float tx = -sinf(a), ty = cosf(a);  // along the face
      c.ax = ed.x - tx * ed.w * 0.5f; c.ay = ed.y - ty * ed.w * 0.5f;
      c.bx = ed.x + tx * ed.w * 0.5f; c.by = ed.y + ty * ed.w * 0.5f;
      c.rad = 2.2f; c.mat = M_TARGET;
      elColl[e] = p.addCollider(c);
    }
  }
  scoopBall = -1; scoopElem = -1; nRides = 0;
  mainBall = -1; serveAt = 0; dropPending = false;
  flipCount = 0;
  setup(app);
  deck.prepare(look);
}

bool TableKit::lampInfo(int i, LampDef &out) const {
  if (i < 0 || i >= def->nLamp) return false;
  memcpy(&out, &def->lamps[i], sizeof(out));
  return true;
}

int TableKit::elemByTag(uint8_t tag) const { return tag ? tag - 1 : -1; }

void TableKit::dropReset(int e) {
  if (e < 0 || e >= def->nElem) return;
  elDown[e] = false;
  // (collider re-enabled in tick, once no ball overlaps it)
}
void TableKit::dropBank(int first, int count) { for (int i = 0; i < count; i++) dropReset(first + i); }

int TableKit::liveBalls(App &app) const {
  int n = 0;
  for (int i = 0; i < app.phys.nBalls; i++) if (app.phys.balls[i].alive && app.phys.balls[i].gravity) n++;
  return n;
}

void TableKit::serveBall(App &app) {
  Physics &p = app.phys;
  int bi;
  if (def->laneX > 0) {
    bi = p.addBall(def->laneX, def->plungerY - ballR - 0.5f, ballR, true);
  } else {
    bi = p.addBall(def->serveX, def->serveY, ballR, true);
    if (bi >= 0) { p.balls[bi].frozen = true; dropPending = true; }
  }
  if (bi < 0) return;
  p.balls[bi].kind = BS_CHROME;
  p.balls[bi].mass = 1.0f;
  mainBall = bi;
  leftLane = false;
  app.sound(S_WOOD, 0.35f);
}

int TableKit::addMultiball(App &app, float x, float y, float vx, float vy) {
  int bi = app.phys.addBall(x, y, ballR, true);
  if (bi < 0) return -1;
  Ball &b = app.phys.balls[bi];
  b.vx = vx; b.vy = vy; b.kind = BS_CHROME; b.mass = 1.0f;
  app.sound(S_LAUNCH, 0.8f);
  return bi;
}

void TableKit::releaseScoop(App &app) {
  if (scoopBall < 0) return;
  Ball &b = app.phys.balls[scoopBall];
  ElemDef ed;
  memcpy(&ed, &def->elems[scoopElem], sizeof(ed));
  float a = ed.ang * DEG2RAD;
  b.frozen = false;
  b.vx = cosf(a) * ed.p0; b.vy = sinf(a) * ed.p0;
  b.x += cosf(a) * 3; b.y += sinf(a) * 3;
  b.z = b.r;
  app.sound(S_KICKOUT, 0.9f);
  app.rumble(0.8f, 1.2f);
  app.shake(0, 0.8f);
  scoopBall = -1;
  scoopAt = app.now() + 400;  // re-capture lockout
}

bool TableKit::onDrain(App &app, int bi) {
  Physics &p = app.phys;
  p.balls[bi].alive = false;
  if (liveBalls(app) > 0) { app.sound(S_DRAIN, 0.6f); return true; }   // multiball continues
  if (app.now() < saveUntil && !saveSpent) {
    saveSpent = true; saveUntil = 0;
    app.message("BALL SAVED", "", 1400, 1);
    app.sound(S_JINGLE_SHORT, 0.8f);
    serveAt = app.now() + 600;
    return true;
  }
  app.sound(S_DRAIN, 1.0f);
  app.rumble(1.0f, 2.0f);
  app.shake(0, 0.6f);
  saveSpent = false; saveUntil = 0;
  app.ballLost();
  if (app.scene == SC_PLAY) serveAt = app.now() + 1300;
  return false;
}

void TableKit::drawUnder(Surface &sf, const FrameSnap &s, const CameraRig &cam) {
  (void)s;
  for (int r = 0; r < def->nRamp && r < 4; r++) {
    RampPath rp;
    memcpy(&rp, &def->ramps[r], sizeof(rp));
    drawRamp3D(sf, cam, rp.pts, rp.n, rampStyle[r], rampCol[r]);
  }
}

float kitRampZ(const RampPath &rp, float t, float &x, float &y) {
  int n = rp.n;
  if (n < 2) { x = rp.pts[0][0]; y = rp.pts[0][1]; return rp.pts[0][2]; }
  float f = clampf(t, 0, 1) * (n - 1);
  int i = (int)f;
  if (i >= n - 1) i = n - 2;
  float u = f - i;
  x = lerpf(rp.pts[i][0], rp.pts[i + 1][0], u);
  y = lerpf(rp.pts[i][1], rp.pts[i + 1][1], u);
  return lerpf(rp.pts[i][2], rp.pts[i + 1][2], u);
}

void TableKit::tick(App &app, float dt, const PlayIn &in) {
  Physics &p = app.phys;
  uint32_t now = app.now();
  for (int i = 0; i < p.nFlip; i++) p.flip[i].pressed = (i % 2 == 0) ? in.left : in.right;
  if (serveAt && now >= serveAt) { serveAt = 0; serveBall(app); }

  // ---- shooter lane or drop lane ----
  Ball *mb = (mainBall >= 0 && p.balls[mainBall].alive) ? &p.balls[mainBall] : nullptr;
  if (def->laneX > 0) {
    inLane = mb && mb->x > def->laneIn && mb->y > def->plungerY - 70;
    float rest = def->plungerY - ballR - 0.5f;
    bool ready = inLane && mb->y > rest - 3 && fabsf(mb->vy) < 40;
    g_plungerReady = ready;
    if (inLane) {
      if (mb->y > rest) { mb->y = rest; mb->vy = mb->vy > 60 ? -mb->vy * 0.2f : 0; }
      mb->vx = 0; mb->x = def->laneX;
    }
    if (ready && in.plunger > 0.05f && pull < 0.05f) app.sound(S_PLUNGER_PULL, 0.7f);
    if (ready) pull = in.plunger; else pull *= 0.7f;
    if (in.fire && ready) {
      float pw = fmaxf(pull, 0.12f);
      mb->vy = -(650.0f + 1350.0f * powf(pw, 1.1f));
      app.sound(S_LAUNCH, 0.5f + 0.5f * pw);
      app.rumble(0.5f + 0.5f * pw, 1.3f);
      pull = 0;
      onLaunch(app);
    }
    if (mb && !leftLane && mb->x < def->laneIn - 4) { leftLane = true; if (!saveSpent) saveUntil = now + 6000; }
  } else {
    g_plungerReady = false;
    if (dropPending && mb && (in.action || in.fire)) {
      dropPending = false;
      mb->frozen = false;
      mb->vx = 0; mb->vy = 60;
      app.sound(S_GATE, 0.8f);
      if (!saveSpent) saveUntil = now + 5000;
      onLaunch(app);
    }
  }

  // ---- physics ----
  p.step(dt);
  app.handlePhysEvents(inLane ? 1 : 0);
  for (int i = 0; i < p.nEvents; i++) {
    const PhysEvent &e = p.events[i];
    if ((e.type == EV_WALL || e.type == EV_KICK) && e.tag >= 100) {
      onTagHit(app, e.tag, e.a, e.impulse);
    } else if ((e.type == EV_WALL || e.type == EV_KICK) && e.tag) {
      int el = e.tag - 1;
      if (el < def->nElem && now - elLastHit[el] > 220) {
        elLastHit[el] = now;
        elFlash[el] = 12;
        ElemDef ed;
        memcpy(&ed, &def->elems[el], sizeof(ed));
        if (ed.type == EL_DROP && !elDown[el]) {
          elDown[el] = true;
          p.coll[elColl[el]].flags |= F_DISABLED;
          app.sound(S_DROP, 0.8f);
        } else if (ed.type == EL_BUMPER) {
          app.rumble(0.7f, 1.0f);   // the pop sound comes from the kick event
        } else if (ed.type == EL_STANDUP) {
          app.sound(S_TARGET, 0.7f);
        }
        onElem(app, el, e.a, e.impulse);
      }
    } else if (e.type == EV_FLIPPER) {
      if (e.flipperActive) flipCount++;
      onFlipperHit(app, e.a, e.b, e.impulse, e.flipperActive);
    } else if (e.type == EV_WALL) {
      onWall(app, e.a, e.mat, e.impulse);
    }
  }
  // re-arm raised drop targets once clear of balls
  for (int el = 0; el < def->nElem; el++) {
    if (elColl[el] < 0 || elDown[el]) continue;
    Collider &c = p.coll[elColl[el]];
    if (!(c.flags & F_DISABLED)) continue;
    bool clear = true;
    for (int i = 0; i < p.nBalls; i++) {
      const Ball &b = p.balls[i];
      if (!b.alive) continue;
      if (sqr(b.x - (c.ax + c.bx) * 0.5f) + sqr(b.y - (c.ay + c.by) * 0.5f) < sqr(14)) clear = false;
    }
    if (clear) c.flags &= (uint8_t)~F_DISABLED;
  }

  // ---- sensors: rollovers, spinners, scoops, ramps ----
  for (int i = 0; i < p.nBalls; i++) {
    Ball &b = p.balls[i];
    if (!b.alive || b.frozen || !b.gravity) continue;
    float sp = sqrtf(b.vx * b.vx + b.vy * b.vy);
    for (int el = 0; el < def->nElem && el < 32; el++) {
      ElemDef ed;
      memcpy(&ed, &def->elems[el], sizeof(ed));
      if (ed.type != EL_ROLLOVER && ed.type != EL_SPINNER && ed.type != EL_SCOOP && ed.type != EL_RAMP && ed.type != EL_SENSOR) continue;
      if (elOff[el]) continue;
      float r = ed.type == EL_SPINNER ? ed.w * 0.5f : ed.r;
      bool in = sqr(b.x - ed.x) + sqr(b.y - ed.y) < r * r;
      bool was = (insideMask[i] >> el) & 1;
      if (in && !was) {
        if (ed.type == EL_ROLLOVER || ed.type == EL_SENSOR) {
          elFlash[el] = 20;
          if (ed.type == EL_ROLLOVER) app.sound(S_ROLLOVER, 0.6f);
          onElem(app, el, i, sp);
        } else if (ed.type == EL_SPINNER) {
          int spins = 1 + (int)(sp / 160.0f);
          spinRate[el] = sp * 0.06f;
          app.sound(S_SPIN, 0.5f + fminf(sp / 2400.0f, 0.4f), (uint8_t)(spins * 2 < 12 ? spins * 2 : 12));
          onSpin(app, el, spins);
        } else if (ed.type == EL_SCOOP) {
          if (scoopBall < 0 && now >= scoopAt && sp < 1100) {
            scoopBall = i; scoopElem = el;
            b.frozen = true; b.vx = b.vy = 0; b.x = ed.x; b.y = ed.y; b.z = b.r * 0.4f;
            scoopAt = now + scoopHoldMs;
            scoopHoldMs = 1200;
            app.sound(S_POCKET, 0.7f);
            app.rumble(0.5f);
            onScoop(app, el, i);
          }
        } else if (ed.type == EL_RAMP) {
          float a = ed.ang * DEG2RAD;
          float along = b.vx * cosf(a) + b.vy * sinf(a);
          if (along > ed.p1 && nRides < 4) {
            Ride &rd = rides[nRides++];
            rd.ball = i; rd.path = (int)ed.p0; rd.elem = el; rd.t = 0;
            float len = 0;
            RampPath rp;
            memcpy(&rp, &def->ramps[rd.path], sizeof(rp));
            for (int k = 1; k < rp.n; k++) len += sqrtf(sqr(rp.pts[k][0] - rp.pts[k - 1][0]) + sqr(rp.pts[k][1] - rp.pts[k - 1][1]));
            rd.dur = len / clampf(along * tune.rideSpeed, 420.0f, 1300.0f);
            b.frozen = true;
            app.sound(S_WIRE_IN, 0.8f);
          } else if (along > 0) {
            // not enough speed: the ramp throws it back
            b.vx = -b.vx * 0.5f; b.vy = -b.vy * 0.5f;
            onRamp(app, el, i, false);
          }
        }
      }
      if (in) insideMask[i] |= (1u << el); else insideMask[i] &= ~(1u << el);
    }
  }
  // scoop hold
  if (scoopBall >= 0 && now >= scoopAt) releaseScoop(app);
  // ramp rides
  for (int k = 0; k < nRides; k++) {
    Ride &rd = rides[k];
    Ball &b = p.balls[rd.ball];
    RampPath rp;
    memcpy(&rp, &def->ramps[rd.path], sizeof(rp));
    rd.t += dt / fmaxf(rd.dur, 0.05f);
    float x, y;
    float z = kitRampZ(rp, rd.t, x, y);
    b.x = x; b.y = y; b.z = b.r + z;
    if (rd.t >= 1.0f) {
      b.frozen = false; b.z = b.r;
      b.vx = rp.exitVx; b.vy = rp.exitVy;
      app.sound(S_METAL, 0.45f);
      app.sound(S_WOOD, 0.6f, 35);   // off the end of the wire, onto the playfield
      int el = rd.elem;
      rides[k] = rides[--nRides];
      k--;
      onRamp(app, el, rd.ball, true);
    }
  }
  // a ball on a wire ramp: rolling along the wire
  if (nRides > 0) app.synth.setRoll(850.0f, 0, 2);
  // spinner decay
  for (int el = 0; el < def->nElem && el < KIT_MAX_ELEM; el++) {
    spinPhase[el] += spinRate[el] * dt;
    spinRate[el] *= (1.0f - 1.6f * dt);
  }
  for (int el = 0; el < KIT_MAX_ELEM; el++) if (elFlash[el]) elFlash[el]--;
  for (int l = 0; l < KIT_MAX_LAMPS; l++) if (lampFlash[l]) lampFlash[l]--;

  // ---- ball search: a ball sitting dead still (not held by the table) gets kicked free ----
  for (int i = 0; i < p.nBalls; i++) {
    Ball &b = p.balls[i];
    if (!b.alive || !b.gravity || b.frozen || i == scoopBall) { stillT[i] = 0; continue; }
    bool laneRest = def->laneX > 0 && b.x > def->laneIn;
    bool cradled = false;
    for (int f = 0; f < p.nFlip; f++) if (p.flip[f].pressed && sqr(b.x - p.flip[f].px) + sqr(b.y - p.flip[f].py) < sqr(p.flip[f].len + 10)) cradled = true;
    if (laneRest || cradled || b.vx * b.vx + b.vy * b.vy > 25.0f) { stillT[i] = 0; continue; }
    stillT[i] += dt;
    if (stillT[i] > 3.0f) {
      stillT[i] = 0;
      // off whatever ledge it found: a firm sideways kick, a little up
      b.vx = (b.x < def->W * 0.5f ? 1 : -1) * 320.0f;
      b.vy = -180.0f;
      app.sound(S_KICKOUT, 0.6f);
      app.rumble(0.5f);
    }
  }

  // ---- drains ----
  for (int i = 0; i < p.nBalls; i++) {
    Ball &b = p.balls[i];
    if (!b.alive || !b.gravity) continue;
    if (b.y > def->drainY) {
      if (i == scoopBall) scoopBall = -1;
      if (!onDrain(app, i)) {}
      if (i == mainBall) mainBall = -1;
      if (mainBall < 0) {
        for (int k = 0; k < p.nBalls; k++) if (p.balls[k].alive && p.balls[k].gravity) { mainBall = k; break; }
      }
    }
  }
  rules(app, dt);
}

void TableKit::fill(App &app, FrameSnap &s) {
  Physics &p = app.phys;
  uint32_t now = app.now();
  s.nBalls = 0;
  float lowY = -1e9f, camX = 120, camVY = 0;
  bool has = false;
  for (int i = 0; i < p.nBalls; i++) {
    const Ball &b = p.balls[i];
    if (!b.alive || b.tag < 0) continue;   // tag < 0: the table draws it (pins, boulder)
    if (s.nBalls >= PHYS_MAX_BALLS + 4) break;
    BallDraw &d = s.balls[s.nBalls++];
    d.x = b.x; d.y = b.y; d.z = b.z > 0 ? b.z : b.r; d.r = b.r;
    memcpy(d.rot, b.rot, sizeof(d.rot));
    d.style = b.kind; d.num = b.num;
    d.fade = 255; d.shrink = 255; d.shadow = b.z < b.r * 3;
    if (b.gravity && b.y > lowY) { lowY = b.y; camX = b.x; camVY = b.vy; has = true; }
  }
  s.camHas = has; s.camX = camX; s.camY = has ? lowY : def->H - 60.0f; s.camVY = camVY;
  s.nFlips = (uint8_t)p.nFlip;
  for (int i = 0; i < p.nFlip; i++) {
    const Flipper &f = p.flip[i];
    s.flips[i] = {f.px, f.py, f.len, f.r0, f.r1, f.ang};
  }
  // lamps: steady value, flashing overrides
  s.nLamps = (uint8_t)(def->nLamp < 24 ? def->nLamp : 24);
  for (int i = 0; i < s.nLamps; i++) {
    uint8_t v = lamp[i];
    if (lampFlash[i]) v = ((lampFlash[i] / 5) & 1) ? 255 : 40;
    s.lamp[i] = v;
  }
  // element visuals: drop targets standing, bumper flashes, spinners
  s.nGlows = 0;
  for (int el = 0; el < def->nElem; el++) {
    ElemDef ed;
    memcpy(&ed, &def->elems[el], sizeof(ed));
    if ((ed.type == EL_DROP && !elDown[el]) || ed.type == EL_STANDUP) {
      if (s.nProps < SNAP_PROPS) {
        PropDraw &pr = s.props[s.nProps++];
        memset(&pr, 0, sizeof(pr));
        pr.type = PR_BOX;
        pr.x = ed.x; pr.y = ed.y; pr.z = 0;
        pr.w = ed.w; pr.d = 3.0f; pr.h = ed.type == EL_DROP ? 9.0f : 7.0f;
        pr.ang = ed.ang * DEG2RAD - (float)M_PI * 0.5f;
        bool fl = elFlash[el] > 0;
        pr.col = fl ? rgb565(255, 255, 255) : (ed.type == EL_DROP ? look.flipEdge : rgb565(240, 200, 40));
        pr.col2 = fl ? rgb565(200, 200, 200) : (ed.type == EL_DROP ? look.flipBody : rgb565(150, 110, 20));
      }
    }
    if (ed.type == EL_BUMPER && bumpers3D && s.nProps < SNAP_PROPS) {
      PropDraw &pr = s.props[s.nProps++];
      memset(&pr, 0, sizeof(pr));
      pr.type = PR_BUMPER;
      pr.x = ed.x; pr.y = ed.y; pr.w = ed.r; pr.h = ed.r * 1.25f;
      pr.col = bumperCap; pr.col2 = bumperSkirt;
      pr.a = (uint8_t)clampi(elFlash[el] * 22, 0, 255);
    }
    if (ed.type == EL_BUMPER && elFlash[el] && s.nGlows < SNAP_GLOWS) {
      GlowDraw &g = s.glows[s.nGlows++];
      g.x = ed.x; g.y = ed.y; g.r = ed.r * 0.8f; g.ring = false;
      g.cr = 255; g.cg = 255; g.cb = 230; g.inten = (uint8_t)(elFlash[el] * 20);
    } else if (ed.type == EL_SPINNER && s.nProps < SNAP_PROPS) {
      PropDraw &pr = s.props[s.nProps++];
      memset(&pr, 0, sizeof(pr));
      pr.type = PR_SPIN;
      pr.x = ed.x; pr.y = ed.y; pr.w = ed.w; pr.d = ed.ang * DEG2RAD + (float)M_PI * 0.5f;
      pr.ang = spinPhase[el];
      pr.col = rgb565(230, 230, 236); pr.col2 = rgb565(120, 120, 130);
    }
  }
  if (def->laneX > 0) {
    s.showPlunger = true;
    s.plungerX = def->laneX; s.plungerY = def->plungerY; s.plunger = pull;
  } else s.showPlunger = false;
  s.ballSave = now < saveUntil && leftLane;
  extra(app, s);
}
