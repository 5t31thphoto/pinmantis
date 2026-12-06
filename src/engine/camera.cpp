#include "camera.h"
#include <math.h>
#include "tuning.h"

static void spring(float &x, float &v, float target, float omega, float dt) {
  // critically damped spring
  float f = 1.0f + 2.0f * dt * omega;
  float oo = omega * omega;
  float hoo = dt * oo;
  float hhoo = dt * hoo;
  float detInv = 1.0f / (f + hhoo);
  float detX = f * x + dt * v + hhoo * target;
  float detV = v + hoo * (target - x);
  x = detX * detInv;
  v = detV * detInv;
}

void CameraRig::snapTo(float bx, float by) {
  fx = worldW * 0.5f + (bx - worldW * 0.5f) * leanX;
  fy = clampf(by + lookAhead, minFy, maxFy);
  vfx = vfy = 0;
  yaw = roll = 0;
  build();
}

void CameraRig::update(float dt, float bx, float by, bool hasBall, float bvy) {
  if (!(dt > 0.0f)) dt = 0.0f;
  if (dt > 0.1f) dt = 0.1f;
  if (!(fabsf(bx) < 1e4f) || !(fabsf(by) < 1e4f)) { hasBall = false; bx = worldW * 0.5f; by = maxFy; }
  if (!(fabsf(bvy) < 1e5f)) bvy = 0;
  float off = bx - worldW * 0.5f;
  float tx = worldW * 0.5f + off * leanX * tune.camLateral;
  // look where the ball is going: a falling ball pulls the view toward the flippers early
  float tl = clampf(bvy * tune.camLead, -45.0f, 70.0f);
  lead += (tl - lead) * clampf(dt * 4.0f, 0, 1);
  float ty = clampf(by + lookAhead + lead, minFy, maxFy);
  if (!hasBall) { tx = worldW * 0.5f; ty = maxFy; off = 0; }
  spring(fx, vfx, tx, tune.camFollowX, dt);
  spring(fy, vfy, ty, tune.camFollowY, dt);
  // head lean: yaw/roll toward the ball, eased. The pan (yaw) is kept small and slow:
  // a camera that swings side to side after the ball makes people sick.
  // The head mostly tilts up and down the table; side to side it barely moves (pan, roll and
  // sideways follow are all scaled down by the cam.* handles) and eases slowly.
  float ty2 = off * yawK * tune.camYaw, tr = off * rollK * tune.camRoll;
  yaw += (ty2 - yaw) * clampf(dt * 1.0f, 0, 1);
  roll += (tr - roll) * clampf(dt * 1.5f, 0, 1);
  // when looking far up the table the player lifts their head: the main motion
  float up01 = 1.0f - clampf((fy - minFy) / (maxFy - minFy + 1e-3f), 0, 1);
  elevOff += (up01 * 0.07f * tune.camPitch - elevOff) * clampf(dt * 2.0f, 0, 1);
  // shake: damped oscillator, sub-stepped so it stays stable at any frame time
  // (the device renders at 10-20 fps; one explicit step at that rate diverges)
  const float k = 900.0f, c = 22.0f, H = 1.0f / 480.0f;
  for (float rem = dt; rem > 1e-6f; rem -= H) {
    float h = rem < H ? rem : H;
    shakeVX += (-k * shakeX - c * shakeVX) * h;
    shakeVY += (-k * shakeY - c * shakeVY) * h;
    shakeX += shakeVX * h;
    shakeY += shakeVY * h;
  }
  shakeX = clampf(shakeX, -8.0f, 8.0f);
  shakeY = clampf(shakeY, -8.0f, 8.0f);
  shakeOutX = shakeX * tune.camShake; shakeOutY = shakeY * tune.camShake;
  // never let a bad value strand the camera off the table
  if (!(fabsf(fx) < 1e4f) || !(fabsf(fy) < 1e4f) || !(fabsf(vfx) < 1e5f) || !(fabsf(vfy) < 1e5f) ||
      !(fabsf(shakeVX) < 1e5f) || !(fabsf(shakeVY) < 1e5f) || !(fabsf(yaw) < 1.0f) || !(fabsf(roll) < 1.0f)) {
    fx = tx; fy = ty; vfx = vfy = 0; yaw = roll = 0; lead = 0;
    shakeX = shakeY = shakeVX = shakeVY = 0;
  }
  build();
}

void CameraRig::build() {
  float el = elev + elevOff;
  float ce = cosf(el), se = sinf(el);
  float cyw = cosf(yaw), syw = sinf(yaw);
  // eye offset from focus: toward the player (+y) and up (+z), rotated by yaw about z
  V3 off = v3(syw * ce * dist, cyw * ce * dist, se * dist);
  V3 F = v3(fx + shakeOutX, fy + shakeOutY, 0);
  C = F + off;
  fwd = norm(F - C);
  // deck coords are x right, y toward the player, z up (left-handed),
  // so the cross products run the other way round
  V3 r0 = norm(cross(v3(0, 0, 1), fwd));   // screen right (+x)
  V3 u0 = cross(fwd, r0);                    // screen up (far end / sky)
  float cr = cosf(roll), sr = sinf(roll);
  right = r0 * cr + u0 * sr;
  up = u0 * cr - r0 * sr;
}

bool CameraRig::project(V3 p, float &sx, float &sy, float &scale) const {
  V3 d = p - C;
  float zc = dot(d, fwd);
  if (zc < 1.0f) return false;
  float inv = f / zc;
  sx = cx + dot(d, right) * inv;
  sy = cy - dot(d, up) * inv;
  scale = inv;
  return true;
}
