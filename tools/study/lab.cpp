// ============================================================
//  PINMANTIS TEST LAB
//  A configurable test table on the real physics engine, a player model that flips the
//  way people do (cradle, drop, flip at a chosen moment, live flips off feeds, plunges),
//  with human timing error, and one experiment per design question:
//    1 physics sheet        material rebounds, flipper output, rolling, frame-rate travel
//    2 aim atlas            how reliably each spot on the table can be hit, by which flipper
//    3 entrances            lanes/ramps/orbits: width, angle, position -> made %, misses
//    4 ramp speed           how fast shots arrive at ramp mouths (sets ramp minimum speed)
//    5 returns              where a ramp/wire return should drop the ball to be caught
//    6 orbits               wall loops around the arch: where they come out, catchable?
//    7 combos               loop timing: shot -> return -> cradled -> next shot
//    8 skill shot           plunger power vs where the ball first arrives
//    9 bumper clusters      pops, time in the cluster, where balls leave
//   10 scoops               kick direction -> caught on a flipper / drained
//   11 target banks         aimed hit %, bank clear time, rebound risk
//   12 table checker        every real table: each element's hit %, drain rate
//  CSV + numbers go to tools/out/lab; tools/study/lab_report.py draws them.
// ============================================================
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include <functional>
#include <algorithm>
#include "../../src/engine/physics.h"
#include "../../src/gen/backnine_table.h"
#include "../../src/gen/royal_table.h"
#include "../../src/gen/twentyone_table.h"
#include "../../src/gen/pixelprey_table.h"
#include "../../src/gen/legend_table.h"
#include "../../src/gen/strike_table.h"
#include "../../src/gen/tower_table.h"

static const int SHELL_N = 34;              // backnine shell (no chute)
static const float BR = 6.3f, DT = 1.0f / 600.0f;
static std::string OUT = "tools/out/lab";
static FILE *NUM;                            // headline numbers

// ---------------- the configurable test table ----------------
struct Sensor {
  int kind;            // 0 rollover/target zone, 1 ramp mouth, 2 scoop
  float x, y, r;
  float ang;           // ramp: entry direction (rad); scoop: kick direction
  float p0, p1;        // ramp: min speed; scoop: kick speed
  float ex, ey, evx, evy, ride;   // ramp exit point/velocity, ride seconds
};
struct Lab {
  std::vector<ColliderDef> extra;
  std::vector<Sensor> sens;
  const ColliderDef *shell = BACKNINE_COLL;
  int shellN = SHELL_N;
  const FlipperDef *flips = BACKNINE_FLIP;
  float gravity = 500, rollDecel = 58;
};

static void build(Physics &p, const Lab &L) {
  p.reset(240, 480);
  p.gravity = L.gravity; p.rollDecel = L.rollDecel;
  p.loadColliders(L.shell, L.shellN);
  for (const ColliderDef &c : L.extra) p.addCollider(c);
  p.buildGrid();
  for (int i = 0; i < 2; i++) { FlipperDef f; memcpy(&f, &L.flips[i], sizeof(f)); p.addFlipper(f); }
}
static ColliderDef seg(float ax, float ay, float bx, float by, float r, uint8_t m) { ColliderDef c = {ax, ay, bx, by, r, m, 0, 0}; return c; }

// ---------------- the player ----------------
// A flip script: hold flipper f from t0 to t1 (a second press optional). Flippers held at t=0
// start up (a cradle).
struct Flip { int f; float t0, t1; int f2; float t20, t21; int f3 = -1; float t30 = 0, t31 = 0; };
enum End { E_HOME = 0, E_DRAIN, E_TIME, E_SENSOR };
struct Result {
  int end, sensor;        // which sensor fired first (if any)
  float tSensor, spSensor, alongSensor;
  bool exited; float exitSp, exitAng, apexY;
  int hits[64];           // collider hits by index (extra colliders only)
  int nHits;
  float t, homeX;
  std::vector<float> xs, ys;
};
struct RunOpt { float maxT = 5; bool record = false; bool stopAtSensor = true; bool stopAtHome = true; int sensorMask = -1; };

