#pragma once
// PINMANTIS physical sound synthesis.
// Impacts are modal: an exciter (click + filtered noise burst) rings a small
// bank of damped resonators tuned to the material (phenolic pool balls,
// felt-over-rubber cushions, lacquered wood, steel wire, solenoid plungers).
// Rolling is continuous filtered noise driven by ball speed and surface.
#include <stdint.h>

enum SndId : uint8_t {
  S_CLACK = 0, S_CUSHION, S_WOOD, S_METAL, S_RUBBER, S_SLING,
  S_FLIP_UP, S_FLIP_DN, S_FLIP_HIT, S_POCKET, S_DRAIN, S_PLUNGER_PULL, S_LAUNCH,
  S_GATE, S_KNOCKER, S_NUDGE, S_TILT, S_UI_MOVE, S_UI_OK,
  S_JINGLE_SHORT, S_JINGLE_AWARD, S_JINGLE_BIG, S_JINGLE_OVER, S_JINGLE_START,
  S_COUNT
};

struct SndEvent { uint8_t id; uint8_t param; uint16_t delayMs; float amp; };

// What the table itself sounds like when the ball hits something on it: the cabinet's body
// modes (a dead, thuddy box: maple ply, veneer, plexiglass) and how bright the contact knock is.
// Each table sets its own; the foley (coils, plunger, knocker, drain, clacks) is shared.
struct TableVoice {
  float body[3][3];   // {Hz, T60 s, gain}
  float knockHz;      // low-pass on the contact noise: lower = duller knock
  float knock;        // level of the contact knock relative to the thump
  // the table's chime unit / bells / bleeps: harmonic recipe, one inharmonic partial
  // (bars and bells ring at non-integer ratios), how long a note rings, and its key
  float harm[4];      // amplitudes of harmonics 1..4
  float bellRatio, bellGain, bellDecay;   // extra partial: ratio to the note, level, its ring (s)
  float ring;         // note decay (s)
  int8_t key;         // transpose, semitones
};
// table voices
static const TableVoice TV_PLYWOOD   = {{{108, 0.045f, 0.80f}, {226, 0.030f, 0.42f}, {520, 0.016f, 0.14f}}, 1300, 0.35f, {1.0f, 0.10f, 0.03f, 0.0f}, 2.76f, 0.35f, 0.25f, 0.70f, 0};  // maple ply, veneer, plexi
static const TableVoice TV_SLATE     = {{{ 82, 0.040f, 0.85f}, {171, 0.026f, 0.40f}, {390, 0.012f, 0.10f}},  850, 0.25f, {1.0f, 0.25f, 0.06f, 0.02f}, 0.0f, 0.0f, 0.1f, 0.30f, -5};  // slate under felt: heavy, dead
static const TableVoice TV_LANE      = {{{ 96, 0.070f, 0.80f}, {205, 0.050f, 0.45f}, {610, 0.022f, 0.18f}}, 1700, 0.40f, {1.0f, 0.05f, 0.02f, 0.0f}, 2.40f, 0.55f, 0.35f, 0.55f, 2};  // hollow maple lane: a longer bonk
static const TableVoice TV_ARCADE    = {{{132, 0.040f, 0.70f}, {300, 0.028f, 0.40f}, {780, 0.014f, 0.16f}}, 1600, 0.40f, {1.0f, 0.0f, 0.33f, 0.0f}, 0.0f, 0.0f, 0.1f, 0.12f, 7};  // MDF arcade cab, plastic inserts
static const TableVoice TV_STONE     = {{{ 70, 0.034f, 0.90f}, {150, 0.020f, 0.40f}, {340, 0.010f, 0.10f}},  800, 0.22f, {1.0f, 0.0f, 0.0f, 0.18f}, 3.93f, 0.25f, 0.05f, 0.22f, -3};  // carved stone: thud, nothing rings
static const TableVoice TV_TOWER     = {{{100, 0.050f, 0.80f}, {245, 0.036f, 0.40f}, {930, 0.030f, 0.10f}}, 1400, 0.32f, {1.0f, 0.0f, 0.12f, 0.0f}, 5.40f, 0.30f, 0.60f, 0.90f, 5};  // oak floor, a faint brass tick
static const TableVoice TV_CASINO    = {{{ 94, 0.040f, 0.85f}, {198, 0.026f, 0.40f}, {450, 0.012f, 0.10f}}, 1000, 0.28f, {1.0f, 0.45f, 0.25f, 0.15f}, 4.20f, 0.30f, 0.30f, 0.45f, 0};  // padded felt card table
static const TableVoice TV_GREEN     = {{{ 88, 0.030f, 0.85f}, {180, 0.018f, 0.35f}, {400, 0.010f, 0.08f}},  700, 0.20f, {1.0f, 0.0f, 0.04f, 0.0f}, 4.00f, 0.20f, 0.40f, 0.60f, -2};  // carpet over board

