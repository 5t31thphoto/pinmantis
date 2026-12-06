#include "tuning.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

Tuning tune;

// audio.cpp adds the table voices and instruments
int audioTuneKeys(TuneKey *out, int max);

#define TK(k, field, lo, hi, help) {k, &tune.field, nullptr, nullptr, nullptr, lo, hi, help}
static const TuneKey PHYS_KEYS[] = {
  TK("ball.gravity", gravity, 200, 1200, "px/s^2 down the table: higher = heavier, faster game"),
  TK("ball.rollDecel", rollDecel, 0, 300, "rolling resistance of the pinball"),
  TK("ball.contactDrag", contactDecelK, 0, 1, "drag factor while leaning on a wall"),
  TK("ball.maxSpeed", maxSpeed, 800, 4000, "speed cap"),
  TK("ball.ballBallE", ballBallE, 0.3f, 1, "restitution ball on ball"),
  TK("ball.massRecoil", massRecoil, 0, 1.5f, "how much the ball's weight slows a swinging flipper"),
  TK("ball.nudge", nudge, 0, 250, "shove strength"),
  TK("flip.accel", flipAccUp, 1000, 20000, "flipper swing acceleration, rad/s^2"),
  TK("flip.maxSpeed", flipMaxUp, 8, 70, "flipper top swing speed, rad/s"),
  TK("flip.e", flipE, 0, 0.9f, "rebound off a resting flipper"),
  TK("flip.eHeld", flipEHeld, 0, 0.9f, "rebound off a held-up flipper (dead catch)"),
  TK("flip.grip", flipGrip, 0, 1, "sliding speed kept landing on a still flipper"),
  TK("flip.gripHeld", flipGripHeld, 0, 1, "sliding speed kept landing on a held flipper"),
  TK("mat.cushion.e", eCushion, 0, 1, ""), TK("mat.cushion.f", fCushion, 0, 1, ""),
  TK("mat.rail.e", eRail, 0, 1, ""), TK("mat.rail.f", fRail, 0, 1, ""),
  TK("mat.metal.e", eMetal, 0, 1, ""), TK("mat.metal.f", fMetal, 0, 1, ""),
  TK("mat.rubber.e", eRubber, 0, 1, ""), TK("mat.rubber.f", fRubber, 0, 1, ""),
  TK("mat.sling.e", eSling, 0, 1, ""), TK("mat.sling.f", fSling, 0, 1, ""), TK("mat.sling.kick", kSling, 0, 800, "slingshot kick, px/s"),
  TK("mat.gate.e", eGate, 0, 1, ""), TK("mat.gate.f", fGate, 0, 1, ""),
  TK("mat.post.e", ePost, 0, 1, ""), TK("mat.post.f", fPost, 0, 1, ""),
  TK("mat.bumper.e", eBumper, 0, 1, ""), TK("mat.bumper.f", fBumper, 0, 1, ""), TK("mat.bumper.kick", kBumper, 0, 800, "pop bumper kick, px/s"),
  TK("mat.target.e", eTarget, 0, 1, ""), TK("mat.target.f", fTarget, 0, 1, ""),
  TK("mat.stone.e", eStone, 0, 1, ""), TK("mat.stone.f", fStone, 0, 1, ""),
  TK("mat.wood.e", eWood, 0, 1, ""), TK("mat.wood.f", fWood, 0, 1, ""),
  TK("mat.brick.e", eBrick, 0, 1, ""), TK("mat.brick.f", fBrick, 0, 1, ""),
  TK("mat.soft.e", eSoft, 0, 1, ""), TK("mat.soft.f", fSoft, 0, 1, ""),
  TK("cam.lateral", camLateral, 0, 2, "sideways follow"),
  TK("cam.yaw", camYaw, 0, 2, "pan toward the ball"),
  TK("cam.roll", camRoll, 0, 2, "head roll"),
  TK("cam.pitch", camPitch, 0, 4, "tilt up the table when the ball is high"),
  TK("cam.followX", camFollowX, 0.5f, 12, "sideways spring (lower = calmer)"),
  TK("cam.followY", camFollowY, 0.5f, 12, "up/down spring"),
  TK("cam.lead", camLead, 0, 0.3f, "look-ahead per px/s of falling speed"),
  TK("cam.shake", camShake, 0, 3, "impact shake"),
  TK("maze.tiltAccel", mazeTiltAccel, 200, 6000, "labyrinth: px/s^2 per g of tilt"),
  TK("maze.rollDecel", mazeRollDecel, 0, 200, "labyrinth: marble rolling resistance"),
  TK("maze.deadZone", mazeDeadZone, 0, 0.1f, "labyrinth: tilt dead zone, g"),
  TK("maze.signX", mazeSignX, -1, 1, "labyrinth: -1 flips left/right"),
  TK("maze.signY", mazeSignY, -1, 1, "labyrinth: -1 flips toward/away"),
  TK("pool.cueMass", poolCueMass, 0.3f, 4, ""),
  TK("pool.objMass", poolObjMass, 0.3f, 4, ""),
  TK("pool.cloth", poolCloth, 0, 600, "cloth drag on object balls"),
  TK("pool.cueCloth", poolCueCloth, 0, 600, "cloth drag on the cue ball"),
  TK("pool.cushionE", poolCushionE, 0, 1, ""),
  TK("pool.plungeMin", poolPlungeMin, 100, 2000, ""),
  TK("pool.plungeMax", poolPlungeMax, 100, 2500, ""),
  TK("pool.flipScale", poolFlipScale, 0.3f, 1.5f, "flipper power on the pool table"),
  TK("bowl.pinMass", pinMass, 0.2f, 3, ""),
  TK("bowl.pinSkid", pinSkid, 0, 800, "fallen pins skid to a stop"),
  TK("golf.cupRadius", cupRadius, 5, 12, "ball drops if its centre is this close"),
  TK("golf.cupSpeed", cupSpeed, 200, 2000, "and slower than this"),
  TK("golf.rollDecel", golfRollDecel, 20, 400, "carpet drag"),
  TK("golf.putAcc", golfPutAcc, 500, 8000, "putter swing acceleration"),
  TK("golf.putMax", golfPutMax, 5, 60, "putter top speed"),
  TK("golf.sand", golfSand, 1, 4, "bunker drag multiplier"),
  TK("golf.rough", golfRough, 1, 3, "rough drag multiplier"),
  TK("golf.minLean", golfMinLean, 0.3f, 1.2f, "obstacles lean at least this much"),
  TK("arcade.mushStart", arcMushStart, 0, 30, "mushrooms in a fresh centipede field"),
  TK("arcade.mushMax", arcMushMax, 0, 40, "most mushrooms on the field"),
  TK("arcade.mushChance", arcMushChance, 0, 1, "chance a shot segment leaves a mushroom"),
  TK("arcade.mushLowY", arcMushLowY, 100, 330, "no mushroom below this line"),
  TK("snd.rollWood", sndRollWood, 0, 0.5f, "rolling on wood: level"),
  TK("snd.rollRate", sndRollRate, 0, 2, "rolling on wood: micro-impacts per px"),
  TK("snd.rollSteel", sndRollSteel, 0, 1, "rolling on wire/steel: level"),
  TK("snd.wireSpacing", sndWireSpacing, 6, 80, "px between cross-wires"),
  TK("snd.impact", sndImpact, 0, 2, "all hits"),
  TK("snd.jingle", sndJingle, 0, 2, "all jingles"),
  TK("feel.rideSpeed", rideSpeed, 0.3f, 1.5f, "wire ramp ride speed"),
};

