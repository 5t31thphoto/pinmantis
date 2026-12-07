#if defined(ARDUINO)
#pragma GCC optimize("O2")
#endif
#include <stdlib.h>
#include "audio.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "tuning.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

// ------------------------------------------------------------------------------------------
// Resonator recipes {Hz, T60 s, gain}.
// ------------------------------------------------------------------------------------------
// steel ball on a hardwood rail: hard contact click, dense-wood knock (scaled by the table's
// knockHz), then the panels and box answer (from the table voice)
static const float MD_RAILCLICK[][3] = {{2300, 0.005f, 0.50f}, {3500, 0.004f, 0.30f}};
// steel rail / guide
static const float MD_TINK[][3]      = {{2250, 0.070f, 0.35f}, {3350, 0.050f, 0.25f}, {5100, 0.035f, 0.14f}};
// ball on ball
static const float MD_STEELCLICK[][3] = {{3100, 0.020f, 0.60f}, {4600, 0.014f, 0.30f}};
static const float MD_PHENOLIC[][3]  = {{2500, 0.022f, 0.60f}, {3700, 0.015f, 0.30f}, {1250, 0.012f, 0.15f}};
static const float MD_CUSHION[][3]   = {{125, 0.070f, 0.90f}, {260, 0.040f, 0.30f}};
// rubber post: a "thup" falling in pitch, and the light snap of rubber on steel
static const float MD_RUBTHUP[][3]   = {{320, 0.050f, 0.90f}, {660, 0.025f, 0.25f}};
static const float MD_RUBSNAP[][3]   = {{1300, 0.010f, 0.30f}, {2300, 0.007f, 0.15f}};
// flipper rubber on the ball: 1200 -> 250 Hz in ~10 ms, a 2-5 kHz snap, the ball's own ping
static const float MD_FLIPCRACK[][3] = {{1200, 0.025f, 0.90f}, {1900, 0.018f, 0.30f}};
static const float MD_FLIPSNAP[][3]  = {{3000, 0.010f, 0.50f}, {4500, 0.008f, 0.30f}};
static const float MD_BALLPING[][3]  = {{7000, 0.006f, 0.40f}};
// flipper mechanism: plunger hits the coil stop (thump + click), return-spring snap on release
static const float MD_SOLENOID[][3]  = {{118, 0.045f, 1.00f}, {176, 0.032f, 0.50f}};
static const float MD_COILSTOP[][3]  = {{1500, 0.012f, 0.45f}, {2650, 0.009f, 0.25f}};
static const float MD_RETURN[][3]    = {{700, 0.020f, 0.45f}, {1320, 0.014f, 0.30f}, {2000, 0.010f, 0.15f}};
static const float MD_RETTHUMP[][3]  = {{140, 0.030f, 0.50f}};
// pop bumper: skirt + wafer click, heavy coil slam sweeping 300 -> 100 Hz, cap/spring rattle
static const float MD_SKIRT[][3]     = {{1900, 0.013f, 0.50f}, {3200, 0.010f, 0.25f}};
static const float MD_POPSLAM[][3]   = {{300, 0.090f, 1.00f}, {450, 0.050f, 0.35f}};
static const float MD_CAPRATTLE[][3] = {{1100, 0.008f, 0.40f}, {1850, 0.006f, 0.30f}, {2450, 0.005f, 0.15f}};
// slingshot: stretched rubber twang 320 -> 150 Hz, rubber snap, kicker arm clack, lighter coil,
// spring retraction click
static const float MD_TWANG[][3]     = {{320, 0.060f, 1.00f}, {640, 0.030f, 0.20f}};
static const float MD_SLINGSNAP[][3] = {{1600, 0.010f, 0.40f}, {2700, 0.008f, 0.20f}};
static const float MD_ARMCLACK[][3]  = {{600, 0.020f, 0.45f}, {1250, 0.015f, 0.30f}, {1900, 0.010f, 0.15f}};
static const float MD_SLINGCOIL[][3] = {{150, 0.035f, 0.80f}, {210, 0.025f, 0.35f}};
static const float MD_SPRINGCLK[][3] = {{1400, 0.008f, 0.30f}};
static const float MD_COIL[][3]      = {{72, 0.090f, 1.00f}, {150, 0.050f, 0.45f}};
static const float MD_SAUCER[][3]    = {{1150, 0.060f, 0.35f}, {2300, 0.040f, 0.15f}};
static const float MD_PLASTIC[][3]   = {{880, 0.025f, 0.60f}, {1960, 0.015f, 0.30f}};
static const float MD_DROPCLK[][3]   = {{1300, 0.020f, 0.50f}, {2700, 0.012f, 0.25f}};
static const float MD_DROPTHK[][3]   = {{160, 0.050f, 0.60f}, {330, 0.030f, 0.20f}};
static const float MD_SWITCH[][3]    = {{2000, 0.006f, 0.40f}, {3500, 0.004f, 0.20f}, {140, 0.020f, 0.30f}};
static const float MD_FLAP[][3]      = {{1250, 0.020f, 0.50f}, {2600, 0.012f, 0.20f}, {180, 0.025f, 0.30f}};
static const float MD_WIRE[][3]      = {{2700, 0.035f, 0.40f}, {4300, 0.022f, 0.15f}};
static const float MD_WIRECLANK[][3] = {{950, 0.20f, 0.40f}, {1620, 0.16f, 0.35f}, {2480, 0.12f, 0.30f}, {3890, 0.09f, 0.20f}};
static const float MD_CUPTHK[][3]    = {{170, 0.060f, 0.80f}, {420, 0.030f, 0.30f}};
static const float MD_CUP[][3]       = {{1350, 0.070f, 0.50f}, {2400, 0.050f, 0.25f}, {3700, 0.030f, 0.10f}};
static const float MD_GULLY[][3]     = {{480, 0.030f, 0.55f}, {1050, 0.020f, 0.25f}};
static const float MD_DUMP[][3]      = {{95, 0.080f, 0.80f}, {210, 0.050f, 0.30f}};
static const float MD_TROUGH[][3]    = {{520, 0.030f, 0.50f}, {1150, 0.020f, 0.25f}};
static const float MD_STACK[][3]     = {{2800, 0.030f, 0.50f}, {4300, 0.020f, 0.25f}, {120, 0.030f, 0.40f}};
static const float MD_SPRING[][3]    = {{620, 0.120f, 0.50f}, {1650, 0.070f, 0.20f}};
static const float MD_CREAK[][3]     = {{700, 0.020f, 0.20f}, {1650, 0.015f, 0.10f}};
static const float MD_THUMP[][3]     = {{90, 0.060f, 0.70f}};
static const float MD_LANETICK[][3]  = {{1900, 0.030f, 0.30f}, {3000, 0.020f, 0.12f}};
static const float MD_KNOCKER[][3]   = {{55, 0.250f, 1.00f}, {130, 0.120f, 0.40f}};
static const float MD_CRACK[][3]     = {{620, 0.050f, 0.40f}, {1450, 0.035f, 0.25f}};
static const float MD_CABINET[][3]   = {{48, 0.160f, 1.00f}, {105, 0.080f, 0.40f}};
static const float MD_LEGS[][3]      = {{900, 0.015f, 0.20f}};
static const float MD_BUZZ[][3]      = {{110, 0.500f, 0.50f}, {220, 0.450f, 0.35f}, {330, 0.400f, 0.25f}, {440, 0.350f, 0.15f}};
static const float MD_UITICK[][3]    = {{1900, 0.020f, 0.50f}, {3100, 0.012f, 0.25f}};
static const float MD_KEYCLICK[][3]  = {{2600, 0.004f, 0.25f}, {4100, 0.003f, 0.15f}};
static const float MD_CLAVE[][3]     = {{2500, 0.050f, 0.60f}, {3900, 0.030f, 0.20f}};
#define N(arr) (int)(sizeof(arr) / sizeof(arr[0]))


