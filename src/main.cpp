// ============================================================
//  PINMANTIS — mantis sigil pinball · Core2 · Basalt Softworks
//  2.5D four-table pinball cabinet:
//    1 PIXEL PREY   — arcade mashup (bricks / invaders)
//    2 RACK & ROLL  — pool · procedural minigolf · bowling
//    3 PRAY&PAYOUT  — video poker · blackjack · roulette ramp
//    4 ENDLESS MOLT — treadmill runner table
// ============================================================
#include <M5Unified.h>
#include <math.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>
#include "mantis_splash.h"

static const int W = 320, H = 240;
static const int TOP = 16;    // below HUD bar
static const int BOT = 236;   // flipper line / drain plane

// ---------- palette (hard set: teal / purple / pink on near-black) ----------
static const uint16_t COL_BG     = 0x0804;  // #05020c-ish deep space
static const uint16_t COL_PANEL  = 0x1040;  // #0e0820-ish
static const uint16_t COL_TEAL   = 0x0E9B;  // #1ad4c0
static const uint16_t COL_PURP   = 0xC1FE;  // #c43cff
static const uint16_t COL_PINK   = 0xF9AD;  // #ff4fd8
static const uint16_t COL_TEXT   = 0xEF9D;  // #f0e8ff
static const uint16_t COL_DIM    = 0x8A75;  // #8a7aad
static const uint16_t COL_GREEN  = 0x4FEB;  // mantis green
//statis const uint16_t COL_YEL    = 0xFFE0;
static inline uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
}
static uint16_t hsv565(float h, float s, float v) {
  while (h < 0) h += 360.f;
  while (h >= 360.f) h -= 360.f;
  float c = v * s, x = c * (1.f - fabsf(fmodf(h / 60.f, 2.f) - 1.f)), m = v - c;
  float r = 0, g = 0, b = 0;
  if (h < 60) { r = c; g = x; }
  else if (h < 120) { r = x; g = c; }
  else if (h < 180) { g = c; b = x; }
  else if (h < 240) { g = x; b = c; }
  else if (h < 300) { r = x; b = c; }
  else { r = c; b = x; }
  return rgb565((uint8_t)((r + m) * 255), (uint8_t)((g + m) * 255), (uint8_t)((b + m) * 255));
}

static M5Canvas canvas(&M5.Display);

// shared run-state globals (defined before the physics core uses them)
static uint8_t g_hardExit = 0;        // ball left the shooter lane with ramp speed
static uint8_t g_golfSegBase = 0;     // collider slot reserved for the moving gate
static int g_pinsAtRollStart = 0;     // standing pins when a bowling roll begins
static void forceGameOver(const char *msg);

// ---------- haptic (non-blocking) ----------
static uint32_t g_hapUntil = 0;
static uint8_t g_hapLevel = 0;
static void hap(uint8_t level, uint16_t ms) {
  g_hapLevel = level;
  g_hapUntil = millis() + ms;
  M5.Power.setVibration(level);
}
static void hapService() {
  if (g_hapLevel && millis() >= g_hapUntil) {
    M5.Power.setVibration(0);
    g_hapLevel = 0;
  }
}

// ---------- sound (async tones; no blocking delays in play) ----------
static bool g_spkOn = false;
static void spkBegin() {
  if (!g_spkOn) { M5.Speaker.begin(); M5.Speaker.setVolume(200); g_spkOn = true; }
}
static void spkEnd() {
  if (g_spkOn) { M5.Speaker.stop(); M5.Speaker.end(); g_spkOn = false; }
}
static void toneHz(int f, int ms) { if (g_spkOn && f > 0) M5.Speaker.tone(f, ms); }

static void sfxFlip()     { toneHz(190, 18); }
static void sfxBumper()   { toneHz(520 + (rand() % 120), 24); hap(70, 18); }
static void sfxSling()    { toneHz(320, 30); hap(90, 22); }
static void sfxTarget()   { toneHz(880, 40); hap(60, 15); }
static void sfxScore()    { toneHz(1047, 35); }
static void sfxServe()    { toneHz(240, 60); hap(80, 30); }
static void sfxRamp()     { toneHz(660, 40); toneHz(990, 60); }
static void sfxDrain() {
  toneHz(392, 90); delay(60); toneHz(311, 90); delay(60); toneHz(233, 140);
  hap(180, 200);
}
static void sfxGameOver() {
  const int seq[] = {523, 494, 440, 392, 330, 262};
  for (int i = 0; i < 6; i++) { toneHz(seq[i], 110); delay(120); }
}
static void sfxFanfare() {
  const int seq[] = {523, 659, 784, 1047, 784, 1047};
  for (int i = 0; i < 6; i++) { toneHz(seq[i], 70); delay(78); }
}

// ---------- pixel mantis art ----------
static void drawTinyMantis(int cx, int cy) {
  const int sc = 5;
  int dw = MANTIS_W / sc, dh = MANTIS_H / sc;
  int ox = cx - dw / 2, oy = cy - dh / 2;
  for (int y = 0; y < dh; y++) {
    for (int x = 0; x < dw; x++) {
      uint16_t col = mantis_splash[(y * sc) * MANTIS_W + (x * sc)];
      if (!col) continue;
      canvas.drawPixel(ox + x, oy + y, col);
    }
  }
}

static void splash() {
  spkBegin();
  canvas.fillSprite(rgb565(6, 2, 14));
  int ox = (W - MANTIS_W) / 2;
  int oy = 10;
  for (int y = 0; y < MANTIS_H; y++) {
    for (int x = 0; x < MANTIS_W; x++) {
      uint16_t col = mantis_splash[y * MANTIS_W + x];
      if (!col) continue;
      canvas.drawPixel(ox + x, oy + y, col);
    }
  }
  canvas.setTextSize(2);
  canvas.setTextColor(COL_TEAL);
  canvas.setCursor((W - 9 * 12) / 2, oy + MANTIS_H + 6);
  canvas.print("PINMANTIS");
  canvas.setTextSize(1);
  canvas.setTextColor(rgb565(120, 180, 160));
  canvas.setCursor(74, oy + MANTIS_H + 28);
  canvas.print("basalt softworks");
  canvas.setTextColor(COL_DIM);
  canvas.setCursor(96, oy + MANTIS_H + 40);
  canvas.print("four tables. three balls.");
  canvas.pushSprite(0, 0);
  const int seq[][2] = {
    {523, 55}, {659, 55}, {784, 55}, {1047, 110}, {0, 35},
    {784, 45}, {1047, 45}, {1319, 150}
  };
  for (unsigned i = 0; i < sizeof(seq) / sizeof(seq[0]); i++) {
    if (seq[i][0] == 0) delay(seq[i][1]);
    else { toneHz(seq[i][0], seq[i][1]); delay(seq[i][1] + 12); }
  }
  delay(320);
}

// ============================================================
//  PHYSICS — small custom 2.5D engine
//  World = screen space, y down. Ball has a drop shadow drawn
//  with an offset proportional to its "height" cue, walls get
//  bevel highlights: the 2.5D read.
// ============================================================
static const float GRAV = 0.16f;      // px / frame^2
static const float MAXV = 13.5f;
static const int BALL_R = 5;

struct Ball {
  float x, y, vx, vy;
  bool live;          // on the deck (false = captured / served)
};

struct Seg {          // static line collider, with optional kick
  float x1, y1, x2, y2;
  float kx, ky;       // impulse added on hit
  uint8_t oneWay;     // 1 = solid only when ball not moving up fast (shooter gate)
  uint8_t flash;      // render flash timer
};
struct Bumper {       // circular kicker
  float x, y, r;
  float kick;
  int score;
  uint8_t flash;
};

static Ball g_ball;
static bool g_inLane;             // ball resting in / travelling the shooter lane
static float g_plunger;           // 0..1 charge while B held
static bool g_plungHeld = false;

#define MAX_SEG 40
#define MAX_BMP 12
static Seg g_seg[MAX_SEG];
static int g_nSeg = 0;
static Bumper g_bmp[MAX_BMP];
static int g_nBmp = 0;

static void clearField() { g_nSeg = 0; g_nBmp = 0; }

static void addSeg(float x1, float y1, float x2, float y2, float kx = 0, float ky = 0, uint8_t oneWay = 0) {
  if (g_nSeg >= MAX_SEG) return;
  g_seg[g_nSeg++] = {x1, y1, x2, y2, kx, ky, oneWay, 0};
}
static void addBumper(float x, float y, float r, float kick, int score) {
  if (g_nBmp >= MAX_BMP) return;
  g_bmp[g_nBmp++] = {x, y, r, kick, score, 0};
}

// ---------- flippers ----------
struct Flipper {
  float px, py;         // pivot
  float len;
  float rest, act;      // angles (deg, 0 = +x, y down)
  float ang;            // current
  float w;              // half-width
  bool up;
};
static Flipper g_flipL, g_flipR;

static void flippersInit() {
  g_flipL = {118, 214, 30, 32, -52, 32, 4.5f, false};
  g_flipR = {202, 214, 30, 148, 232, 148, 4.5f, false};
}
static void flipperSet(Flipper &f, bool up) { f.up = up; }
static void flippersUpdate() {
  Flipper *fs[2] = {&g_flipL, &g_flipR};
  for (int i = 0; i < 2; i++) {
    Flipper &f = *fs[i];
    float target = f.up ? f.act : f.rest;
    float d = target - f.ang;
    float step = f.up ? -13.f : 9.f;   // swing speed deg/frame (up is ccw for L)
    // normalize direction: move toward target
    if (fabsf(d) < fabsf(step)) f.ang = target;
    else f.ang += (d > 0 ? 1 : -1) * fabsf(step);
  }
}
// ---------- ball helpers ----------
static void ballServe() {
  g_ball.x = 296; g_ball.y = 206;
  g_ball.vx = 0; g_ball.vy = 0;
  g_ball.live = true;
  g_inLane = true;
  g_hardExit = 0;
  g_plunger = 0; g_plungHeld = false;
}
static void ballToDeck(float x, float y) {
  g_ball.x = x; g_ball.y = y; g_ball.vx = 0; g_ball.vy = 0;
  g_ball.live = true; g_inLane = false;
}
static void clampSpeed(Ball &b) {
  float s = sqrtf(b.vx * b.vx + b.vy * b.vy);
  if (s > MAXV) { b.vx *= MAXV / s; b.vy *= MAXV / s; }
}

