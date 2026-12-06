#pragma once
// TableKit: shared pinball machinery for data-driven tables.
// Geometry + elements come from tools/tables/<name>.py (src/gen/<name>_table.h);
// a table subclasses TableKit and only writes its rules.
#include "app.h"

enum ElemType : uint8_t {
  EL_BUMPER = 1,  // pop bumper: x,y,r
  EL_DROP,        // drop target: x,y centre, w width, ang (deg) of its face normal
  EL_STANDUP,     // standup target: same shape, never drops
  EL_ROLLOVER,    // lane switch / sensor: x,y,r
  EL_SCOOP,       // saucer: x,y,r, ang = kick direction (deg), p0 = kick speed
  EL_SPINNER,     // x,y, w width, ang = lane direction (deg)
  EL_RAMP,        // entry x,y,r, ang = entry direction (deg), p0 = path index, p1 = min speed
  EL_SENSOR,      // generic circle sensor
};
struct ElemDef { uint8_t type, tag; float x, y, r, w, ang, p0, p1; };
struct RampPath { uint8_t n; float pts[10][3]; float exitVx, exitVy; };
struct KitDef {
  const char *asset;
  int W, H;
  const uint8_t *jpg; uint32_t jpgLen;
  const ColliderDef *coll; int nColl;
  const FlipperDef *flips; int nFlip;
  const ElemDef *elems; int nElem;
  const LampDef *lamps; int nLamp;
  const RampPath *ramps; int nRamp;
  float laneX, laneIn, plungerY, drainY;  // laneX < 0: no shooter lane
  float serveX, serveY;                   // ball drop point for tables without a plunger
  float drainX0, drainX1;                 // the gap between the flippers
};

#define KIT_MAX_ELEM 64
#define KIT_MAX_LAMPS 48

class TableKit : public Table {
 public:
  void load(App &app) override;
  void tick(App &app, float dt, const PlayIn &in) override;
  void fill(App &app, FrameSnap &s) override;
  bool lampInfo(int i, LampDef &out) const override;
  bool usesPlunger() const override { return def->laneX > 0; }
  void drawUnder(Surface &sf, const FrameSnap &s, const CameraRig &cam) override;

 protected:
  explicit TableKit(const KitDef *d) : def(d) {}
  // 3D dressing (tables set these in setup): ramp look per ramp, pop bumper colours
  uint8_t rampStyle[4] = {0, 0, 0, 0};
  uint16_t rampCol[4] = {0xC618, 0xC618, 0xC618, 0xC618};
  uint16_t bumperCap = 0xE1E7, bumperSkirt = 0xEF7D;
  bool bumpers3D = true;
  // ---- rule hooks ----
  virtual void setup(App &app) { (void)app; }            // after load: look, camera, tuning
  virtual void onElem(App &app, int e, int ball, float strength) { (void)app; (void)e; (void)ball; (void)strength; }
  virtual void onSpin(App &app, int e, int spins) { (void)app; (void)e; (void)spins; }
  virtual void onScoop(App &app, int e, int ball) { (void)app; (void)e; (void)ball; }   // ball captured
  virtual void onRamp(App &app, int e, int ball, bool made) { (void)app; (void)e; (void)ball; (void)made; }
  virtual bool onDrain(App &app, int ball);    // return true if the table handled it
  virtual void onLaunch(App &app) { (void)app; }
  virtual void rules(App &app, float dt) { (void)app; (void)dt; }
  virtual void extra(App &app, FrameSnap &s) { (void)app; (void)s; }
  virtual void onFlipperHit(App &app, int ball, int flipper, float imp, bool active) { (void)app; (void)ball; (void)flipper; (void)imp; (void)active; }
  virtual void onWall(App &app, int ball, uint8_t mat, float imp) { (void)app; (void)ball; (void)mat; (void)imp; }
  // collider tags >= 100 belong to the table's own dynamic objects
  virtual void onTagHit(App &app, int tag, int ball, float imp) { (void)app; (void)tag; (void)ball; (void)imp; }

  // ---- helpers ----
  void serveBall(App &app);                         // into the shooter lane / drop lane
  int addMultiball(App &app, float x, float y, float vx, float vy);
  int liveBalls(App &app) const;
  void dropReset(int e);                            // raise a drop target
  bool dropDown(int e) const { return elDown[e]; }
  void dropBank(int first, int count);              // raise a bank
  void setLamp(int i, uint8_t v) { if (i >= 0 && i < KIT_MAX_LAMPS) lamp[i] = v; }
  void flashLamp(int i, uint16_t frames) { if (i >= 0 && i < KIT_MAX_LAMPS) lampFlash[i] = frames; }
  void holdScoop(uint32_t ms) { scoopHoldMs = ms; }
  void releaseScoop(App &app);
  void ballSave(App &app, uint32_t ms) { saveUntil = app.now() + ms; }
  int elemByTag(uint8_t tag) const;

  const KitDef *def;
  int elColl[KIT_MAX_ELEM];       // collider index per element (-1 none)
  bool elDown[KIT_MAX_ELEM];
  bool elOff[KIT_MAX_ELEM];       // switched off by the rules (collapsed ramp, etc.)
  uint8_t elFlash[KIT_MAX_ELEM];
  uint32_t elLastHit[KIT_MAX_ELEM];   // debounce: one impact = one hit
  uint8_t lamp[KIT_MAX_LAMPS];
  uint16_t lampFlash[KIT_MAX_LAMPS];
  uint32_t insideMask[PHYS_MAX_BALLS];   // per-ball sensor occupancy (first 32 elements)
  float spinPhase[KIT_MAX_ELEM];
  float spinRate[KIT_MAX_ELEM];
  // scoop
  int scoopBall = -1, scoopElem = -1;
  uint32_t scoopAt = 0, scoopHoldMs = 1200;
  // ramps
  struct Ride { int ball, path, elem; float t, dur; };
  Ride rides[4];
  int nRides = 0;
  // lane / serve
  bool inLane = false, leftLane = false;
  float pull = 0;
  uint32_t saveUntil = 0, serveAt = 0;
  bool saveSpent = false;     // one ball save per ball, like a real machine
  bool dropPending = false;      // no-plunger tables: ball waits for B
  int mainBall = -1;
  uint16_t flipCount = 0;
  float stillT[PHYS_MAX_BALLS];   // ball search timers
  float ballR = 6.3f;
};

// draws a ramp-riding ball's height for the renderer
float kitRampZ(const RampPath &p, float t, float &x, float &y);
