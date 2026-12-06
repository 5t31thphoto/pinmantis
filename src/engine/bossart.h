#pragma once
// Boss artwork for THE TOWER: built-in from src/gen/boss_art.h (tools/art/make_boss_art.py),
// replaceable at boot by /pinmantis/art/bossN.pmi files on the SD card (same tool, --sd).
#include <stdint.h>
#include <stddef.h>
#ifndef PROGMEM
#define PROGMEM
#endif

enum BossRole : uint8_t { BR_CORE = 0, BR_GUARD, BR_STUN, BR_BONUS };
struct BossHit { float u, v, r; uint8_t role, hp, whileStunned; char label[13]; };   // u,v,r: fractions of the art's width/height
struct BossArt {
  char name[24];
  uint16_t w, h;
  const uint16_t *pal;     // 256 RGB565 colours, index 0 = transparent
  const uint8_t *px;       // w*h indices
  float height, move;      // stands this tall on the table (world px); side-to-side speed
  uint8_t teleport, nHit;
  BossHit hit[8];
};
#define BOSS_COUNT 4
const BossArt &bossArt(int i);
bool bossArtLoad(int i, const uint8_t *buf, size_t len);   // parse a .pmi file (copies it)
