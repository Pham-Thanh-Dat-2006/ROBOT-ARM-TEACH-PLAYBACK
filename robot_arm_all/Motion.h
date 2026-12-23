#pragma once
#include "Config.h"
#include <math.h>

struct Pose {
  int32_t base = 0;
  float servo[cfg::SERVO_COUNT] = {};
};

struct Waypoint {
  int32_t base = 0;
  int16_t servo[cfg::SERVO_COUNT] = {};
  uint32_t moveMs = 2000;
  uint32_t holdMs = 500;
};

inline Pose initialPose() {
  Pose p;
  for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) p.servo[i] = cfg::START_DEG[i];
  return p;
}

inline Pose poseOf(const Waypoint &p) {
  Pose out;
  out.base = p.base;
  for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) out.servo[i] = p.servo[i];
  return out;
}

inline bool validPose(const Pose &p) {
  if (p.base < cfg::BASE_MIN || p.base > cfg::BASE_MAX) return false;
  for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i)
    if (!isfinite(p.servo[i]) || p.servo[i] < cfg::MIN_DEG[i] ||
        p.servo[i] > cfg::MAX_DEG[i]) return false;
  return true;
}

inline bool validWaypoint(const Waypoint &p) {
  return validPose(poseOf(p)) && p.moveMs >= cfg::MIN_MOVE_MS &&
      p.moveMs <= cfg::MAX_MOVE_MS && p.holdMs <= cfg::MAX_HOLD_MS;
}

// Hardware-independent planner. Advance exactly once per physical tick; no
// catch-up bursts after HTTP/I2C stalls. Late ticks extend actual move duration.
class Motion {
 public:
  Pose current = initialPose();
  bool active = false;
  bool live = false;  // Dang bam theo muc tieu truc tiep (dieu khien lien tuc tu web).