// ---------- collision ----------
static void collideSegs(Ball &b) {
  for (int i = 0; i < g_nSeg; i++) {
    Seg &s = g_seg[i];
    if (s.oneWay && b.vy < -2.f) continue;    // rising fast: pass (shooter gate)
    float dx = s.x2 - s.x1, dy = s.y2 - s.y1;
    float L2 = dx * dx + dy * dy;
    if (L2 < 0.001f) continue;
    float t = ((b.x - s.x1) * dx + (b.y - s.y1) * dy) / L2;
    if (t < 0) t = 0; if (t > 1) t = 1;
    float cx = s.x1 + dx * t, cy = s.y1 + dy * t;
    float nx = b.x - cx, ny = b.y - cy;
    float d2 = nx * nx + ny * ny;
    float rr = BALL_R;
    if (d2 >= rr * rr) continue;
    float d = sqrtf(d2); if (d < 0.001f) { nx = 0; ny = -1; d = 1; }
    nx /= d; ny /= d;
    // positional correction
    b.x += nx * (rr - d);
    b.y += ny * (rr - d);
    float vn = b.vx * nx + b.vy * ny;
    if (vn < 0) {
      float e = 0.5f;
      b.vx -= (1 + e) * vn * nx;
      b.vy -= (1 + e) * vn * ny;
      b.vx += s.kx; b.vy += s.ky;
      if (s.kx != 0 || s.ky != 0) { s.flash = 8; sfxSling(); }
    }
  }
}
static void collideBumpers(Ball &b, void (*onScore)(int)) {
  for (int i = 0; i < g_nBmp; i++) {
    Bumper &p = g_bmp[i];
    float nx = b.x - p.x, ny = b.y - p.y;
    float rr = p.r + BALL_R;
    float d2 = nx * nx + ny * ny;
    if (d2 >= rr * rr || d2 < 0.001f) continue;
    float d = sqrtf(d2);
    nx /= d; ny /= d;
    b.x = p.x + nx * (rr + 0.5f);
    b.y = p.y + ny * (rr + 0.5f);
    float vn = b.vx * nx + b.vy * ny;
    if (vn < 0) { b.vx -= 1.7f * vn * nx; b.vy -= 1.7f * vn * ny; }
    b.vx += nx * p.kick; b.vy += ny * p.kick;
    p.flash = 10;
    sfxBumper();
    onScore(p.score);
  }
}
static void collideFlipper(Ball &b, Flipper &f) {
  float a = f.ang * (float)M_PI / 180.f;
  float dx = cosf(a), dy = sinf(a);
  float t = ((b.x - f.px) * dx + (b.y - f.py) * dy) / (f.len * f.len);
  if (t < 0) t = 0; if (t > 1) t = 1;
  float cx = f.px + dx * f.len * t, cy = f.py + dy * f.len * t;
  float nx = b.x - cx, ny = b.y - cy;
  float rr = BALL_R + f.w;
  float d2 = nx * nx + ny * ny;
  if (d2 >= rr * rr) return;
  float d = sqrtf(d2); if (d < 0.001f) { nx = 0; ny = -1; d = 1; }
  nx /= d; ny /= d;
  b.x += nx * (rr - d);
  b.y += ny * (rr - d);
  // surface velocity from angular motion
  float angSpd = f.up ? -13.f : 9.f;                    // deg/frame
  float w = angSpd * (float)M_PI / 180.f;               // rad/frame
  float rx = cx - f.px, ry = cy - f.py;
  float pvx = -w * ry, pvy = w * rx;                    // point velocity
  float rvx = b.vx - pvx, rvy = b.vy - pvy;
  float vn = rvx * nx + rvy * ny;
  if (vn < 0) {
    rvx -= (1 + 0.25f) * vn * nx;
    rvy -= (1 + 0.25f) * vn * ny;
    b.vx = rvx + pvx; b.vy = rvy + pvy;
    if (f.up) sfxFlip();
  }
}

// ---------- base table geometry (every table shares this) ----------
static void buildBaseField() {
  clearField();
  // outer walls
  addSeg(8,  TOP, 8,  236);          // left
  addSeg(312, TOP, 312, 236);        // right
  addSeg(8,  TOP, 312, TOP);         // top
  // shooter lane (right): inner wall solid only below the exit gap
  addSeg(284, 48, 284, 236, 0, 0, 1);
  addSeg(284, 214, 312, 214);        // lane floor
  // outlane guides funnel toward flippers
  addSeg(8,   170, 30, 196);         // left inlane wall
  addSeg(312, 170, 284, 196);        // right inlane wall (into lane mouth)
  addSeg(30, 196, 44, 214);
  addSeg(284, 196, 276, 214);
  // slingshots above flippers
  addSeg(52,  168, 86,  196, 2.6f, -3.4f);   // left sling (kicks up-right)
  addSeg(268, 168, 234, 196, -2.6f, -3.4f);  // right sling
  // two classic bumpers mid-field
  addBumper(96,  84, 13, 3.4f, 100);
  addBumper(224, 84, 13, 3.4f, 100);
}

// ball integration; returns true if ball drained this frame
static bool ballStep(bool extraPull) {
  if (!g_ball.live) return false;
  Ball &b = g_ball;
  for (int sub = 0; sub < 2; sub++) {
    float g = GRAV * 0.5f;
    if (extraPull && !g_inLane) g += 0.05f;   // cue-ball table pull
    b.vy += g;
    b.vx *= 0.999f; b.vy *= 0.999f;
    if (fabsf(b.vx) < 0.02f) b.vx = 0;
    clampSpeed(b);
    b.x += b.vx * 0.5f;
    b.y += b.vy * 0.5f;

    if (g_inLane) {
      // keep inside lane while rising
      if (b.x < 284 + BALL_R) { b.x = 284 + BALL_R; if (b.vx < 0) b.vx = -b.vx * 0.5f; }
      if (b.x > 312 - BALL_R) { b.x = 312 - BALL_R; if (b.vx > 0) b.vx = -b.vx * 0.5f; }
      if (b.y < 48 + BALL_R && b.vy < 0) {
        // exit the top of the lane into the field
        float ev = -b.vy;
        b.vy = -ev * 0.4f;
        b.vx = -3.2f;
        g_inLane = false;
        g_hardExit = (ev > 7.f) ? 1 : 0;   // enough steam to reach the wheel
      }
      if (b.y > 214 - BALL_R) { b.y = 214 - BALL_R; b.vy = 0; b.vx = 0; }
    } else {
      collideSegs(b);
      collideFlipper(b, g_flipL);
      collideFlipper(b, g_flipR);
    }
  }
  for (int i = 0; i < g_nSeg; i++)
    if (g_seg[i].flash) g_seg[i].flash--;
  for (int i = 0; i < g_nBmp; i++)
    if (g_bmp[i].flash) g_bmp[i].flash--;
  if (b.y > BOT + 6) { b.live = false; return true; }  // drained
  return false;
}

// ---------- 2.5D render helpers ----------
static void drawDeckBase(uint16_t tint) {
  // cabinet: beveled rim + lit deck
  canvas.fillRect(0, 0, W, H, COL_BG);
  canvas.fillRect(4, 4, W - 8, H - 8, rgb565(14, 9, 26));       // rim outer
  canvas.drawRect(4, 4, W - 8, H - 8, COL_PURP);
  canvas.fillRect(8, TOP, 304, 236 - TOP, tint);                // deck
  canvas.drawFastHLine(8, TOP, 304, rgb565(60, 45, 90));        // deck top bevel light
  canvas.drawFastHLine(8, 235, 304, rgb565(0, 0, 0));           // deck bottom shade
  // playfield glow that follows the ball
  if (g_ball.live) {
    for (int r = 46; r > 6; r -= 8) {
      float a = 0.05f * (1.f - (float)r / 50.f);
      canvas.drawCircle((int)g_ball.x, (int)g_ball.y, r,
                        hsv565(160 + g_ball.x * 0.2f, 0.5f, a));
    }
  }
}
static void drawSegs() {
  for (int i = 0; i < g_nSeg; i++) {
    Seg &s = g_seg[i];
    uint16_t c = rgb565(90, 70, 130);
    if (s.flash) c = hsv565(300, 0.7f, 0.7f);
    else if (s.kx != 0 || s.ky != 0) c = COL_PINK;
    else if (s.oneWay) c = rgb565(40, 90, 80);
    canvas.drawLine(s.x1, s.y1, s.x2, s.y2, c);
    canvas.drawLine(s.x1, s.y1 - 1, s.x2, s.y2 - 1, rgb565(30, 24, 48)); // bevel shade
  }
}
static void drawBumpers() {
  for (int i = 0; i < g_nBmp; i++) {
    Bumper &p = g_bmp[i];
    uint16_t body = p.flash ? COL_TEXT : hsv565(190 + i * 30, 0.6f, 0.5f);
    canvas.fillCircle((int)p.x, (int)p.y + 2, (int)p.r, rgb565(0, 0, 0));      // shadow
    canvas.fillCircle((int)p.x, (int)p.y, (int)p.r, body);
    canvas.drawCircle((int)p.x, (int)p.y, (int)p.r, COL_TEAL);
    canvas.fillCircle((int)p.x, (int)p.y, (int)(p.r * 0.45f), COL_PANEL);
    canvas.drawCircle((int)p.x, (int)p.y, (int)(p.r * 0.45f), COL_PINK);
  }
}
static void drawFlippers() {
  Flipper *fs[2] = {&g_flipL, &g_flipR};
  uint16_t col[2] = {COL_TEAL, COL_PINK};
  for (int i = 0; i < 2; i++) {
    Flipper &f = *fs[i];
    float a = f.ang * (float)M_PI / 180.f;
    float tx = f.px + cosf(a) * f.len, ty = f.py + sinf(a) * f.len;
    canvas.drawLine((int)f.px, (int)f.py + 1, (int)tx, (int)ty + 1, rgb565(0, 0, 0));
    canvas.drawLine((int)f.px, (int)f.py, (int)tx, (int)ty, col[i]);
    canvas.drawLine((int)f.px, (int)f.py - 1, (int)tx, (int)ty - 1,
                    f.up ? COL_TEXT : rgb565(120, 220, 200));
    canvas.fillCircle((int)f.px, (int)f.py, 4, rgb565(200, 200, 210));
  }
}
static void drawBall() {
  if (!g_ball.live) return;
  // 2.5D: drop shadow offset as if ball floats above the deck
  int so = 3;
  if (g_inLane) so = 1;
  canvas.fillCircle((int)g_ball.x + so, (int)g_ball.y + so, BALL_R, rgb565(0, 0, 0));
  canvas.fillCircle((int)g_ball.x, (int)g_ball.y, BALL_R, rgb565(235, 235, 245));
  canvas.fillCircle((int)g_ball.x - 1, (int)g_ball.y - 2, 2, COL_TEXT);
  canvas.drawCircle((int)g_ball.x, (int)g_ball.y, BALL_R, rgb565(120, 120, 140));
}
static void drawPlunger() {
  // spring in the shooter lane bottom, compresses with charge
  int len = 14 - (int)(g_plunger * 8);
  canvas.fillRect(286, 214, 26, 20, COL_PANEL);
  canvas.setTextColor(COL_DIM);
  canvas.setCursor(286, 218);
  for (int i = 0; i < len; i += 4) canvas.print("_");
  if (g_plunger > 0.05f) {
    canvas.fillRect(286, 214, (int)(26 * g_plunger), 3, COL_PINK);
  }
}

// ============================================================
//  FRAMEWORK — menu, lives, HUD, input routing
// ============================================================
enum AppState : uint8_t { ST_MENU = 0, ST_PLAY, ST_OVER };
enum TableId : uint8_t { T_ARCADE = 0, T_SPORTS, T_CASINO, T_RUNNER, T_COUNT };

static AppState g_state = ST_MENU;
static TableId g_table = T_ARCADE;
static int g_sel = 0;                 // menu selection
static int g_lives = 3;
static uint32_t g_score = 0;          // per-table run score
static uint32_t g_overAt = 0;
static uint8_t g_overShown = 0;
static float g_t = 0;
static uint8_t g_tiltWarn = 0;
static uint32_t g_lastNudge = 0;

static const char *TABLE_NAME[T_COUNT] = {"PIXEL PREY", "RACK & ROLL", "PRAY & PAYOUT", "ENDLESS MOLT"};
static const char *TABLE_TAG[T_COUNT] = {
  "bricks & invaders",
  "pool / golf / bowling",
  "poker / blackjack / roulette",
  "the deck never stops"
};

// per-table hooks
static void tableEnter();    // reset run state, build field
static void tableUpdate();   // per-frame sim extras + collisions with table toys
static void tableDraw();     // toys, over the deck base
static void tableBShort();   // B tapped (context action)
static void tableDrawHud();  // extra HUD info (credits, hole, frame...)

// ---------- drain / lives / game over ----------
static void onDrain() {
  sfxDrain();
  g_lives--;
  if (g_lives > 0) {
    ballServe();
  } else {
    g_state = ST_OVER;
    g_overAt = millis();
    g_overShown = 0;
    sfxGameOver();
  }
}
static void gameOverTick() {
  if (!g_overShown && millis() - g_overAt > 2600) g_overShown = 1;
  // auto-reset into a fresh run on the same table
  if (g_overShown && millis() - g_overAt > 5200) {
    g_state = ST_PLAY;
    tableEnter();
  }
}
static void drawGameOver() {
  canvas.fillRect(30, 76, 260, 88, COL_PANEL);
  canvas.drawRect(30, 76, 260, 88, COL_PINK);
  canvas.drawRect(31, 77, 258, 86, COL_PURP);
  canvas.setTextSize(2);
  canvas.setTextColor(COL_PINK);
  canvas.setCursor(84, 88);
  canvas.print("GAME OVER");
  canvas.setTextSize(1);
  canvas.setTextColor(COL_TEXT);
  char buf[32];
  snprintf(buf, sizeof(buf), "%s  score %lu", TABLE_NAME[g_table], (unsigned long)g_score);
  canvas.setCursor(320 / 2 - (int)strlen(buf) * 3, 114);
  canvas.print(buf);
  if (!g_overShown) {
    canvas.setTextColor(COL_TEAL);
    canvas.setCursor(96, 132);
    canvas.print("the mantis eats well");
  } else {
    canvas.setTextColor(COL_DIM);
    canvas.setCursor(76, 132);
    canvas.print("B relaunch  /  hold B menu");
  }
  drawTinyMantis(160, 158);
}

