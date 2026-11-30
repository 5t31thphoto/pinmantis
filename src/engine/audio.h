#pragma once
// PINMANTIS sound synthesis.
// Every sound is built from struck resonators: a short contact (low-passed so it is a knock,
// not a crack) rings a few damped modes tuned to what was hit. Modes can glide in pitch (the
// "thup" of rubber, the "thoomp" of a pop bumper) and a voice can re-strike itself on a
// schedule (a ball rattling in a cup, knocking down a trough, ticking along a wire).
// Rolling is a deep rumble plus real contact grains, never hiss.
// Each table has its own cabinet body, chime instrument and composed jingles.
#include <stdint.h>

enum SndId : uint8_t {
  S_CLACK = 0, S_CUSHION, S_WOOD, S_METAL, S_RUBBER, S_SLING,
  S_FLIP_UP, S_FLIP_DN, S_FLIP_HIT, S_POCKET, S_DRAIN, S_PLUNGER_PULL, S_LAUNCH,
  S_GATE, S_KNOCKER, S_NUDGE, S_TILT, S_UI_MOVE, S_UI_OK,
  S_JINGLE_SHORT, S_JINGLE_AWARD, S_JINGLE_BIG, S_JINGLE_OVER, S_JINGLE_START,
  S_POP,        // pop bumper
  S_KICKOUT,    // scoop / saucer kicks the ball out
  S_TARGET,     // standup target
  S_DROP,       // drop target falls
  S_ROLLOVER,   // rollover switch
  S_SPIN,       // spinner (param = turns)
  S_COUNT
};

struct SndEvent { uint8_t id; uint8_t param; uint16_t delayMs; float amp; };

// What a table sounds like: its cabinet body (what answers every hit), how bright a contact
// knock is, its chime instrument (harmonics + one off-pitch partial, how long a note rings),
// its key, and which composed jingle set it plays at what tempo.
struct TableVoice {
  float body[3][3];   // {Hz, T60 s, gain}
  float knockHz;      // low-pass on the contact: lower = duller knock
  float knock;        // body level under impacts
  float harm[4];      // chime instrument: amplitudes of harmonics 1..4
  float bellRatio, bellGain, bellDecay;   // its off-pitch partial: ratio, level, ring (s)
  float ring;         // note decay (s)
  int8_t key;         // transpose, semitones
  uint8_t style;      // jingle set (see audio.cpp)
  uint16_t tempoMs;   // one step of its jingles
};
// table voices
static const TableVoice TV_PLYWOOD  = {{{108, 0.045f, 0.80f}, {226, 0.030f, 0.42f}, {520, 0.016f, 0.14f}}, 1300, 0.55f, {1.0f, 0.10f, 0.03f, 0.0f}, 2.76f, 0.35f, 0.25f, 0.70f, 0, 0, 95};   // maple ply under plexi; EM chime bars
static const TableVoice TV_SLATE    = {{{ 82, 0.040f, 0.85f}, {171, 0.026f, 0.40f}, {390, 0.012f, 0.10f}},  850, 0.45f, {1.0f, 0.35f, 0.10f, 0.05f}, 7.00f, 0.15f, 0.05f, 0.55f, -3, 1, 120};  // slate under felt; electric piano, lounge jazz
static const TableVoice TV_ARCADE   = {{{132, 0.040f, 0.70f}, {300, 0.028f, 0.40f}, {780, 0.014f, 0.16f}}, 1600, 0.50f, {1.0f, 0.0f, 0.33f, 0.0f}, 0.0f, 0.0f, 0.1f, 0.09f, 7, 2, 55};       // MDF arcade cab; square-wave bleeps
static const TableVoice TV_GREEN    = {{{ 88, 0.030f, 0.85f}, {180, 0.018f, 0.35f}, {400, 0.010f, 0.08f}},  700, 0.40f, {1.0f, 0.0f, 0.04f, 0.0f}, 4.00f, 0.20f, 0.40f, 0.90f, -2, 3, 150};   // carpet over board; vibraphone
static const TableVoice TV_LANE     = {{{ 96, 0.070f, 0.80f}, {205, 0.050f, 0.45f}, {610, 0.022f, 0.18f}}, 1700, 0.60f, {1.0f, 0.05f, 0.02f, 0.0f}, 2.40f, 0.55f, 0.35f, 0.55f, 2, 4, 90};    // hollow maple lane; alley ding bell
static const TableVoice TV_CASINO   = {{{ 94, 0.040f, 0.85f}, {198, 0.026f, 0.40f}, {450, 0.012f, 0.10f}}, 1000, 0.45f, {1.0f, 0.45f, 0.25f, 0.15f}, 4.20f, 0.30f, 0.30f, 0.45f, 0, 5, 60};  // felt card table; slot-machine bells
static const TableVoice TV_CARDROOM = {{{ 90, 0.045f, 0.85f}, {190, 0.030f, 0.40f}, {480, 0.014f, 0.12f}}, 1100, 0.45f, {1.0f, 0.0f, 0.06f, 0.0f}, 2.62f, 0.60f, 0.90f, 1.10f, 0, 6, 105};  // blackjack felt; brass call bell, cha-cha
static const TableVoice TV_STONE    = {{{ 70, 0.034f, 0.90f}, {150, 0.020f, 0.40f}, {340, 0.010f, 0.10f}},  800, 0.55f, {1.0f, 0.0f, 0.0f, 0.18f}, 3.93f, 0.25f, 0.05f, 0.22f, -3, 7, 95};   // carved stone; marimba and log drum
static const TableVoice TV_TOWER    = {{{100, 0.050f, 0.80f}, {245, 0.036f, 0.40f}, {930, 0.030f, 0.10f}}, 1400, 0.50f, {1.0f, 0.0f, 0.12f, 0.0f}, 5.40f, 0.30f, 0.60f, 0.90f, 5, 8, 120};  // oak and brass; celesta

