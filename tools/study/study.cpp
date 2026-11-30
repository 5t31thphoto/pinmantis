// ============================================================
//  PINMANTIS flow study: how the ball really moves on our engine.
//  A bare cabinet (shell, funnel, two flippers, nothing else), the real physics
//  and real flipper hits the way a player makes them:
//   * cradle shots: catch, let the ball roll down the flipper, flip at the spot
//   * live shots: ball falling onto a resting flipper, flipped at some timing
//   * returns: balls coming off the upper playfield with no help
//   * obstacle sweeps: one post / bar at a time, everywhere, and what changes
//  Writes CSV for tools/study/report.py.
//  Build: tools/study/build.sh   Run: tools/study/study out_dir
// ============================================================
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include "../../src/engine/physics.h"
#include "../../src/gen/backnine_table.h"   // only its bare shell + flippers are used

static const int SHELL_N = 34;   // backnine's shell: arch, walls, inlane guides, funnel (its last collider, the chute, is left out)
static const float BALL_R = 6.3f, DT = 1.0f / 600.0f;

struct Obs { float ax, ay, bx, by, r; uint8_t mat; };

static void setup(Physics &p, const std::vector<Obs> &obs) {
  p.reset(240, 480);
  p.gravity = 500.0f;   // same as every kit table
  p.rollDecel = 58.0f;
  p.loadColliders(BACKNINE_COLL, SHELL_N);
  for (const Obs &o : obs) {
    ColliderDef d = {o.ax, o.ay, o.bx, o.by, o.r, o.mat, 0, 0};
    p.addCollider(d);
  }
  p.buildGrid();
  for (int i = 0; i < 2; i++) { FlipperDef f; memcpy(&f, &BACKNINE_FLIP[i], sizeof(f)); p.addFlipper(f); }
}

// ---------- one simulated ball; flips scripted by a callback ----------
struct Trace { std::vector<float> x, y; int hits; float exitVx, exitVy, exitX, exitY; float apexY; bool exited; int end; float tEnd; int obsHits; };
enum { END_DRAIN = 0, END_CAUGHT, END_TIME };

// script: flipper f pressed while t in [on, off)
struct Script { int f; float on, off; int f2; float on2, off2; };

static Trace run(Physics &p, float x, float y, float vx, float vy, const Script &sc, float maxT, int obsFrom, bool record) {
  for (int i = 0; i < p.nBalls; i++) p.balls[i].alive = false;
  p.nBalls = 0;
  for (int f = 0; f < p.nFlip; f++) {
    bool heldAtStart = (sc.f == f && sc.on <= 0.0f);   // a cradle starts with the flipper already up
    p.flip[f].ang = heldAtStart ? p.flip[f].up : p.flip[f].rest; p.flip[f].omega = 0; p.flip[f].pressed = heldAtStart;
  }
  int bi = p.addBall(x, y, BALL_R, true);
  Ball &b = p.balls[bi];
  b.vx = vx; b.vy = vy;
  Trace tr = {};
  tr.apexY = 1e9f; tr.end = END_TIME;
  bool onFlip = true;
  float t = 0;
  int n = 0;
  for (; t < maxT; t += DT, n++) {
    for (int f = 0; f < 2; f++) {
      bool pr = (sc.f == f && t >= sc.on && t < sc.off) || (sc.f2 == f && t >= sc.on2 && t < sc.off2);
      p.flip[f].pressed = pr;
    }
    p.nEvents = 0;
    p.step(DT);
    for (int e = 0; e < p.nEvents; e++)
      if ((p.events[e].type == EV_WALL || p.events[e].type == EV_KICK) && p.events[e].idx >= obsFrom && obsFrom >= 0) tr.obsHits++;
    // leaving the flipper zone upward = the shot
    if (onFlip && b.y < 380 && b.vy < 0) {
      onFlip = false; tr.exited = true;
      tr.exitVx = b.vx; tr.exitVy = b.vy; tr.exitX = b.x; tr.exitY = b.y;
    }
    if (!onFlip && b.y < tr.apexY) tr.apexY = b.y;
    if (record && (n % 6) == 0) { tr.x.push_back(b.x); tr.y.push_back(b.y); }
    if (b.y > 445) { tr.end = END_DRAIN; break; }
    if (!onFlip && b.y > 392 && b.vy > 0 && t > 0.3f) {
      // came back down: is it on a flipper (catchable) or going down the middle?
      tr.end = (b.x < 104 || b.x > 136) ? END_CAUGHT : END_DRAIN;
      if (record) { tr.x.push_back(b.x); tr.y.push_back(b.y); }
      break;
    }
  }
  tr.tEnd = t;
  return tr;
}