static TuneKey *g_keys = nullptr;
static int g_nKeys = 0;

int tuneKeys(const TuneKey **out) {
  if (!g_keys) {
    int np = (int)(sizeof(PHYS_KEYS) / sizeof(PHYS_KEYS[0]));
    int na = audioTuneKeys(nullptr, 0);
    g_keys = (TuneKey *)malloc(sizeof(TuneKey) * (np + na));
    memcpy(g_keys, PHYS_KEYS, sizeof(PHYS_KEYS));
    audioTuneKeys(g_keys + np, na);
    g_nKeys = np + na;
  }
  *out = g_keys;
  return g_nKeys;
}

static void setKey(const TuneKey &k, float v) {
  if (v < k.lo) v = k.lo;
  if (v > k.hi) v = k.hi;
  if (k.f) *k.f = v;
  else if (k.i8) *k.i8 = (int8_t)(v < 0 ? v - 0.5f : v + 0.5f);
  else if (k.u8) *k.u8 = (uint8_t)(v + 0.5f);
  else if (k.u16) *k.u16 = (uint16_t)(v + 0.5f);
}

int tuneApplyJson(const char *js, int len) {
  const TuneKey *keys;
  int nk = tuneKeys(&keys), applied = 0;
  int i = 0;
  char name[64];
  while (i < len) {
    // "key"
    while (i < len && js[i] != '"') i++;
    if (i >= len) break;
    int s = ++i;
    while (i < len && js[i] != '"') i++;
    if (i >= len) break;
    int n = i - s;
    i++;
    if (n <= 0 || n >= (int)sizeof(name)) continue;
    memcpy(name, js + s, n); name[n] = 0;
    // : number
    while (i < len && (js[i] == ' ' || js[i] == '\t' || js[i] == '\r' || js[i] == '\n')) i++;
    if (i >= len || js[i] != ':') continue;
    i++;
    while (i < len && (js[i] == ' ' || js[i] == '\t' || js[i] == '\r' || js[i] == '\n')) i++;
    if (i >= len || !(js[i] == '-' || js[i] == '.' || (js[i] >= '0' && js[i] <= '9'))) continue;
    char num[32]; int m = 0;
    while (i < len && m < 31 && (js[i] == '-' || js[i] == '+' || js[i] == '.' || js[i] == 'e' || js[i] == 'E' || (js[i] >= '0' && js[i] <= '9'))) num[m++] = js[i++];
    num[m] = 0;
    float v = (float)atof(num);
    for (int k = 0; k < nk; k++)
      if (!strcmp(keys[k].key, name)) { setKey(keys[k], v); applied++; break; }
  }
  return applied;
}

int tuneWriteJson(char *buf, int max) {
  const TuneKey *keys;
  int nk = tuneKeys(&keys), n = 0;
  n += snprintf(buf + n, max - n, "{\n");
  for (int k = 0; k < nk && n < max - 80; k++) {
    float v = keys[k].f ? *keys[k].f : keys[k].i8 ? *keys[k].i8 : keys[k].u8 ? *keys[k].u8 : *keys[k].u16;
    n += snprintf(buf + n, max - n, "  \"%s\": %g%s\n", keys[k].key, v, k + 1 < nk ? "," : "");
  }
  n += snprintf(buf + n, max - n, "}\n");
  return n;
}
