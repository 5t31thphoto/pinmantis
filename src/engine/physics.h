#pragma once
// PINMANTIS physics: fixed-step 2D table physics with a height channel.
// Units: world pixels (deck image pixels), seconds. +y runs down the table
// toward the player; gravity (table slope) pulls toward +y.
#include "tuning.h"
#include <stdint.h>
#include "mathx.h"
#include "table_data.h"

enum Mat : uint8_t {
  M_CUSHION = 0, M_RAIL, M_METAL, M_RUBBER, M_SLING, M_GATE, M_POST,
  M_BUMPER, M_TARGET, M_STONE, M_WOOD, M_BRICK, M_SOFT, M_COUNT
};
enum : uint8_t { F_ONEWAY = 1, F_DISABLED = 2 };

struct MatProps {
  float e;         // restitution
  float friction;  // tangential (Coulomb-ish)
  float kick;      // active kick speed (slings, pop bumpers), px/s
};

struct Collider {
  float ax, ay, bx, by, rad;
  float dx, dy, invL2, nx, ny;  // nx,ny = one-way normal
  float cvx, cvy;               // surface velocity of a moving collider (px/s)
  uint8_t mat, flags, tag;      // tag: table element id (0 = plain wall)
  uint8_t flash;                // render/lamp feedback
};

struct Ball {
  float x, y, z, vx, vy, r;
  float mass;        // relative mass (1 = object ball)
  float rot[9];      // orientation (local->world), for rendering spin
  bool alive;
  bool gravity;
  bool sleeping;
  bool frozen;       // scripted (ramp ride, scoop): physics leaves it alone
  uint8_t kind;      // table-defined visual kind
  uint8_t num;       // number (pool), etc.
  uint8_t lastFlipper;   // 0 none, else flipper index+1 (recent contact)
  int16_t tag;       // table-defined
  uint8_t touch;     // steps since a resting contact with a wall (internal)
};

struct Flipper {
  float px, py, len, r0, r1;
  float rest, up;    // radians
  float ang, omega;
  bool pressed;
  bool disabled;
  bool moving() const { return omega > 3.0f || omega < -3.0f; }
};

enum EvType : uint8_t { EV_WALL = 0, EV_BALLBALL, EV_FLIPPER, EV_KICK };
struct PhysEvent {
  uint8_t type, mat;
  int8_t a, b;       // ball indices (b = flipper index for EV_FLIPPER)
  int16_t idx;       // collider index for walls/kicks
  uint8_t tag;       // collider tag
  float impulse;     // px/s of velocity change
  float x, y;
  bool flipperActive;
};

#define PHYS_MAX_BALLS 18
#define PHYS_MAX_COLL 320
#define PHYS_MAX_EVENTS 48
#define PHYS_CELL 16

class Physics {
 public:
  void reset(int worldW, int worldH);
  int addCollider(const ColliderDef &d);
  void setSeg(int i, float ax, float ay, float bx, float by);  // move a (dynamic) collider
  void loadColliders(const ColliderDef *defs, int n);
  void buildGrid();
  int addFlipper(const FlipperDef &d);
  int addBall(float x, float y, float r, bool gravity);

  void step(float dt);

  // tuning
  float gravity = 420.0f;            // px/s^2 along +y (rolling, ~6.5 deg)
  float rollDecel = 14.0f;           // rolling resistance, gravity balls
  float rollDecelFree = 52.0f;       // rolling resistance, no-gravity balls (felt)
  float ballBallE = 0.94f;
  float maxSpeed = 2300.0f;
  float contactDecelK = 0.35f;       // rolling drag while leaning on a wall
  // player "play feel" settings (kept across table loads): scale on top of each table's tuning
  float feelGravity = 1.0f, feelFlip = 1.0f, feelBounce = 1.0f;
  float flipAccUp = 7000.0f, flipMaxUp = 36.0f;   // flipper swing (rad/s^2, rad/s); minigolf uses a softer putter
  float nudgeVX = 0, nudgeVY = 0;    // pending nudge impulse (applied next step)
  // optional terrain field (minigolf hills, sand): adds accel, scales rolling resistance
  void (*field)(void *ctx, float x, float y, float &ax, float &ay, float &fric) = nullptr;
  void *fieldCtx = nullptr;
  int nGrid = 0;                     // colliders [0,nGrid) are gridded; the rest are dynamic

  MatProps mats[M_COUNT];

  Collider coll[PHYS_MAX_COLL];
  int nColl = 0;
  Ball balls[PHYS_MAX_BALLS];
  int nBalls = 0;
  Flipper flip[8];
  int nFlip = 0;

  PhysEvent events[PHYS_MAX_EVENTS];
  int nEvents = 0;

  int worldW = 240, worldH = 480;

 private:
  void stepOnce(float dt);
  void collideStatic(int bi);
  void collideOne(int bi, int ci);
  void collideFlipper(int bi, int fi);
  void collideBalls();
  void integrateSpin(Ball &b, float dt);
  void emit(uint8_t type, uint8_t mat, int a, int b, int idx, float imp, float x, float y, bool fa = false);

  // spatial grid (CSR)
  int gw = 0, gh = 0;
  uint16_t *cellStart = nullptr;  // gw*gh+1
  uint16_t *cellItems = nullptr;
  int cellItemsCap = 0;
  uint16_t stamp[PHYS_MAX_COLL];
  uint16_t stampId = 1;
};
