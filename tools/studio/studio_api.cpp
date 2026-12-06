// PINMANTIS studio library: the real game engine (physics, tables, renderer, synth, tuning)
// behind a small C API, loaded by tools/studio/studio.py through ctypes.
// Build: python3 tools/studio/build_lib.py   (g++ or clang; MinGW-w64 g++ on Windows)
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include "../../src/engine/app.h"
#include "../../src/engine/plat.h"
#include "../../src/engine/tuning.h"
#include "../../src/engine/bossart.h"

#if defined(_WIN32)
#define API extern "C" __declspec(dllexport)
#else
#define API extern "C" __attribute__((visibility("default")))
#endif

static double g_simMs = 0;
static std::string g_assets;

namespace plat {
uint32_t ms() { return (uint32_t)g_simMs; }
void motor(uint8_t) {}
void *bigAlloc(size_t b) { return calloc(1, b); }
bool loadImage(const char *name, const uint8_t *, uint32_t, uint16_t *dst, int w, int h) {
  std::string p = g_assets + "/" + name + "_deck.rgb565";
  FILE *f = fopen(p.c_str(), "rb");
  if (!f) { fprintf(stderr, "missing %s\n", p.c_str()); return false; }
  size_t n = fread(dst, 2, (size_t)w * h, f);
  fclose(f);
  return n == (size_t)w * h;
}
bool loadBlob(const char *, void *, size_t) { return false; }
void saveBlob(const char *, const void *, size_t) {}
void setVolume(uint8_t) {}
void setScreenFlip(bool) {}
}  // namespace plat

static App *g_app = nullptr;
static FrameRenderer *g_fr = nullptr;
static FrameSnap *g_snap = nullptr;
static uint16_t g_fb[SCR_W * SCR_H];
static std::vector<int16_t> g_audio;
static double g_audioAcc = 0;
static int g_table = -1;
static int g_stepN = 0;
static float g_shoveX = 0, g_shoveY = 0;

API int pm_init(const char *assets) {
  g_assets = assets ? assets : "assets";
  if (!g_app) {
    g_app = new App();
    g_fr = new FrameRenderer();
    g_snap = new FrameSnap();
    g_app->init();
  }
  return 1;
}

API void pm_start_table(int id) {
  g_table = id;
  g_app->debugStart(id);
  // let it load
  for (int i = 0; i < 60; i++) { g_app->step(1.0f / 600.0f); g_simMs += 1000.0 / 600.0; }
}

// run the game for `seconds` with these controls held
API void pm_step(double seconds, int left, int right, int b, int a, int c, float tiltX, float tiltY, int tiltValid) {
  int n = (int)(seconds * 600.0 + 0.5);
  for (int i = 0; i < n; i++) {
    RawInput in;
    in.btnA = left || a; in.btnC = right || c; in.btnB = b != 0;
    if (tiltValid) { in.accelValid = true; in.ax = tiltX; in.ay = tiltY; in.az = 1.0f; }
    if (g_shoveX != 0 || g_shoveY != 0) {
      if (g_app->scene == SC_PLAY) {
        float l = sqrtf(g_shoveX * g_shoveX + g_shoveY * g_shoveY) + 1e-4f;
        g_app->phys.nudgeVX = g_shoveX / l * tune.nudge;
        g_app->phys.nudgeVY = g_shoveY / l * tune.nudge * 0.6f - tune.nudge * 0.25f;
        g_app->sound(S_NUDGE, 0.8f);
      }
      g_shoveX = g_shoveY = 0;
    }
    if ((g_stepN++ & 1) == 0) g_app->input(in);
    g_app->step(1.0f / 600.0f);
    g_simMs += 1000.0 / 600.0;
    g_audioAcc += (double)SYNTH_RATE / 600.0;
    while (g_audioAcc >= 160) {
      int16_t buf[160];
      g_app->synth.render(buf, 160);
      if (g_audio.size() < SYNTH_RATE * 4) g_audio.insert(g_audio.end(), buf, buf + 160);
      g_audioAcc -= 160;
    }
  }
}

API void pm_shove(float dx, float dy) { g_shoveX = dx; g_shoveY = dy; }

// a touch for one frame (menus, pause button)
API void pm_touch(int x, int y) {
  RawInput in;
  in.n = 1; in.t[0].x = (int16_t)x; in.t[0].y = (int16_t)y; in.t[0].down = true;
  g_app->input(in);
  for (int i = 0; i < 20; i++) { g_app->step(1.0f / 600.0f); g_simMs += 1000.0 / 600.0; }
  RawInput up;
  g_app->input(up);
}

API int pm_audio(int16_t *out, int max) {
  int n = (int)g_audio.size() < max ? (int)g_audio.size() : max;
  if (n > 0) { memcpy(out, g_audio.data(), n * 2); g_audio.erase(g_audio.begin(), g_audio.begin() + n); }
  return n;
}
API int pm_audio_rate() { return SYNTH_RATE; }

// render the current frame as 320x240 RGB (3 bytes per pixel)
API void pm_render(uint8_t *rgb, float frameDt) {
  g_app->snapshot(*g_snap);
  g_fr->begin(*g_snap, *g_app, frameDt);
  for (int y0 = 0; y0 < SCR_H; y0 += 40) {
    Surface sf = {g_fb + y0 * SCR_W, y0, 40};
    g_fr->strip(sf, *g_snap, *g_app);
  }
  for (int i = 0; i < SCR_W * SCR_H; i++) {
    uint16_t c = g_fb[i];
    rgb[i * 3 + 0] = (uint8_t)(((c >> 11) & 31) * 255 / 31);
    rgb[i * 3 + 1] = (uint8_t)(((c >> 5) & 63) * 255 / 63);
    rgb[i * 3 + 2] = (uint8_t)((c & 31) * 255 / 31);
  }
}