// ------------------------------------------------------------------------------------------
// Jingles: each table has its own composed set, played on its own instrument.
// {semitone from the table's root, step}; 127 ends a phrase. Order: start, short, award,
// jackpot, game over.
// ------------------------------------------------------------------------------------------
#define E {127, 0}
struct JSet { const int8_t (*p[5])[2]; };
// 0  EM chime bars (the classic three-bar chime unit)
static const int8_t EM_S[][2] = {{7, 0}, {4, 2}, {0, 4}, {7, 7}, {12, 8}, E};
static const int8_t EM_H[][2] = {{12, 0}, {7, 1}, E};
static const int8_t EM_A[][2] = {{0, 0}, {4, 1}, {7, 2}, {12, 3}, {7, 5}, {12, 6}, E};
static const int8_t EM_B[][2] = {{0, 0}, {4, 1}, {7, 2}, {0, 3}, {4, 4}, {7, 5}, {0, 6}, {4, 7}, {7, 8}, {12, 10}, {7, 10}, {4, 10}, {12, 12}, E};
static const int8_t EM_O[][2] = {{12, 0}, {7, 3}, {4, 6}, {0, 9}, E};
// 1  lounge jazz (pool hall)
static const int8_t PJ_S[][2] = {{2, 0}, {5, 1}, {9, 2}, {12, 3}, {11, 5}, {7, 6}, {0, 8}, {4, 8}, {7, 8}, {11, 8}, E};
static const int8_t PJ_H[][2] = {{14, 0}, {11, 1}, {7, 3}, E};
static const int8_t PJ_A[][2] = {{0, 0}, {4, 1}, {7, 2}, {11, 3}, {14, 4}, {12, 6}, {14, 7}, {16, 8}, {11, 8}, {7, 8}, E};
static const int8_t PJ_B[][2] = {{2, 0}, {5, 1}, {9, 2}, {12, 3}, {14, 4}, {17, 5}, {21, 6}, {19, 8}, {16, 9}, {12, 10}, {0, 12}, {4, 12}, {7, 12}, {11, 12}, {14, 12}, E};
static const int8_t PJ_O[][2] = {{9, 0}, {8, 2}, {7, 4}, {6, 6}, {5, 8}, {2, 8}, {-3, 8}, E};
// 2  8-bit arcade
static const int8_t AR_S[][2] = {{0, 0}, {4, 1}, {7, 2}, {12, 3}, {7, 4}, {12, 5}, {16, 6}, {19, 7}, {24, 8}, E};
static const int8_t AR_H[][2] = {{12, 0}, {19, 1}, {24, 2}, E};
static const int8_t AR_A[][2] = {{0, 0}, {4, 1}, {7, 2}, {12, 3}, {4, 4}, {7, 5}, {12, 6}, {16, 7}, {7, 8}, {12, 9}, {16, 10}, {19, 11}, {24, 12}, E};
static const int8_t AR_B[][2] = {{0, 0}, {7, 1}, {12, 2}, {16, 3}, {19, 4}, {24, 5}, {19, 6}, {24, 7}, {28, 8}, {24, 9}, {28, 10}, {31, 11}, {36, 12}, {31, 13}, {36, 14}, E};
static const int8_t AR_O[][2] = {{7, 0}, {6, 2}, {5, 4}, {4, 6}, {3, 8}, {2, 10}, {1, 12}, {0, 14}, {-12, 16}, E};
// 3  clubhouse vibraphone (pentatonic)
static const int8_t GV_S[][2] = {{0, 0}, {4, 1}, {7, 2}, {9, 3}, {12, 5}, {16, 5}, E};
static const int8_t GV_H[][2] = {{9, 0}, {12, 1}, E};
static const int8_t GV_A[][2] = {{7, 0}, {9, 1}, {12, 2}, {16, 3}, {14, 5}, {16, 6}, E};
static const int8_t GV_B[][2] = {{0, 0}, {4, 1}, {7, 2}, {12, 3}, {16, 4}, {19, 5}, {21, 6}, {24, 8}, {19, 8}, {16, 8}, E};
static const int8_t GV_O[][2] = {{9, 0}, {7, 2}, {4, 4}, {2, 6}, {0, 8}, E};
// 4  bowling-alley bells
static const int8_t BW_S[][2] = {{0, 0}, {0, 1}, {7, 2}, {12, 4}, {16, 4}, E};
static const int8_t BW_H[][2] = {{12, 0}, {12, 1}, E};
static const int8_t BW_A[][2] = {{0, 0}, {4, 1}, {7, 2}, {12, 3}, {12, 5}, {16, 6}, E};
static const int8_t BW_B[][2] = {{0, 0}, {4, 1}, {7, 2}, {12, 3}, {16, 4}, {19, 5}, {24, 6}, {24, 7}, {24, 8}, {19, 10}, {24, 11}, E};
static const int8_t BW_O[][2] = {{12, 0}, {7, 2}, {4, 4}, {0, 6}, {-5, 9}, E};
// 5  slot-machine bells (video poker)
static const int8_t SL_S[][2] = {{12, 0}, {12, 1}, {12, 2}, {12, 3}, {7, 4}, {12, 5}, {16, 6}, {19, 8}, E};
static const int8_t SL_H[][2] = {{19, 0}, {19, 1}, {19, 2}, E};
static const int8_t SL_A[][2] = {{12, 0}, {16, 1}, {19, 2}, {12, 3}, {16, 4}, {19, 5}, {24, 6}, {24, 7}, {24, 8}, E};
static const int8_t SL_B[][2] = {{24, 0}, {19, 1}, {24, 2}, {19, 3}, {24, 4}, {19, 5}, {24, 6}, {19, 7}, {24, 8}, {19, 9}, {24, 10}, {19, 11}, {12, 13}, {16, 13}, {19, 13}, {24, 13}, E};
static const int8_t SL_O[][2] = {{7, 0}, {4, 2}, {0, 4}, {-5, 7}, E};
// 6  card-room cha-cha (A minor, brass call bell)
static const int8_t CR_S[][2] = {{9, 0}, {12, 2}, {16, 3}, {16, 4}, {21, 6}, {16, 7}, {21, 8}, E};
static const int8_t CR_H[][2] = {{21, 0}, {16, 1}, {21, 2}, E};
static const int8_t CR_A[][2] = {{9, 0}, {12, 1}, {16, 2}, {21, 3}, {19, 5}, {21, 6}, {24, 7}, {24, 8}, E};
static const int8_t CR_B[][2] = {{9, 0}, {12, 1}, {16, 2}, {21, 3}, {24, 4}, {28, 5}, {33, 6}, {28, 8}, {33, 9}, {33, 10}, {21, 12}, {24, 12}, {28, 12}, E};
static const int8_t CR_O[][2] = {{16, 0}, {15, 2}, {14, 4}, {13, 6}, {9, 8}, {-3, 8}, E};
// 7  jungle marimba and log drum (minor pentatonic)
static const int8_t JM_S[][2] = {{-12, 0}, {-12, 2}, {7, 2}, {10, 3}, {12, 4}, {7, 6}, {-12, 6}, {12, 8}, {15, 8}, E};
static const int8_t JM_H[][2] = {{10, 0}, {12, 1}, E};
static const int8_t JM_A[][2] = {{0, 0}, {3, 1}, {5, 2}, {7, 3}, {10, 4}, {12, 5}, {12, 7}, {7, 7}, {-12, 7}, E};
static const int8_t JM_B[][2] = {{-12, 0}, {-12, 1}, {-12, 3}, {0, 4}, {3, 5}, {7, 6}, {10, 7}, {12, 8}, {15, 9}, {19, 10}, {24, 12}, {-12, 12}, {12, 12}, E};
static const int8_t JM_O[][2] = {{7, 0}, {5, 2}, {3, 4}, {0, 6}, {-12, 9}, E};
// 8  arcane celesta (harmonic minor)
static const int8_t TC_S[][2] = {{0, 0}, {3, 1}, {7, 2}, {12, 3}, {15, 4}, {19, 5}, {23, 7}, {24, 8}, E};
static const int8_t TC_H[][2] = {{15, 0}, {19, 1}, {24, 2}, E};
static const int8_t TC_A[][2] = {{12, 0}, {15, 1}, {19, 2}, {24, 3}, {23, 4}, {24, 5}, {27, 7}, E};
static const int8_t TC_B[][2] = {{0, 0}, {3, 1}, {7, 2}, {11, 3}, {12, 4}, {15, 5}, {19, 6}, {23, 7}, {24, 8}, {27, 9}, {31, 10}, {36, 12}, {24, 12}, E};
static const int8_t TC_O[][2] = {{24, 0}, {20, 2}, {17, 4}, {14, 6}, {11, 8}, {0, 11}, E};
#undef E
static const JSet JSETS[9] = {
  {{EM_S, EM_H, EM_A, EM_B, EM_O}}, {{PJ_S, PJ_H, PJ_A, PJ_B, PJ_O}}, {{AR_S, AR_H, AR_A, AR_B, AR_O}},
  {{GV_S, GV_H, GV_A, GV_B, GV_O}}, {{BW_S, BW_H, BW_A, BW_B, BW_O}}, {{SL_S, SL_H, SL_A, SL_B, SL_O}},
  {{CR_S, CR_H, CR_A, CR_B, CR_O}}, {{JM_S, JM_H, JM_A, JM_B, JM_O}}, {{TC_S, TC_H, TC_A, TC_B, TC_O}},
};