// left flipper geometry helpers
static void flipPoint(const Flipper &f, float s, float ang, float &x, float &y, bool up) {
  float ca = cosf(ang), sa = sinf(ang);
  float nx = sa, ny = -ca;              // normal
  if (ny > 0) { nx = -nx; ny = -ny; }    // pointing up the table
  (void)up;
  float rf = f.r0 + (f.r1 - f.r0) * s;
  x = f.px + ca * f.len * s + nx * (rf + BALL_R + 0.3f);
  y = f.py + sa * f.len * s + ny * (rf + BALL_R + 0.3f);
}

// ---------- shot sets ----------
struct Shot { float x, y, vx, vy; Script sc; const char *kind; float param; };

static std::vector<Shot> makeShots(Physics &p, bool dense) {
  std::vector<Shot> v;
  Flipper &L = p.flip[0];
  // cradle shots: ball resting in the raised flipper's cradle, flipper dropped, re-flipped
  // after a delay (the ball rolls down toward the tip meanwhile: later = further out)
  for (float d = 0.0f; d <= 0.60f; d += dense ? 0.01f : 0.03f) {
    float x, y;
    flipPoint(L, 0.12f, L.up, x, y, true);
    Shot s = {x, y, 0, 0, {0, 0.0f, 0.8f, 0, 0.8f + d, 0.8f + d + 0.25f}, "cradle", d};
    v.push_back(s);
  }
  // live shots: ball arrives from above onto the resting flipper; flipped with a timing offset
  for (float ix = 64; ix <= 112; ix += dense ? 4 : 8)
    for (float ivy = 150; ivy <= 600; ivy += dense ? 75 : 150)
      for (float tf = 0.0f; tf <= 0.16f; tf += dense ? 0.02f : 0.04f) {
        Shot s = {ix, 360, (ix < 80 ? 60.0f : 0.0f), ivy, {0, tf, tf + 0.25f, -1, 0, 0}, "live", tf};
        v.push_back(s);
      }
  return v;
}

static FILE *open(const std::string &dir, const char *name) {
  std::string p = dir + "/" + name;
  FILE *f = fopen(p.c_str(), "w");
  if (!f) { perror(p.c_str()); exit(1); }
  return f;
}

