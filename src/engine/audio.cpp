#if defined(ARDUINO)
#pragma GCC optimize("O2")
#endif
#include "audio.h"
#include <math.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

// mode tables: {Hz, T60 seconds, gain}
// A steel ball in a wooden cabinet: short, low, dull. Every hit carries the cabinet's
// body thump; the bright partials are brief clicks, never ringing tones.
static const float MD_BODY[][3]    = {{96, 0.055f, 0.75f}, {182, 0.04f, 0.38f}};
static const float MD_CLACK[][3]   = {{2350, 0.018f, 0.45f}, {3900, 0.012f, 0.25f}, {1300, 0.014f, 0.15f}};   // phenolic pool balls
static const float MD_CUSHION[][3] = {{132, 0.06f, 0.75f}, {330, 0.035f, 0.32f}};
static const float MD_WOOD[][3]    = {{410, 0.035f, 0.5f}, {960, 0.022f, 0.26f}};
static const float MD_METAL[][3]   = {{1250, 0.045f, 0.22f}, {2300, 0.03f, 0.12f}};
static const float MD_RUBBER[][3]  = {{150, 0.032f, 0.6f}, {400, 0.02f, 0.22f}};
static const float MD_COIL[][3]    = {{68, 0.085f, 1.0f}, {134, 0.055f, 0.5f}, {610, 0.02f, 0.14f}};
static const float MD_CLACKPL[][3] = {{900, 0.016f, 0.26f}, {1900, 0.01f, 0.12f}};
static const float MD_SNAP[][3]    = {{1700, 0.012f, 0.2f}};
static const float MD_THUD[][3]    = {{150, 0.06f, 0.65f}, {360, 0.035f, 0.28f}};
static const float MD_DRAIN[][3]   = {{80, 0.12f, 0.85f}, {170, 0.07f, 0.4f}};
static const float MD_SPRING[][3]  = {{620, 0.12f, 0.2f}, {1650, 0.07f, 0.09f}};
static const float MD_GATE[][3]    = {{1800, 0.02f, 0.16f}, {2900, 0.012f, 0.08f}};
static const float MD_KNOCK[][3]   = {{55, 0.22f, 1.0f}, {300, 0.12f, 0.3f}, {900, 0.05f, 0.1f}};
static const float MD_BOX[][3]     = {{52, 0.14f, 0.9f}, {120, 0.08f, 0.4f}};
static const float MD_BUZZ[][3]    = {{110, 0.5f, 0.5f}, {220, 0.45f, 0.35f}, {330, 0.4f, 0.25f}, {440, 0.35f, 0.15f}};

// semitone table offset from A4 handled in jingle()
static const uint8_t JG_SHORT[] = {76, 79, 84};
static const uint8_t JG_AWARD[] = {72, 76, 79, 84, 79, 84, 88};
static const uint8_t JG_BIG[] = {60, 64, 67, 72, 76, 79, 84, 0, 84, 88, 91, 96};
static const uint8_t JG_OVER[] = {72, 67, 64, 60, 55, 52, 48};
static const uint8_t JG_START[] = {67, 72, 76, 79, 0, 76, 79, 84};

void Synth::setTable(const TableVoice &tv) {
  table = tv;
  float norm = 0;
  for (int k = 0; k < 4; k++) norm += tv.harm[k];
  if (norm < 1e-3f) norm = 1;
  for (int i = 0; i < 256; i++) {
    float ph = i * (2.0f * (float)M_PI / 256.0f), s = 0;
    for (int k = 0; k < 4; k++) if (tv.harm[k] > 0) s += sinf(ph * (k + 1)) * tv.harm[k];
    wave[i] = s / norm;
  }
}

void Synth::init(int sr) {
  rate = sr;
  setTable(TV_PLYWOOD);
  memset(v, 0, sizeof(v));
  qHead = qTail = 0;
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
    if (!v[i].active) { memset(&v[i], 0, sizeof(Voice)); return &v[i]; }
    if (v[i].age >= oldest) { oldest = v[i].age; best = &v[i]; }
  }
  memset(best, 0, sizeof(Voice));
  return best;
}