// ------------------------------------------------------------------------------------------
// Instruments. Each table plays its jingles on a completely different engine:
//   bell       slot-machine bells (the casino table only)
//   epiano     FM tine piano with suitcase tremolo (pool hall lounge)
//   guitar     plucked nylon string, Karplus-Strong (clubhouse)
//   tonewheel  drawbar organ with percussion, key click and rotating-speaker wobble (bowling alley)
//   analog     detuned saw + pulse + sub through a resonant filter sweep, laser pitch drop (sci-fi arcade)
//   brass      saw section, filter opens with the breath, pitch scoop, late vibrato (card room)
//   marimba    struck rosewood bars, log drum on the downbeat (jungle temple)
//   pipe       flue pipes with a celeste rank, chiff on the attack, slow speech (wizard's tower)
// ------------------------------------------------------------------------------------------
struct InstDef { float a, d, s, r; int8_t oct; float gain; float p[12]; };
// every number here is a studio handle ("inst.<name>.<field>")
static InstDef INST[I_COUNT] = {
  // bell: p0 ring multiplier
  {0.004f, 0.0f, 0.0f, 0.0f, 0, 1.00f, {3.0f}},
  // epiano: p0 FM index, p1 index per velocity, p2 index decay s, p3 tine, p4 tremolo Hz, p5 tremolo depth
  {0.003f, 2.6f, 0.0f, 0.35f, -1, 0.51f, {0.30f, 0.45f, 0.9f, 0.25f, 4.8f, 0.22f}},
  // guitar: p0 pluck brightness, p1 brightness per velocity, p2 string damping per period
  {0.0f, 0.0f, 0.0f, 0.0f, -1, 1.43f, {0.25f, 0.30f, 0.9935f}},
  // tonewheel: p0-5 drawbars 16' 8' 5 1/3' 4' 2 2/3' 2', p6 percussion, p7 perc decay s, p8 leslie Hz, p9 leslie vibrato, p10 leslie AM, p11 key click
  {0.005f, 0.1f, 1.0f, 0.07f, -1, 0.42f, {0.55f, 0.90f, 0.45f, 0.55f, 0.0f, 0.30f, 0.75f, 0.45f, 6.7f, 0.0035f, 0.16f, 0.6f}},
  // analog: p0 cutoff Hz, p1 filter sweep Hz, p2 resonance damping (low = more), p3 sweep decay s, p4 laser drop ratio, p5 laser time s, p6 detune, p7 pulse level, p8 sub level, p9 vibrato Hz, p10 vibrato depth
  {0.002f, 0.40f, 0.55f, 0.14f, 0, 0.80f, {450, 4200, 0.28f, 0.30f, 2.0f, 0.009f, 1.006f, 0.7f, 0.4f, 6.0f, 0.007f}},
  // brass: p0 cutoff Hz, p1 breath opening Hz, p2 damping, p3 settle s, p4 scoop ratio, p5 scoop time s, p6 detune, p7 vibrato Hz, p8 vibrato depth, p9 mute (band-pass mix)
  {0.024f, 0.45f, 0.80f, 0.10f, -1, 1.44f, {380, 2400, 1.0f, 0.9f, 0.944f, 0.018f, 1.0028f, 5.5f, 0.006f, 0.6f}},
  // marimba: p0 2nd bar mode ratio, p1 3rd ratio, p2-4 their decays s, p5 mallet hardness Hz, p6 2nd level, p7 3rd level, p8 log drum level
  {0.0f, 0.0f, 0.0f, 0.0f, -1, 1.12f, {3.93f, 9.15f, 0.60f, 0.16f, 0.05f, 1800, 0.35f, 0.12f, 1.0f}},
  // pipe: p0-5 ranks 16' 8' 8'celeste 4' 2 2/3' 2', p6 chiff, p7 chiff decay s, p8 tremulant Hz, p9 tremulant depth, p10 celeste detune
  {0.065f, 0.1f, 1.0f, 0.55f, -1, 0.26f, {0.40f, 0.75f, 0.55f, 0.50f, 0.16f, 0.28f, 2.5f, 0.14f, 5.2f, 0.05f, 1.0045f}},
};
static const char *INST_NAME[I_COUNT] = {"bell", "epiano", "guitar", "tonewheel", "analog", "brass", "marimba", "pipe"};
static const float TW_R[6] = {0.5f, 1.0f, 1.5f, 2.0f, 3.0f, 4.0f};

// the table voices, editable (studio "voice.<name>.<field>"); tables pick theirs by style
static TableVoice g_voice[9] = {TV_PLYWOOD, TV_SLATE, TV_ARCADE, TV_GREEN, TV_LANE, TV_CASINO, TV_CARDROOM, TV_STONE, TV_TOWER};
static const char *VOICE_NAME[9] = {"emchime", "pool", "arcade", "golf", "bowling", "poker", "blackjack", "legend", "tower"};