#define SYNTH_VOICES 18
#define SYNTH_RATE 16000   // plenty for thuds and clacks, and cheap enough to stream while a table loads
#define SYNTH_QUEUE 64

class Synth {
 public:
  void init(int sampleRate);
  // thread-safe for one producer (physics/game thread) and one consumer (audio)
  void post(uint8_t id, float amp, uint8_t param = 0, uint16_t delayMs = 0);
  // continuous rolling: speed px/s; surface 0 = playfield, 1 = metal lane, 2 = wire/plastic ramp
  void setRoll(float cueSpeed, float otherSpeed, uint8_t surface) {
    rollCue = cueSpeed; rollOther = otherSpeed; rollSurf = surface;
  }
  void render(int16_t *out, int n);
  void setTable(const TableVoice &tv);
  float master = 0.85f;
  volatile bool muted = false;

 private:
  struct Mode { float a1, a2, y1, y2, w, r; };
  struct Voice {
    bool active;
    uint32_t delay;      // samples before start
    uint32_t age;
    Mode m[4];
    uint8_t nm;
    float excite[4];     // drive gain per mode
    float glide;         // multiplier on every mode's pitch, per 16 samples (1 = steady)
    uint16_t burst, burstN;   // contact still driving the modes (samples left / total)
    float burstAmp, drvA, drvZ;
    uint8_t repLeft;     // re-strikes still to come (rattles, trough knocks)
    float repT, repInt, repIntMul, repAmpMul;
    float toneAmp, toneDecay, tonePh, toneInc;   // musical note
    float bellAmp, bellDecay, bellPh, bellInc;   // its off-pitch partial
    float gain;
  };
  struct JN { int8_t semi; uint8_t step; };
  void start(const SndEvent &e);
  Voice *alloc();
  Voice *hit(const float (*md)[3], int n, float amp, float contactMs, float lpHz, uint32_t dly, float glide = 1.0f);
  void body(float amp, uint32_t dly);
  void addModes(Voice &v, const float (*md)[3], int n, float amp, float contactMs, float lpHz);
  void note(float semiFromRoot, float amp, uint32_t dly, float ringScale = 1.0f);
  void jingle(int which, float amp, uint32_t dly);

  int rate = SYNTH_RATE;
  TableVoice table = TV_PLYWOOD;
  float wave[256];     // one cycle of the table's chime instrument
  Voice v[SYNTH_VOICES];
  SndEvent q[SYNTH_QUEUE];
  volatile uint16_t qHead = 0, qTail = 0;
  uint32_t rng = 0x1234567;
  float noise() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return (int32_t)rng * (1.0f / 2147483648.0f); }
  // rolling
  volatile float rollCue = 0, rollOther = 0;
  volatile uint8_t rollSurf = 0;
  float rollAmp = 0, rollAmp2 = 0, rl1 = 0, rl2 = 0, rl3 = 0, rollPh = 0, grainT = 0;
  Mode grainBody[2], grainMetal[2];   // resonators the rolling grains strike (w holds the drive gain)
  float dcZ = 0;
};