// Impacts are driven by a short burst of contact noise rather than a single click: a real
// hit is a brief scuff of two surfaces, and a resonator rung by noise sounds like a knock, a
// thump or a clack. Rung by an impulse it sounds like a tuned bell (the "wind chime" problem).
// Harder hits make shorter, brighter contacts.
void Synth::addModes(Voice &vc, const float (*md)[3], int n, float amp, float contactMs, float lpHz) {
  float ms = contactMs * (1.25f - 0.5f * fminf(amp, 1.0f));
  int bs = (int)(ms * 0.001f * rate);
  if (bs < 1) bs = 1;
  vc.burst = vc.burstN = (uint16_t)bs;
  vc.burstAmp = 1.6f / sqrtf((float)bs);
  // a low-passed contact is a soft knock, not a crack; the filter also needs a little gain back
  vc.drvA = lpHz > 0 ? expf(-2.0f * (float)M_PI * lpHz / rate) : 0.0f;
  if (lpHz > 0) vc.burstAmp *= 1.0f + 2.2f * vc.drvA;
  vc.drvZ = 0;
  for (int i = 0; i < n && vc.nm < 4; i++) {
    float det = 1.0f + noise() * 0.025f;
    float f = md[i][0] * det;
    if (f > rate * 0.45f) continue;
    float w = 2.0f * (float)M_PI * f / rate;
    float r = expf(-6.9f / (md[i][1] * rate));
    Mode &m = vc.m[vc.nm];
    m.a1 = 2.0f * r * cosf(w);
    m.a2 = r * r;
    m.y1 = m.y2 = 0;
    vc.excite[vc.nm] = md[i][2] * amp * sinf(w) * 1.0f;
    vc.nm++;
  }
}

void Synth::addNoise(Voice &vc, float amp, float ms, float lpHz, bool highpass) {
  vc.noiseAmp = amp;
  vc.noiseDecay = expf(-1.0f / (ms * 0.001f * rate));
  float x = expf(-2.0f * (float)M_PI * lpHz / rate);
  vc.lpA = x;
  vc.hp = highpass ? 1.0f : 0.0f;
}

void Synth::addTone(Voice &vc, float hz, float amp, float decayS, uint32_t delaySamples) {
  vc.toneAmp = amp;
  vc.toneDecay = expf(-1.0f / (decayS * rate));
  vc.toneInc = hz / rate;
  vc.toneInc2 = hz * 2.0f / rate;
  vc.delay = delaySamples;
}

void Synth::jingle(const uint8_t *notes, int n, int stepMs, float amp) {
  for (int i = 0; i < n; i++) {
    if (!notes[i]) continue;
    float hz = 440.0f * powf(2.0f, (notes[i] + table.key - 69) / 12.0f);
    Voice *vc = alloc();
    vc->active = true;
    vc->gain = 1;
    addTone(*vc, hz, amp, table.ring, (uint32_t)(i * stepMs * rate / 1000));
    if (table.bellGain > 0 && hz * table.bellRatio < rate * 0.45f) {
      vc->bellAmp = amp * table.bellGain;
      vc->bellDecay = expf(-1.0f / (table.bellDecay * rate));
      vc->bellInc = hz * table.bellRatio / rate;
    }
  }
}

// A ball hitting something on the table: a soft, low-passed knock, the table's own damped
// thump right behind it, and a faint, very short colour from the material it hit.
void Synth::impact(float a, const float (*md)[3], int n, float colour, float lpHz, uint32_t dly) {
  Voice *vc = alloc();
  vc->active = true; vc->gain = 1; vc->delay = dly;
  float body[3][3];
  for (int i = 0; i < 3; i++) for (int k = 0; k < 3; k++) body[i][k] = table.body[i][k];
  addModes(*vc, body, 3, a * 0.9f, 3.5f, table.knockHz);
  // the knock itself: the same soft contact, heard directly
  addNoise(*vc, a * table.knock * 0.5f, 2.2f, table.knockHz * 1.3f, false);
  if (n > 0 && colour > 0.01f && a > 0.12f) {
    Voice *vm = alloc();
    vm->active = true; vm->gain = 1; vm->delay = dly;
    addModes(*vm, md, n, a * colour, 2.0f, lpHz);
  }
}

