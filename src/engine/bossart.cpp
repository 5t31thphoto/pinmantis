#include "bossart.h"
#include <string.h>
#include "plat.h"
#include "../gen/boss_art.h"

static BossArt g_art[BOSS_COUNT];
static bool g_init = false;

const BossArt &bossArt(int i) {
  if (!g_init) { for (int k = 0; k < BOSS_COUNT; k++) g_art[k] = BOSS_ART_DEFAULT[k]; g_init = true; }
  return g_art[((i % BOSS_COUNT) + BOSS_COUNT) % BOSS_COUNT];
}

bool bossArtLoad(int i, const uint8_t *b, size_t len) {
  bossArt(0);
  if (i < 0 || i >= BOSS_COUNT || len < 4 + 14 + 24 || memcmp(b, "PMI1", 4)) return false;
  BossArt a;
  memset(&a, 0, sizeof(a));
  size_t o = 4;
  memcpy(&a.w, b + o, 2); memcpy(&a.h, b + o + 2, 2); memcpy(&a.height, b + o + 4, 4); memcpy(&a.move, b + o + 8, 4);
  a.teleport = b[o + 12]; a.nHit = b[o + 13];
  o += 14;
  memcpy(a.name, b + o, 24); a.name[23] = 0; o += 24;
  if (a.nHit > 8 || a.w == 0 || a.h == 0 || a.w > 256 || a.h > 256) return false;
  for (int k = 0; k < a.nHit; k++) {
    if (o + 28 > len) return false;
    memcpy(&a.hit[k].u, b + o, 4); memcpy(&a.hit[k].v, b + o + 4, 4); memcpy(&a.hit[k].r, b + o + 8, 4);
    a.hit[k].role = b[o + 12]; a.hit[k].hp = b[o + 13]; a.hit[k].whileStunned = b[o + 14];
    memcpy(a.hit[k].label, b + o + 15, 13); a.hit[k].label[12] = 0;
    o += 28;
  }
  size_t need = 512 + (size_t)a.w * a.h;
  if (o + need > len) return false;
  uint8_t *mem = (uint8_t *)plat::bigAlloc(need);
  if (!mem) return false;
  memcpy(mem, b + o, need);
  a.pal = (const uint16_t *)mem;
  a.px = mem + 512;
  g_art[i] = a;
  return true;
}
