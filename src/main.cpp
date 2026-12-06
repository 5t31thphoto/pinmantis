// ============================================================
//  PINMANTIS — M5Stack Core2 · Basalt Softworks
//  Device layer: landscape 320x240 (A/B/C below the screen), physics+input on core 0 at
//  600 Hz, rendering on core 1 in 40-row strips with DMA,
//  synthesized audio streamed to the speaker, haptics on the
//  vibration motor, IMU shake = nudge.
// ============================================================
#include <M5Unified.h>
#include <Preferences.h>
#include <SD.h>
#include <SPI.h>
#include <esp_heap_caps.h>
#include "engine/app.h"
#include "engine/plat.h"
#include "engine/tuning.h"
#include "engine/bossart.h"

// IMU -> "downhill" in screen space (x right, y down the screen), in g, for the display at
// rotation 1 (normal landscape). This is the mapping BasaltSoftworks' Mantis Synapse uses
// for its tilt gravity on the Core2 (verified on hardware): downhill x = -accel.y,
// downhill y = +accel.x. The upside-down screen setting (rotation 3) negates both.
#define IMU_SCREEN_X(ax, ay) (-(ay))
#define IMU_SCREEN_Y(ax, ay) (ax)
static volatile bool screenFlipped = false;

static App app;
static FrameRenderer renderer;
static FrameSnap snap;
static SemaphoreHandle_t simLock;
static uint16_t *stripBuf[2];
static const int STRIP_H = 40;
static volatile int8_t pendingRotation = -1;
static Preferences prefs;

namespace plat {
uint32_t ms() { return millis(); }
void motor(uint8_t level) { M5.Power.setVibration(level); }
void *bigAlloc(size_t b) {
  void *p = heap_caps_malloc(b, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!p) p = malloc(b);
  if (p) memset(p, 0, b);
  return p;
}
bool loadImage(const char *name, const uint8_t *jpg, uint32_t len, uint16_t *dst, int w, int h) {
  (void)name;
  if (!dst) return false;
  M5Canvas c;
  c.setPsram(true);
  c.setColorDepth(16);
  if (!c.createSprite(w, h)) return false;
  c.drawJpg(jpg, len, 0, 0);
  // 16-bit sprites hold byte-swapped RGB565; the engine works in native order
  const uint16_t *src = (const uint16_t *)c.getBuffer();
  for (int i = 0; i < w * h; i++) dst[i] = __builtin_bswap16(src[i]);
  c.deleteSprite();
  return true;
}
bool loadBlob(const char *key, void *buf, size_t len) {
  prefs.begin("pinmantis", true);
  size_t n = prefs.getBytesLength(key) == len ? prefs.getBytes(key, buf, len) : 0;
  prefs.end();
  return n == len;
}
void saveBlob(const char *key, const void *buf, size_t len) {
  prefs.begin("pinmantis", false);
  prefs.putBytes(key, buf, len);
  prefs.end();
}
void setVolume(uint8_t v) { M5.Speaker.setVolume(v); }
void setScreenFlip(bool f) { pendingRotation = f ? 3 : 1; screenFlipped = f; }
}  // namespace plat

// ---------------- physics + input (core 0) ----------------
// The Core2's FT6336 touch controller tracks two fingers, but when one of two fingers lifts,
// the library's point list can keep reporting the lifted one, so a released flipper stayed up
// until both were let go. Read the controller's own registers instead: each point carries an
// event flag (0 down, 1 lift, 2 contact, 3 none), so a lifted finger is dropped the moment it
// lifts and each flipper button is independent of the other.
static bool readTouchRaw(RawInput &in) {
  uint8_t b[13];
  if (!M5.In_I2C.readRegister(0x38, 0x02, b, sizeof(b), 400000)) return false;
  int np = b[0] & 0x0F;
  if (np > 2) np = 0;   // 0x0F = no valid data
  for (int p = 0; p < np; p++) {
    const uint8_t *r = b + 1 + p * 6;
    int ev = r[0] >> 6;
    if (ev == 1 || ev == 3) continue;          // lifting / no contact
    int x = ((r[0] & 0x0F) << 8) | r[1];
    int y = ((r[2] & 0x0F) << 8) | r[3];
    if (x < 0 || x >= SCR_W || y < 0 || y >= 280) continue;
    if (screenFlipped) { x = SCR_W - 1 - x; if (y < SCR_H) y = SCR_H - 1 - y; }
    if (y >= SCR_H) {                          // the button strip under the screen
      if (x < SCR_W / 3) in.btnA = true; else if (x < 2 * SCR_W / 3) in.btnB = true; else in.btnC = true;
      continue;
    }
    if (in.n >= 2) continue;
    in.t[in.n].x = (int16_t)x;
    in.t[in.n].y = (int16_t)y;
    in.t[in.n].down = true;
    in.n++;
  }
  return true;
}