void Synth::start(const SndEvent &e) {
  float a = e.amp;
  if (a <= 0.001f) return;
  uint32_t dly = (uint32_t)e.delayMs * rate / 1000;
  float contact = 1.0f;   // ms of contact noise for the next mk()
  float lp = 2400;        // low-pass on that contact: shared foley is solid, never splashy
  auto mk = [&](const float (*md)[3], int n, float amp, float nAmp, float nMs, float nHz, bool hp, uint32_t extraDelay) {
    Voice *vc = alloc();
    vc->active = true;
    vc->gain = 1;
    vc->delay = dly + extraDelay;
    addModes(*vc, md, n, amp, contact, lp);
    if (nAmp > 0) addNoise(*vc, nAmp * amp, nMs, nHz, hp);
  };
#define N(arr) (int)(sizeof(arr) / sizeof(arr[0]))
  switch (e.id) {
    case S_CLACK: contact = 0.5f; lp = 4200; mk(MD_CLACK, N(MD_CLACK), a, 0.3f, 1.6f, 5000, true, 0); break;
    case S_CUSHION: impact(a * 0.8f, MD_CUSHION, N(MD_CUSHION), 0.6f, 500, dly); break;
    case S_WOOD: impact(a, MD_WOOD, N(MD_WOOD), 0.35f, 900, dly); break;
    case S_METAL: impact(a * 0.85f, MD_METAL, N(MD_METAL), 0.25f, 2600, dly); break;
    case S_RUBBER: impact(a * 0.85f, MD_RUBBER, N(MD_RUBBER), 0.5f, 600, dly); break;
    case S_SLING:
      contact = 2.0f;
      mk(MD_COIL, N(MD_COIL), 0.8f * a, 0.5f, 11.0f, 700, false, 0);
      mk(MD_RUBBER, N(MD_RUBBER), a, 0.3f, 3.0f, 1100, false, 0);
      mk(MD_SNAP, N(MD_SNAP), a, 0.25f, 1.5f, 4000, true, 0);
      break;
    case S_FLIP_UP:
      contact = 5.0f;
      mk(MD_COIL, N(MD_COIL), a, 0.6f, 9.0f, 450, false, 0);
      mk(MD_CLACKPL, N(MD_CLACKPL), a, 0.3f, 1.5f, 3500, true, rate * 6 / 1000);
      break;
    case S_FLIP_DN:
      contact = 3.0f;
      mk(MD_COIL, N(MD_COIL), 0.38f * a, 0.25f, 8.0f, 500, false, 0);
      mk(MD_CLACKPL, N(MD_CLACKPL), 0.5f * a, 0.1f, 2.0f, 4000, true, 0);
      break;
    case S_FLIP_HIT: impact(a * 0.8f, MD_RUBBER, N(MD_RUBBER), 0.45f, 600, dly); break;
    case S_POCKET:
      contact = 3.0f;
      mk(MD_THUD, N(MD_THUD), a, 0.5f, 9.0f, 1100, false, 0);
      mk(MD_CLACK, N(MD_CLACK), 0.32f * a, 0.15f, 2.0f, 6000, true, rate * 38 / 1000);
      mk(MD_CLACK, N(MD_CLACK), 0.18f * a, 0.1f, 2.0f, 6000, true, rate * 74 / 1000);
      {  // the ball rolling away down the gully
        Voice *vc = alloc();
        vc->active = true; vc->gain = 1; vc->delay = dly + rate * 95 / 1000;
        addNoise(*vc, 0.55f * a, 340.0f, 260.0f, false);
      }
      break;
    case S_DRAIN:
      contact = 6.0f;
      mk(MD_DRAIN, N(MD_DRAIN), a, 0.6f, 14.0f, 500, false, 0);
      {
        Voice *vc = alloc();
        vc->active = true; vc->gain = 1; vc->delay = dly + rate * 60 / 1000;
        addNoise(*vc, 0.6f * a, 520.0f, 200.0f, false);
      }
      break;
    case S_PLUNGER_PULL: mk(MD_SPRING, N(MD_SPRING), 0.25f * a, 0.0f, 1, 1000, false, 0); break;
    case S_LAUNCH:
      contact = 1.5f;
      mk(MD_SPRING, N(MD_SPRING), a, 0.2f, 3.0f, 4000, true, 0);
      mk(MD_THUD, N(MD_THUD), 0.6f * a, 0.4f, 6.0f, 900, false, 0);
      break;
    case S_GATE: contact = 0.3f; mk(MD_GATE, N(MD_GATE), a, 0.15f, 1.2f, 4000, true, 0); break;
    case S_KNOCKER: contact = 4.0f; mk(MD_KNOCK, N(MD_KNOCK), a, 0.6f, 15.0f, 800, false, 0); break;
    case S_NUDGE: contact = 6.0f; mk(MD_BOX, N(MD_BOX), a, 0.6f, 20.0f, 400, false, 0); break;
    case S_TILT: mk(MD_BUZZ, N(MD_BUZZ), a * 0.5f, 0.0f, 1, 100, false, 0); break;
    case S_UI_MOVE: { Voice *vc = alloc(); vc->active = true; vc->gain = 1; vc->delay = dly; addTone(*vc, 1320, 0.18f * a, 0.04f, dly); } break;
    case S_UI_OK: jingle(JG_SHORT, N(JG_SHORT), 45, 0.22f * a); break;
    case S_JINGLE_SHORT: jingle(JG_SHORT, N(JG_SHORT), 70, 0.26f * a); break;
    case S_JINGLE_AWARD: jingle(JG_AWARD, N(JG_AWARD), 75, 0.26f * a); break;
    case S_JINGLE_BIG: jingle(JG_BIG, N(JG_BIG), 85, 0.28f * a); break;
    case S_JINGLE_OVER: jingle(JG_OVER, N(JG_OVER), 150, 0.26f * a); break;
    case S_JINGLE_START: jingle(JG_START, N(JG_START), 95, 0.26f * a); break;
    default: break;
  }
#undef N
}