int audioTuneKeys(TuneKey *out, int max) {
  // The key names live on the heap, not in static RAM: 14 KB of fixed DRAM pushed the Core2 link
  // over its DRAM limit. On the device a block this size comes from PSRAM. Only allocated when
  // the names are actually wanted (the counting pass passes out = nullptr).
  enum { NAME_SLOTS = 9 * 24 + I_COUNT * 18 };
  static char (*names)[40] = nullptr;
  if (out && !names) names = (char (*)[40])malloc(sizeof(char[40]) * NAME_SLOTS);
  if (out && !names) return 0;
  int n = 0, nn = 0;
  auto add = [&](const char *a, const char *b, float *f, int8_t *i8, uint8_t *u8, uint16_t *u16, float lo, float hi) {
    if (out && n < max && nn < NAME_SLOTS) {
      snprintf(names[nn], sizeof(names[nn]), "%s.%s", a, b);
      out[n] = {names[nn], f, i8, u8, u16, lo, hi, ""};
    }
    n++; nn++;
  };
  char g[40];
  for (int t = 0; t < 9; t++) {
    TableVoice &tv = g_voice[t];
    snprintf(g, sizeof(g), "voice.%s", VOICE_NAME[t]);
    static char gs[9][40];
    snprintf(gs[t], sizeof(gs[t]), "%s", g);
    const char *G = gs[t];
    const char *pn[8] = {"panel0Hz", "panel0T60", "panel1Hz", "panel1T60", "panel2Hz", "panel2T60", "panel3Hz", "panel3T60"};
    for (int k = 0; k < 4; k++) { add(G, pn[k * 2], &tv.panel[k][0], 0, 0, 0, 40, 1200); add(G, pn[k * 2 + 1], &tv.panel[k][1], 0, 0, 0, 0.005f, 0.4f); }
    add(G, "boxHz", &tv.boxHz, 0, 0, 0, 30, 300); add(G, "boxT60", &tv.boxT60, 0, 0, 0, 0.01f, 0.4f);
    add(G, "knockHz", &tv.knockHz, 0, 0, 0, 200, 2500); add(G, "knock", &tv.knock, 0, 0, 0, 0, 2);
    add(G, "key", 0, &tv.key, 0, 0, -12, 12); add(G, "tempoMs", 0, 0, 0, &tv.tempoMs, 30, 400);
    add(G, "inst", 0, 0, &tv.inst, 0, 0, I_COUNT - 1);
    add(G, "bellRing", &tv.ring, 0, 0, 0, 0.05f, 3); add(G, "bellRatio", &tv.bellRatio, 0, 0, 0, 0, 12);
    add(G, "bellGain", &tv.bellGain, 0, 0, 0, 0, 2); add(G, "bellDecay", &tv.bellDecay, 0, 0, 0, 0.01f, 3);
    const char *hn[4] = {"harm1", "harm2", "harm3", "harm4"};
    for (int k = 0; k < 4; k++) add(G, hn[k], &tv.harm[k], 0, 0, 0, 0, 1);
  }
  for (int i = 0; i < I_COUNT; i++) {
    InstDef &d = INST[i];
    static char gi[I_COUNT][40];
    snprintf(gi[i], sizeof(gi[i]), "inst.%s", INST_NAME[i]);
    const char *G = gi[i];
    add(G, "attack", &d.a, 0, 0, 0, 0, 1); add(G, "decay", &d.d, 0, 0, 0, 0, 8);
    add(G, "sustain", &d.s, 0, 0, 0, 0, 1); add(G, "release", &d.r, 0, 0, 0, 0, 3);
    add(G, "octave", 0, &d.oct, 0, 0, -3, 3); add(G, "gain", &d.gain, 0, 0, 0, 0, 4);
    const char *pn[12] = {"p0", "p1", "p2", "p3", "p4", "p5", "p6", "p7", "p8", "p9", "p10", "p11"};
    for (int k = 0; k < 12; k++) add(G, pn[k], &d.p[k], 0, 0, 0, -1, 20000);
  }
  return n;
}

static float SINT[1024];
// band-limited step correction (PolyBLEP): keeps saws and pulses clean at 16 kHz instead of
// folding a fog of aliases across the spectrum
static inline float blep(float t, float dt) {
  if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
  if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
  return 0.0f;
}
static inline float sn(float ph) { return SINT[(int)(ph * 1024.0f) & 1023]; }

static void setMode(float &a1, float &a2, float hz, float t60, int rate, float &w, float &r) {
  w = 2.0f * (float)M_PI * hz / rate;
  r = expf(-6.9f / (t60 * rate));
  a1 = 2.0f * r * cosf(w);
  a2 = r * r;
}

void Synth::setTable(const TableVoice &tvIn) {
  const TableVoice &tv = g_voice[tvIn.style % 9];   // the editable copy
  table = tv;
  float norm = 0;
  for (int k = 0; k < 4; k++) norm += tv.harm[k];
  if (norm < 1e-3f) norm = 1;
  for (int i = 0; i < 256; i++) {
    float ph = i * (2.0f * (float)M_PI / 256.0f), s = 0;
    for (int k = 0; k < 4; k++) if (tv.harm[k] > 0) s += sinf(ph * (k + 1)) * tv.harm[k];
    wave[i] = s / norm;
  }
  // rolling resonators: the table's own wood (panels + woody upper partials), and a steel wireform
  const float wood[5][3] = {{tv.panel[0][0], 0.035f, 1.0f}, {tv.panel[1][0], 0.030f, 0.8f}, {tv.panel[2][0], 0.025f, 0.6f},
                            {tv.knockHz * 0.9f, 0.020f, 0.5f}, {tv.knockHz * 1.9f, 0.015f, 0.35f}};
  const float steel[5][3] = {{950, 0.25f, 1.0f}, {1620, 0.20f, 0.8f}, {2480, 0.15f, 0.7f}, {3890, 0.10f, 0.5f}, {5300, 0.08f, 0.35f}};
  for (int k = 0; k < 5; k++) {
    float w, r;
    setMode(rollWood[k].a1, rollWood[k].a2, wood[k][0], wood[k][1], rate, w, r);
    rollWood[k].w = sinf(w) * wood[k][2]; rollWood[k].y1 = rollWood[k].y2 = 0;
    setMode(rollSteel[k].a1, rollSteel[k].a2, steel[k][0], steel[k][1], rate, w, r);
    rollSteel[k].w = sinf(w) * steel[k][2]; rollSteel[k].y1 = rollSteel[k].y2 = 0;
  }
}

void Synth::init(int sr) {
  rate = sr;
  for (int i = 0; i < 1024; i++) SINT[i] = sinf(i * (2.0f * (float)M_PI / 1024.0f));
  memset(v, 0, sizeof(v));
  qHead = qTail = 0;
  setTable(TV_PLYWOOD);
}

void Synth::post(uint8_t id, float amp, uint8_t param, uint16_t delayMs) {
  uint16_t h = qHead;
  uint16_t nh = (uint16_t)((h + 1) % SYNTH_QUEUE);
  if (nh == qTail) return;  // full: drop
  q[h].id = id; q[h].amp = amp; q[h].param = param; q[h].delayMs = delayMs;
  qHead = nh;
}

Synth::Voice *Synth::alloc() {
  Voice *best = nullptr;
  uint32_t oldest = 0;
  for (int i = 0; i < SYNTH_VOICES; i++) {
    if (!v[i].active) { best = &v[i]; break; }
    // steal the oldest foley voice before any note that is still sounding
    uint32_t score = v[i].age + (v[i].inst < I_COUNT ? 0 : 100000);
    if (score >= oldest) { oldest = score; best = &v[i]; }
  }
  memset(best, 0, sizeof(Voice));
  best->inst = I_COUNT;
  return best;
}

// a struck set of modes; the contact is a short smooth swell of low-passed noise (a knock),
// shorter and brighter for harder hits
void Synth::addModes(Voice &vc, const float (*md)[3], int n, float amp, float contactMs, float lpHz) {
  float ms = contactMs * (1.25f - 0.5f * fminf(amp, 1.0f));
  int bs = (int)(ms * 0.001f * rate);
  if (bs < 1) bs = 1;
  vc.burst = vc.burstN = (uint16_t)bs;
  vc.burstAmp = 1.6f / sqrtf((float)bs);
  vc.drvA = lpHz > 0 ? expf(-2.0f * (float)M_PI * lpHz / rate) : 0.0f;
  if (lpHz > 0) vc.burstAmp *= 1.0f + 2.2f * vc.drvA;
  vc.drvZ = 0;
  for (int i = 0; i < n && vc.nm < 4; i++) {
    float f = md[i][0] * (1.0f + noise() * 0.02f);
    if (f > rate * 0.45f) continue;
    Mode &m = vc.m[vc.nm];
    setMode(m.a1, m.a2, f, md[i][1], rate, m.w, m.r);
    m.y1 = m.y2 = 0;
    vc.excite[vc.nm] = md[i][2] * amp * sinf(m.w);
    vc.nm++;
  }
}

Synth::Voice *Synth::hit(const float (*md)[3], int n, float amp, float contactMs, float lpHz, uint32_t dly, float glide, uint8_t glideN) {
  Voice *vc = alloc();
  vc->active = true; vc->delay = dly; vc->glide = glide; vc->glideN = glideN;
  addModes(*vc, md, n, amp, contactMs, lpHz);
  return vc;
}