// ---------- HUD ----------
static void drawHud() {
  // top bar
  canvas.fillRect(0, 0, W, 14, COL_PANEL);
  canvas.drawFastHLine(0, 14, W, COL_PURP);
  canvas.setTextSize(1);
  canvas.setTextColor(COL_TEAL);
  canvas.setCursor(6, 3);
  canvas.print("pinmantis");
  canvas.setTextColor(COL_PURP);
  canvas.setCursor(66, 3);
  canvas.print(TABLE_NAME[g_table]);
  // score
  char buf[16];
  snprintf(buf, sizeof(buf), "%lu", (unsigned long)g_score);
  canvas.setTextColor(COL_TEXT);
  canvas.setCursor(196 - (int)strlen(buf) * 6, 3);
  canvas.print(buf);
  // lives: three mantis eggs
  for (int i = 0; i < 3; i++) {
    uint16_t c = i < g_lives ? COL_GREEN : rgb565(30, 30, 40);
    canvas.fillEllipse(262 + i * 14, 7, 5, 6, c);
    if (i < g_lives) canvas.drawEllipse(262 + i * 14, 7, 5, 6, COL_TEAL);
  }
  canvas.setTextColor(COL_DIM);
  canvas.setCursor(308, 3);
  canvas.print("x");
  // table-specific extras
  tableDrawHud();
  // bottom bar
  canvas.fillRect(0, 226, W, 14, COL_PANEL);
  canvas.drawFastHLine(0, 226, W, COL_PURP);
  canvas.setTextColor(COL_DIM);
  canvas.setCursor(8, 229);
  canvas.print("<");
  canvas.setCursor(W - 14, 229);
  canvas.print(">");
  canvas.setTextColor(COL_TEAL);
  canvas.setCursor(W / 2 - 24, 229);
  canvas.print(g_inLane && g_ball.live ? "launch" : "holdB");
}

// ---------- menu ----------
static void menuDraw() {
  canvas.fillSprite(rgb565(6, 2, 14));
  canvas.setTextSize(2);
  canvas.setTextColor(COL_TEAL);
  canvas.setCursor(64, 8);
  canvas.print("PINMANTIS");
  canvas.setTextSize(1);
  canvas.setTextColor(COL_DIM);
  canvas.setCursor(78, 26);
  canvas.print("basalt softworks");
  drawTinyMantis(160, 74);
  for (int i = 0; i < T_COUNT; i++) {
    int y = 116 + i * 26;
    bool sel = (i == g_sel);
    canvas.fillRect(24, y, 272, 22, sel ? rgb565(24, 14, 44) : COL_PANEL);
    canvas.drawRect(24, y, 272, 22, sel ? COL_PINK : rgb565(40, 26, 70));
    canvas.setTextColor(sel ? COL_PINK : COL_TEAL);
    canvas.setCursor(34, y + 4);
    canvas.print(TABLE_NAME[i]);
    canvas.setTextColor(sel ? COL_TEXT : COL_DIM);
    char buf[40];
    snprintf(buf, sizeof(buf), "%d  %s", i + 1, TABLE_TAG[i]);
    canvas.setCursor(150, y + 7);
    canvas.print(buf);
  }
  canvas.setTextColor(COL_DIM);
  canvas.setCursor(56, 224);
  canvas.print("A/C pick table  B play");
}

// ============================================================
//  TABLE 1 — PIXEL PREY (classic arcade mashup)
//  Alternating waves: brick-breaker rows, then a space-invader
//  squadron. Bonus flies wander the deck. All toys are pixel
//  sprites that spawn with each wave.
// ============================================================
static const uint8_t SPR_A0[8] = {0x18,0x3C,0x7E,0xDB,0xFF,0x24,0x5A,0xA5};
static const uint8_t SPR_A1[8] = {0x18,0x3C,0x7E,0xDB,0xFF,0x5A,0x81,0x42};
static const uint8_t SPR_B0[8] = {0x24,0x7E,0xFF,0x5A,0xFF,0x24,0x42,0x81};
static const uint8_t SPR_B1[8] = {0x24,0x7E,0xFF,0x5A,0xFF,0x42,0x81,0x24};
static const uint8_t SPR_FLY[8] = {0x24,0x7E,0xDB,0x7E,0x24,0x42,0x00,0x00};

static void drawSprite(int x, int y, const uint8_t *bmp, int w, int h, uint16_t col) {
  for (int r = 0; r < h; r++) {
    uint8_t bits = bmp[r];
    for (int c = 0; c < w; c++) {
      if (bits & (0x80 >> c)) canvas.drawPixel(x + c, y + r, col);
    }
  }
}

#define BRICK_COLS 8
#define BRICK_ROWS 5
struct Brick { float x, y; uint8_t hp, alive; };
static Brick g_brick[BRICK_COLS * BRICK_ROWS];

#define INV_COLS 6
#define INV_ROWS 3
struct Invader { float x, y; uint8_t type, alive; };
static Invader g_inv[INV_COLS * INV_ROWS];
static float g_invDir = 1, g_invSpeed;
static int g_invAliveN = 0;
static uint32_t g_invStepAt = 0;

struct Fly { float x, y, ph; uint8_t alive; };
static Fly g_fly[3];

static uint8_t g_wave = 0;            // 0=bricks,1=invaders,...
static uint8_t g_arcMsg = 0;          // banner timer
static char g_arcMsgTxt[20];

static void arcadeBanner(const char *s) {
  strncpy(g_arcMsgTxt, s, sizeof(g_arcMsgTxt) - 1);
  g_arcMsgTxt[sizeof(g_arcMsgTxt) - 1] = 0;
  g_arcMsg = 90;
}

static void arcadeWalls() {
  buildBaseField();
  addSeg(36, 150, 36, 170);           // brick-guard posts
  addSeg(284, 150, 284, 170);
  addBumper(160, 120, 11, 3.0f, 50);  // center mothership bumper
}

static void arcadeSpawnWave() {
  g_wave++;
  if (g_wave & 1) {
    // invader squadron
    g_invAliveN = 0;
    for (int r = 0; r < INV_ROWS; r++)
      for (int c = 0; c < INV_COLS; c++) {
        Invader &v = g_inv[r * INV_COLS + c];
        v.x = 60 + c * 34; v.y = 30 + r * 18;
        v.type = (r == 0) ? 1 : 0;
        v.alive = 1;
        g_invAliveN++;
      }
    g_invDir = 1;
    g_invSpeed = 0.35f + g_wave * 0.05f;
    arcadeBanner("WAVE: INVADERS");
  } else {
    // brick field (hp scales with wave)
    uint8_t hpMax = (g_wave >= 4) ? 2 : 1;
    for (int r = 0; r < BRICK_ROWS; r++)
      for (int c = 0; c < BRICK_COLS; c++) {
        Brick &b = g_brick[r * BRICK_COLS + c];
        b.x = 26 + c * 32; b.y = 30 + r * 13;
        b.hp = hpMax; b.alive = 1;
      }
    arcadeBanner("WAVE: BRICKS");
  }
  // bonus flies spawn every wave
  for (int i = 0; i < 3; i++) {
    g_fly[i].x = 60 + i * 80;
    g_fly[i].y = 120 + (i * 27) % 60;
    g_fly[i].ph = i * 2.1f;
    g_fly[i].alive = 1;
  }
  sfxFanfare();
}

static void arcadeEnter() {
  g_score = 0;
  g_lives = 3;
  g_wave = 0;
  flippersInit();
  arcadeWalls();
  arcadeSpawnWave();
  ballServe();
}

// circle vs brick AABB
static bool ballHitsRect(float x, float y, float w, float h) {
  float cx = g_ball.x, cy = g_ball.y;
  float nx = cx < x ? x : (cx > x + w ? x + w : cx);
  float ny = cy < y ? y : (cy > y + h ? y + h : cy);
  float dx = cx - nx, dy = cy - ny;
  if (dx * dx + dy * dy > (float)(BALL_R * BALL_R)) return false;
  // reflect along smallest penetration
  if (fabsf(dx) > fabsf(dy)) g_ball.vx = -g_ball.vx;
  else g_ball.vy = -g_ball.vy;
  return true;
}

static void arcadeUpdate() {
  // invader march
  if (g_wave & 1) {
    uint32_t now = millis();
    float sp = g_invSpeed + (1.f - (float)g_invAliveN / (INV_COLS * INV_ROWS)) * 0.8f;
    if (now - g_invStepAt > (uint32_t)(24 - sp * 6)) {
      g_invStepAt = now;
      bool drop = false;
      for (int i = 0; i < INV_COLS * INV_ROWS; i++) {
        if (!g_inv[i].alive) continue;
        g_inv[i].x += g_invDir * 4;
        if (g_inv[i].x < 24 || g_inv[i].x > 264) drop = true;
      }
      if (drop) {
        g_invDir = -g_invDir;
        for (int i = 0; i < INV_COLS * INV_ROWS; i++)
          if (g_inv[i].alive) g_inv[i].y += 10;
      }
    }
    // invasion check
    for (int i = 0; i < INV_COLS * INV_ROWS; i++)
      if (g_inv[i].alive && g_inv[i].y > 158) {
        arcadeBanner("INVASION!");
        for (int j = 0; j < INV_COLS * INV_ROWS; j++) {
          g_inv[j].y = 30 + (j / INV_COLS) * 18;
          g_inv[j].x = 60 + (j % INV_COLS) * 34;
        }
        break;
      }
    // ball vs invaders
    if (g_ball.live) {
      for (int i = 0; i < INV_COLS * INV_ROWS; i++) {
        Invader &v = g_inv[i];
        if (!v.alive) continue;
        if (ballHitsRect(v.x, v.y, 10, 8)) {
          v.alive = 0;
          g_invAliveN--;
          g_score += 150;
          sfxTarget();
          if (g_invAliveN == 0) { g_score += 1000; arcadeSpawnWave(); }
        }
      }
    }
  } else {
    // ball vs bricks
    if (g_ball.live) {
      int alive = 0;
      for (int i = 0; i < BRICK_COLS * BRICK_ROWS; i++) {
        Brick &b = g_brick[i];
        if (!b.alive) continue;
        alive++;
        if (ballHitsRect(b.x, b.y, 30, 10)) {
          b.hp--;
          g_score += 50;
          sfxScore();
          if (b.hp == 0) { b.alive = 0; g_score += 50; sfxTarget(); }
        }
      }
      if (alive == 0) { g_score += 1000; arcadeSpawnWave(); }
    }
  }
  // flies wander; ball eats them
  for (int i = 0; i < 3; i++) {
    Fly &f = g_fly[i];
    if (!f.alive) continue;
    f.ph += 0.05f;
    f.x += sinf(f.ph) * 0.8f;
    f.y += cosf(f.ph * 0.7f) * 0.5f;
    if (f.x < 16) f.x = 16; if (f.x > 268) f.x = 268;
    if (f.y < 30) f.y = 30; if (f.y > 200) f.y = 200;
    if (g_ball.live && !g_inLane) {
      float dx = f.x + 4 - g_ball.x, dy = f.y + 4 - g_ball.y;
      if (dx * dx + dy * dy < 81) {
        f.alive = 0;
        g_score += 250;
        sfxFanfare();
        arcadeBanner("FLY +250");
      }
    }
  }
  if (g_arcMsg) g_arcMsg--;
}

