#pragma once
// PINMANTIS sound synthesis.
// Foley: every hit is struck resonators. A short contact (brighter for harder hits) rings damped
// modes tuned to what was hit, the playfield/cabinet panels and the box answer it, and modes
// can sweep in pitch (rubber, coil slams) or re-strike on a schedule (rattles, trough knocks).
// Rolling: a stream of micro-impacts, rate and level following the ball's speed, ringing the
// table's wooden modes (or a wireform's steel modes) through a speed-driven low-pass.
// Music: each table plays its own composed jingles on its own instrument engine (electric
// piano, nylon guitar, tonewheel organ, analog synth, brass section, marimba, pipe organ, or
// slot-machine bells for the casino table only).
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
  S_WIRE_IN,    // ball drops onto a wireform ramp
  S_COUNT
};

struct SndEvent { uint8_t id; uint8_t param; uint16_t delayMs; float amp; };

// the instrument a table's jingles are played on
enum InstId : uint8_t { I_BELL = 0, I_EPIANO, I_GUITAR, I_TONEWHEEL, I_ANALOG, I_BRASS, I_MARIMBA, I_PIPE, I_COUNT };

// What a table sounds like: its playfield/cabinet panels and box (what answers every hit), its
// wood knock, its instrument and key, and which composed jingle set it plays at what tempo.
struct TableVoice {
  float panel[4][2];  // playfield + cabinet wall modes {Hz, T60 s}
  float boxHz, boxT60;   // enclosed air cavity thump
  float knockHz;      // dense-wood knock of a rail hit (lowest of its 3 modes)
  float knock;        // how loud the cabinet answers
  float harm[4];      // bell instrument only: amplitudes of harmonics 1..4
  float bellRatio, bellGain, bellDecay;   // bell instrument only: its off-pitch partial
  float ring;         // bell instrument only: note decay (s)
  int8_t key;         // transpose, semitones
  uint8_t style;      // jingle set (see audio.cpp)
  uint16_t tempoMs;   // one step of its jingles
  uint8_t inst;       // InstId
};
// table voices
static const TableVoice TV_PLYWOOD  = {{{125, 0.060f}, {195, 0.050f}, {285, 0.040f}, {390, 0.035f}},  88, 0.080f, 720, 0.60f, {1.0f, 0.10f, 0.03f, 0.0f}, 2.76f, 0.35f, 0.25f, 0.70f, 0, 0, 95, I_BELL};       // maple ply under glass
static const TableVoice TV_SLATE    = {{{100, 0.050f}, {160, 0.040f}, {232, 0.032f}, {330, 0.025f}},  72, 0.070f, 600, 0.55f, {0}, 0, 0, 0.1f, 0.5f, -3, 1, 125, I_EPIANO};                          // slate bed under felt
static const TableVoice TV_ARCADE   = {{{142, 0.045f}, {222, 0.038f}, {320, 0.030f}, {455, 0.025f}}, 100, 0.060f, 850, 0.55f, {0}, 0, 0, 0.1f, 0.5f, 0, 2, 70, I_ANALOG};                            // MDF arcade cabinet
static const TableVoice TV_GREEN    = {{{112, 0.035f}, {176, 0.028f}, {255, 0.022f}, {350, 0.018f}},  80, 0.060f, 560, 0.45f, {0}, 0, 0, 0.1f, 0.5f, -2, 3, 150, I_GUITAR};                          // carpet over board
static const TableVoice TV_LANE     = {{{118, 0.090f}, {188, 0.075f}, {276, 0.060f}, {400, 0.045f}},  84, 0.100f, 780, 0.65f, {0}, 0, 0, 0.1f, 0.5f, 2, 4, 100, I_TONEWHEEL};                       // hollow maple lane
static const TableVoice TV_CASINO   = {{{108, 0.055f}, {172, 0.045f}, {252, 0.036f}, {350, 0.030f}},  78, 0.075f, 680, 0.50f, {1.0f, 0.45f, 0.25f, 0.15f}, 4.20f, 0.30f, 0.30f, 0.45f, 0, 5, 60, I_BELL};   // felt card table: slot-machine bells
static const TableVoice TV_CARDROOM = {{{104, 0.055f}, {168, 0.045f}, {246, 0.036f}, {342, 0.030f}},  76, 0.075f, 660, 0.50f, {0}, 0, 0, 0.1f, 0.5f, 0, 6, 105, I_BRASS};                          // blackjack felt
static const TableVoice TV_STONE    = {{{ 92, 0.040f}, {150, 0.030f}, {214, 0.024f}, {300, 0.018f}},  64, 0.090f, 520, 0.65f, {0}, 0, 0, 0.1f, 0.5f, -3, 7, 95, I_MARIMBA};                         // carved stone
static const TableVoice TV_TOWER    = {{{115, 0.070f}, {182, 0.060f}, {270, 0.050f}, {382, 0.040f}},  82, 0.090f, 700, 0.60f, {0}, 0, 0, 0.1f, 0.5f, 5, 8, 125, I_PIPE};                            // oak and brass