// the playfield panels and the cabinet box answering a hit. scale shifts the panel modes:
// hits on different parts of the table excite slightly different panels
void Synth::body(float amp, uint32_t dly, float scale) {
  if (amp < 0.03f) return;
  const float pg[4] = {1.0f, 0.7f, 0.5f, 0.35f};
  float md[4][3];
  for (int i = 0; i < 4; i++) { md[i][0] = table.panel[i][0] * scale; md[i][1] = table.panel[i][1]; md[i][2] = pg[i]; }
  hit(md, 4, amp * table.knock, 3.0f, 900, dly);
  // the enclosed air under the glass: only a solid hit moves it
  float box[1][3] = {{table.boxHz, table.boxT60, 1.0f}};
  if (amp > 0.15f) hit(box, 1, amp * amp * table.knock * 0.9f, 5.0f, 300, dly);
}

// steel ball on a hardwood rail: click, dense-wood knock, panels and box
void Synth::woodHit(float a, uint32_t d, float scale) {
  float lpHz = 1000.0f + 4000.0f * fminf(a, 1.0f);
  Voice *c = hit(MD_RAILCLICK, N(MD_RAILCLICK), a * 0.5f, 2.5f, lpHz, d);
  c->repLeft = 1; c->repInt = c->repT = 0.009f * rate; c->repIntMul = 1; c->repAmpMul = 0.28f;   // off the glass
  float k = table.knockHz * scale;
  float knock[3][3] = {{k, 0.026f, 0.70f}, {k * 1.58f, 0.020f, 0.40f}, {k * 2.31f, 0.015f, 0.20f}};
  hit(knock, 3, a * 0.8f, 1.0f, lpHz, d);
  body(powf(a, 1.3f), d, scale);
}

void Synth::note(float semi, float amp, uint32_t dly, uint32_t gate) {
  uint8_t in = table.inst < I_COUNT ? table.inst : (uint8_t)I_BELL;
  const InstDef &id = INST[in];
  float hz = 261.63f * powf(2.0f, (semi + table.key + 12 * id.oct) / 12.0f);
  if (in == I_GUITAR) while (hz < (float)rate / (SYNTH_KS - 3)) hz *= 2;
  if (hz > rate * 0.3f) return;
  float vel = fminf(1.0f, fmaxf(0.3f, amp * 3.5f));
  if (in == I_MARIMBA) {
    float md[3][3] = {{hz, id.p[2], 1.0f}, {hz * id.p[0], id.p[3], id.p[6]}, {hz * id.p[1], id.p[4], id.p[7]}};
    hit(md, 3, amp * id.gain, 1.6f, id.p[5] + 1500.0f * vel, dly);
    return;
  }
  Voice *vc = alloc();
  vc->active = true; vc->delay = dly; vc->inst = in;
  vc->vel = amp * id.gain;
  vc->inc = hz / rate;
  vc->gate = gate;
  vc->aInc = id.a > 0 ? 1.0f / (id.a * rate) : 1.0f;
  vc->dCoef = id.d > 0 ? expf(-6.9f / (id.d * rate)) : 1.0f;
  vc->sus = id.s;
  vc->rCoef = id.r > 0 ? expf(-6.9f / (id.r * rate)) : 0.0f;
  vc->pMul = 1; vc->pCoef = 0;
  switch (in) {
    case I_BELL:
      vc->dCoef = expf(-6.9f / (table.ring * id.p[0] * rate)); vc->sus = 0; vc->gate = 0xFFFFFF;
      vc->aInc = 1.0f / 60.0f;
      if (table.bellGain > 0 && hz * table.bellRatio < rate * 0.45f) {
        vc->bellAmp = table.bellGain;
        vc->bellDecay = expf(-1.0f / (table.bellDecay * rate));
        vc->bellInc = hz * table.bellRatio / rate;
      }
      break;
    case I_EPIANO:
      vc->aux = id.p[0] + id.p[1] * vel; vc->auxCoef = expf(-6.9f / (fmaxf(id.p[2], 0.01f) * rate));
      vc->amp[2] = hz * 7 < rate * 0.45f ? id.p[3] : 0.0f;   // tine bark
      vc->gate = gate + rate / 4;
      break;
    case I_GUITAR: {
      vc->ksL = (float)rate / hz - 0.5f;
      int li = (int)ceilf(vc->ksL) + 1;
      float z = 0, z2 = 0, bright = fminf(0.95f, id.p[0] + id.p[1] * vel);
      for (int i = 0; i < li && i < SYNTH_KS; i++) {
        z += (noise() - z) * bright;      // a soft nylon pluck: the excitation is already dull
        z2 += (z - z2) * bright;
        vc->ks[i] = z2 * 2.2f;
      }
      vc->ksW = (uint16_t)(li % SYNTH_KS);
      vc->lvl = 1;
      break;
    }
    case I_TONEWHEEL:
      for (int k = 0; k < 6; k++) vc->amp[k] = hz * TW_R[k] < 7000 ? id.p[k] : 0;
      vc->aux = hz * 3 < 7000 ? id.p[6] : 0; vc->auxCoef = expf(-6.9f / (fmaxf(id.p[7], 0.01f) * rate));   // percussion on the 3rd harmonic
      if (id.p[11] > 0) addModes(*vc, MD_KEYCLICK, N(MD_KEYCLICK), id.p[11], 0.3f, 0);
      break;
    case I_PIPE:
      for (int k = 0; k < 6; k++) vc->amp[k] = hz * (k == 2 ? id.p[10] : TW_R[k == 0 ? 0 : (k < 2 ? 1 : k)]) < 7000 ? id.p[k] : 0;
      vc->aux = 1.0f; vc->auxCoef = expf(-6.9f / (fmaxf(id.p[7], 0.01f) * rate));   // chiff
      vc->gate = gate + rate / 10;
      break;
    case I_ANALOG:
      vc->aux = 1.0f; vc->auxCoef = expf(-6.9f / (fmaxf(id.p[3], 0.01f) * rate));   // filter sweep down
      vc->pMul = id.p[4]; vc->pCoef = expf(-1.0f / (fmaxf(id.p[5], 0.001f) * rate));  // laser drop into the note
      break;
    case I_BRASS:
      vc->aux = 1.0f; vc->auxCoef = expf(-6.9f / (fmaxf(id.p[3], 0.01f) * rate));
      vc->pMul = id.p[4]; vc->pCoef = expf(-1.0f / (fmaxf(id.p[5], 0.001f) * rate));  // scoop up from a semitone below
      break;
  }
}