static void arcadeDraw() {
  drawDeckBase(rgb565(10, 6, 20));
  // brick wave
  if (!(g_wave & 1)) {
    for (int r = 0; r < BRICK_ROWS; r++)
      for (int c = 0; c < BRICK_COLS; c++) {
        Brick &b = g_brick[r * BRICK_COLS + c];
        if (!b.alive) continue;
        uint16_t col = hsv565(300.f - r * 32.f, 0.75f, b.hp == 2 ? 0.75f : 0.4f);
        canvas.fillRect((int)b.x, (int)b.y, 30, 10, col);
        canvas.fillRect((int)b.x, (int)b.y, 30, 2, COL_TEXT);   // bevel
        canvas.drawRect((int)b.x, (int)b.y, 30, 10, rgb565(0, 0, 0));
      }
  } else {
    // invaders (two-frame walk cycle)
    const uint8_t *fr;
    for (int i = 0; i < INV_COLS * INV_ROWS; i++) {
      Invader &v = g_inv[i];
      if (!v.alive) continue;
      if (v.type == 0) fr = ((g_invStepAt / 48) & 1) ? SPR_A1 : SPR_A0;
      else fr = ((g_invStepAt / 48) & 1) ? SPR_B1 : SPR_B0;
      drawSprite((int)v.x, (int)v.y, fr, 8, 8, v.type ? COL_PINK : COL_TEAL);
    }
  }
  // flies
  for (int i = 0; i < 3; i++)
    if (g_fly[i].alive)
      drawSprite((int)g_fly[i].x, (int)g_fly[i].y, SPR_FLY, 8, 8, COL_GREEN);
  drawSegs();
  drawBumpers();
  drawPlunger();
  drawFlippers();
  drawBall();
  if (g_arcMsg) {
    canvas.fillRect(84, 96, 152, 16, COL_PANEL);
    canvas.drawRect(84, 96, 152, 16, COL_TEAL);
    canvas.setTextColor(COL_TEXT);
    canvas.setCursor(92, 100);
    canvas.print(g_arcMsgTxt);
  }
}

static void arcadeHud() {
  char buf[24];
  snprintf(buf, sizeof(buf), "wave %d", (int)g_wave);
  canvas.setTextColor(COL_DIM);
  canvas.setCursor(150, 3);
  canvas.print(buf);
}
static void arcadeB() { /* B reserved for plunger on this table */ }

// ============================================================
//  TABLE 2 — RACK & ROLL (pool / procedural minigolf / bowling)
// ============================================================
enum Sport : uint8_t { SPORT_POOL = 0, SPORT_GOLF, SPORT_BOWL, SPORT_COUNT };
static const char *SPORT_NAME[SPORT_COUNT] = {"POOL", "MINIGOLF", "BOWLING"};
static Sport g_sport = SPORT_POOL;

// generic ball-vs-ball (elastic-ish, for object balls / pins)
static void ballsCollide(Ball &a, Ball &b) {
  float nx = a.x - b.x, ny = a.y - b.y;
  float rr = 11.f;
  float d2 = nx * nx + ny * ny;
  if (d2 >= rr * rr || d2 < 0.001f) return;
  float d = sqrtf(d2);
  nx /= d; ny /= d;
  float push = (rr - d) / 2 + 0.2f;
  a.x += nx * push; a.y += ny * push;
  b.x -= nx * push; b.y -= ny * push;
  float rvx = a.vx - b.vx, rvy = a.vy - b.vy;
  float vn = rvx * nx + rvy * ny;
  if (vn < 0) {
    float imp = -vn * 0.9f;
    a.vx += imp * nx; a.vy += imp * ny;
    b.vx -= imp * nx; b.vy -= imp * ny;
  }
}
static void toyStep(Ball &b, float fric) {
  b.vy += GRAV;
  b.vx *= fric; b.vy *= fric;
  clampSpeed(b);
  b.x += b.vx; b.y += b.vy;
  collideSegs(b);
  // gutters
  if (b.y > 240) { b.live = false; }
}

// ---------- POOL ----------
#define POOL_BALLS 10
static Ball g_obj[POOL_BALLS];
static uint8_t g_potted[POOL_BALLS];
static float g_pk[6][2];               // pockets x,y
static int g_rackLeft;
static uint8_t g_scratchMsg = 0;

static void poolSetup() {
  // pockets: 4 corners + 2 side (clear of the shooter lane)
  const float P[6][2] = {
    {18, 26}, {266, 26}, {12, 122}, {266, 122}, {18, 206}, {252, 206}
  };
  for (int i = 0; i < 6; i++) { g_pk[i][0] = P[i][0]; g_pk[i][1] = P[i][1]; }
  // rack: triangle point-down toward the flippers
  int i = 0;
  for (int r = 0; r < 4 && i < POOL_BALLS; r++)
    for (int k = 0; k <= r; k++) {
      g_obj[i].x = 140 + (k - r / 2.f) * 14;
      g_obj[i].y = 54 + r * 13;
      g_obj[i].vx = g_obj[i].vy = 0;
      g_obj[i].live = true;
      g_potted[i] = 0;
      i++;
    }
  // last row ball 10 off to the side of the rack
  if (i < POOL_BALLS) {
    g_obj[i].x = 100; g_obj[i].y = 60; g_obj[i].vx = g_obj[i].vy = 0;
    g_obj[i].live = true; g_potted[i] = 0; i++;
  }
  g_rackLeft = i;
}

static void poolUpdate() {
  // step object balls: gravity to the deck only, no funnel pull
  for (int i = 0; i < POOL_BALLS; i++) {
    Ball &b = g_obj[i];
    if (!b.live) continue;
    toyStep(b, 0.992f);
    if (!b.live) continue;    // fell off deck edge somehow
    // pockets
    for (int p = 0; p < 6; p++) {
      float dx = b.x - g_pk[p][0], dy = b.y - g_pk[p][1];
      if (dx * dx + dy * dy < 100) {
        b.live = false;
        g_potted[i] = 1;
        g_rackLeft--;
        g_score += 200;
        sfxTarget();
        if (g_rackLeft == 0) {
          g_score += 1000;
          poolSetup();
          sfxFanfare();
        }
        break;
      }
    }
  }
  for (int i = 0; i < POOL_BALLS; i++)
    if (g_obj[i].live) ballsCollide(g_obj[i], g_ball);
  // cue scratched into a pocket: that is a drain
  if (g_ball.live && !g_inLane) {
    for (int p = 0; p < 6; p++) {
      float dx = g_ball.x - g_pk[p][0], dy = g_ball.y - g_pk[p][1];
      if (dx * dx + dy * dy < 100) {
        g_scratchMsg = 90;
        onDrain();
        break;
      }
    }
  }
  if (g_scratchMsg) g_scratchMsg--;
}

// ---------- MINIGOLF ----------
static uint32_t g_holeSeed;
static uint32_t g_rng;
static int g_holeNo, g_stroke, g_par, g_golfDrains;
static float g_cupX, g_cupY;
static Seg g_golfWall[6];
static int g_golfWallN;
struct Gate { float x, y, len, amp, ph; };
static Gate g_gate[1];
static uint8_t g_golfMsg = 0;
static char g_golfMsgTxt[18];

static uint32_t rndNext() {
  g_rng = g_rng * 1664525UL + 1013904223UL;
  return g_rng >> 16;
}

static void golfBanner(const char *s) {
  strncpy(g_golfMsgTxt, s, sizeof(g_golfMsgTxt) - 1);
  g_golfMsgTxt[sizeof(g_golfMsgTxt) - 1] = 0;
  g_golfMsg = 100;
}

static void golfSetupHole() {
  g_rng = 0x9E3779B9UL ^ (g_holeSeed + (uint32_t)g_holeNo * 2654435761UL);
  g_stroke = 0;
  g_golfDrains = 0;
  g_par = 3;
  g_cupX = 50 + (rndNext() % 190);
  g_cupY = 40 + (rndNext() % 90);
  // procedural walls (avoid cup + serve zone)
  g_golfWallN = 2 + (rndNext() % 3);
  for (int i = 0; i < g_golfWallN; i++) {
    float x1 = 30 + (rndNext() % 200);
    float y1 = 30 + (rndNext() % 110);
    float ang = (rndNext() % 628) / 100.f;
    float len = 30 + (rndNext() % 50);
    float x2 = x1 + cosf(ang) * len, y2 = y1 + sinf(ang) * len;
    if (x2 < 12) x2 = 12; if (x2 > 276) x2 = 276;
    if (y2 < 20) y2 = 20; if (y2 > 200) y2 = 200;
    // keep clear of the cup
    float mx = (x1 + x2) / 2, my = (y1 + y2) / 2;
    float cdx = mx - g_cupX, cdy = my - g_cupY;
    if (cdx * cdx + cdy * cdy < 1600) { x2 = x1 - (x2 - x1); }
    g_golfWall[i] = {x1, y1, x2, y2, 0, 0, 0, 0};
  }
  // dynamic obstacle: one oscillating gate
  g_gate[0].x = 60 + (rndNext() % 160);
  g_gate[0].y = 60 + (rndNext() % 80);
  g_gate[0].len = 26;
  g_gate[0].amp = 18 + (rndNext() % 22);
  g_gate[0].ph = 0;
  golfBanner("HOLE ");
  char tmp[8];
  snprintf(tmp, sizeof(tmp), "%d", g_holeNo);
  strncat(g_golfMsgTxt, tmp, sizeof(g_golfMsgTxt) - strlen(g_golfMsgTxt) - 1);
}

static void golfUpdate() {
  // oscillate the gate: rebuild its segment each frame
  Gate &gt = g_gate[0];
  gt.ph += 0.035f;
  float gx = gt.x + sinf(gt.ph) * gt.amp;
  Seg gateSeg = {gx - gt.len / 2, gt.y, gx + gt.len / 2, gt.y, 0, 0, 0, 0};
  // inject into collider list as a temporary segment (slot 0 of table walls)
  g_seg[g_golfSegBase] = gateSeg;
  // ball vs golf walls
  for (int i = 0; i < g_golfWallN; i++) {
    Seg &s = g_golfWall[i];
    float dx = s.x2 - s.x1, dy = s.y2 - s.y1;
    float L2 = dx * dx + dy * dy;
    if (L2 < 0.001f) continue;
    float t = ((g_ball.x - s.x1) * dx + (g_ball.y - s.y1) * dy) / L2;
    if (t < 0) t = 0; if (t > 1) t = 1;
    float cx = s.x1 + dx * t, cy = s.y1 + dy * t;
    float nx = g_ball.x - cx, ny = g_ball.y - cy;
    float rr = BALL_R;
    float d2 = nx * nx + ny * ny;
    if (d2 >= rr * rr) continue;
    float d = sqrtf(d2); if (d < 0.001f) { nx = 0; ny = -1; d = 1; }
    nx /= d; ny /= d;
    g_ball.x += nx * (rr - d); g_ball.y += ny * (rr - d);
    float vn = g_ball.vx * nx + g_ball.vy * ny;
    if (vn < 0) {
      g_ball.vx -= 1.5f * vn * nx;
      g_ball.vy -= 1.5f * vn * ny;
    }
  }
  // cup capture
  if (g_ball.live && !g_inLane) {
    float dx = g_ball.x - g_cupX, dy = g_ball.y - g_cupY;
    float sp = sqrtf(g_ball.vx * g_ball.vx + g_ball.vy * g_ball.vy);
    if (dx * dx + dy * dy < 36 && sp < 7.f) {
      uint32_t bonus;
      const char *tag;
      if (g_stroke <= 1) { bonus = 1500; tag = "ACE! +1500"; }
      else if (g_stroke <= g_par) { bonus = 800; tag = "BIRDIE +800"; }
      else if (g_stroke == g_par + 1) { bonus = 400; tag = "PAR +400"; }
      else { bonus = 200; tag = "BOGEY +200"; }
      g_score += bonus;
      golfBanner(tag);
      sfxFanfare();
      g_holeNo++;
      golfSetupHole();
      ballServe();
    }
  }
  if (g_golfMsg) g_golfMsg--;
}

// ---------- BOWLING ----------
struct Pin { float hx, hy, x, y, vx, vy; uint8_t down, live; };
static Pin g_pin[10];
static int g_frame, g_rollInFrame, g_rollIdx;
static uint8_t g_rolls[21];
static uint8_t g_bowlSettle = 0;
static char g_bowlMsg[18];