int main(int argc, char **argv) {
  std::string out = argc > 1 ? argv[1] : "tools/out/study";
  Physics p;
  std::vector<Obs> none;
  setup(p, none);

  // ===== 1. shots off the left flipper (the right flipper mirrors them) =====
  std::vector<Shot> shots = makeShots(p, true);
  FILE *fs = open(out, "shots.csv");
  FILE *ft = open(out, "shot_traces.csv");
  fprintf(fs, "id,kind,param,exitx,exity,vx,vy,speed,angle_deg,apexy,x_at_300,x_at_200,x_at_100,end,t\n");
  int id = 0;
  for (const Shot &s : shots) {
    Trace tr = run(p, s.x, s.y, s.vx, s.vy, s.sc, 6.0f, -1, true);
    if (!tr.exited) { id++; continue; }
    float sp = sqrtf(tr.exitVx * tr.exitVx + tr.exitVy * tr.exitVy);
    float ang = atan2f(tr.exitVx, -tr.exitVy) * 57.2958f;   // 0 = straight up, + = rightward
    auto xAt = [&](float yy) -> float {
      for (size_t k = 1; k < tr.y.size(); k++)
        if (tr.y[k - 1] > yy && tr.y[k] <= yy) return tr.x[k];
      return -1;
    };
    fprintf(fs, "%d,%s,%.3f,%.1f,%.1f,%.0f,%.0f,%.0f,%.1f,%.1f,%.1f,%.1f,%.1f,%d,%.2f\n", id, s.kind, s.param, tr.exitX, tr.exitY,
            tr.exitVx, tr.exitVy, sp, ang, tr.apexY, xAt(300), xAt(200), xAt(100), tr.end, tr.tEnd);
    for (size_t k = 0; k < tr.x.size(); k++) fprintf(ft, "%d,%.1f,%.1f\n", id, tr.x[k], tr.y[k]);
    id++;
  }
  fclose(fs); fclose(ft);

  // ===== 2. returns: balls leaving the upper playfield with nothing to help them =====
  FILE *fr = open(out, "returns.csv");
  FILE *frt = open(out, "return_traces.csv");
  fprintf(fr, "id,x0,y0,vx0,vy0,x_at_395,end,t\n");
  srand(7);
  auto frand = [](float a, float b) { return a + (b - a) * (rand() / (float)RAND_MAX); };
  std::vector<float> rx, ry, rvx, rvy;
  for (int k = 0; k < 600; k++) {
    float x = frand(26, 214), y = frand(30, 260);
    if (y < 118 && sqrtf((x - 120) * (x - 120) + (y - 118) * (y - 118)) > 96) { k--; continue; }
    float a = frand(0, 6.283f), v = frand(0, 700);
    rx.push_back(x); ry.push_back(y); rvx.push_back(cosf(a) * v); rvy.push_back(sinf(a) * v);
  }
  Script noFlip = {-1, 0, 0, -1, 0, 0};
  int base_drain = 0, base_caught = 0;
  for (size_t k = 0; k < rx.size(); k++) {
    Trace tr = run(p, rx[k], ry[k], rvx[k], rvy[k], noFlip, 12.0f, -1, k < 160);
    // find x where it crosses y=395
    float x395 = -1;
    for (size_t i = 1; i < tr.y.size(); i++) if (tr.y[i - 1] < 395 && tr.y[i] >= 395) { x395 = tr.x[i]; break; }
    if (tr.end == END_DRAIN) base_drain++; else base_caught++;
    fprintf(fr, "%d,%.1f,%.1f,%.0f,%.0f,%.1f,%d,%.2f\n", (int)k, rx[k], ry[k], rvx[k], rvy[k], x395, tr.end, tr.tEnd);
    if (k < 160) for (size_t i = 0; i < tr.x.size(); i++) fprintf(frt, "%d,%.1f,%.1f\n", (int)k, tr.x[i], tr.y[i]);
  }
  fclose(fr); fclose(frt);
  fprintf(stderr, "returns: %d of %zu end straight down the middle with no help\n", base_drain, rx.size());

  // ===== 3. obstacle sweeps =====
  std::vector<Shot> sshots = makeShots(p, false);
  auto sweep = [&](const char *name, float r, uint8_t mat, float len, float angDeg, int ystep) {
    FILE *fo = open(out, name);
    fprintf(fo, "x,y,shot_hit_rate,shot_apex_mean,return_hit_rate,return_drain_rate,return_time_mean,base_drain_rate\n");
    float ca = cosf(angDeg / 57.2958f), sa = sinf(angDeg / 57.2958f);
    for (float y = 40; y <= 370; y += ystep)
      for (float x = 30; x <= 210; x += 15) {
        if (y < 118 && sqrtf((x - 120) * (x - 120) + (y - 118) * (y - 118)) > 104 - r - 10) continue;
        if (y > 360 && (x < 40 || x > 200)) continue;
        std::vector<Obs> o = {{x - ca * len * 0.5f, y - sa * len * 0.5f, x + ca * len * 0.5f, y + sa * len * 0.5f, r, mat}};
        setup(p, o);
        int obsIdx = SHELL_N;
        int sh = 0, shHit = 0; float apex = 0;
        for (const Shot &s : sshots) {
          Trace tr = run(p, s.x, s.y, s.vx, s.vy, s.sc, 6.0f, obsIdx, false);
          if (!tr.exited) continue;
          sh++; if (tr.obsHits) shHit++; apex += tr.apexY;
        }
        int rn = 0, rHit = 0, rDrain = 0; float rt = 0;
        for (size_t k = 0; k < 220; k++) {
          // skip starts inside the obstacle
          float qx = rx[k], qy = ry[k];
          float dx = qx - x, dy = qy - y;
          if (sqrtf(dx * dx + dy * dy) < r + len * 0.5f + BALL_R + 2) continue;
          Trace tr = run(p, qx, qy, rvx[k], rvy[k], noFlip, 12.0f, obsIdx, false);
          rn++; if (tr.obsHits) rHit++; if (tr.end == END_DRAIN) rDrain++; rt += tr.tEnd;
        }
        fprintf(fo, "%.0f,%.0f,%.3f,%.1f,%.3f,%.3f,%.2f,%.3f\n", x, y, sh ? shHit / (float)sh : 0, sh ? apex / sh : 0,
                rn ? rHit / (float)rn : 0, rn ? rDrain / (float)rn : 0, rn ? rt / rn : 0, base_drain / (float)rx.size());
      }
    fclose(fo);
    fprintf(stderr, "sweep %s done\n", name);
  };
  sweep("sweep_post.csv", 7.0f, M_POST, 0, 0, 20);
  sweep("sweep_bumper.csv", 9.0f, M_BUMPER, 0, 0, 30);
  sweep("sweep_bar_lean_l.csv", 2.5f, M_RUBBER, 30, 35, 30);     // "\" leaning: high on the left
  sweep("sweep_bar_lean_r.csv", 2.5f, M_RUBBER, 30, -35, 30);    // "/" leaning

  // ===== 4. lane mouths: how wide must a lane be to take real shots? =====
  // two rails (2.5 px) 40 px long, axis aimed back at a flipper; "entered" = the ball passes
  // 30 px inside. Placed where the shot fan and the wall flow run.
  {
    FILE *fl = open(out, "lanes.csv");
    fprintf(fl, "x,y,aim,width,entered_pct\n");
    float spots[][2] = {{40, 150}, {70, 90}, {120, 70}, {170, 90}, {200, 150}, {120, 160}, {60, 200}, {180, 200}};
    for (auto &sp : spots)
      for (int aim = 0; aim < 2; aim++)
        for (float w = 14; w <= 30; w += 4) {
          float tx = aim ? 160.0f : 80.0f, ty = 405;   // aimed at the right / left flipper
          float dx = tx - sp[0], dy = ty - sp[1], L = sqrtf(dx * dx + dy * dy);
          float ux = dx / L, uy = dy / L, nx = -uy, ny = ux, hw = w * 0.5f + 2.5f;
          // the lane runs from the mouth (sp) away from the flippers for 40 px
          std::vector<Obs> o;
          for (int sd = -1; sd <= 1; sd += 2)
            o.push_back({sp[0] + nx * hw * sd, sp[1] + ny * hw * sd, sp[0] - ux * 40 + nx * hw * sd, sp[1] - uy * 40 + ny * hw * sd, 2.5f, M_METAL});
          setup(p, o);
          int n = 0, in = 0;
          for (const Shot &s : sshots) {
            Trace tr = run(p, s.x, s.y, s.vx, s.vy, s.sc, 4.0f, -1, true);
            if (!tr.exited) continue;
            n++;
            float gx = sp[0] - ux * 30, gy = sp[1] - uy * 30;
            for (size_t k = 0; k < tr.x.size(); k++)
              if ((tr.x[k] - gx) * (tr.x[k] - gx) + (tr.y[k] - gy) * (tr.y[k] - gy) < (w * 0.5f) * (w * 0.5f)) { in++; break; }
          }
          fprintf(fl, "%.0f,%.0f,%s,%.0f,%.1f\n", sp[0], sp[1], aim ? "right-flipper" : "left-flipper", w, n ? 100.0f * in / n : 0);
        }
    fclose(fl);
    fprintf(stderr, "lanes done\n");
  }
  // ===== 5. kickers (slingshot-style) above the flippers: saves vs blocking =====
  {
    FILE *fk = open(out, "kickers.csv");
    fprintf(fk, "x_top,y_top,len,shot_hit_pct,drain_pct,base_drain_pct\n");
    for (float yt = 300; yt <= 350; yt += 25)
      for (float xt = 30; xt <= 60; xt += 15)
        for (float len = 30; len <= 50; len += 20) {
          // a kicker on each side, leaning in toward the flippers
          std::vector<Obs> o = {{xt, yt, xt + len * 0.5f, yt + len * 0.87f, 2.5f, M_SLING},
                                {240 - xt, yt, 240 - xt - len * 0.5f, yt + len * 0.87f, 2.5f, M_SLING}};
          setup(p, o);
          int sh = 0, hit = 0, rn = 0, dr = 0;
          for (const Shot &s : sshots) {
            Trace tr = run(p, s.x, s.y, s.vx, s.vy, s.sc, 4.0f, SHELL_N, false);
            if (!tr.exited) continue;
            sh++; if (tr.obsHits) hit++;
          }
          for (size_t k = 0; k < 300; k++) {
            Trace tr = run(p, rx[k], ry[k], rvx[k], rvy[k], noFlip, 12.0f, SHELL_N, false);
            rn++; if (tr.end == END_DRAIN) dr++;
          }
          fprintf(fk, "%.0f,%.0f,%.0f,%.1f,%.1f,%.1f\n", xt, yt, len, sh ? 100.0f * hit / sh : 0, 100.0f * dr / rn, 100.0f * base_drain / rx.size());
        }
    fclose(fk);
  }
  // baseline for comparisons
  setup(p, none);
  return 0;
}