float Synth::toneSample(Voice &vc) {
  const float *P = INST[vc.inst].p;
  // envelope
  if (vc.stage == 0) { vc.env += vc.aInc; if (vc.env >= 1) { vc.env = 1; vc.stage = 1; } }
  else if (vc.stage == 1) vc.env = vc.sus + (vc.env - vc.sus) * vc.dCoef;
  else vc.env *= vc.rCoef;
  if (vc.gate) { vc.gate--; if (!vc.gate && vc.stage < 2) vc.stage = 2; }
  float y = 0;
  switch (vc.inst) {
    case I_BELL: {
      vc.ph[0] += vc.inc; if (vc.ph[0] >= 1) vc.ph[0] -= 1;
      y = wave[(int)(vc.ph[0] * 256.0f) & 255];
      if (vc.bellAmp > 0.0005f) {
        vc.bellPh += vc.bellInc; if (vc.bellPh >= 1) vc.bellPh -= 1;
        y += (vc.bellPh < 0.5f ? 4.0f * vc.bellPh - 1.0f : 3.0f - 4.0f * vc.bellPh) * vc.bellAmp;
        vc.bellAmp *= vc.bellDecay;
      }
      y *= vc.env;
      break;
    }
    case I_EPIANO: {
      vc.aux *= vc.auxCoef;
      vc.ph[0] += vc.inc; if (vc.ph[0] >= 1) vc.ph[0] -= 1;
      vc.ph[1] += vc.inc; if (vc.ph[1] >= 1) vc.ph[1] -= 1;
      vc.ph[2] += vc.inc * 7; if (vc.ph[2] >= 1) vc.ph[2] -= 1;
      vc.vibPh += P[4] / rate; if (vc.vibPh >= 1) vc.vibPh -= 1;
      float x = vc.ph[0] + vc.aux * sn(vc.ph[1]);
      y = (sn(x - floorf(x)) + vc.amp[2] * vc.aux * sn(vc.ph[2])) * vc.env * (1.0f + P[5] * sn(vc.vibPh));
      break;
    }
    case I_GUITAR: {
      float rp = (float)vc.ksW - vc.ksL;
      if (rp < 0) rp += SYNTH_KS;
      int i0 = (int)rp;
      float fr = rp - i0;
      int i1 = i0 + 1 >= SYNTH_KS ? 0 : i0 + 1;
      float o = vc.ks[i0] + (vc.ks[i1] - vc.ks[i0]) * fr;
      vc.ks[vc.ksW] = 0.5f * (o + vc.ksPrev) * P[2];
      vc.ksPrev = o;
      if (++vc.ksW >= SYNTH_KS) vc.ksW = 0;
      vc.lvl = fmaxf(fabsf(o), vc.lvl * 0.9995f);
      y = o;
      break;
    }
    case I_TONEWHEEL: {
      vc.vibPh += P[8] / rate; if (vc.vibPh >= 1) vc.vibPh -= 1;
      float vm = 1.0f + P[9] * sn(vc.vibPh);
      vc.aux *= vc.auxCoef;
      for (int k = 0; k < 6; k++) {
        vc.ph[k] += vc.inc * TW_R[k] * vm; if (vc.ph[k] >= 1) vc.ph[k] -= 1;
        float a = vc.amp[k] + (k == 4 ? vc.aux : 0);
        if (a > 0) y += a * sn(vc.ph[k]);
      }
      float am = vc.vibPh + 0.25f; if (am >= 1) am -= 1;
      y *= vc.env * (1.0f + P[10] * sn(am));
      break;
    }
    case I_PIPE: {
      vc.vibPh += P[8] / rate; if (vc.vibPh >= 1) vc.vibPh -= 1;
      vc.aux *= vc.auxCoef;
      static const float PR[6] = {0.5f, 1.0f, 1.0f, 2.0f, 3.0f, 4.0f};
      for (int k = 0; k < 6; k++) {
        vc.ph[k] += vc.inc * (k == 2 ? P[10] : PR[k]); if (vc.ph[k] >= 1) vc.ph[k] -= 1;
        if (vc.amp[k] > 0) y += vc.amp[k] * sn(vc.ph[k]) * (k >= 3 ? 1.0f + P[6] * vc.aux : 1.0f);
      }
      y *= vc.env * (1.0f + P[9] * sn(vc.vibPh));
      break;
    }
    case I_ANALOG:
    case I_BRASS: {
      bool an = vc.inst == I_ANALOG;
      vc.pMul = 1.0f + (vc.pMul - 1.0f) * vc.pCoef;
      vc.vibPh += (an ? P[9] : P[7]) / rate; if (vc.vibPh >= 1) vc.vibPh -= 1;
      float vd = fminf(1.0f, vc.age / (0.14f * rate)) * (an ? P[10] : P[8]);
      float f = vc.inc * vc.pMul * (1.0f + vd * sn(vc.vibPh));
      vc.ph[0] += f; if (vc.ph[0] >= 1) vc.ph[0] -= 1;
      vc.ph[1] += f * P[6]; if (vc.ph[1] >= 1) vc.ph[1] -= 1;
      vc.ph[2] += f * 0.5f; if (vc.ph[2] >= 1) vc.ph[2] -= 1;
      vc.aux *= vc.auxCoef;
      float osc, cut;
      if (an) {
        float pw = 0.5f + 0.2f * sn(vc.ph[3]);
        vc.ph[3] += 0.7f / rate; if (vc.ph[3] >= 1) vc.ph[3] -= 1;
        float d1 = f * P[6], t2 = vc.ph[1] + 1.0f - pw; if (t2 >= 1) t2 -= 1;
        float t3 = vc.ph[2] + 0.5f; if (t3 >= 1) t3 -= 1;
        osc = (2.0f * vc.ph[0] - 1.0f - blep(vc.ph[0], f))
            + P[7] * ((vc.ph[1] < pw ? 1.0f : -1.0f) + blep(vc.ph[1], d1) - blep(t2, d1))
            + P[8] * ((vc.ph[2] < 0.5f ? 1.0f : -1.0f) + blep(vc.ph[2], f * 0.5f) - blep(t3, f * 0.5f));
        cut = P[0] + P[1] * fminf(1.0f, vc.vel * 3.0f) * vc.aux;
      } else {
        osc = (2.0f * vc.ph[0] - 1.0f - blep(vc.ph[0], f)) + 0.8f * (2.0f * vc.ph[1] - 1.0f - blep(vc.ph[1], f * P[6]));
        float open = vc.stage == 0 ? vc.env : 0.55f + 0.45f * vc.aux;
        cut = P[0] + P[1] * fminf(1.0f, vc.vel * 3.0f) * open;
      }
      if ((vc.age & 15) == 0) vc.fcoef = 2.0f * sinf((float)M_PI * fminf(cut, rate * 0.18f) / rate);
      float qd = P[2];
      vc.lp += vc.fcoef * vc.bp;
      float hp = osc - vc.lp - qd * vc.bp;
      vc.bp += vc.fcoef * hp;
      y = (an ? vc.lp : 0.6f * vc.lp + P[9] * vc.bp) * 0.5f * vc.env;
      break;
    }
  }
  return y * vc.vel;
}

void Synth::jingle(int which, float amp, uint32_t dly) {
  const int8_t (*p)[2] = JSETS[table.style % 9].p[which];
  int last = 0, maxStep = 0;
  for (int i = 0; p[i][0] != 127; i++) { last = i; if (p[i][1] > maxStep) maxStep = p[i][1]; }
  uint32_t step = (uint32_t)table.tempoMs * rate / 1000;
  for (int i = 0; p[i][0] != 127; i++) {
    int nxt = -1;
    for (int j = i + 1; p[j][0] != 127; j++) if (p[j][1] > p[i][1]) { nxt = p[j][1]; break; }
    uint32_t gate = nxt >= 0 ? (uint32_t)((nxt - p[i][1]) * step * 0.92f) : step * 4;
    float a = amp * (i == last ? 1.15f : (p[i][1] == 0 ? 1.05f : 0.9f));
    note(p[i][0] + 12, a, dly + (uint32_t)p[i][1] * step, gate);
  }
  // rhythm section for the styles that have one
  for (int s = 0; s <= maxStep; s++) {
    uint32_t t = dly + (uint32_t)s * step;
    if (table.inst == I_MARIMBA && (s % 4) == 0) {        // log drum
      const float ld[2][3] = {{96, 0.22f, 1.0f}, {148, 0.12f, 0.4f}};
      if (INST[I_MARIMBA].p[8] > 0) hit(ld, 2, amp * INST[I_MARIMBA].p[8], 3.0f, 500, t, 0.997f, 30);
    } else if (table.inst == I_BRASS && ((s % 8) == 0 || (s % 8) == 3 || (s % 8) == 6)) {   // claves
      hit(MD_CLAVE, N(MD_CLAVE), amp * 0.5f, 0.3f, 0, t);
    }
  }
}