static void bowlSetupPins() {
  int i = 0;
  for (int r = 0; r < 4; r++)
    for (int k = 0; k <= r; k++) {
      // rack angled toward the shooter-lane exit (upper right)
      g_pin[i].hx = 244 + (r - 1.5f) * 9;
      g_pin[i].hy = 88 + (k - r / 2.f) * 13 - r * 8;
      g_pin[i].x = g_pin[i].hx; g_pin[i].y = g_pin[i].hy;
      g_pin[i].vx = g_pin[i].vy = 0;
      g_pin[i].down = 0; g_pin[i].live = 1;
      i++;
    }
}

static int bowlCountDown() {
  int n = 0;
  for (int i = 0; i < 10; i++) if (g_pin[i].down) n++;
  return n;
}

static int bowlFrameRolls(int f, int &at) {
  // returns number of rolls in frame f, starting at index at; advances at
  if (f < 9) {
    if (g_rolls[at] == 10) { int a = at; at += 1; return 1; }
    at += 2; return 2;
  }
  int n = 2;
  if (g_rolls[at] == 10 || g_rolls[at] + g_rolls[at + 1] == 10) n = 3;
  at += n; return n;
}

static int bowlScoreSoFar() {
  int total = 0, at = 0;
  for (int f = 0; f < g_frame; f++) {
    int start = at;
    int n = bowlFrameRolls(f, at);
    int s = 0;
    for (int i = start; i < at; i++) s += g_rolls[i];
    if (n == 1) s += g_rolls[at] + g_rolls[at + 1];               // strike
    else if (g_rolls[start] + g_rolls[start + 1] == 10) s += g_rolls[at];  // spare
    total += s;
  }
  return total;
}

static void bowlRecordRoll(int pins) {
  g_rolls[g_rollIdx++] = (uint8_t)pins;
  int down = bowlCountDown();
  bool strike = (pins == 10);
  if (g_frame < 9) {
    if (strike || g_rollInFrame == 1) {
      if (g_frame == 8 && (strike || g_rollInFrame == 1)) {
        // 10th frame handled below
      }
      if (g_frame < 9) {
        if (strike || g_rollInFrame == 1) {
          g_frame++;
          g_rollInFrame = 0;
          if (g_frame < 9 || g_frame == 9) { /* continue */ }
          bowlSetupPins();
          if (g_frame == 9 && strike) { /* 10th: reset for up to 2 more */ }
          if (g_frame >= 10) {
            // game complete
            g_score += (uint32_t)bowlScoreSoFar();
            forceGameOver("LANE CLEARED");
            return;
          }
        }
      }
    }
    g_rollInFrame++;
  } else {
    // 10th frame: up to 3 rolls
    if (g_rollIdx >= 21 || (g_rollInFrame >= 2 && g_rolls[18] != 10 &&
        g_rolls[18] + g_rolls[19] != 10)) {
      g_score += (uint32_t)bowlScoreSoFar();
      forceGameOver("GAME SET");
      return;
    }
    if ((strike || (g_rollInFrame == 1 && down == 10))) bowlSetupPins();
    g_rollInFrame++;
  }
  (void)down;
}

static void bowlUpdate() {
  // pin physics: deck gravity only, pin-pin + pin-cue collisions
  for (int i = 0; i < 10; i++) {
    Pin &p = g_pin[i];
    if (!p.live) continue;
    p.vy += GRAV;
    p.vx *= 0.99f; p.vy *= 0.99f;
    p.x += p.vx; p.y += p.vy;
    Ball pb = {p.x, p.y, p.vx, p.vy, true};
    collideSegs(pb);
    p.x = pb.x; p.y = pb.y; p.vx = pb.vx; p.vy = pb.vy;
    if (!p.down) {
      float dx = p.x - p.hx, dy = p.y - p.hy;
      if (dx * dx + dy * dy > 144) {
        p.down = 1;
        g_score += 40;
        sfxScore();
      }
    }
  }
  for (int i = 0; i < 10; i++)
    for (int j = i + 1; j < 10; j++) {
      Pin &a = g_pin[i], &b = g_pin[j];
      float nx = a.x - b.x, ny = a.y - b.y;
      float rr = 10.f;
      float d2 = nx * nx + ny * ny;
      if (d2 >= rr * rr || d2 < 0.001f) continue;
      float d = sqrtf(d2);
      nx /= d; ny /= d;
      float rvx = a.vx - b.vx, rvy = a.vy - b.vy;
      float vn = rvx * nx + rvy * ny;
      if (vn < 0) {
        float imp = -vn * 0.85f;
        a.vx += imp * nx; a.vy += imp * ny;
        b.vx -= imp * nx; b.vy -= imp * ny;
      }
    }
  // cue ball knocks pins
  if (g_ball.live && !g_inLane)
    for (int i = 0; i < 10; i++) {
      Pin &p = g_pin[i];
      float nx = g_ball.x - p.x, ny = g_ball.y - p.y;
      float rr = BALL_R + 5;
      float d2 = nx * nx + ny * ny;
      if (d2 >= rr * rr || d2 < 0.001f) continue;
      float d = sqrtf(d2);
      nx /= d; ny /= d;
      p.vx += nx * 3.5f; p.vy += ny * 3.5f;
      g_ball.vx -= nx * 0.8f; g_ball.vy -= ny * 0.8f;
      sfxSling();
    }
  // end of roll: ball past the deck or drained -> count and re-serve
  if (g_ball.live && !g_bowlSettle && !g_inLane) {
    float sp = sqrtf(g_ball.vx * g_ball.vx + g_ball.vy * g_ball.vy);
    if ((g_ball.y > 168 && g_ball.vy > 0) || sp < 0.15f) {
      g_ball.live = false;                 // swallow the ball; onDrain not used here
      int pins = bowlCountDown();
      int prev = (g_rollInFrame == 1 && g_frame < 9) ? 0 : g_rolls[g_rollIdx - 1];
      int knocked = pins - prev;
      if (knocked < 0) knocked = pins;
      snprintf(g_bowlMsg, sizeof(g_bowlMsg), "%d PINS", knocked);
      bowlRecordRoll(knocked);
      g_bowlSettle = 30;                   // brief beat before next serve
    }
  }
  if (g_bowlSettle) {
    g_bowlSettle--;
    if (g_bowlSettle == 1 && g_state == ST_PLAY) ballServe();
  }
}

// ============================================================
//  TABLE 3 — PRAY & PAYOUT (video poker · blackjack · roulette)
//  Credits are the bet. Targets act as buttons: DEAL/DRAW, the
//  five HOLD lanes under the cards, HIT/STAY, BET, and the
//  RED/BLACK standups that arm a color before the ramp shot.
//  The right ramp feeds the roulette wheel; the wheel pays and
//  spits the ball back down the lane.
// ============================================================
static int g_cred = 500;
static int g_bet = 25;
static uint8_t g_casMsg = 0;
static char g_casMsgTxt[22];

static void casMsg(const char *s) {
  strncpy(g_casMsgTxt, s, sizeof(g_casMsgTxt) - 1);
  g_casMsgTxt[sizeof(g_casMsgTxt) - 1] = 0;
  g_casMsg = 110;
}

// ---------- deck ----------
static uint8_t g_deck[52];
static int g_deckN = 0;
static void deckShuffle() {
  for (int i = 0; i < 52; i++) g_deck[i] = (uint8_t)i;
  for (int i = 51; i > 0; i--) {
    int j = rand() % (i + 1);
    uint8_t t = g_deck[i]; g_deck[i] = g_deck[j]; g_deck[j] = t;
  }
  g_deckN = 52;
}
static uint8_t dealCard() {
  if (g_deckN < 15) deckShuffle();
  return g_deck[--g_deckN];
}
static const char RANK_CH[13] = {'2','3','4','5','6','7','8','9','T','J','Q','K','A'};
static const char SUIT_CH[4]  = {'S','H','D','C'};   // spade heart diamond club
static uint16_t suitColor(uint8_t s) { return (s == 1 || s == 2) ? COL_PINK : COL_TEXT; }

// ---------- game state ----------
enum CasGame : uint8_t { CG_POKER = 0, CG_BLACKJACK };
static CasGame g_cg = CG_POKER;
enum CasPhase : uint8_t { CP_IDLE = 0, CP_POKER_HOLD, CP_POKER_DRAWN, CP_BJ_PLAY };
static CasPhase g_phase = CP_IDLE;
static uint8_t g_hand[6];        // player cards
static uint8_t g_dealer[6];
static uint8_t g_handN, g_dealerN;
static uint8_t g_held[5];
static uint8_t g_rbet = 0;       // 0 none, 1 red, 2 black armed for the ramp

// ---------- targets ----------
struct Target {
  float x, y, r;
  const char *label;
  uint8_t id;          // 0 deal/draw, 1..5 hold, 6 hit, 7 stay, 8 bet, 9 game, 10 red, 11 black
  uint8_t lit;
  uint8_t flash;
};
#define MAX_TGT 12
static Target g_tgt[MAX_TGT];
static int g_nTgt = 0;

static void tgtAdd(float x, float y, uint8_t id, const char *label) {
  if (g_nTgt >= MAX_TGT) return;
  g_tgt[g_nTgt++] = {x, y, 7, label, id, 0, 0};
}
static Target *tgtHit() {
  if (!g_ball.live || g_inLane) return nullptr;
  for (int i = 0; i < g_nTgt; i++) {
    Target &t = g_tgt[i];
    float dx = g_ball.x - t.x, dy = g_ball.y - t.y;
    float rr = t.r + BALL_R;
    if (dx * dx + dy * dy < rr * rr) {
      if (t.flash) continue;
      t.flash = 12;
      g_ball.vy = -fabsf(g_ball.vy) * 0.8f - 1.5f;   // pop the ball back up
      sfxTarget();
      return &t;
    }
  }
  return nullptr;
}

// ---------- poker evaluation ----------
static int pokerPayout() {
  int cnt[13] = {0}, scnt[4] = {0};
  for (int i = 0; i < 5; i++) {
    cnt[g_hand[i] >> 2]++; scnt[g_hand[i] & 3]++;
  }
  bool flush = false;
  for (int s = 0; s < 4; s++) if (scnt[s] == 5) flush = true;
  // straight (A-2-3-4-5 wheel included)
  int mask = 0;
  for (int r = 0; r < 13; r++) if (cnt[r]) mask |= 1 << r;
  bool straight = false;
  for (int r = 0; r <= 8; r++)
    if ((mask & (0x1F << r)) == 0x1F << r) straight = true;
  if ((mask & 0x100F) == 0x100F) straight = true;    // wheel
  int pairs = 0, trips = 0, quads = 0;
  for (int r = 0; r < 13; r++) {
    if (cnt[r] == 2) pairs++;
    if (cnt[r] == 3) trips++;
    if (cnt[r] == 4) quads++;
  }
  bool wheel = (mask & 0x100F) == 0x100F;
  int hi = 12;
  for (int r = 12; r >= 0; r--) if (cnt[r]) { hi = r; break; }
  if (straight && flush) {
    if (!wheel && hi == 12) return 250;      // royal
    return 50;                               // straight flush
  }
  if (quads) return 25;
  if (trips && pairs) return 9;              // full house
  if (flush) return 6;
  if (straight) return 4;
  if (trips) return 3;
  if (pairs == 2) return 2;
  if (pairs == 1 && hi >= 10) return 1;      // jacks or better
  return 0;
}
static const char *pokerName(int mult) {
  switch (mult) {
    case 250: return "ROYAL 250x";
    case 50:  return "STR FLUSH 50x";
    case 25:  return "QUADS 25x";
    case 9:   return "FULL HOUSE 9x";
    case 6:   return "FLUSH 6x";
    case 4:   return "STRAIGHT 4x";
    case 3:   return "TRIPS 3x";
    case 2:   return "TWO PAIR 2x";
    case 1:   return "JACKS+ 1x";
    default:  return "NO HAND";
  }
}

