#include "../engine/app.h"

Table *makePoolTable();
Table *makeStrikeTable();
Table *makeRoyalTable();
Table *makeTwentyOneTable();
Table *makePixelPreyTable();
Table *makeLegendTable();
Table *makeBackNineTable();
Table *makeTowerTable();

Table *makeTable(int id) {
  switch (id) {
    case 0: return makePixelPreyTable();
    case 1: return makePoolTable();
    case 2: return makeBackNineTable();
    case 3: return makeStrikeTable();
    case 4: return makeRoyalTable();
    case 5: return makeTwentyOneTable();
    case 6: return makeLegendTable();
    case 7: return makeTowerTable();
    default: return nullptr;
  }
}