static void readInput(RawInput &in) {
  M5.update();
  in = RawInput();
  if (!readTouchRaw(in)) {
    in = RawInput();
    int n = M5.Touch.getCount();
    for (int i = 0; i < n && in.n < 2; i++) {
      auto d = M5.Touch.getDetail(i);
      if (!d.isPressed()) continue;
      if (d.x < 0 || d.x >= SCR_W || d.y < 0 || d.y >= SCR_H) continue;  // virtual button strip
      in.t[in.n].x = (int16_t)d.x;
      in.t[in.n].y = (int16_t)d.y;
      in.t[in.n].down = true;
      in.n++;
    }
    in.btnA = M5.BtnA.isPressed();
    in.btnB = M5.BtnB.isPressed();
    in.btnC = M5.BtnC.isPressed();
  }
  if (M5.Imu.isEnabled()) {
    M5.Imu.update();
    auto d = M5.Imu.getImuData();
    float ax = d.accel.x, ay = d.accel.y;
    float sx = IMU_SCREEN_X(ax, ay), sy = IMU_SCREEN_Y(ax, ay);
    if (screenFlipped) { sx = -sx; sy = -sy; }
    in.accelValid = true;
    in.ax = sx;
    in.ay = sy;
    in.az = d.accel.z;
  }
}

static void simTask(void *) {
  const float DT = 1.0f / 600.0f;
  uint32_t last = micros(), lastIn = 0;
  float acc = 0;
  RawInput in;
  for (;;) {
    uint32_t now = micros();
    if (now - lastIn >= 4000) {
      readInput(in);
      lastIn = now;
      xSemaphoreTake(simLock, portMAX_DELAY);
      app.input(in);
      xSemaphoreGive(simLock);
    }
    acc += (now - last) * 1e-6f;
    last = now;
    if (acc > 0.05f) acc = 0.05f;   // never spiral after a stall
    if (acc >= DT) {
      xSemaphoreTake(simLock, portMAX_DELAY);
      while (acc >= DT) { app.step(DT); acc -= DT; }
      xSemaphoreGive(simLock);
    }
    vTaskDelay(1);
  }
}

// ---------------- audio (core 0, lower priority) ----------------
// Audio runs on core 1 above the renderer: table loads and physics live on core 0, so
// the stream never starves while a table is being decoded or a course is generated.
static void audioTask(void *) {
  static int16_t buf[3][256];
  int k = 0;
  for (;;) {
    while (M5.Speaker.isPlaying(0) > 1) vTaskDelay(1);
    app.synth.render(buf[k], 256);
    M5.Speaker.playRaw(buf[k], 256, SYNTH_RATE, false, 1, 0, false);
    k = (k + 1) % 3;
  }
}