static Result run(Physics &p, const Lab &L, float x, float y, float vx, float vy, const Flip &fl, const RunOpt &o) {
  for (int i = 0; i < p.nBalls; i++) p.balls[i].alive = false;
  p.nBalls = 0;
  for (int f = 0; f < 2; f++) {
    bool held = (fl.f == f && fl.t0 <= 0) || (fl.f2 == f && fl.t20 <= 0);
    p.flip[f].ang = held ? p.flip[f].up : p.flip[f].rest; p.flip[f].omega = 0; p.flip[f].pressed = held;
  }
  int bi = p.addBall(x, y, BR, true);
  Ball &b = p.balls[bi];
  b.vx = vx; b.vy = vy;
  Result r;
  memset(r.hits, 0, sizeof(r.hits));
  r.end = E_TIME; r.sensor = -1; r.exited = false; r.apexY = 1e9f; r.nHits = 0; r.homeX = -1;
  r.tSensor = r.spSensor = r.alongSensor = 0; r.exitSp = r.exitAng = 0;
  std::vector<char> inside(L.sens.size(), 0);
  float t = 0;
  bool riding = false; float rideT = 0; int rideS = -1;
  for (int n = 0; t < o.maxT; t += DT, n++) {
    for (int f = 0; f < 2; f++) p.flip[f].pressed = (fl.f == f && t >= fl.t0 && t < fl.t1) || (fl.f2 == f && t >= fl.t20 && t < fl.t21) || (fl.f3 == f && t >= fl.t30 && t < fl.t31);
    if (riding) {   // scripted ramp ride, as the kit does it
      rideT += DT;
      const Sensor &s = L.sens[rideS];
      if (rideT >= s.ride) { riding = false; b.frozen = false; b.x = s.ex; b.y = s.ey; b.vx = s.evx; b.vy = s.evy; }
      else { p.nEvents = 0; p.step(DT); continue; }
    }
    p.nEvents = 0;
    p.step(DT);
    for (int e = 0; e < p.nEvents; e++) {
      const PhysEvent &ev = p.events[e];
      if ((ev.type == EV_WALL || ev.type == EV_KICK) && ev.idx >= L.shellN && ev.idx - L.shellN < 64) { r.hits[ev.idx - L.shellN]++; r.nHits++; }
    }
    if (!r.exited && b.y < 382 && b.vy < 0) {
      r.exited = true;
      r.exitSp = sqrtf(b.vx * b.vx + b.vy * b.vy);
      r.exitAng = atan2f(b.vx, -b.vy) * 57.2958f;
    }
    if (r.exited && b.y < r.apexY) r.apexY = b.y;
    if (o.record && n % 6 == 0) { r.xs.push_back(b.x); r.ys.push_back(b.y); }
    // sensors
    for (size_t k = 0; k < L.sens.size(); k++) {
      if (o.sensorMask >= 0 && !((o.sensorMask >> k) & 1)) continue;
      const Sensor &s = L.sens[k];
      bool in = (b.x - s.x) * (b.x - s.x) + (b.y - s.y) * (b.y - s.y) < s.r * s.r;
      if (in && !inside[k]) {
        float sp = sqrtf(b.vx * b.vx + b.vy * b.vy);
        if (s.kind == 1) {
          float along = b.vx * cosf(s.ang) + b.vy * sinf(s.ang);
          if (along > s.p0) {
            if (r.sensor < 0) { r.sensor = (int)k; r.tSensor = t; r.spSensor = sp; r.alongSensor = along; }
            if (o.stopAtSensor) { r.end = E_SENSOR; r.t = t; return r; }
            riding = true; rideT = 0; rideS = (int)k; b.frozen = true;
          } else if (along > 0) { b.vx = -b.vx * 0.5f; b.vy = -b.vy * 0.5f; }
        } else if (s.kind == 2) {
          if (sp < 1100) {
            if (r.sensor < 0) { r.sensor = (int)k; r.tSensor = t; r.spSensor = sp; }
            if (o.stopAtSensor) { r.end = E_SENSOR; r.t = t; return r; }
            b.x = s.x + cosf(s.ang) * 3; b.y = s.y + sinf(s.ang) * 3; b.vx = cosf(s.ang) * s.p1; b.vy = sinf(s.ang) * s.p1;
          }
        } else {
          if (r.sensor < 0) { r.sensor = (int)k; r.tSensor = t; r.spSensor = sp; }
          if (o.stopAtSensor) { r.end = E_SENSOR; r.t = t; return r; }
        }
      }
      inside[k] = in;
    }
    if (b.y > 445) { r.end = E_DRAIN; break; }
    // home: back down at the flippers after a shot (or, with no flips scripted, after a while)
    if (o.stopAtHome && t > 0.35f && b.y > 392 && b.vy > 0 && (r.exited || (fl.f < 0 && t > 1.0f))) {
      r.homeX = b.x;
      r.end = (b.x < 104 || b.x > 136) ? E_HOME : E_DRAIN;
      break;
    }
  }
  r.t = t;
  return r;
}

// cradle start: ball in the cradle of flipper f (held up)
static void cradle(Physics &p, int f, float &x, float &y) {
  Flipper &F = p.flip[f];
  float ca = cosf(F.up), sa = sinf(F.up);
  float nx = sa, ny = -ca;
  if (ny > 0) { nx = -nx; ny = -ny; }
  float s = 0.17f, rf = F.r0 + (F.r1 - F.r0) * s;
  x = F.px + ca * F.len * s + nx * (rf + BR + 0.3f);
  y = F.py + sa * F.len * s + ny * (rf + BR + 0.3f);
}
// a drop-and-flip shot from flipper f with delay d (s) after letting the flipper fall
static Flip aimFlip(int f, float d) { Flip fl = {f, 0.0f, 0.8f, f, 0.8f + d, 0.8f + d + 0.3f}; return fl; }   // settle in the cradle, drop, re-flip

static FILE *csv(const char *name, const char *hdr) {
  std::string p = OUT + "/" + name;
  FILE *f = fopen(p.c_str(), "w");
  if (!f) { perror(p.c_str()); exit(1); }
  fprintf(f, "%s\n", hdr);
  return f;
}
static float gauss(float x, float s) { return expf(-0.5f * x * x / (s * s)); }
// probability of success with human timing error sigma, aiming at the best moment
static float pSuccess(const std::vector<char> &hit, float step, float sigma) {
  int n = (int)hit.size();
  float best = 0;
  for (int c = 0; c < n; c++) {
    if (!hit[c]) continue;
    float num = 0, den = 0;
    int w = (int)(4 * sigma / step) + 1;
    for (int k = -w; k <= w; k++) {
      float g = gauss(k * step, sigma);
      den += g;
      int i = c + k;
      if (i >= 0 && i < n && hit[i]) num += g;
    }
    if (num / den > best) best = num / den;
  }
  return best;
}
static const float SIG_PRO = 0.010f, SIG_AVG = 0.025f;   // human flip timing error (s)
static const float AIM_STEP = 0.004f, AIM_D0 = 0.04f, AIM_D1 = 0.66f;