  // Dat muc tieu truc tiep. Goi lien tuc khi keo thanh truot; khong khoi dong lai duong cong,
  // van toc/gia toc duoc giu lien tuc va bi gioi han boi cfg::*_MAX_*.
  bool setLive(const Pose &target) {
    if (active || !validPose(target)) return false;
    if (!live) {
      baseVel = 0;
      basePos = float(current.base);
      for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) servoVel[i] = 0;
      live = true;
    }
    liveTo = target;
    return true;
  }

  void advanceLive() {
    if (!live) return;
    const float dt = cfg::TICK_US / 1000000.0f;
    // Dong bo thoi gian hoan thanh giua ca De xoay (Stepper) va 5 khop Servo
    // de duong di theo truc X / Y / Z thang nhat (khong bi vong cung).
    const float baseErr = fabsf(float(liveTo.base) - basePos);
    float maxTime = baseErr / float(cfg::BASE_MAX_PPS);
    float baseDps[cfg::SERVO_COUNT];
    for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) {
      baseDps[i] = fminf(cfg::SERVO_MAX_DPS,
          cfg::SERVO_MAX_US_PER_SEC * 180.0f / (cfg::MAX_US[i] - cfg::MIN_US[i]));
      const float t = fabsf(liveTo.servo[i] - current.servo[i]) / baseDps[i];
      if (t > maxTime) maxTime = t;
    }
    const float baseRatio = (maxTime > 0.01f) ? fmaxf(0.15f, (baseErr / float(cfg::BASE_MAX_PPS)) / maxTime) : 1.0f;
    bool moving = track(basePos, baseVel, float(liveTo.base),
                        float(cfg::BASE_MAX_PPS) * baseRatio,
                        float(cfg::BASE_MAX_ACCEL) * fmaxf(0.25f, baseRatio), dt);
    current.base = int32_t(lroundf(basePos));
    for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) {
      const float e = fabsf(liveTo.servo[i] - current.servo[i]);
      const float ratio = (maxTime > 0.01f) ? fmaxf(0.15f, (e / baseDps[i]) / maxTime) : 1.0f;
      const float acc = cfg::SERVO_MAX_ACCEL * fmaxf(0.25f, ratio);
      if (track(current.servo[i], servoVel[i], liveTo.servo[i], baseDps[i] * ratio, acc, dt))
        moving = true;
    }
    if (!moving) live = false;
  }

  bool start(const Pose &target, uint32_t requestedMs) {
    if (!validPose(target) || requestedMs < cfg::MIN_MOVE_MS ||
        requestedMs > cfg::MAX_MOVE_MS) return false;
    live = false;
    from = current;
    to = target;
    // Quintic S-curve: zero velocity AND acceleration at each endpoint.
    // Peak first derivative = 1.875; peak second derivative = 10/sqrt(3).
    constexpr float peakVelocity = 1.875f, peakAccel = 5.773503f;
    float seconds = requestedMs / 1000.0f;
    const float baseDistance = fabsf(float(to.base - from.base));
    seconds = fmaxf(seconds, peakVelocity * baseDistance / cfg::BASE_MAX_PPS);
    seconds = fmaxf(seconds, sqrtf(peakAccel * baseDistance / cfg::BASE_MAX_ACCEL));
    for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) {
      const float distance = fabsf(to.servo[i] - from.servo[i]);
      const float maxDps = fminf(cfg::SERVO_MAX_DPS,
          cfg::SERVO_MAX_US_PER_SEC * 180.0f / (cfg::MAX_US[i] - cfg::MIN_US[i]));
      seconds = fmaxf(seconds, peakVelocity * distance / maxDps);
      seconds = fmaxf(seconds, sqrtf(peakAccel * distance / cfg::SERVO_MAX_ACCEL));
    }
    ticks = uint32_t(ceilf(seconds * 1000000.0f / cfg::TICK_US));
    // Additional constraint guarantees <= 1 STEP pulse per tick after rounding.
    const uint32_t stepTicks = uint32_t(ceilf(peakVelocity * baseDistance)) + 1;
    if (ticks < stepTicks) ticks = stepTicks;
    elapsed = 0;
    active = true;
    return true;
  }

  void advance() {
    if (!active) return;
    ++elapsed;
    if (elapsed >= ticks) {
      current = to;
      active = false;
      return;
    }
    const double u = double(elapsed) / ticks;
    const double t = u * u * u * (10.0 + u * (-15.0 + 6.0 * u));
    current.base = from.base + int32_t(lroundf((to.base - from.base) * t));
    for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i)
      current.servo[i] = from.servo[i] + (to.servo[i] - from.servo[i]) * t;
  }

  void stop() { active = false; live = false; }
  // Phanh muot ngay tai vi tri hien tai khi nguoi dung tha nut giu tren Web.
  void brakeMask(uint32_t mask) {
    if (!live) return;
    if (mask & 1U) {
      int32_t stopB = int32_t(lroundf(basePos + baseVel * 0.06f));
      if (stopB < cfg::BASE_MIN) stopB = cfg::BASE_MIN;
      if (stopB > cfg::BASE_MAX) stopB = cfg::BASE_MAX;
      liveTo.base = stopB;
    }
    for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) {
      if (!(mask & (1U << (i + 1)))) continue;
      float stopS = current.servo[i] + servoVel[i] * 0.08f;
      if (stopS < cfg::MIN_DEG[i]) stopS = cfg::MIN_DEG[i];
      if (stopS > cfg::MAX_DEG[i]) stopS = cfg::MAX_DEG[i];
      liveTo.servo[i] = stopS;
    }
  }
  const Pose &target() const { return active ? to : (live ? liveTo : current); }
  uint32_t durationMs() const { return ticks * cfg::TICK_US / 1000; }

 private:
  // Bam muc tieu 1 truc: tang toc co gioi han, giam toc muot (bo dem tuyen tinh gan dich
  // de khong bi khuc-dung giua cac goi tin Web 65-80ms).
  static bool track(float &pos, float &vel, float target, float vmax, float amax, float dt) {
    const float err = target - pos;
    const float absErr = fabsf(err);
    if (absErr < 0.02f && fabsf(vel) <= amax * dt + 0.2f) { pos = target; vel = 0; return false; }
    const float brakeVel = sqrtf(2.0f * amax * absErr);
    const float smoothVel = absErr * 4.2f;
    const float desired = (err > 0 ? 1.0f : -1.0f) * fminf(vmax, fminf(brakeVel, smoothVel));
    const float limit = amax * dt;
    vel += fmaxf(-limit, fminf(limit, desired - vel));
    const float next = pos + vel * dt;
    if ((target - next) * err <= 0) { pos = target; vel = 0; return false; }
    pos = next;
    return true;
  }
  Pose from, to, liveTo;
  float basePos = 0, baseVel = 0, servoVel[cfg::SERVO_COUNT] = {};
  uint32_t elapsed = 0, ticks = 1;
};