API int pm_info(char *buf, int max) {
  return snprintf(buf, max, "{\"scene\": %d, \"table\": %d, \"score\": %u, \"ball\": %d}", g_app->scene, g_table, (unsigned)g_app->score, g_app->ball);
}

// ---- tuning ----
API int pm_tune_count() { const TuneKey *k; return tuneKeys(&k); }
API const char *pm_tune_key(int i) { const TuneKey *k; int n = tuneKeys(&k); return i >= 0 && i < n ? k[i].key : ""; }
API const char *pm_tune_help(int i) { const TuneKey *k; int n = tuneKeys(&k); return i >= 0 && i < n ? k[i].help : ""; }
API float pm_tune_lo(int i) { const TuneKey *k; int n = tuneKeys(&k); return i >= 0 && i < n ? k[i].lo : 0; }
API float pm_tune_hi(int i) { const TuneKey *k; int n = tuneKeys(&k); return i >= 0 && i < n ? k[i].hi : 0; }
API int pm_tune_isint(int i) { const TuneKey *k; int n = tuneKeys(&k); return i >= 0 && i < n && !k[i].f; }
API float pm_tune_get(int i) {
  const TuneKey *k; int n = tuneKeys(&k);
  if (i < 0 || i >= n) return 0;
  return k[i].f ? *k[i].f : k[i].i8 ? *k[i].i8 : k[i].u8 ? *k[i].u8 : *k[i].u16;
}
API void pm_tune_set(int i, float v) {
  char js[160];
  snprintf(js, sizeof(js), "{\"%s\": %.9g}", pm_tune_key(i), v);
  tuneApplyJson(js, (int)strlen(js));
}
API int pm_tune_apply(const char *json) { return tuneApplyJson(json, (int)strlen(json)); }
API int pm_tune_json(char *buf, int max) { return tuneWriteJson(buf, max); }
// re-apply the table voice (after changing voice.* / inst.* while a table is running)
API void pm_refresh_voice() {
  // tables pick their voice by style; the synth keeps a copy, so ask it again
  static const TableVoice *TV[9] = {&TV_PLYWOOD, &TV_SLATE, &TV_ARCADE, &TV_GREEN, &TV_LANE, &TV_CASINO, &TV_CARDROOM, &TV_STONE, &TV_TOWER};
  static const int TABLE_STYLE[8] = {2, 1, 3, 4, 5, 6, 7, 8};
  int st = g_table >= 0 && g_table < 8 ? TABLE_STYLE[g_table] : 0;
  g_app->synth.setTable(*TV[st]);
}

// ---- sound audition: render one sound on one table voice, offline ----
static const char *SND_NAMES[S_COUNT] = {
  "ball_clack", "pool_cushion", "wood_rail_hit", "steel_rail_tink", "rubber_post_thup", "slingshot",
  "flipper_up", "flipper_down", "flipper_hits_ball", "cup_or_scoop", "drain_trough", "plunger_pull", "plunger_launch",
  "wire_gate", "knocker", "cabinet_nudge", "tilt_buzz", "menu_move", "menu_select",
  "jingle_short", "jingle_award", "jingle_jackpot", "jingle_game_over", "jingle_start",
  "pop_bumper", "scoop_kickout", "standup_target", "drop_target", "rollover", "spinner", "wire_ramp_entry"};
API int pm_sound_count() { return S_COUNT; }
API const char *pm_sound_name(int i) { return i >= 0 && i < S_COUNT ? SND_NAMES[i] : ""; }
// voiceStyle: 0 emchime 1 pool 2 arcade 3 golf 4 bowling 5 poker 6 blackjack 7 legend 8 tower
// roll > 0 renders a rolling ball instead (surface 0 wood, 1 steel lane, 2 wireform)
API int pm_render_sound(int voiceStyle, int id, float amp, float roll, int surface, int16_t *out, int max) {
  static Synth sy;
  static const TableVoice *TV[9] = {&TV_PLYWOOD, &TV_SLATE, &TV_ARCADE, &TV_GREEN, &TV_LANE, &TV_CASINO, &TV_CARDROOM, &TV_STONE, &TV_TOWER};
  sy.init(SYNTH_RATE);
  sy.setTable(*TV[voiceStyle % 9]);
  if (roll > 0) sy.setRoll(roll, 0, (uint8_t)surface);
  else sy.post((uint8_t)id, amp, id == S_SPIN ? 10 : 0, 0);
  int n = 0, last = 0;
  while (n + 256 <= max) {
    sy.render(out + n, 256);
    for (int i = n; i < n + 256; i++) if (abs(out[i]) > 30) last = i;
    n += 256;
    if (roll <= 0 && n - last > SYNTH_RATE / 4 && n > SYNTH_RATE / 2) break;
  }
  return roll > 0 ? n : (last + SYNTH_RATE / 20 < n ? last + SYNTH_RATE / 20 : n);
}

// ---- boss art: load a .pmi into the running engine (what the SD card does at boot) ----
API int pm_boss_load(int i, const uint8_t *buf, int len) { return bossArtLoad(i, buf, (size_t)len) ? 1 : 0; }
// start THE TOWER on this floor (boss floors are 3, 6, 9, 12); -1 = normal
extern int g_studioFloor;
API void pm_set_floor(int f) { g_studioFloor = f; }
