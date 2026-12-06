#pragma once
// Every physics / camera / feel handle in one place.
//
// The defaults below are the game's tuning. At boot the firmware reads /pinmantis/tuning.json
// from the SD card (if there is one) and overrides any key it finds, so a file exported from
// the tuning studio (tools/studio) changes the game without a rebuild. The same registry is
// what the studio edits and what `pinhost --dump-tuning` prints.
//
// JSON format: one flat object, "group.name": number, e.g. {"ball.gravity": 540, "cam.yaw": 0.4}
// Voice and instrument keys ("voice.<table>.<field>", "inst.<name>.<field>") come from audio.cpp.
#include <stdint.h>

struct Tuning {
  // ---- the ball and the table ----
  float gravity = 540.0f;        // px/s^2 down the table (1 px = 2.14 mm)
  float rollDecel = 58.0f;       // rolling resistance of the pinball, px/s^2
  float contactDecelK = 0.35f;   // drag factor while the ball leans on a wall
  float maxSpeed = 2300.0f;      // speed cap, px/s
  float ballBallE = 0.94f;       // restitution ball on ball
  float massRecoil = 0.45f;      // how much a heavy ball slows a swinging flipper (0 = weightless ball)
  float nudge = 85.0f;           // shove strength, px/s per g of shove
  // ---- flippers ----
  float flipAccUp = 7000.0f;     // swing acceleration, rad/s^2
  float flipMaxUp = 36.0f;       // top swing speed, rad/s
  float flipE = 0.44f;           // rebound off a resting flipper
  float flipEHeld = 0.16f;       // rebound off a held-up flipper (dead catch)
  float flipGrip = 0.71f;        // sliding speed kept landing on a still flipper
  float flipGripHeld = 0.36f;    // ... on a held-up flipper (lets you trap)
  // ---- materials: restitution, friction ----
  float eCushion = 0.72f, fCushion = 0.12f;
  float eRail = 0.46f, fRail = 0.12f;
  float eMetal = 0.44f, fMetal = 0.07f;
  float eRubber = 0.56f, fRubber = 0.20f;
  float eSling = 0.60f, fSling = 0.12f, kSling = 310.0f;     // + kick speed
  float eGate = 0.15f, fGate = 0.05f;
  float ePost = 0.54f, fPost = 0.20f;
  float eBumper = 0.52f, fBumper = 0.10f, kBumper = 290.0f;  // + kick speed
  float eTarget = 0.45f, fTarget = 0.12f;
  float eStone = 0.36f, fStone = 0.14f;
  float eWood = 0.40f, fWood = 0.14f;
  float eBrick = 0.50f, fBrick = 0.08f;
  float eSoft = 0.22f, fSoft = 0.30f;
  // ---- camera ----
  float camLateral = 0.45f;      // sideways follow (x of the table's own lean)
  float camYaw = 0.35f;          // pan toward the ball (x of the table's own)
  float camRoll = 0.30f;         // head roll (x of the table's own)
  float camPitch = 1.8f;         // tilt up the table when the ball is high (x of the base)
  float camFollowX = 2.6f;       // sideways spring, 1/s (lower = calmer)
  float camFollowY = 6.5f;       // up/down spring, 1/s
  float camLead = 0.11f;         // look-ahead per px/s of falling speed
  float camShake = 1.0f;         // impact shake
  // ---- labyrinth (LEGEND) ----
  float mazeTiltAccel = 2600.0f; // px/s^2 per g of tilt
  float mazeRollDecel = 22.0f;   // marble rolling resistance
  float mazeDeadZone = 0.012f;   // g
  float mazeSignX = 1.0f;        // flip to -1 if left/right feels backwards
  float mazeSignY = 1.0f;        // flip to -1 if toward/away feels backwards
  // ---- pool (BREAK SHOT) ----
  float poolCueMass = 1.4f;      // the cue ball (the steel pinball)
  float poolObjMass = 1.6f;      // object balls: heavy, so they roll, not zip
  float poolCloth = 230.0f;      // cloth drag on object balls, px/s^2
  float poolCueCloth = 120.0f;   // extra drag on the cue ball on the cloth
  float poolCushionE = 0.64f;
  float poolPlungeMin = 480.0f, poolPlungeMax = 900.0f;
  float poolFlipScale = 0.82f;   // flipper power on the pool table
  // ---- bowling (STRIKE LANE) ----
  float pinMass = 0.85f;
  float pinSkid = 300.0f;        // fallen pins skid to a stop, px/s^2
  // ---- golf (BACK NINE) ----
  float cupRadius = 9.2f;        // the ball drops if its centre is this close...
  float cupSpeed = 900.0f;       // ...and slower than this (minus 40 px/s per px off centre)
  // ---- golf course rules (BACK NINE) ----
  float golfRollDecel = 160.0f;  // carpet drag on the golf ball
  float golfPutAcc = 2600.0f;    // putter swing acceleration
  float golfPutMax = 28.0f;      // putter top speed
  float golfSand = 1.7f;         // bunker drag multiplier
  float golfRough = 1.3f;        // rough drag multiplier
  float golfMinLean = 0.84f;     // obstacles lean at least this much (never flat tops)
  // ---- arcade rules (PIXEL PREY) ----
  float arcMushStart = 8.0f;     // mushrooms in a fresh centipede field
  float arcMushMax = 10.0f;      // most mushrooms ever on the field
  float arcMushChance = 0.33f;   // chance a shot segment leaves a mushroom
  float arcMushLowY = 220.0f;    // no mushroom below this line
  // ---- sound (shared) ----
  float sndRollWood = 0.11f;     // rolling on wood: level
  float sndRollRate = 0.55f;     // rolling on wood: micro-impacts per px travelled
  float sndRollSteel = 0.28f;    // rolling on a wireform / steel lane: level
  float sndWireSpacing = 22.0f;  // px between a wireform's cross-wires
  float sndImpact = 1.0f;        // all hits
  float sndJingle = 1.0f;        // all jingles
  // ---- table feel ----
  float rideSpeed = 0.8f;        // wire ramp ride speed (x the ball's entry speed)
};

extern Tuning tune;

// registry: what the studio and the JSON loader see
struct TuneKey { const char *key; float *f; int8_t *i8; uint8_t *u8; uint16_t *u16; float lo, hi; const char *help; };
int tuneKeys(const TuneKey **out);
// apply "key": number pairs from a JSON text; returns how many keys were applied
int tuneApplyJson(const char *json, int len);
// write every key and its value as JSON (for the defaults file / studio); returns length
int tuneWriteJson(char *buf, int max);
