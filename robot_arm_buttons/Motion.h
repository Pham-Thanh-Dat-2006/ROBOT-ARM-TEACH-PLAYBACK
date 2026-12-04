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

  bool start(const Pose &target, uint32_t requestedMs) {
    if (!validPose(target) || requestedMs < cfg::MIN_MOVE_MS ||
        requestedMs > cfg::MAX_MOVE_MS) return false;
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

  void stop() { active = false; }
  const Pose &target() const { return active ? to : current; }
  uint32_t durationMs() const { return ticks * cfg::TICK_US / 1000; }

 private:
  Pose from, to;
  uint32_t elapsed = 0, ticks = 1;
};