// run the whole aim fan of both flippers once and keep the traces
struct Fan { std::vector<Result> shots[2]; };
static Fan fan(Physics &p, const Lab &L, const RunOpt &o) {
  Fan F;
  for (int f = 0; f < 2; f++)
    for (float d = AIM_D0; d <= AIM_D1; d += AIM_STEP) {
      float x, y;
      cradle(p, f, x, y);
      F.shots[f].push_back(run(p, L, x, y, 0, 0, aimFlip(f, d), o));
    }
  return F;
}

// the direction (rad) and speed of the best-matching cradle shot passing a spot on its way up:
// a designer lines a lane or ramp up with the shot that actually goes there
static bool shotLine(Physics &p, const Lab &L, int f, float sx, float sy, float &ang, float &speed) {
  float best = 1e9f;
  for (float d = AIM_D0; d <= AIM_D1; d += AIM_STEP) {
    float x, y; cradle(p, f, x, y);
    RunOpt o; o.record = true; o.maxT = 2.0f;
    Result r = run(p, L, x, y, 0, 0, aimFlip(f, d), o);
    size_t ka = 0;
    for (size_t k = 0; k < r.ys.size(); k++) if (r.ys[k] < r.ys[ka]) ka = k;
    for (size_t k = 1; k <= ka && k < r.xs.size(); k++) {
      if (r.ys[k] > 385 || r.ys[k] >= r.ys[k - 1]) continue;   // only the flight up the table
      float ex = r.xs[k] - r.xs[k - 1], ey = r.ys[k] - r.ys[k - 1], l2 = ex * ex + ey * ey + 1e-6f;
      float tt = clampf(((sx - r.xs[k - 1]) * ex + (sy - r.ys[k - 1]) * ey) / l2, 0, 1);
      float dd = hypotf(r.xs[k - 1] + ex * tt - sx, r.ys[k - 1] + ey * tt - sy);
      if (dd < best) {
        best = dd;
        ang = atan2f(r.ys[k - 1] - r.ys[k], r.xs[k - 1] - r.xs[k]);    // pointing back toward the flipper
        speed = hypotf(r.xs[k] - r.xs[k - 1], r.ys[k] - r.ys[k - 1]) / (6 * DT);
      }
    }
  }
  return best < 10;
}

// =====================================================================
// 1. physics sheet
static void physicsSheet() {
  Physics p;
  Lab L;
  fprintf(NUM, "\n== 1. PHYSICS SHEET (scale: 1 px = 2.14 mm; table 480 px = 1.03 m) ==\n");
  fprintf(NUM, "gravity along the table %.0f px/s^2 (= %.2f m/s^2, a 6.4 deg playfield); rolling drag %.0f px/s^2\n", L.gravity, L.gravity * 0.00214f, L.rollDecel);
  // material rebounds: ball at 600 px/s straight into a long wall of each material (no gravity)
  const char *mn[] = {"cushion", "rail", "metal", "rubber", "sling", "gate", "post", "bumper", "target", "stone", "wood", "brick", "soft"};
  fprintf(NUM, "rebound speed off each material (ball in at 300 / 600 / 1200 px/s, head-on):\n");
  for (int m = 0; m < M_COUNT; m++) {
    fprintf(NUM, "  %-8s", mn[m]);
    for (float vin : {300.0f, 600.0f, 1200.0f}) {
      p.reset(240, 480); p.gravity = 0; p.rollDecel = 0; p.rollDecelFree = 0;
      ColliderDef c = seg(20, 200, 220, 200, 2, (uint8_t)m);
      p.addCollider(c); p.buildGrid();
      int bi = p.addBall(120, 260, BR, false);
      p.balls[bi].vy = -vin;
      float out = 0;
      for (int n = 0; n < 600; n++) { p.nEvents = 0; p.step(DT); if (p.balls[bi].vy > 0) { out = sqrtf(p.balls[bi].vx * p.balls[bi].vx + p.balls[bi].vy * p.balls[bi].vy); break; } }
      fprintf(NUM, "  %4.0f->%4.0f", vin, out);
    }
    fprintf(NUM, "\n");
  }
  // flipper: exit speed and angle vs where on the flipper the ball sits (ball at rest, full flip)
  build(p, L);
  fprintf(NUM, "left flipper, ball resting on it, full flip: contact point -> exit speed / angle\n  ");
  for (float s = 0.2f; s <= 0.95f; s += 0.15f) {
    Flipper &F = p.flip[0];
    float ca = cosf(F.rest), sa = sinf(F.rest), nx = sa, ny = -ca;
    if (ny > 0) { nx = -nx; ny = -ny; }
    float rf = F.r0 + (F.r1 - F.r0) * s;
    float x = F.px + ca * F.len * s + nx * (rf + BR + 0.3f), y = F.py + sa * F.len * s + ny * (rf + BR + 0.3f);
    Flip fl = {0, 0.001f, 0.4f, -1, 0, 0};
    RunOpt o; o.maxT = 1.0f;
    Result r = run(p, L, x, y, 0, 0, fl, o);
    fprintf(NUM, " %.0f%%: %4.0f px/s %+5.1f deg |", s * 100, r.exitSp, r.exitAng);
  }
  fprintf(NUM, "\n");
  // rolling: a ball released at the top of the table, time to the flippers
  build(p, L);
  {
    Flip none = {-1, 0, 0, -1, 0, 0};
    RunOpt o; o.maxT = 6;
    Result r = run(p, L, 40, 120, 0, 0, none, o);
    fprintf(NUM, "ball let go at the top left (40,120): reaches the flippers in %.2f s\n", r.t);
  }
  fprintf(NUM, "frame-rate travel: a 1200 px/s ball moves %.0f px per frame at 15 fps, %.0f at 20, %.0f at 30 (the ball is 12.6 px)\n", 1200 / 15.0f, 1200 / 20.0f, 1200 / 30.0f);
}