void Synth::start(const SndEvent &e) {
  float a = e.amp * (e.id >= S_JINGLE_SHORT && e.id <= S_JINGLE_START ? tune.sndJingle : tune.sndImpact);
  if (a <= 0.001f) return;
  uint32_t d = (uint32_t)e.delayMs * rate / 1000;
  uint32_t ms = (uint32_t)rate / 1000;
  float loc = e.param ? 0.88f + 0.24f * (e.param / 255.0f) : 1.0f;   // where on the table
  switch (e.id) {
    case S_WOOD: woodHit(a, d, loc); break;
    case S_RUBBER:
      hit(MD_RUBTHUP, N(MD_RUBTHUP), a, 3.5f, 900, d, 0.985f, 40);
      hit(MD_RUBSNAP, N(MD_RUBSNAP), a * a * 0.4f, 0.4f, 0, d);
      body(a * 0.5f, d, loc);
      break;
    case S_METAL: hit(MD_TINK, N(MD_TINK), a * 0.75f, 0.25f, 0, d); body(a * 0.25f, d, 1.12f); break;
    case S_CLACK:
      if (table.style == 1) hit(MD_PHENOLIC, N(MD_PHENOLIC), a, 0.2f, 0, d);
      else hit(MD_STEELCLICK, N(MD_STEELCLICK), a * 0.8f, 0.2f, 0, d);
      break;
    case S_CUSHION: hit(MD_CUSHION, N(MD_CUSHION), a, 5.0f, 500, d); break;
    case S_FLIP_HIT: {
      float lp = 1000.0f + 4000.0f * fminf(a, 1.0f);
      hit(MD_FLIPCRACK, N(MD_FLIPCRACK), a, 3.0f, lp, d, 0.855f, 10);
      hit(MD_FLIPSNAP, N(MD_FLIPSNAP), a * a * 0.8f, 0.4f, 0, d);
      hit(MD_BALLPING, N(MD_BALLPING), a * a * 0.5f, 0.15f, 0, d);
      body(a * 0.45f, d + 5 * ms);
      break;
    }
    case S_FLIP_UP:
      hit(MD_SOLENOID, N(MD_SOLENOID), a, 4.0f, 600, d);
      hit(MD_COILSTOP, N(MD_COILSTOP), a * 0.6f, 0.4f, 0, d + 5 * ms);
      body(a * 0.6f, d);
      break;
    case S_FLIP_DN:
      hit(MD_RETURN, N(MD_RETURN), a * 0.6f, 0.5f, 0, d + 45 * ms);
      hit(MD_RETTHUMP, N(MD_RETTHUMP), a * 0.3f, 3.0f, 500, d + 45 * ms);
      break;
    case S_SLING:
      hit(MD_TWANG, N(MD_TWANG), a, 2.0f, 2500, d, 0.975f, 30);
      hit(MD_SLINGSNAP, N(MD_SLINGSNAP), a * 0.5f, 0.3f, 0, d);
      hit(MD_SLINGCOIL, N(MD_SLINGCOIL), a * 0.7f, 4.0f, 600, d + 2 * ms);
      hit(MD_ARMCLACK, N(MD_ARMCLACK), a * 0.6f, 0.5f, 0, d + 4 * ms);
      hit(MD_SPRINGCLK, N(MD_SPRINGCLK), a * 0.15f, 0.2f, 0, d + 40 * ms);
      body(a * 0.6f, d);
      break;
    case S_POP: {
      hit(MD_SKIRT, N(MD_SKIRT), a * 0.6f, 0.4f, 0, d);
      hit(MD_POPSLAM, N(MD_POPSLAM), a, 4.0f, 700, d + 2 * ms, 0.947f, 20);
      body(a * 0.8f, d + 2 * ms);
      Voice *r = hit(MD_CAPRATTLE, N(MD_CAPRATTLE), a * 0.35f, 0.3f, 0, d + 10 * ms);
      r->repLeft = 5; r->repInt = r->repT = 0.006f * rate; r->repIntMul = 1.15f; r->repAmpMul = 0.65f; r->repJit = 0.3f;
      break;
    }
    case S_KICKOUT:
      hit(MD_COIL, N(MD_COIL), a * 0.9f, 6.0f, 400, d);
      hit(MD_SAUCER, N(MD_SAUCER), a * 0.6f, 0.4f, 0, d);
      body(a * 0.6f, d);
      break;
    case S_TARGET: hit(MD_PLASTIC, N(MD_PLASTIC), a, 0.6f, 3500, d); body(a * 0.5f, d, loc); break;
    case S_DROP:
      hit(MD_DROPCLK, N(MD_DROPCLK), a, 0.5f, 0, d);
      hit(MD_DROPTHK, N(MD_DROPTHK), a * 0.6f, 4.0f, 600, d + 35 * ms);
      hit(MD_WIRE, N(MD_WIRE), a * 0.2f, 0.2f, 0, d + 70 * ms);
      break;
    case S_ROLLOVER: hit(MD_SWITCH, N(MD_SWITCH), a * 0.7f, 0.2f, 0, d); break;
    case S_SPIN: {
      Voice *vc = hit(MD_FLAP, N(MD_FLAP), a * 0.6f, 0.2f, 0, d);
      vc->repLeft = (uint8_t)(e.param ? (e.param > 12 ? 12 : e.param) : 6);
      vc->repInt = vc->repT = 0.028f * rate; vc->repIntMul = 1.12f; vc->repAmpMul = 0.88f;
      break;
    }
    case S_GATE: {
      Voice *vc = hit(MD_WIRE, N(MD_WIRE), a * 0.6f, 0.2f, 0, d);
      vc->repLeft = 1; vc->repInt = vc->repT = 0.018f * rate; vc->repIntMul = 1; vc->repAmpMul = 0.6f;
      break;
    }
    case S_WIRE_IN:
      hit(MD_WIRECLANK, N(MD_WIRECLANK), a * 0.5f, 0.3f, 0, d);
      hit(MD_RAILCLICK, N(MD_RAILCLICK), a * 0.5f, 0.3f, 0, d);
      break;
    case S_POCKET: {
      hit(MD_CUPTHK, N(MD_CUPTHK), a, 3.0f, 1200, d);
      if (table.style == 1) {
        Voice *g = hit(MD_GULLY, N(MD_GULLY), a * 0.5f, 1.0f, 2500, d + 120 * ms);
        g->repLeft = 7; g->repInt = g->repT = 0.045f * rate; g->repIntMul = 1.05f; g->repAmpMul = 0.8f;
      } else {
        Voice *c = hit(MD_CUP, N(MD_CUP), a * 0.6f, 0.6f, 4500, d + 25 * ms);
        c->repLeft = 5; c->repInt = c->repT = 0.055f * rate; c->repIntMul = 0.72f; c->repAmpMul = 0.62f;
      }
      break;
    }
    case S_DRAIN: {
      hit(MD_DUMP, N(MD_DUMP), a, 4.0f, 600, d);
      Voice *t = hit(MD_TROUGH, N(MD_TROUGH), a * 0.55f, 0.8f, 3000, d + 60 * ms);
      t->repLeft = 9; t->repInt = t->repT = 0.038f * rate; t->repIntMul = 1.07f; t->repAmpMul = 0.88f;
      hit(MD_STACK, N(MD_STACK), a * 0.6f, 0.3f, 0, d + 520 * ms);
      break;
    }
    case S_PLUNGER_PULL: {
      Voice *vc = hit(MD_CREAK, N(MD_CREAK), a * 0.5f, 0.5f, 0, d);
      vc->repLeft = 3; vc->repInt = vc->repT = 0.07f * rate; vc->repIntMul = 1; vc->repAmpMul = 0.8f;
      break;
    }
    case S_LAUNCH: {
      hit(MD_SPRING, N(MD_SPRING), a * 0.7f, 1.0f, 3500, d);
      hit(MD_THUMP, N(MD_THUMP), a * 0.7f, 5.0f, 500, d);
      Voice *r = hit(MD_LANETICK, N(MD_LANETICK), a * 0.35f, 0.4f, 5000, d + 30 * ms);
      r->repLeft = 5; r->repInt = r->repT = 0.03f * rate; r->repIntMul = 1.15f; r->repAmpMul = 0.7f;
      break;
    }
    case S_KNOCKER:
      hit(MD_KNOCKER, N(MD_KNOCKER), a, 6.0f, 300, d);
      hit(MD_CRACK, N(MD_CRACK), a * 0.8f, 1.0f, 0, d);
      break;
    case S_NUDGE: {
      hit(MD_CABINET, N(MD_CABINET), a, 10.0f, 250, d);
      Voice *l = hit(MD_LEGS, N(MD_LEGS), a * 0.4f, 0.3f, 0, d + 15 * ms);
      l->repLeft = 2; l->repInt = l->repT = 0.025f * rate; l->repIntMul = 1.2f; l->repAmpMul = 0.6f;
      break;
    }
    case S_TILT: hit(MD_BUZZ, N(MD_BUZZ), a * 0.5f, 30.0f, 0, d); break;
    case S_UI_MOVE: hit(MD_UITICK, N(MD_UITICK), a * 0.3f, 0.3f, 0, d); break;
    case S_UI_OK: {
      const float m1[2][3] = {{784, 0.25f, 1.0f}, {3080, 0.06f, 0.3f}};
      const float m2[2][3] = {{1175, 0.30f, 1.0f}, {4620, 0.06f, 0.3f}};
      hit(m1, 2, a * 0.35f, 1.5f, 2500, d);
      hit(m2, 2, a * 0.4f, 1.5f, 2500, d + 60 * ms);
      break;
    }
    case S_JINGLE_START: jingle(0, 0.26f * a, d); break;
    case S_JINGLE_SHORT: jingle(1, 0.26f * a, d); break;
    case S_JINGLE_AWARD: jingle(2, 0.26f * a, d); break;
    case S_JINGLE_BIG: jingle(3, 0.28f * a, d); break;
    case S_JINGLE_OVER: jingle(4, 0.26f * a, d); break;
    default: break;
  }
}