// ---------------- tuning from the SD card ----------------
// /pinmantis/tuning.json (exported by the tuning studio) overrides any handle it names.
// On first boot with a card the game writes /pinmantis/tuning_defaults.json: every handle and
// its built-in value, a starting point for editing by hand or loading into the studio.
static int g_tuneApplied = -1;
static void loadTuning() {
  if (!SD.begin(GPIO_NUM_4, SPI, 25000000)) return;
  if (!SD.exists("/pinmantis")) SD.mkdir("/pinmantis");
  if (!SD.exists("/pinmantis/tuning_defaults.json")) {
    const int MAX = 40000;
    char *buf = (char *)malloc(MAX);
    if (buf) {
      int n = tuneWriteJson(buf, MAX);
      File f = SD.open("/pinmantis/tuning_defaults.json", FILE_WRITE);
      if (f) { f.write((const uint8_t *)buf, n); f.close(); }
      free(buf);
    }
  }
  File f = SD.open("/pinmantis/tuning.json", FILE_READ);
  if (f) {
    size_t n = f.size();
    char *buf = (char *)malloc(n + 1);
    if (buf) {
      f.read((uint8_t *)buf, n);
      buf[n] = 0;
      g_tuneApplied = tuneApplyJson(buf, (int)n);
      free(buf);
    }
    f.close();
  }
  // drop-in boss art: /pinmantis/art/boss1.pmi .. boss4.pmi (tools/art/make_boss_art.py --sd)
  for (int i = 0; i < BOSS_COUNT; i++) {
    char path[40];
    snprintf(path, sizeof(path), "/pinmantis/art/boss%d.pmi", i + 1);
    File a = SD.open(path, FILE_READ);
    if (!a) continue;
    size_t n = a.size();
    uint8_t *buf = (uint8_t *)malloc(n);
    if (buf) {
      a.read(buf, n);
      bossArtLoad(i, buf, n);
      free(buf);
    }
    a.close();
  }
  SD.end();
}

void setup() {
  auto cfg = M5.config();
  cfg.internal_imu = true;
  cfg.internal_mic = false;
  cfg.internal_spk = true;
  M5.begin(cfg);
  M5.Display.setRotation(1);
  M5.Display.fillScreen(TFT_BLACK);
  M5.Speaker.begin();
  M5.Speaker.setVolume(180);
  if (M5.Imu.isEnabled()) {   // stored calibration, then let the filter settle
    M5.Imu.loadOffsetFromNVS();
    for (int i = 0; i < 15; i++) { M5.Imu.update(); delay(4); }
  }

  loadTuning();   // before anything reads a handle
  if (g_tuneApplied >= 0) {
    M5.Display.setTextColor(TFT_GREEN, TFT_BLACK);
    M5.Display.setCursor(8, 8);
    M5.Display.printf("tuning.json: %d settings", g_tuneApplied);
    delay(900);
  }

  stripBuf[0] = (uint16_t *)heap_caps_malloc(SCR_W * STRIP_H * 2, MALLOC_CAP_DMA | MALLOC_CAP_8BIT);
  stripBuf[1] = (uint16_t *)heap_caps_malloc(SCR_W * STRIP_H * 2, MALLOC_CAP_DMA | MALLOC_CAP_8BIT);

  simLock = xSemaphoreCreateMutex();
  app.init();
  if (pendingRotation >= 0) { M5.Display.setRotation(pendingRotation); pendingRotation = -1; }

  xTaskCreatePinnedToCore(simTask, "sim", 10240, nullptr, 5, nullptr, 0);
  xTaskCreatePinnedToCore(audioTask, "audio", 4096, nullptr, 3, nullptr, 1);
}

void loop() {
  static uint32_t lastUs = micros();
  uint32_t nowUs = micros();
  float dt = (nowUs - lastUs) * 1e-6f;
  lastUs = nowUs;
  if (pendingRotation >= 0) { M5.Display.setRotation(pendingRotation); pendingRotation = -1; }

  xSemaphoreTake(simLock, portMAX_DELAY);
  app.snapshot(snap);
  xSemaphoreGive(simLock);

  renderer.begin(snap, app, dt);
  M5.Display.startWrite();
  for (int i = 0; i < SCR_H / STRIP_H; i++) {
    uint16_t *b = stripBuf[i & 1];
    Surface sf = {b, i * STRIP_H, STRIP_H};
    renderer.strip(sf, snap, app);
    for (int k = 0; k < SCR_W * STRIP_H; k++) b[k] = __builtin_bswap16(b[k]);
    M5.Display.waitDMA();
    M5.Display.pushImageDMA(0, i * STRIP_H, SCR_W, STRIP_H, (const lgfx::swap565_t *)b);
  }
  M5.Display.waitDMA();
  M5.Display.endWrite();
}