// =====================================================================
// 2. aim atlas: can a player hit a 14 px target at each spot, and with which flipper?
static void aimAtlas() {
  Physics p; Lab L; build(p, L);
  RunOpt o; o.record = true; o.maxT = 3.0f; o.stopAtHome = true;
  Fan F = fan(p, L, o);
  FILE *f = csv("aim_atlas.csv", "x,y,pL_pro,pL_avg,pR_pro,pR_avg,winL_ms,winR_ms");
  int cells = 0, easy = 0;
  for (float y = 30; y <= 360; y += 10)
    for (float x = 22; x <= 218; x += 10) {
      if (y < 118 && hypotf(x - 120, y - 118) > 98) continue;
      float pp[2][2]; float win[2];
      for (int fl = 0; fl < 2; fl++) {
        std::vector<char> hit;
        for (const Result &r : F.shots[fl]) {
          bool h = false;
          // only the way up (until the apex) counts as a shot at it
          float apex = 1e9f; size_t ka = 0;
          for (size_t k = 0; k < r.ys.size(); k++) if (r.ys[k] < apex) { apex = r.ys[k]; ka = k; }
          for (size_t k = 0; k <= ka && k < r.xs.size(); k++)
            if ((r.xs[k] - x) * (r.xs[k] - x) + (r.ys[k] - y) * (r.ys[k] - y) < 7.0f * 7.0f + BR * BR) { h = true; break; }
          hit.push_back(h);
        }
        pp[fl][0] = pSuccess(hit, AIM_STEP, SIG_PRO);
        pp[fl][1] = pSuccess(hit, AIM_STEP, SIG_AVG);
        int best = 0, cur = 0;
        for (char h : hit) { cur = h ? cur + 1 : 0; if (cur > best) best = cur; }
        win[fl] = best * AIM_STEP * 1000;
      }
      fprintf(f, "%.0f,%.0f,%.3f,%.3f,%.3f,%.3f,%.0f,%.0f\n", x, y, pp[0][0], pp[0][1], pp[1][0], pp[1][1], win[0], win[1]);
      cells++;
      if (fmaxf(pp[0][1], pp[1][1]) > 0.5f) easy++;
    }
  fclose(f);
  fprintf(NUM, "\n== 2. AIM ATLAS ==\n%d of %d spots can be hit more than half the time by an average player (timing error 25 ms) with a 14 px target\n", easy, cells);
}

// =====================================================================
// 3 + 4. entrances: a lane/ramp mouth (two rails) at a spot, aimed at a flipper
static void entrances() {
  Physics p;
  FILE *f = csv("entrances.csv", "x,y,aim_off_deg,width,kind,p_pro,p_avg,miss_drain_pct,along_p10,along_p50,along_p90");
  fprintf(NUM, "\n== 3. ENTRANCES (two rails 50 px long; made = reaches 30 px inside) ==\n");
  struct Spot { float x, y; int shooter; const char *name; };
  Spot spots[] = {{40, 170, 1, "left orbit/ramp mouth, right flipper"}, {66, 120, 1, "left upper"}, {94, 100, 1, "left-centre"},
                  {120, 96, 0, "centre (left flipper)"}, {146, 100, 0, "right-centre"}, {174, 120, 0, "right upper"}, {200, 170, 0, "right orbit/ramp mouth, left flipper"},
                  {120, 200, 1, "centre low (right flipper)"}, {70, 230, 1, "left low"}, {170, 230, 0, "right low"}};
  for (const Spot &s : spots)
    for (float off : {0.0f, 15.0f, 30.0f})
      for (float w : {20.0f, 24.0f, 28.0f, 32.0f}) {
        // rails lined up with the shot that really goes through this spot, then rotated by off
        float a0 = 0, sp0 = 0;
        { Lab bare; build(p, bare); if (!shotLine(p, bare, s.shooter, s.x, s.y, a0, sp0)) continue; }
        float a = a0 + off / 57.2958f;
        float ux = cosf(a), uy = sinf(a), nx = -uy, ny = ux, hw = w * 0.5f + 2.5f;
        Lab L;
        for (int sd = -1; sd <= 1; sd += 2)
          L.extra.push_back(seg(s.x + nx * hw * sd, s.y + ny * hw * sd, s.x - ux * 50 + nx * hw * sd, s.y - uy * 50 + ny * hw * sd, 2.5f, M_METAL));
        Sensor sn = {0, s.x - ux * 30, s.y - uy * 30, w * 0.5f, a + 3.14159f, 0, 0, 0, 0, 0, 0, 0};
        L.sens.push_back(sn);
        build(p, L);
        RunOpt o; o.maxT = 3.0f;
        std::vector<char> hit; int misses = 0, missDrain = 0; std::vector<float> along;
        for (float d = AIM_D0; d <= AIM_D1; d += AIM_STEP) {
          float x, y; cradle(p, s.shooter, x, y);
          o.stopAtSensor = true;
          Result r = run(p, L, x, y, 0, 0, aimFlip(s.shooter, d), o);
          hit.push_back(r.end == E_SENSOR);
          if (r.end == E_SENSOR) along.push_back(r.spSensor);
          else { misses++; if (r.end == E_DRAIN) missDrain++; }
        }
        std::sort(along.begin(), along.end());
        auto q = [&](float pc) { return along.empty() ? 0.0f : along[(size_t)(pc * (along.size() - 1))]; };
        float pp = pSuccess(hit, AIM_STEP, SIG_PRO), pa = pSuccess(hit, AIM_STEP, SIG_AVG);
        fprintf(f, "%.0f,%.0f,%.0f,%.0f,%s,%.3f,%.3f,%.1f,%.0f,%.0f,%.0f\n", s.x, s.y, off, w, s.name, pp, pa, misses ? 100.0f * missDrain / misses : 0, q(.1), q(.5), q(.9));
      }
  fclose(f);
}