#define SYNTH_VOICES 24
#define SYNTH_RATE 16000   // plenty for thuds and clacks, and cheap enough to stream while a table loads
#define SYNTH_QUEUE 64
#define SYNTH_KS 160       // plucked-string delay line (lowest note 100 Hz)

class Synth {
 public:
  void init(int sampleRate);
  // thread-safe for one producer (physics/game thread) and one consumer (audio)
  void post(uint8_t id, float amp, uint8_t param = 0, uint16_t delayMs = 0);
  // continuous rolling: speed px/s; surface 0 = playfield, 1 = steel shooter lane, 2 = wireform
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
    // ---- struck modes ----
    Mode m[4];
    uint8_t nm;
    float excite[4];     // drive gain per mode
    float glide;         // multiplier on every mode's pitch, per 16 samples
    uint8_t glideN;      // glide steps left
    uint16_t burst, burstN;   // contact still driving the modes (samples left / total)
    float burstAmp, drvA, drvZ;
    uint8_t repLeft;     // re-strikes still to come (rattles, trough knocks)
    float repT, repInt, repIntMul, repAmpMul, repJit;
    // ---- musical note ----
    uint8_t inst, stage;     // instrument (I_COUNT = none); envelope stage 0 attack 1 hold 2 release
    float vel, env, aInc, dCoef, sus, rCoef;
    uint32_t gate;
    float inc, ph[6], amp[6];
    float aux, auxCoef;      // FM index / organ percussion / pipe chiff / filter envelope
    float pMul, pCoef;       // pitch scoop
    float vibPh, lp, bp, fcoef;
    float lvl;               // running output level (plucked string end detection)
    float bellAmp, bellDecay, bellPh, bellInc;
    float ks[SYNTH_KS];      // plucked string
    float ksL, ksPrev;
    uint16_t ksW;
  };
  void start(const SndEvent &e);
  Voice *alloc();
  Voice *hit(const float (*md)[3], int n, float amp, float contactMs, float lpHz, uint32_t dly, float glide = 1.0f, uint8_t glideN = 0);
  void body(float amp, uint32_t dly, float scale = 1.0f);
  void woodHit(float a, uint32_t d, float scale);
  void addModes(Voice &v, const float (*md)[3], int n, float amp, float contactMs, float lpHz);
  void note(float semi, float amp, uint32_t dly, uint32_t gate);
  void jingle(int which, float amp, uint32_t dly);
  float toneSample(Voice &v);

  int rate = SYNTH_RATE;
  TableVoice table = TV_PLYWOOD;
  float wave[256];     // one cycle of the bell instrument
  Voice v[SYNTH_VOICES];
  SndEvent q[SYNTH_QUEUE];
  volatile uint16_t qHead = 0, qTail = 0;
  uint32_t rng = 0x1234567;
  float noise() { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return (int32_t)rng * (1.0f / 2147483648.0f); }
  float rnd01() { return noise() * 0.5f + 0.5f; }
  // rolling
  volatile float rollCue = 0, rollOther = 0;
  volatile uint8_t rollSurf = 0;
  float rollAmp = 0, rollAmp2 = 0, rollPh = 0, rollLp = 0, weldT = 0, rail2 = 0;
  int rail2T = 0;
  Mode rollWood[5], rollSteel[5];   // resonators the rolling contact rings (w holds drive gain)
  float dcZ = 0;
};