#define SYNTH_VOICES 14
#define SYNTH_RATE 16000   // plenty for thuds and clacks, and cheap enough to stream while a table loads
#define SYNTH_QUEUE 64

class Synth {
 public:
  void init(int sampleRate);
  // thread-safe for one producer (physics/game thread) and one consumer (audio)
  void post(uint8_t id, float amp, uint8_t param = 0, uint16_t delayMs = 0);
  // continuous rolling: speed px/s, surface 0 = felt, 1 = wood/metal lane
  void setRoll(float cueSpeed, float otherSpeed, uint8_t surface) {
    rollCue = cueSpeed; rollOther = otherSpeed; rollSurf = surface;
  }
  void render(int16_t *out, int n);
  void setTable(const TableVoice &tv);
  float master = 0.85f;
  volatile bool muted = false;

 private:
  struct Mode { float a1, a2, y1, y2; };
  struct Voice {
    bool active;
    uint32_t delay;      // samples before start
    uint32_t age;
    Mode m[4];
    uint8_t nm;
    float excite[4];     // impulse per mode (applied at start)
    float noiseAmp, noiseDecay, lpA, lpZ, hp, hpZ;
    float toneAmp, toneDecay, tonePh, toneInc, toneInc2;  // musical voice
    float bellAmp, bellDecay, bellPh, bellInc;            // its inharmonic partial
    float gain;
    uint16_t burst, burstN;   // contact noise still driving the resonators (samples left / total)
    float burstAmp;
    float drvA, drvZ;         // one-pole low-pass on the contact noise (softens the attack)
  };
  void start(const SndEvent &e);
  Voice *alloc();
  void addModes(Voice &v, const float (*md)[3], int n, float amp, float contactMs = 1.0f, float lpHz = 0);
  void impact(float a, const float (*md)[3], int n, float colour, float lpHz, uint32_t dly);
  void addNoise(Voice &v, float amp, float ms, float lpHz, bool highpass);
  void addTone(Voice &v, float hz, float amp, float decayS, uint32_t delaySamples);
  void jingle(const uint8_t *notes, int n, int stepMs, float amp);

  int rate = SYNTH_RATE;
  TableVoice table = TV_PLYWOOD;
  float wave[256];     // one cycle of the jingle tone (fundamental + soft harmonics)
  Voice v[SYNTH_VOICES];
  SndEvent q[SYNTH_QUEUE];
  volatile uint16_t qHead = 0, qTail = 0;
  uint32_t rng = 0x1234567;
  float noise() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return (int32_t)rng * (1.0f / 2147483648.0f); }
  // rolling state
  volatile float rollCue = 0, rollOther = 0;
  volatile uint8_t rollSurf = 0;
  float rollAmp = 0, rollAmp2 = 0, bpLow = 0, bpBand = 0, rumble = 0;
  float dcZ = 0;
};