// =====================================================================
// 5. returns: a ramp/wire return drops the ball here; the player holds the flipper to catch
static void returns() {
  Physics p; Lab L; build(p, L);
  FILE *f = csv("returns_catch.csv", "x,y,vx,vy,held,caught_pct,drain_pct");
  fprintf(NUM, "\n== 5. RETURNS: where a ramp/wire return should drop the ball ==\n");
  struct D { float x, y; const char *what; };
  D drops[] = {{24, 330, "left wall, low (inlane guide top)"}, {40, 350, "left inlane guide"}, {60, 368, "left inlane, near flipper"},
               {216, 330, "right wall, low"}, {200, 350, "right inlane guide"}, {180, 368, "right inlane, near flipper"},
               {90, 330, "left of centre, mid-low"}, {120, 330, "dead centre, mid-low"}};
  for (const D &d : drops)
    for (float v : {100.0f, 250.0f, 400.0f, 600.0f}) {
      int caught = 0, drained = 0, n = 0;
      for (float ang = -20; ang <= 20; ang += 5) {
        // heading down the table toward the near flipper
        float tx = d.x < 120 ? 92.0f : 148.0f;
        float a = atan2f(400 - d.y, tx - d.x) + ang / 57.2958f;
        int f = d.x < 120 ? 0 : 1;
        Flip hold = {f, 0.0f, 3.0f, -1, 0, 0};   // a player holding the flipper to trap it
        RunOpt o; o.maxT = 3.0f; o.stopAtHome = false;
        Result r = run(p, L, d.x, d.y, cosf(a) * v, sinf(a) * v, hold, o);
        Ball &b = p.balls[0];
        n++;
        bool trapped = r.end == E_TIME && b.alive && b.y > 380 && fabsf(b.vx) + fabsf(b.vy) < 40;
        if (trapped) caught++; else if (r.end == E_DRAIN || b.y > 440) drained++;
      }
      fprintf(f, "%.0f,%.0f,%.0f,%.0f,1,%.1f,%.1f\n", d.x, d.y, v, 0.0f, 100.0f * caught / n, 100.0f * drained / n);
      fprintf(NUM, "  %-34s at %3.0f px/s: caught on a held flipper %3.0f%%, drained %3.0f%%\n", d.what, v, 100.0f * caught / n, 100.0f * drained / n);
    }
  fclose(f);
}

// =====================================================================
// 6. orbits: a lane up each wall into the arch
static void orbits() {
  Physics p;
  fprintf(NUM, "\n== 6. ORBITS (lane up the wall into the arch; shot by the opposite flipper) ==\n");
  for (float inner : {34.0f, 40.0f, 46.0f}) {
    Lab L;
    // left orbit: inner rail from y=290 up to y=118 at x=inner; right orbit mirrored
    L.extra.push_back(seg(inner, 290, inner, 120, 2.5f, M_METAL));
    L.extra.push_back(seg(240 - inner, 290, 240 - inner, 120, 2.5f, M_METAL));
    Sensor sL = {0, (16 + inner) * 0.5f, 200, (inner - 16) * 0.5f - 1, 0, 0, 0, 0, 0, 0, 0, 0};
    Sensor sR = {0, 240 - (16 + inner) * 0.5f, 200, (inner - 16) * 0.5f - 1, 0, 0, 0, 0, 0, 0, 0, 0};
    L.sens.push_back(sL); L.sens.push_back(sR);
    build(p, L);
    for (int shooter = 0; shooter < 2; shooter++) {
      std::vector<char> hit; int other = 0, made = 0; float tsum = 0; int home = 0, homeCatch = 0;
      for (float d = AIM_D0; d <= AIM_D1; d += AIM_STEP) {
        float x, y; cradle(p, shooter, x, y);
        RunOpt o; o.maxT = 5.0f; o.stopAtSensor = false;
        Result r = run(p, L, x, y, 0, 0, aimFlip(shooter, d), o);
        // made: entered the orbit on the far side from the shooter, going up
        int want = shooter == 0 ? 1 : 0;
        bool ok = r.sensor == want;
        hit.push_back(ok);
        if (ok) { made++; tsum += r.t; if (r.end == E_HOME) homeCatch++; home++; }
        if (r.sensor == 1 - want) other++;
      }
      fprintf(NUM, "  lane width %2.0f, shot from the %s flipper: pro %3.0f%% avg %3.0f%%; after a made orbit the ball comes home to a flipper (not the middle) %3.0f%% of the time, %.1f s round trip\n",
              inner - 16 - 5, shooter ? "right" : "left", 100 * pSuccess(hit, AIM_STEP, SIG_PRO), 100 * pSuccess(hit, AIM_STEP, SIG_AVG),
              home ? 100.0f * homeCatch / home : 0, made ? tsum / made : 0);
    }
  }
}