void Synth::render(int16_t *out, int n) {
  while (qTail != qHead) {
    SndEvent e = q[qTail];
    qTail = (uint16_t)((qTail + 1) % SYNTH_QUEUE);
    start(e);
  }
  // ---- rolling: micro-impacts whose rate and level follow the speed, ringing the table's
  // wood (or a wireform's steel), through a low-pass that opens as the ball speeds up ----
  float cue = rollCue, oth = rollOther;
  uint8_t surf = rollSurf;
  bool steel = surf != 0;
  float spd = fminf(cue / 1600.0f, 1.3f);
  float tAmp = cue > 25 ? powf(spd, 1.1f) * (steel ? 0.30f : 0.55f) : 0;
  float tAmp2 = oth > 20 ? powf(fminf(oth / 1600.0f, 1.3f), 1.1f) * 0.35f : 0;
  float pWood = steel ? 0 : (40.0f + cue * tune.sndRollRate) / rate;     // grain contacts per sample
  float pOther = (oth * 0.4f) / rate;
  float lpc = 1.0f - expf(-2.0f * (float)M_PI * ((steel ? 1500.0f : 300.0f) + cue * (steel ? 3.0f : 2.2f)) / rate);
  float weldSpacing = surf == 2 ? tune.sndWireSpacing : tune.sndWireSpacing * 2.0f;               // px between cross-wires / lane seams
  float rotInc = cue / (2.0f * (float)M_PI * 6.3f) / rate;
  float ra = rollAmp, ra2 = rollAmp2;
  float dA = (tAmp - ra) / n, dA2 = (tAmp2 - ra2) / n;
  bool landing = ra < 0.004f && tAmp > 0.03f;                  // the ball sets down / starts rolling

  for (int i = 0; i < n; i++) {
    float s = 0;
    for (int k = 0; k < SYNTH_VOICES; k++) {
      Voice &vc = v[k];
      if (!vc.active) continue;
      if (vc.delay) { vc.delay--; continue; }
      if (vc.repLeft) {   // re-strike on schedule
        vc.repT -= 1.0f;
        if (vc.repT <= 0) {
          vc.burst = vc.burstN; vc.burstAmp *= vc.repAmpMul;
          vc.repInt *= vc.repIntMul; vc.repT = vc.repInt * (1.0f + vc.repJit * noise());
          vc.repLeft--;
        }
      }
      float vs = 0;
      if (vc.nm) {
        float drive = 0;
        if (vc.burst) {
          float u = 1.0f - (float)vc.burst / vc.burstN;
          float env = 4.0f * u * (1.0f - u) + 0.15f;
          float x = noise() * vc.burstAmp * env;
          vc.drvZ = x + (vc.drvZ - x) * vc.drvA;
          drive = vc.drvZ;
          vc.burst--;
        }
        if (vc.glideN && (vc.age & 15) == 0) {
          for (int m = 0; m < vc.nm; m++) { vc.m[m].w *= vc.glide; vc.m[m].a1 = 2.0f * vc.m[m].r * cosf(vc.m[m].w); }
          vc.glideN--;
        }
        for (int m = 0; m < vc.nm; m++) {
          Mode &md = vc.m[m];
          float y = md.a1 * md.y1 - md.a2 * md.y2 + drive * vc.excite[m];
          md.y2 = md.y1; md.y1 = y;
          vs += y;
        }
      }
      if (vc.inst < I_COUNT) vs += toneSample(vc);
      s += vs;
      vc.age++;
      if ((vc.age & 255) == 0 && !vc.repLeft && !vc.burst) {
        float en = 0;
        for (int m = 0; m < vc.nm; m++) en += fabsf(vc.m[m].y1) + fabsf(vc.m[m].y2);
        if (vc.inst < I_COUNT) {
          if (vc.inst == I_GUITAR) en += vc.lvl * vc.vel;
          else if (vc.gate || (vc.stage < 2 && vc.sus > 0)) en += 1;
          else en += vc.env * vc.vel;
        }
        if (en < 0.0008f) vc.active = false;
      }
    }
    // ---- rolling ----
    ra += dA; ra2 += dA2;
    if (ra > 0.0005f || ra2 > 0.0005f || landing) {
      rollPh += rotInc;
      if (rollPh >= 1) rollPh -= 1;
      float am = 1.0f + 0.3f * (rollPh < 0.5f ? 4.0f * rollPh - 1.0f : 3.0f - 4.0f * rollPh);
      float gw = 0, gs = 0;
      if (landing) { if (steel) gs = tAmp * 1.5f; else gw = tAmp * 1.5f; landing = false; }
      if (!steel && ra > 0.001f && rnd01() < pWood) { float r = rnd01(); gw += ra * (0.3f + 0.7f * r * r) * am; }
      if (ra2 > 0.001f && rnd01() < pOther) { float r = rnd01(); gw += ra2 * (0.3f + 0.7f * r * r); }
      float fr = 0;
      if (steel && ra > 0.001f) {
        weldT -= 1.0f;
        if (weldT <= 0) {   // a cross-wire or seam: one click per rail
          weldT = rate * weldSpacing / fmaxf(cue, 60.0f) * (1.0f + 0.15f * noise());
          gs += ra * (0.7f + 0.3f * rnd01());
          rail2T = 4 + (int)(rnd01() * 12); rail2 = ra * 0.55f;
        }
        if (rail2T > 0 && --rail2T == 0) gs += rail2;
        fr = noise() * ra * 0.03f * am;   // steel on steel: a faint whir, rung through the wire's modes
      }
      float x = 0;
      for (int k = 0; k < 5; k++) {
        Mode &mw = rollWood[k];
        float y = mw.a1 * mw.y1 - mw.a2 * mw.y2 + gw * mw.w * tune.sndRollWood;
        mw.y2 = mw.y1; mw.y1 = y; x += y;
        Mode &mst = rollSteel[k];
        float ys = mst.a1 * mst.y1 - mst.a2 * mst.y2 + (gs + fr) * mst.w * tune.sndRollSteel;
        mst.y2 = mst.y1; mst.y1 = ys; x += ys;
      }
      rollLp += (x - rollLp) * lpc;
      s += rollLp;
    }

    // DC block + soft clip
    float y = s - dcZ;
    dcZ += y * 0.0015f;
    y *= master * 2.0f;
    y = y / (1.0f + fabsf(y));
    if (muted) y = 0;
    int vi = (int)(y * 32000.0f);
    out[i] = (int16_t)(vi > 32767 ? 32767 : (vi < -32768 ? -32768 : vi));
  }
  rollAmp = tAmp; rollAmp2 = tAmp2;
}