// ---------- blackjack helpers ----------
static int bjValue(const uint8_t *cards, int n) {
  int v = 0, aces = 0;
  for (int i = 0; i < n; i++) {
    int r = cards[i] >> 2;
    if (r >= 9 && r <= 11) v += 10;          // T J Q K
    else if (r == 12) { v += 11; aces++; }
    else v += r + 2;
  }
  while (v > 21 && aces) { v -= 10; aces--; }
  return v;
}
static bool bjBj(const uint8_t *cards, int n) {
  return n == 2 && bjValue(cards, n) == 21;
}

// ---------- casino table build ----------
static void casinoWalls() {
  buildBaseField();
  // roulette wheel housing top-right; ramp mouth below it
  // (drawn only; physics uses lane + capture zone)
  // orbit guide feeding the ramp
  addSeg(262, 120, 262, 170);
}

// target layout (positions fixed)
static void casinoTargets() {
  g_nTgt = 0;
  tgtAdd(60,  168, 9,  "GAME");      // cycle poker/blackjack
  tgtAdd(118, 168, 8,  "BET");
  tgtAdd(176, 168, 0,  (g_phase == CP_IDLE) ? "DEAL" :
         (g_cg == CG_POKER && g_phase == CP_POKER_HOLD) ? "DRAW" : "DEAL");
  tgtAdd(234, 168, 6,  "HIT");
  tgtAdd(234, 120, 7,  "STAY");
  tgtAdd(244, 196, 10, "RED");
  tgtAdd(268, 196, 11, "BLK");
  if (g_cg == CG_POKER && (g_phase == CP_POKER_HOLD || g_phase == CP_POKER_DRAWN))
    for (int i = 0; i < 5; i++) {
      tgtAdd(52 + i * 34, 116, (uint8_t)(1 + i), g_held[i] ? "HELD" : "HOLD");
    }
}

static uint8_t g_rState = 0;      // 0 idle, 1 spinning
static float g_rAngle = 0, g_rVel = 0;
static uint32_t g_rUntil = 0;
static uint8_t g_rResult = 0;

static void casinoEnter() {
  g_cred = 500; g_bet = 25;
  g_rState = 0; g_rbet = 0;
  g_phase = CP_IDLE;
  g_cg = CG_POKER;
  g_rbet = 0;
  g_lives = 3;
  g_score = 0;
  deckShuffle();
  casinoWalls();
  casinoTargets();
  ballServe();
  casMsg("PRAY THEN PAYOUT");
}

// ---------- casino actions ----------
static bool casWager() {
  if (g_cred >= g_bet) { g_cred -= g_bet; return true; }
  casMsg("NOT ENOUGH CRED");
  return false;
}

static void casDeal() {
  if (g_cg == CG_POKER) {
    if (!casWager()) return;
    g_handN = 5;
    for (int i = 0; i < 5; i++) { g_hand[i] = dealCard(); g_held[i] = 0; }
    g_phase = CP_POKER_HOLD;
    casMsg("HOLD THEN DRAW");
  } else {
    if (g_phase != CP_IDLE) return;
    if (!casWager()) return;
    g_handN = 2; g_dealerN = 2;
    g_hand[0] = dealCard(); g_hand[1] = dealCard();
    g_dealer[0] = dealCard(); g_dealer[1] = dealCard();
    g_phase = CP_BJ_PLAY;
    if (bjBj(g_hand, g_handN)) {
      int pay = (bjBj(g_dealer, g_dealerN)) ? g_bet : (g_bet * 3) / 2 + g_bet;
      g_cred += pay;
      g_score += (uint32_t)pay;
      casMsg(bjBj(g_dealer, g_dealerN) ? "PUSH" : "BLACKJACK!");
      g_phase = CP_IDLE;
      sfxFanfare();
    }
  }
}

static void casDraw() {
  if (g_cg != CG_POKER || g_phase != CP_POKER_HOLD) return;
  for (int i = 0; i < 5; i++)
    if (!g_held[i]) g_hand[i] = dealCard();
  int mult = pokerPayout();
  int pay = mult * g_bet;
  g_cred += pay;
  g_score += (uint32_t)pay;
  casMsg(pokerName(mult));
  if (mult >= 3) sfxFanfare(); else if (mult > 0) sfxScore();
  g_phase = CP_IDLE;
}

static void casHit() {
  if (g_cg != CG_BLACKJACK || g_phase != CP_BJ_PLAY) return;
  if (g_handN >= 6) return;
  g_hand[g_handN++] = dealCard();
  if (bjValue(g_hand, g_handN) > 21) {
    casMsg("BUST");
    g_phase = CP_IDLE;
    sfxDrain();
  }
}

static void casStay() {
  if (g_cg != CG_BLACKJACK || g_phase != CP_BJ_PLAY) return;
  while (bjValue(g_dealer, g_dealerN) < 17 && g_dealerN < 6)
    g_dealer[g_dealerN++] = dealCard();
  int p = bjValue(g_hand, g_handN), d = bjValue(g_dealer, g_dealerN);
  if (d > 21 || p > d) {
    g_cred += g_bet * 2;
    g_score += (uint32_t)(g_bet * 2);
    casMsg("WIN");
    sfxFanfare();
  } else if (p == d) {
    g_cred += g_bet;
    casMsg("PUSH");
  } else {
    casMsg("DEALER TAKES");
    sfxDrain();
  }
  g_phase = CP_IDLE;
}

// ---------- roulette ----------

static const uint8_t RED_NUM[18] = {1,3,5,7,9,12,14,16,18,19,21,23,25,27,30,32,34,36};
static bool rouletteIsRed(uint8_t n) {
  for (int i = 0; i < 18; i++) if (RED_NUM[i] == n) return true;
  return false;
}
static const char *rouletteColor(uint8_t n) {
  if (n == 0) return "GREEN";
  return rouletteIsRed(n) ? "RED" : "BLACK";
}

static void rouletteStart() {
  g_rState = 1;
  g_rVel = 0.55f + (rand() % 20) * 0.005f;
  g_rUntil = millis() + 2200;
  g_ball.live = false;             // captured by the wheel
  sfxRamp();
  hap(120, 60);
}
static void rouletteTick() {
  if (!g_rState) return;
  g_rAngle += g_rVel;
  g_rVel *= 0.982f;
  if (millis() > g_rUntil && g_rVel < 0.02f) {
    g_rState = 0;
    g_rResult = (uint8_t)(rand() % 37);
    if (g_rbet) {
      bool win;
      uint8_t hit = g_rbet == 1 ? 1 : 2;   // 1=red 2=black
      uint8_t got = g_rResult == 0 ? 0 : (rouletteIsRed(g_rResult) ? 1 : 2);
      if (got == 0) { win = true; g_cred += g_bet * 7; g_score += (uint32_t)(g_bet * 7); casMsg("ZERO x7!"); }
      else if (got == hit) { win = true; g_cred += g_bet * 2; g_score += (uint32_t)(g_bet * 2); casMsg("RAMP PAY x2"); }
      else { win = false; casMsg("RAMP LOSS"); }
      (void)win;
      g_rbet = 0;
      if (got == 0 || got == hit) sfxFanfare(); else sfxDrain();
    } else {
      g_score += 100;
      casMsg("RAMP +100");
    }
    // spit the ball back into play
    ballServe();
  }
}

static void casinoUpdate() {
  casinoTargets();   // labels follow phase
  if (g_rState) { rouletteTick(); return; }
  Target *t = tgtHit();
  if (t) {
    switch (t->id) {
      case 0:
        if (g_cg == CG_POKER && g_phase == CP_POKER_HOLD) casDraw();
        else if (g_phase == CP_IDLE) casDeal();
        break;
      case 8:
        g_bet = (g_bet >= 100) ? 10 : (g_bet == 10 ? 25 : (g_bet == 25 ? 50 : 100));
        break;
      case 9:
        if (g_phase == CP_IDLE) {
          g_cg = (g_cg == CG_POKER) ? CG_BLACKJACK : CG_POKER;
          casMsg(g_cg == CG_POKER ? "VIDEO POKER" : "BLACKJACK");
        }
        break;
      case 6: casHit(); break;
      case 7: casStay(); break;
      case 10:
        g_rbet = (g_rbet == 1) ? 0 : 1;
        casMsg(g_rbet ? "BET RED" : "RAMP BET OFF");
        break;
      case 11:
        g_rbet = (g_rbet == 2) ? 0 : 2;
        casMsg(g_rbet ? "BET BLACK" : "RAMP BET OFF");
        break;
      default:
        if (t->id >= 1 && t->id <= 5 && g_cg == CG_POKER && g_phase == CP_POKER_HOLD) {
          int i = t->id - 1;
          g_held[i] = !g_held[i];
        }
        break;
    }
  }
  // ramp capture: only a hard lane exit reaches the wheel mouth
  if (g_ball.live && !g_inLane && g_hardExit) {
    if (g_ball.x > 248 && g_ball.y < 115) {
      g_hardExit = 0;
      rouletteStart();
    }
  }
  // idle drain guard: hand in progress is void
  if (g_casMsg) g_casMsg--;
}

// draw a card face
static void drawCard(int x, int y, uint8_t card, bool held) {
  canvas.fillRect(x + 1, y + 1, 24, 32, rgb565(0, 0, 0));
  canvas.fillRect(x, y, 24, 32, held ? rgb565(40, 34, 60) : COL_TEXT);
  canvas.drawRect(x, y, 24, 32, held ? COL_PINK : rgb565(90, 90, 110));
  uint8_t rank = card >> 2, suit = card & 3;
  canvas.setTextColor(suitColor(suit));
  canvas.setCursor(x + 3, y + 3);
  canvas.print(RANK_CH[rank]);
  canvas.setCursor(x + 3, y + 13);
  canvas.print(SUIT_CH[suit]);
  canvas.setCursor(x + 14, y + 22);
  canvas.print(RANK_CH[rank]);
}

static void casinoDraw() {
  drawDeckBase(rgb565(12, 8, 18));
  // roulette wheel (top-right housing)
  int wx = 272, wy = 52;
  canvas.fillCircle(wx + 2, wy + 3, 36, rgb565(0, 0, 0));
  canvas.fillCircle(wx, wy, 36, rgb565(28, 20, 44));
  canvas.drawCircle(wx, wy, 36, COL_TEAL);
  canvas.drawCircle(wx, wy, 27, COL_PURP);
  for (int i = 0; i < 37; i++) {
    float a = g_rAngle + i * (2.f * (float)M_PI / 37.f);
    uint8_t n = (uint8_t)i;
    uint16_t c = n == 0 ? COL_GREEN : (rouletteIsRed(n) ? COL_PINK : rgb565(30, 30, 40));
    canvas.drawLine(wx + (int)(cosf(a) * 28), wy + (int)(sinf(a) * 28),
                    wx + (int)(cosf(a) * 35), wy + (int)(sinf(a) * 35), c);
  }
  canvas.fillCircle(wx, wy, 8, COL_TEXT);
  canvas.fillCircle(wx, wy, 3, COL_PINK);
  // ball-in-wheel indicator while spinning
  if (g_rState) {
    float ba = -g_rAngle * 2.3f;
    canvas.fillCircle(wx + (int)(cosf(ba) * 22), wy + (int)(sinf(ba) * 22), 3, COL_TEXT);
  }
  // ramp guide visual
  canvas.drawLine(262, 120, 284, 96, rgb565(70, 60, 100));
  canvas.drawLine(284, 96, 284, 48, rgb565(70, 60, 100));
  // cards
  if (g_cg == CG_POKER && g_phase != CP_IDLE) {
    for (int i = 0; i < 5; i++)
      drawCard(40 + i * 34, 40, g_hand[i], g_held[i] != 0);
  } else if (g_cg == CG_BLACKJACK && g_dealerN >= 2) {
    drawCard(60, 40, g_dealer[0], false);
    if (g_phase == CP_BJ_PLAY) {
      canvas.fillRect(90, 40, 24, 32, rgb565(60, 30, 80));
      canvas.drawRect(90, 40, 24, 32, COL_PURP);
    } else {
      drawCard(90, 40, g_dealer[1], false);
    }
    for (int i = 0; i < g_handN; i++) drawCard(60 + i * 28, 84, g_hand[i], false);
  } else {
    canvas.setTextColor(rgb565(60, 50, 90));
    canvas.setCursor(52, 60);
    canvas.print(g_cg == CG_POKER ? "VIDEO POKER" : "BLACKJACK");
  }
  // targets
  for (int i = 0; i < g_nTgt; i++) {
    Target &t = g_tgt[i];
    bool active = true;
    if (t.id == 6 || t.id == 7) active = (g_cg == CG_BLACKJACK && g_phase == CP_BJ_PLAY);
    if (t.id >= 1 && t.id <= 5) active = (g_cg == CG_POKER && g_phase == CP_POKER_HOLD);
    if (t.id == 10) active = g_rbet != 2;
    if (t.id == 11) active = g_rbet != 1;
    uint16_t c;
    if (t.id == 10) c = COL_PINK;
    else if (t.id == 11) c = COL_TEXT;
    else c = active ? COL_TEAL : rgb565(50, 44, 66);
    if (t.flash) c = COL_TEXT;
    canvas.fillCircle((int)t.x, (int)t.y, (int)t.r, c);
    canvas.drawCircle((int)t.x, (int)t.y, (int)t.r, rgb565(0, 0, 0));
    canvas.setTextColor(active ? COL_TEXT : COL_DIM);
    int ll = 0; for (const char *q = t.label; *q; q++) ll++;
    canvas.setCursor((int)t.x - ll * 3, (int)t.y + 9);
    canvas.print(t.label);
    if (t.flash) t.flash--;
  }
  drawSegs();
  drawBumpers();
  drawPlunger();
  drawFlippers();
  drawBall();
  if (g_casMsg) {
    canvas.fillRect(64, 140, 192, 14, COL_PANEL);
    canvas.drawRect(64, 140, 192, 14, COL_TEAL);
    canvas.setTextColor(COL_TEXT);
    canvas.setCursor(70, 143);
    canvas.print(g_casMsgTxt);
  }
  if (g_rState) {
    canvas.fillRect(84, 96, 152, 16, COL_PANEL);
    canvas.drawRect(84, 96, 152, 16, COL_PINK);
    canvas.setTextColor(COL_TEXT);
    canvas.setCursor(92, 100);
    canvas.print("ROULETTE...");
  }
}