// =====================================================================
// 7. combos: shot -> comes back -> cradle -> next shot; how long does a loop take?
static void combos() {
  Physics p;
  fprintf(NUM, "\n== 7. COMBOS (ramp returns feeding the other flipper) ==\n");
  // a left ramp mouth shot by the right flipper whose return wire drops the ball on the left inlane,
  // and the mirror; a combo is right ramp -> left flipper -> left ramp -> ...
  Lab L;
  for (int side = 0; side < 2; side++) {
    float mx = side ? 150.0f : 90.0f, my = 110;
    int shooter = side ? 0 : 1;
    float a = 0, sp0 = 0;
    { Physics pb; Lab bare; build(pb, bare); bool ok = shotLine(pb, bare, shooter, mx, my, a, sp0); fprintf(NUM, "  ramp mouth (%.0f,%.0f): shot line found %d, angle %.0f deg, speed %.0f\n", mx, my, ok, a * 57.3f, sp0); }
    float ux = cosf(a), uy = sinf(a), nx = -uy, ny = ux, hw = 28 * 0.5f + 2.5f;
    for (int sd = -1; sd <= 1; sd += 2)
      L.extra.push_back(seg(mx + nx * hw * sd, my + ny * hw * sd, mx - ux * 40 + nx * hw * sd, my - uy * 40 + ny * hw * sd, 2.5f, M_METAL));
    // the ramp: mouth sensor; ride 0.9 s; drops on the OTHER side's... no: on the shooter's opposite inlane
    float ex = side ? 216.0f : 24.0f;   // each ramp returns down its own side: the left ramp (shot by the right flipper) feeds the left flipper
    Sensor s = {1, mx - ux * 26, my - uy * 26, 13, a + 3.14159f, 250, 0, ex, 335, side ? -80.0f : 80.0f, 260, 0.9f};
    L.sens.push_back(s);
  }
  build(p, L);
  for (int shooter = 0; shooter < 2; shooter++) {
    int made = 0, fed = 0, n = 0; float tloop = 0;
    for (float d = AIM_D0; d <= AIM_D1; d += AIM_STEP) {
      float x, y; cradle(p, shooter, x, y);
      RunOpt o; o.maxT = 6.0f; o.stopAtSensor = false; o.stopAtHome = true;
      // the player holds the other flipper up to catch the return
      Flip fl = aimFlip(shooter, d);
      fl.f3 = 1 - shooter; fl.t30 = 0.8f + d + 0.35f; fl.t31 = 6.0f;
      Flip combo = {shooter, 0.0f, 0.6f, shooter, 0.6f + d, 0.6f + d + 0.3f};
      (void)combo;
      Result r = run(p, L, x, y, 0, 0, fl, o);
      n++;
      if (r.sensor >= 0) {
        made++;
        // caught on the other flipper?
        Ball &b = p.balls[0];
        bool onOther = b.alive && ((shooter == 0 && b.x > 120) || (shooter == 1 && b.x < 120));
        if (onOther) { fed++; tloop += r.t; }
      }
    }
    fprintf(NUM, "  from the %s flipper: %d of %d timings make the ramp; the return reaches the other flipper %d times; shot-to-return %.1f s\n",
            shooter ? "right" : "left", made, n, fed, fed ? tloop / fed : 0);
  }
}

// =====================================================================
// 8. skill shot: plunger power -> where the ball first comes over the top
static void skillShot() {
  Physics p;
  Lab L;
  L.shell = ROYAL_COLL; L.shellN = 0;
  // count only the royal shell part: its first colliders up to the lane gate
  ColliderDef cs[64]; int n = 0;
  for (int i = 0; i < 43 && n < 64; i++) { ColliderDef c; memcpy(&c, &ROYAL_COLL[i], sizeof(c)); if (c.mat <= M_GATE && c.tag == 0) cs[n++] = c; }
  L.shell = cs; L.shellN = n;
  L.flips = ROYAL_FLIP;
  build(p, L);
  fprintf(NUM, "\n== 8. SKILL SHOT (shooter lane at x=%.0f; plunger speed = 650 + 1350 * pull^1.1 px/s) ==\n", ROYAL_DEF.laneX);
  FILE *f = csv("skillshot.csv", "pull,speed,first_x_at_top,apex_y,first_y_below_118_x");
  for (float pull = 0.1f; pull <= 1.001f; pull += 0.05f) {
    float v = 650.0f + 1350.0f * powf(pull, 1.1f);
    Flip none = {-1, 0, 0, -1, 0, 0};
    RunOpt o; o.maxT = 3.0f; o.record = true; o.stopAtHome = true;
    Result r = run(p, L, ROYAL_DEF.laneX, ROYAL_DEF.plungerY - BR - 1, 0, -v, none, o);
    // where does it come round the top: first x when y < 60 heading left
    float xt = -1, xb = -1;
    for (size_t k = 1; k < r.xs.size(); k++) {
      if (xt < 0 && r.ys[k] < 60 && r.xs[k] < ROYAL_DEF.laneIn - 10) xt = r.xs[k];
      if (xb < 0 && xt >= 0 && r.ys[k] > 118) { xb = r.xs[k]; break; }
    }
    fprintf(f, "%.2f,%.0f,%.1f,%.1f,%.1f\n", pull, v, xt, r.apexY, xb);
    fprintf(NUM, "  pull %.2f (%4.0f px/s): comes over the top at x=%5.1f, falls back past y=118 at x=%5.1f\n", pull, v, xt, xb);
  }
  fclose(f);
}

