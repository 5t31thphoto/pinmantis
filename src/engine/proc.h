#pragma once
// ProcTable: tables whose upper playfield is generated on the device
// (BACK NINE holes, TOWER floors). The cabinet and lower playfield come from
// the pre-rendered base deck; the course above PROC_Y1 is built from features
// (walls, areas, hills, rocks, rings, cups) into a height map + material-tile
// map, then lit with soft shadows and ambient occlusion into the deck.
#include "kit.h"

#define PROC_Y1 292
#define PROC_CELL 4
#define CUP_R 8.6f          // minigolf cup radius (the ball is 6.3)
// does a ball this far from the cup centre, this fast, drop? (centre pass forgives more)
// forgiving: if the ball's centre is over the hole and it isn't flying, it drops
inline bool cupCatch(float d, float sp) { return d < tune.cupRadius && sp < tune.cupSpeed - 40.0f * d; }

enum AreaKind : uint8_t { AK_GROUND = 0, AK_WALL, AK_SAND, AK_WATER, AK_ROUGH, AK_CUP, AK_DECOR };

class ProcTable : public TableKit {
 public:
  void load(App &app) override;

 protected:
  ProcTable(const KitDef *d, const uint8_t *floorBits) : TableKit(d), floor(floorBits) {}
  // ---- course building (physics thread) ----
  void courseBegin(App &app, uint8_t groundTileA, uint8_t groundTileB, bool stripes);
  void cWall(App &app, float ax, float ay, float bx, float by, float r, uint8_t tile, float height, uint8_t pmat, bool collide = true);
  void cArea(float x, float y, float r, uint8_t tile, float dh, uint8_t kind);
  void cHill(float x, float y, float r, float amp);
  void cRock(App &app, float x, float y, float r, uint8_t tile, bool bumper, uint8_t tag = 0);
  void cRing(float x, float y, float r, float w, uint8_t tile);
  void cCup(float x, float y);
  void courseEnd(App &app);
  int dynSeg(App &app, float r, uint8_t pmat, uint8_t tag);   // moving collider, returns index

  // ---- layout rules: every obstacle stands free, with room for the ball all round ----
  // Solid obstacles and water are recorded so the generator can check spacing
  // (nothing a ball can wedge in or rest on) and shot corridors (a real line to the cup).
  struct Obst { float ax, ay, bx, by, r; bool water; bool sand; };   // sand only keeps solids out
  Obst obs[48];
  int nObs = 0;
  float bX0 = 16, bX1 = 224, archCx = 120, archCy = 118, archR = 104;   // course bounds
  float minLean = 0.47f;       // tan of the least lean a bar may have (25 degrees)
  float minGap = 18.0f;        // free space between any two solids (ball is 12.6 across)
  float gapAt(float ax, float ay, float bx, float by, float r, bool withWater) const;
  bool inCourse(float x, float y, float margin) const;
  bool addRock(App &app, float x, float y, float r, uint8_t tile, bool bumper, float gap = -1);
  bool addBar(App &app, float ax, float ay, float bx, float by, float r, uint8_t tile, float height, uint8_t pmat, float gap = -1);
  void addWater(float x, float y, float r);
  bool addSand(float x, float y, float r);
  void noteSolid(float ax, float ay, float bx, float by, float r);
  bool corridor(float px, float py, float qx, float qy, float rad) const;
  uint8_t kindAt(float x, float y) const;
  bool onFloor(int x, int y) const {
    if ((unsigned)x >= (unsigned)def->W || (unsigned)y >= (unsigned)def->H) return false;
    int i = y * def->W + x;
    return (floor[i >> 3] >> (7 - (i & 7))) & 1;
  }

  const uint8_t *floor;
  uint16_t *deckOwn = nullptr;
  const uint16_t *deckBase = nullptr;
  int16_t *hgt = nullptr;     // 1/16 px
  uint8_t *tl = nullptr;      // material tile per pixel
  uint8_t *kind = nullptr;    // AreaKind per pixel
  float *slope = nullptr;     // per cell: ax, ay, friction
  int baseColl = 0;
  uint8_t gA = 0, gB = 0;
  bool stripes = false;
  float lightX = -0.45f, lightY = -0.55f, lightZ = 0.70f;
  float skyR = 0.55f, skyG = 0.66f, skyB = 0.78f;
  float ambientK = 0.42f;
  float sandFric = 6.0f, roughFric = 3.0f;   // rolling-drag multipliers (kept below the slope)
  bool building = false;      // render shows a curtain while the course is rebuilt
  static void fieldFn(void *ctx, float x, float y, float &ax, float &ay, float &fric);
};