static void casinoHud() {
  char buf[28];
  snprintf(buf, sizeof(buf), "cred %d bet %d", g_cred, g_bet);
  canvas.setTextColor(COL_DIM);
  canvas.setCursor(104, 3);
  canvas.print(buf);
}
static void casinoB() {
  if (g_phase == CP_POKER_HOLD) casDraw();
  else if (g_phase == CP_IDLE) casDeal();
}

// ============================================================
//  TABLE 4 — ENDLESS MOLT (treadmill runner)
//  Classic pinball hardware marches down the deck from the top
//  and off the bottom. Survive. Distance is the score.
// ============================================================
struct ObSeg { float x1, y1, x2, y2; uint8_t kind; uint8_t flash; };
struct ObBmp { float x, y, r, kick; uint8_t flash; };
#define MAX_OBS 24
static ObSeg g_os[MAX_OBS];
static int g_osN = 0;
static ObBmp g_ob[MAX_OBS];
static int g_obN = 0;
static float g_scroll;         // px scrolled total = distance
static float g_speed;          // current scroll speed px/frame
static uint32_t g_dist;        // score distance
static uint32_t g_nextSpawn;   // distance of next spawn row
static uint32_t g_lastRowY;    // last row spawn height (screen y)

static void runnerClear() { g_osN = 0; g_obN = 0; }

static void runnerSpawnRow() {
  // choose a gap column so there is always a survivable lane
  int gap = rand() % 5;                 // 0..4 lanes across 24..268
  uint8_t kind = (uint8_t)(rand() % 4);
  for (int lane = 0; lane < 5; lane++) {
    if (lane == gap) continue;
    float x = 36 + lane * 48;
    if (kind == 0) {
      // slalom slingshot posts
      if (g_osN < MAX_OBS) {
        float tilt = ((lane & 1) ? 14 : -14);
        g_os[g_osN++] = {x - 16, -4, x + 16, -4 + tilt, 1, 0};
      }
    } else if (kind == 1) {
      // bumper
      if (g_obN < MAX_OBS)
        g_ob[g_obN++] = {x, -8, 11, 3.2f, 0};
    } else if (kind == 2) {
      // gate wall
      if (g_osN < MAX_OBS)
        g_os[g_osN++] = {x - 20, -4, x + 20, -4, 0, 0};
    } else {
      // target trio (score)
      if (g_obN < MAX_OBS)
        g_ob[g_obN++] = {x, -8, 6, 0.0f, 0};
    }
  }
}

static void runnerEnter() {
  g_score = 0;
  g_lives = 3;
  g_scroll = 0;
  g_speed = 1.1f;
  g_dist = 0;
  g_nextSpawn = 0;
  runnerClear();
  flippersInit();
  buildBaseField();
  // slim the field: remove the stock bumpers so obstacles own the deck
  g_nBmp = 0;
  ballServe();
}

static void runnerUpdate() {
  g_speed += 0.00025f;                 // relentless
  if (g_speed > 3.4f) g_speed = 3.4f;
  float dy = g_speed;
  g_scroll += dy;
  g_dist = (uint32_t)(g_scroll / 10.f);
  // scroll everything down
  for (int i = 0; i < g_osN; i++) { g_os[i].y1 += dy; g_os[i].y2 += dy; }
  for (int i = 0; i < g_obN; i++) g_ob[i].y += dy;
  // cull off the bottom
  int w = 0;
  for (int i = 0; i < g_osN; i++)
    if (g_os[i].y1 < H + 20 && g_os[i].y2 < H + 20) g_os[w++] = g_os[i];
  g_osN = w;
  w = 0;
  for (int i = 0; i < g_obN; i++)
    if (g_ob[i].y < H + 20) g_ob[w++] = g_ob[i];
  g_obN = w;
  // spawn rows
  if (g_scroll >= g_nextSpawn) {
    runnerSpawnRow();
    g_nextSpawn = g_scroll + (150 - g_speed * 22);   // tighter as it speeds up
  }
  // ball vs obstacle segs (slings kick)
  Ball &b = g_ball;
  if (b.live && !g_inLane) {
    for (int i = 0; i < g_osN; i++) {
      ObSeg &s = g_os[i];
      float dx = s.x2 - s.x1, dyy = s.y2 - s.y1;
      float L2 = dx * dx + dyy * dyy;
      if (L2 < 0.001f) continue;
      float t = ((b.x - s.x1) * dx + (b.y - s.y1) * dyy) / L2;
      if (t < 0) t = 0; if (t > 1) t = 1;
      float cx = s.x1 + dx * t, cy = s.y1 + dyy * t;
      float nx = b.x - cx, ny = b.y - cy;
      float rr = BALL_R + 2;
      float d2 = nx * nx + ny * ny;
      if (d2 >= rr * rr) continue;
      float d = sqrtf(d2); if (d < 0.001f) { nx = 0; ny = -1; d = 1; }
      nx /= d; ny /= d;
      b.x += nx * (rr - d); b.y += ny * (rr - d);
      float vn = b.vx * nx + b.vy * ny;
      if (vn < 0) {
        b.vx -= 1.5f * vn * nx;
        b.vy -= 1.5f * vn * ny;
        if (s.kind == 1) {
          b.vx += nx * 3.f; b.vy += ny * 3.f - 2.f;
          s.flash = 8;
          sfxSling();
        }
      }
    }
    for (int i = 0; i < g_obN; i++) {
      ObBmp &p = g_ob[i];
      float nx = b.x - p.x, ny = b.y - p.y;
      float rr = p.r + BALL_R;
      float d2 = nx * nx + ny * ny;
      if (d2 >= rr * rr || d2 < 0.001f) continue;
      float d = sqrtf(d2);
      nx /= d; ny /= d;
      b.x = p.x + nx * (rr + 0.5f);
      b.y = p.y + ny * (rr + 0.5f);
      float vn = b.vx * nx + b.vy * ny;
      if (vn < 0) { b.vx -= 1.7f * vn * nx; b.vy -= 1.7f * vn * ny; }
      if (p.kick > 0) {
        b.vx += nx * p.kick; b.vy += ny * p.kick;
        p.flash = 10;
        sfxBumper();
        g_score += 50;
      } else {
        // score target: pop it
        p.y = H + 40;
        g_score += 150;
        sfxTarget();
      }
    }
  }
  for (int i = 0; i < g_osN; i++) if (g_os[i].flash) g_os[i].flash--;
  for (int i = 0; i < g_obN; i++) if (g_ob[i].flash) g_ob[i].flash--;
}

static void runnerDraw() {
  // deck with motion streaks to sell the treadmill
  drawDeckBase(rgb565(8, 5, 16));
  for (int i = 0; i < 10; i++) {
    float y = fmodf(i * 27.f + g_scroll * 1.4f, (float)H);
    canvas.drawFastHLine(10, (int)y, 300, rgb565(14, 10, 26));
  }
  for (int i = 0; i < g_osN; i++) {
    ObSeg &s = g_os[i];
    uint16_t c = s.flash ? COL_TEXT : (s.kind == 1 ? COL_PINK : rgb565(90, 70, 130));
    canvas.drawLine((int)s.x1, (int)s.y1, (int)s.x2, (int)s.y2, c);
  }
  for (int i = 0; i < g_obN; i++) {
    ObBmp &p = g_ob[i];
    if (p.kick > 0) {
      canvas.fillCircle((int)p.x, (int)p.y + 2, (int)p.r, rgb565(0, 0, 0));
      canvas.fillCircle((int)p.x, (int)p.y, (int)p.r, p.flash ? COL_TEXT : hsv565(190, 0.6f, 0.5f));
      canvas.drawCircle((int)p.x, (int)p.y, (int)p.r, COL_TEAL);
    } else {
      canvas.drawCircle((int)p.x, (int)p.y, (int)p.r, COL_GREEN);
      canvas.drawCircle((int)p.x, (int)p.y, (int)p.r - 3, COL_TEAL);
    }
  }
  drawSegs();
  drawPlunger();
  drawFlippers();
  drawBall();
}

static void runnerHud() {
  char buf[20];
  snprintf(buf, sizeof(buf), "%lum", (unsigned long)g_dist);
  canvas.setTextColor(COL_DIM);
  canvas.setCursor(150, 3);
  canvas.print(buf);
}
static void runnerPrev() {}
static void runnerNext() {}

// ============================================================
//  TABLE 2 (continued) — draw + hooks + sports switching
// ============================================================
static void poolDraw() {
  // pockets
  for (int p = 0; p < 6; p++) {
    canvas.fillCircle((int)g_pk[p][0], (int)g_pk[p][1] + 1, 9, rgb565(0, 0, 0));
    canvas.fillCircle((int)g_pk[p][0], (int)g_pk[p][1], 9, rgb565(4, 2, 8));
    canvas.drawCircle((int)g_pk[p][0], (int)g_pk[p][1], 9, COL_TEAL);
  }
  // object balls
  for (int i = 0; i < POOL_BALLS; i++) {
    Ball &b = g_obj[i];
    if (!b.live) continue;
    canvas.fillCircle((int)b.x + 2, (int)b.y + 2, 6, rgb565(0, 0, 0));
    uint16_t col = i == 0 ? COL_YEL() : hsv565((float)i * 36.f, 0.7f, 0.75f);
    canvas.fillCircle((int)b.x, (int)b.y, 6, col);
    canvas.fillCircle((int)b.x, (int)b.y, 3, COL_TEXT);
    canvas.setTextColor(rgb565(20, 20, 30));
    canvas.setCursor((int)b.x - 2, (int)b.y - 3);
    char nb[3]; snprintf(nb, sizeof(nb), "%d", i + 1);
    canvas.print(nb);
  }
  if (g_scratchMsg) {
    canvas.setTextColor(COL_PINK);
    canvas.setCursor(120, 100);
    canvas.print("SCRATCH!");
  }
}
static uint16_t COL_YEL { return rgb565(240, 210, 60); }