// =====================================================================
// 9. bumper clusters
static void bumpers() {
  Physics p;
  fprintf(NUM, "\n== 9. POP BUMPER CLUSTERS (three r=9 bumpers in a triangle; balls fed from the flippers' fan) ==\n");
  for (float cy : {90.0f, 140.0f, 190.0f})
    for (float sp : {26.0f, 32.0f, 40.0f}) {
      Lab L;
      float cx = 120;
      L.extra.push_back(seg(cx - sp * 0.5f, cy, cx - sp * 0.5f, cy, 9, M_BUMPER));
      L.extra.push_back(seg(cx + sp * 0.5f, cy, cx + sp * 0.5f, cy, 9, M_BUMPER));
      L.extra.push_back(seg(cx, cy - sp * 0.87f, cx, cy - sp * 0.87f, 9, M_BUMPER));
      build(p, L);
      RunOpt o; o.maxT = 6.0f; o.stopAtSensor = false;
      Fan F = fan(p, L, o);
      int shots = 0, entered = 0, pops = 0, home = 0, drain = 0; float tin = 0;
      for (int fl = 0; fl < 2; fl++)
        for (const Result &r : F.shots[fl]) {
          if (!r.exited) continue;
          shots++;
          int h = r.hits[0] + r.hits[1] + r.hits[2];
          if (h) { entered++; pops += h; if (r.end == E_HOME) home++; else if (r.end == E_DRAIN) drain++; tin += r.t; }
        }
      fprintf(NUM, "  centre y=%3.0f spacing %2.0f: %3.0f%% of shots reach it, %.1f pops each, %.1f s until the ball is home; after it %3.0f%% come back to a flipper, %3.0f%% down the middle\n",
              cy, sp, 100.0f * entered / shots, entered ? (float)pops / entered : 0, entered ? tin / entered : 0,
              entered ? 100.0f * home / entered : 0, entered ? 100.0f * drain / entered : 0);
    }
}

// =====================================================================
// 10. scoops: kick direction -> where the ball goes
static void scoops() {
  Physics p; Lab L; build(p, L);
  fprintf(NUM, "\n== 10. SCOOP KICKOUTS (ball kicked out at 380 px/s; player holds the near flipper) ==\n");
  for (float sx : {40.0f, 120.0f, 200.0f})
    for (float sy : {150.0f, 230.0f}) {
      fprintf(NUM, "  scoop at (%3.0f,%3.0f):", sx, sy);
      float bestA = 0, bestP = -1;
      for (float ang = 40; ang <= 140; ang += 10) {
        float a = ang / 57.2958f;
        int caught = 0, n = 0;
        for (float jit = -6; jit <= 6; jit += 3) {
          float aa = a + jit / 57.2958f;
          for (int f = 0; f < 2; f++) {
            Flip hold = {f, 0.0f, 3.0f, -1, 0, 0};
            RunOpt o; o.maxT = 3.0f; o.stopAtHome = false;
            Result r = run(p, L, sx, sy, cosf(aa) * 380, sinf(aa) * 380, hold, o);
            Ball &b = p.balls[0];
            if (r.end == E_TIME && b.alive && b.y > 380 && fabsf(b.vx) + fabsf(b.vy) < 40) caught++;
            n++;
          }
        }
        float pc = 100.0f * caught / n * 2;   // per-flipper choice: best of the two holds
        if (pc > bestP) { bestP = pc; bestA = ang; }
      }
      fprintf(NUM, " best kick %3.0f deg (90 = straight down) -> caught %3.0f%%\n", bestA, fminf(100, bestP));
    }
}

// =====================================================================
// 11. target banks: 3 standups in a row facing the flippers
static void banks() {
  Physics p;
  fprintf(NUM, "\n== 11. TARGET BANKS (3 targets 12 px wide, 2 px apart, facing the shooting flipper) ==\n");
  struct B { float x, y; int f; const char *n; };
  B bs[] = {{60, 150, 1, "left side, right flipper"}, {120, 120, 0, "centre, left flipper"}, {180, 150, 0, "right side, left flipper"},
            {120, 220, 1, "centre low, right flipper"}};
  for (const B &bk : bs) {
    float tx = bk.f ? 132.0f : 108.0f;
    float a = atan2f(398 - bk.y, tx - bk.x);          // face normal toward the flipper
    float ux = -sinf(a), uy = cosf(a);                 // along the bank
    Lab L;
    for (int k = -1; k <= 1; k++) {
      float cx = bk.x + ux * k * 14, cy = bk.y + uy * k * 14;
      L.extra.push_back(seg(cx - ux * 6, cy - uy * 6, cx + ux * 6, cy + uy * 6, 2.2f, M_TARGET));
    }
    build(p, L);
    RunOpt o; o.maxT = 4.0f;
    std::vector<char> any, each[3]; int afterDrain = 0, afterN = 0;
    for (float d = AIM_D0; d <= AIM_D1; d += AIM_STEP) {
      float x, y; cradle(p, bk.f, x, y);
      Result r = run(p, L, x, y, 0, 0, aimFlip(bk.f, d), o);
      bool h = r.hits[0] || r.hits[1] || r.hits[2];
      any.push_back(h);
      for (int k = 0; k < 3; k++) each[k].push_back(r.hits[k] > 0 && r.hits[(k + 1) % 3] == 0 && r.hits[(k + 2) % 3] == 0);
      if (h) { afterN++; if (r.end == E_DRAIN) afterDrain++; }
    }
    fprintf(NUM, "  %-28s any target: pro %3.0f%% avg %3.0f%%; one chosen target: avg %3.0f / %3.0f / %3.0f%%; after a hit the ball goes down the middle %3.0f%%\n",
            bk.n, 100 * pSuccess(any, AIM_STEP, SIG_PRO), 100 * pSuccess(any, AIM_STEP, SIG_AVG),
            100 * pSuccess(each[0], AIM_STEP, SIG_AVG), 100 * pSuccess(each[1], AIM_STEP, SIG_AVG), 100 * pSuccess(each[2], AIM_STEP, SIG_AVG),
            afterN ? 100.0f * afterDrain / afterN : 0);
  }
}