void Synth::render(int16_t *out, int n) {
  while (qTail != qHead) {
    SndEvent e = q[qTail];
    qTail = (uint16_t)((qTail + 1) % SYNTH_QUEUE);
    start(e);
  }
  // rolling targets
  float cue = rollCue, oth = rollOther;
  float tAmp = cue > 30 ? powf(fminf(cue / 1600.0f, 1.3f), 1.25f) * (rollSurf ? 0.16f : 0.085f) : 0;
  float tAmp2 = oth > 20 ? powf(fminf(oth / 1600.0f, 1.3f), 1.2f) * 0.05f : 0;
  float fc = (rollSurf ? 260.0f : 150.0f) + cue * (rollSurf ? 0.35f : 0.12f);
  float f = 2.0f * sinf((float)M_PI * fminf(fc, 3000.0f) / rate);
  float qd = rollSurf ? 0.9f : 1.3f;
  float ra = rollAmp, ra2 = rollAmp2;
  float dA = (tAmp - ra) / n, dA2 = (tAmp2 - ra2) / n;

  for (int i = 0; i < n; i++) {
    float s = 0;
    for (int k = 0; k < SYNTH_VOICES; k++) {
      Voice &vc = v[k];
      if (!vc.active) continue;
      if (vc.delay) { vc.delay--; continue; }
      float vs = 0;
      float drive = 0;
      if (vc.burst) {
        // a smooth swell and release of contact (parabola), not a sharp edge
        float u = 1.0f - (float)vc.burst / vc.burstN;
        float env = 4.0f * u * (1.0f - u) + 0.15f;
        float x = noise() * vc.burstAmp * env;
        vc.drvZ = x + (vc.drvZ - x) * vc.drvA;
        drive = vc.drvZ;
        vc.burst--;
      }
      for (int m = 0; m < vc.nm; m++) {
        Mode &md = vc.m[m];
        float y = md.a1 * md.y1 - md.a2 * md.y2 + drive * vc.excite[m];
        md.y2 = md.y1; md.y1 = y;
        vs += y;
      }
      if (vc.noiseAmp > 0.0005f) {
        float x = noise() * vc.noiseAmp;
        vc.noiseAmp *= vc.noiseDecay;
        vc.lpZ = x + (vc.lpZ - x) * vc.lpA;
        float o = vc.lpZ;
        if (vc.hp > 0) { o = x - vc.lpZ; }
        vs += o;
      }
      if (vc.toneAmp > 0.0005f) {
        vc.tonePh += vc.toneInc;
        if (vc.tonePh >= 1) vc.tonePh -= 1;
        float env = vc.age < 80 ? vc.age / 80.0f : 1.0f;
        vs += wave[(int)(vc.tonePh * 256.0f) & 255] * vc.toneAmp * env;
        vc.toneAmp *= vc.toneDecay;
        if (vc.bellAmp > 0.0005f) {   // the bar's / bell's off-pitch partial: what makes it a chime
          vc.bellPh += vc.bellInc;
          if (vc.bellPh >= 1) vc.bellPh -= 1;
          float bp = vc.bellPh < 0.5f ? 4.0f * vc.bellPh - 1.0f : 3.0f - 4.0f * vc.bellPh;   // cheap triangle
          vs += bp * vc.bellAmp * env;
          vc.bellAmp *= vc.bellDecay;
        }
      }
      vs *= vc.gain;
      s += vs;
      vc.age++;
      if ((vc.age & 255) == 0) {
        float e = fabsf(vc.toneAmp) + vc.noiseAmp;
        for (int m = 0; m < vc.nm; m++) e += fabsf(vc.m[m].y1) + fabsf(vc.m[m].y2);
        if (e < 0.0008f) vc.active = false;
      }
    }
    // rolling: band-passed noise (state-variable filter) + low rumble
    ra += dA; ra2 += dA2;
    float x = noise();
    bpLow += f * bpBand;
    float high = x - bpLow - qd * bpBand;
    bpBand += f * high;
    rumble += (x - rumble) * 0.02f;
    s += bpBand * ra * 1.6f + rumble * ra * 2.2f + bpBand * ra2;

    // DC block + soft clip
    float y = s - dcZ;
    dcZ += y * 0.0015f;
    y *= master * 2.0f;
    y = y / (1.0f + fabsf(y));          // smooth saturation, never hard-clips
    if (muted) y = 0;
    int vi = (int)(y * 32000.0f);
    out[i] = (int16_t)(vi > 32767 ? 32767 : (vi < -32768 ? -32768 : vi));
  }
  rollAmp = tAmp; rollAmp2 = tAmp2;
}