static void golfDraw() {
  // walls
  for (int i = 0; i < g_golfWallN; i++) {
    Seg &s = g_golfWall[i];
    canvas.drawLine((int)s.x1, (int)s.y1, (int)s.x2, (int)s.y2, rgb565(90, 70, 130));
    canvas.drawLine((int)s.x1, (int)s.y1 - 1, (int)s.x2, (int)s.y2 - 1, rgb565(40, 32, 60));
  }
  // cup + flag
  canvas.fillCircle((int)g_cupX, (int)g_cupY + 1, 7, rgb565(0, 0, 0));
  canvas.fillCircle((int)g_cupX, (int)g_cupY, 7, rgb565(2, 1, 4));
  canvas.drawCircle((int)g_cupX, (int)g_cupY, 7, COL_TEXT);
  canvas.drawLine((int)g_cupX, (int)g_cupY, (int)g_cupX, (int)g_cupY - 22, COL_TEXT);
  canvas.fillTriangle((int)g_cupX, (int)g_cupY - 22, (int)g_cupX + 10, (int)g_cupY - 18,
                      (int)g_cupX, (int)g_cupY - 14, COL_PINK);
  if (g_golfMsg) {
    canvas.fillRect(84, 96, 152, 16, COL_PANEL);
    canvas.drawRect(84, 96, 152, 16, COL_TEAL);
    canvas.setTextColor(COL_TEXT);
    canvas.setCursor(92, 100);
    canvas.print(g_golfMsgTxt);
  }
}

static void bowlDraw() {
  // lane arrows
  for (int i = 0; i < 3; i++) {
    int ax = 244, ay = 150 + i * 14;
    canvas.drawLine(ax - 6, ay + 6, ax, ay, COL_DIM);
    canvas.drawLine(ax, ay, ax + 6, ay + 6, COL_DIM);
  }
  for (int i = 0; i < 10; i++) {
    Pin &p = g_pin[i];
    if (p.down && (g_bowlSettle == 0)) continue;   // cleared between rolls
    canvas.fillCircle((int)p.x + 1, (int)p.y + 2, 5, rgb565(0, 0, 0));
    canvas.fillCircle((int)p.x, (int)p.y, 5, p.down ? rgb565(90, 90, 100) : COL_TEXT);
    if (!p.down) canvas.fillCircle((int)p.x, (int)p.y - 1, 2, COL_PINK);
  }
  if (g_bowlSettle) {
    canvas.setTextColor(COL_TEAL);
    canvas.setCursor(130, 120);
    canvas.print(g_bowlMsg);
  }
}

static void sportsEnter() {
  g_score = 0;
  g_lives = 3;
  g_sport = SPORT_POOL;
  flippersInit();
  buildBaseField();
  poolSetup();
  ballServe();
}

static void sportsSet(Sport s) {
  g_sport = s;
  buildBaseField();
  if (s == SPORT_POOL) poolSetup();
  else if (s == SPORT_GOLF) {
    g_holeNo = 1;
    g_holeSeed = (uint32_t)esp_random();
    golfSetupHole();
    // reserve a collider slot for the moving gate
    g_golfSegBase = (uint8_t)g_nSeg;
    addSeg(0, -50, 0, -50);
  } else {
    g_frame = 0; g_rollInFrame = 0; g_rollIdx = 0;
    memset(g_rolls, 0, sizeof(g_rolls));
    bowlSetupPins();
    g_bowlSettle = 0;
  }
  ballServe();
}

static void sportsUpdate() {
  switch (g_sport) {
    case SPORT_POOL: poolUpdate(); break;
    case SPORT_GOLF: golfUpdate(); break;
    case SPORT_BOWL: bowlUpdate(); break;
    default: break;
  }
}
static void sportsDraw() {
  drawDeckBase(rgb565(8, 14, 10));   // green felt tint
  if (g_sport == SPORT_POOL) poolDraw();
  else if (g_sport == SPORT_GOLF) golfDraw();
  else bowlDraw();
  drawSegs();
  drawBumpers();
  drawPlunger();
  drawFlippers();
  drawBall();
}
static void sportsHud() {
  char buf[26];
  if (g_sport == SPORT_POOL) snprintf(buf, sizeof(buf), "POOL rack %d", g_rackLeft);
  else if (g_sport == SPORT_GOLF)
    snprintf(buf, sizeof(buf), "HOLE %d PAR %d S%d", g_holeNo, g_par, g_stroke);
  else snprintf(buf, sizeof(buf), "F%d R%d  %d", g_frame + 1, g_rollInFrame + 1,
                bowlScoreSoFar());
  canvas.setTextColor(COL_DIM);
  canvas.setCursor(150, 3);
  canvas.print(buf);
}
static void sportsPrev() { sportsSet((Sport)((g_sport + SPORT_COUNT - 1) % SPORT_COUNT)); }
static void sportsNext() { sportsSet((Sport)((g_sport + 1) % SPORT_COUNT)); }

// ============================================================
//  DISPATCH — one home for table hooks
// ============================================================
static void forceGameOver(const char *msg) {
  (void)msg;
  g_state = ST_OVER;
  g_overAt = millis();
  g_overShown = 0;
  sfxGameOver();
}

static void tableEnter() {
  switch (g_table) {
    case T_ARCADE: arcadeEnter(); break;
    case T_SPORTS: sportsEnter(); break;
    case T_CASINO: casinoEnter(); break;
    case T_RUNNER: runnerEnter(); break;
    default: break;
  }
}
static void tableUpdate() {
  switch (g_table) {
    case T_ARCADE: arcadeUpdate(); break;
    case T_SPORTS: sportsUpdate(); break;
    case T_CASINO: casinoUpdate(); break;
    case T_RUNNER: runnerUpdate(); break;
    default: break;
  }
}
static void tableDraw() {
  switch (g_table) {
    case T_ARCADE: arcadeDraw(); break;
    case T_SPORTS: sportsDraw(); break;
    case T_CASINO: casinoDraw(); break;
    case T_RUNNER: runnerDraw(); break;
    default: break;
  }
}
static void tablePrev() {
  if (g_table == T_SPORTS) sportsPrev();
  else if (g_table == T_CASINO) {
    if (g_phase == CP_IDLE) {
      g_cg = (g_cg == CG_POKER) ? CG_BLACKJACK : CG_POKER;
      casMsg(g_cg == CG_POKER ? "VIDEO POKER" : "BLACKJACK");
    }
  }
}
static void tableNext() {
  if (g_table == T_SPORTS) sportsNext();
  else if (g_table == T_CASINO) {
    g_bet = (g_bet >= 100) ? 10 : (g_bet == 10 ? 25 : (g_bet == 25 ? 50 : 100));
    casMsg("BET SET");
  }
}
// return true if the table consumed the drain (no life lost)
static bool tableDrain() {
  switch (g_table) {
    case T_SPORTS:
      if (g_sport == SPORT_BOWL) {
        int pins = bowlCountDown();
        int knocked = pins - g_pinsAtRollStart;
        if (knocked < 0) knocked = 0;
        snprintf(g_bowlMsg, sizeof(g_bowlMsg), "%d PINS", knocked);
        bowlRecordRoll(knocked);
        g_bowlSettle = 30;
        return true;
      }
      if (g_sport == SPORT_GOLF) {
        g_golfDrains++;
        g_stroke++;
        if (g_golfDrains >= 3) {
          g_lives--;
          if (g_lives <= 0) { forceGameOver("OUT OF BALLS"); return true; }
          g_holeNo++;
          golfSetupHole();
          ballServe();
          golfBanner("FORFEIT");
        } else {
          ballServe();
        }
        return true;
      }
      return false;                     // pool: drain = life (scratch handled live)
    case T_CASINO:
      if (g_phase != CP_IDLE) { casMsg("HAND VOID"); g_phase = CP_IDLE; }
      return false;                     // bankrupt path
    default:
      return false;
  }
}
static void tableDrawHud() {
  switch (g_table) {
    case T_ARCADE: arcadeHud(); break;
    case T_SPORTS: sportsHud(); break;
    case T_CASINO: casinoHud(); break;
    case T_RUNNER: runnerHud(); break;
    default: break;
  }
}

// ============================================================
//  INPUT
// ============================================================
static uint32_t g_btnBDown = 0;
static bool g_btnBLong = false;
static uint32_t g_lastBtn = 0;

static void inputMenu() {
  auto td = M5.Touch.getDetail();
  bool prev = M5.BtnA.wasPressed(), next = M5.BtnC.wasPressed();
  if (td.wasPressed() && td.y > H - 18) {
    if (td.x < 100) prev = true;
    if (td.x > 220) next = true;
  }
  if (prev && millis() - g_lastBtn > 160) {
    g_sel = (g_sel + T_COUNT - 1) % T_COUNT; g_lastBtn = millis(); sfxFlip();
  }
  if (next && millis() - g_lastBtn > 160) {
    g_sel = (g_sel + 1) % T_COUNT; g_lastBtn = millis(); sfxFlip();
  }
  if (M5.BtnB.wasPressed()) {
    g_table = (TableId)g_sel;
    g_state = ST_PLAY;
    spkBegin();
    tableEnter();
    sfxServe();
  }
}

static void launchBall() {
  g_ball.vy = -(9.f + 4.5f * g_plunger);
  g_ball.vx = 0;
  g_plunger = 0;
  g_plungHeld = false;
  if (g_table == T_SPORTS && g_sport == SPORT_GOLF) g_stroke++;
  sfxServe();
}

static void inputPlay() {
  auto td = M5.Touch.getDetail();
  bool tl = M5.BtnA.isPressed() || (td.isPressed() && td.x < 160 && td.y <= 226);
  bool tr = M5.BtnC.isPressed() || (td.isPressed() && td.x >= 160 && td.y <= 226);
  flipperSet(g_flipL, tl);
  flipperSet(g_flipR, tr);

  if (td.wasPressed() && td.y > 226 && millis() - g_lastBtn > 200) {
    if (td.x < 160) tablePrev(); else tableNext();
    g_lastBtn = millis();
  }

  if (M5.BtnB.isPressed()) {
    if (g_inLane && g_ball.live) {
      g_plungHeld = true;
      g_plunger += 0.018f;
      if (g_plunger > 1.f) g_plunger = 1.f;
    } else {
      if (g_btnBDown == 0) g_btnBDown = millis();
      else if (!g_btnBLong && millis() - g_btnBDown > 700) {
        g_btnBLong = true;
        g_state = ST_MENU;
        sfxDrain();
      }
    }
  }
  if (M5.BtnB.wasReleased()) {
    if (g_plungHeld && g_inLane && g_ball.live) launchBall();
    g_plungHeld = false;
    g_plunger = 0;
    g_btnBDown = 0;
    g_btnBLong = false;
  }
}

static void inputOver() {
  if (M5.BtnB.wasPressed()) {
    g_state = ST_PLAY;
    tableEnter();
  }
  if (M5.BtnB.isPressed() && millis() - g_overAt > 1200) {
    g_state = ST_MENU;
  }
}

// ============================================================
//  SETUP / LOOP
// ============================================================
void setup() {
  auto cfg = M5.config();
  cfg.internal_imu = false;      // pinball runs on touch + buttons
  cfg.internal_mic = false;
  cfg.internal_spk = true;
  M5.begin(cfg);
  M5.Display.setRotation(1);
  canvas.setColorDepth(16);
  canvas.createSprite(W, H);
  srand((unsigned)esp_random());
  g_state = ST_MENU;
  splash();
}

void loop() {
  M5.update();
  hapService();
  g_t += 0.05f;

  switch (g_state) {
    case ST_MENU:
      inputMenu();
      menuDraw();
      break;

    case ST_PLAY: {
      inputPlay();
      flippersUpdate();
      bool extraPull = (g_table == T_SPORTS && g_sport == SPORT_POOL);
      bool drained = ballStep(extraPull);
      if (drained) {
        if (!tableDrain()) onDrain();
      }
      if (g_state == ST_PLAY) tableUpdate();
      tableDraw();
      drawHud();
      break;
    }

    case ST_OVER:
      inputOver();
      gameOverTick();
      tableDraw();
      drawGameOver();
      break;
  }
  canvas.pushSprite(0, 0);
}