// =====================================================================
// 12. table checker: every kit table's elements, shot from the cradle
static void checker() {
  struct T { const char *name; const KitDef *def; };
  T ts[] = {{"ROYAL DRAW", &ROYAL_DEF}, {"TWENTY-ONE", &TWENTYONE_DEF}, {"PIXEL PREY", &PIXELPREY_DEF}, {"LEGEND", &LEGEND_DEF},
            {"STRIKE LANE", &STRIKE_DEF}, {"THE TOWER", &TOWER_DEF}};
  const char *tn[] = {"", "bumper", "drop", "standup", "rollover", "scoop", "spinner", "ramp", "sensor"};
  fprintf(NUM, "\n== 12. TABLE CHECKER (avg player = 25 ms timing error; best flipper) ==\n");
  Physics p;
  for (const T &t : ts) {
    if (getenv("ONLY") && !strstr(t.name, getenv("ONLY"))) continue;
    Lab L;
    L.shell = t.def->coll; L.shellN = t.def->nColl; L.flips = t.def->flips;
    // elements as colliders where the kit makes them, plus a sensor ring on every element
    for (int e = 0; e < t.def->nElem; e++) {
      ElemDef ed; memcpy(&ed, &t.def->elems[e], sizeof(ed));
      float r = ed.r > 0 ? ed.r : 6;
      if (ed.type == EL_BUMPER) { L.extra.push_back(seg(ed.x, ed.y, ed.x, ed.y, ed.r, M_BUMPER)); r = ed.r + BR + 2; }
      if (ed.type == EL_DROP || ed.type == EL_STANDUP) {
        float a = ed.ang * 0.0174533f, tx = -sinf(a), ty = cosf(a);
        L.extra.push_back(seg(ed.x - tx * ed.w * 0.5f, ed.y - ty * ed.w * 0.5f, ed.x + tx * ed.w * 0.5f, ed.y + ty * ed.w * 0.5f, 2.2f, M_TARGET));
        r = ed.w * 0.5f + BR + 3;
      }
      Sensor s = {0, ed.x, ed.y, r + 1, 0, 0, 0, 0, 0, 0, 0, 0};
      L.sens.push_back(s);
    }
    build(p, L);
    fprintf(NUM, "  %s (%d elements):\n", t.name, t.def->nElem);
    for (int e = 0; e < t.def->nElem && e < 31; e++) {
      ElemDef ed; memcpy(&ed, &t.def->elems[e], sizeof(ed));
      float best = 0, bestPro = 0; int bf = 0;
      for (int f = 0; f < 2; f++) {
        std::vector<char> hit;
        for (float d = AIM_D0; d <= AIM_D1; d += AIM_STEP * 2) {
          float x, y; cradle(p, f, x, y);
          RunOpt o; o.maxT = 3.0f; o.sensorMask = 1 << e;
          Result r = run(p, L, x, y, 0, 0, aimFlip(f, d), o);
          hit.push_back(r.end == E_SENSOR);
        }
        float pa = pSuccess(hit, AIM_STEP * 2, SIG_AVG), pp = pSuccess(hit, AIM_STEP * 2, SIG_PRO);
        if (pa > best) { best = pa; bestPro = pp; bf = f; }
      }
      fprintf(NUM, "    %-8s at (%3.0f,%3.0f): avg %3.0f%%  pro %3.0f%%  (%s flipper)%s\n", tn[ed.type < 9 ? ed.type : 0], ed.x, ed.y, 100 * best, 100 * bestPro,
              bf ? "right" : "left", best < 0.25f ? "   <- hard to hit" : "");
    }
    // loose-ball drain rate on this table (no flips)
    srand(11);
    int dr = 0, n = 0;
    for (int k = 0; k < 200; k++) {
      float x = 30 + rand() % 180, y = 40 + rand() % 220, a = (rand() % 628) / 100.0f, v = rand() % 600;
      bool clear = true;
      for (int i = 0; i < p.nColl; i++) {
        Collider &c = p.coll[i];
        float t2 = clampf(((x - c.ax) * c.dx + (y - c.ay) * c.dy) * c.invL2, 0, 1);
        if (hypotf(x - c.ax - c.dx * t2, y - c.ay - c.dy * t2) < c.rad + BR + 1) { clear = false; break; }
      }
      if (!clear) continue;
      Flip none = {-1, 0, 0, -1, 0, 0};
      RunOpt o; o.maxT = 10; o.sensorMask = 0;
      Result r = run(p, L, x, y, cosf(a) * v, sinf(a) * v, none, o);
      n++; if (r.end == E_DRAIN) dr++;
    }
    fprintf(NUM, "    loose balls going straight down the middle: %.0f%% (bare table: 55%%)\n", n ? 100.0f * dr / n : 0);
  }
}

int main(int argc, char **argv) {
  if (argc > 1) OUT = argv[1];
  std::string which = argc > 2 ? argv[2] : "all";
  NUM = fopen((OUT + "/lab_numbers.txt").c_str(), which == "all" ? "w" : "a");
  if (!NUM) { perror("numbers"); return 1; }
  auto want = [&](const char *k) { return which == "all" || which == k; };
  if (want("physics")) physicsSheet();
  if (want("aim")) aimAtlas();
  if (want("entrances")) entrances();
  if (want("returns")) returns();
  if (want("orbits")) orbits();
  if (want("combos")) combos();
  if (want("skill")) skillShot();
  if (want("bumpers")) bumpers();
  if (want("scoops")) scoops();
  if (want("banks")) banks();
  if (want("checker")) checker();
  fclose(NUM);
  return 0;
}
