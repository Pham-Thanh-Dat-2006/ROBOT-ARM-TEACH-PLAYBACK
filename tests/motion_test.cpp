#include "../robot_arm_web/Motion.h"
#include "../robot_arm_web/Program.h"
#include <assert.h>
#include <stdio.h>

void runTo(Motion &m, const Pose &target, uint32_t ms) {
  const Pose start = m.current;
  assert(m.start(target, ms));
  uint32_t count = 0;
  float previousDelta[cfg::SERVO_COUNT] = {};
  while (m.active) {
    const Pose before = m.current;
    m.advance();
    assert(validPose(m.current));
    // Every update must be implementable with zero or one physical pulse.
    assert(abs(m.current.base - before.base) <= 1);
    if (target.base >= start.base) assert(m.current.base >= before.base);
    else assert(m.current.base <= before.base);
    for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) {
      const float maxDelta = cfg::SERVO_MAX_DPS * cfg::TICK_US / 1000000.0f + 0.0001f;
      const float delta = m.current.servo[i] - before.servo[i];
      assert(fabsf(delta) <= maxDelta);
      const float dt = cfg::TICK_US / 1000000.0f;
      assert(fabsf(delta - previousDelta[i]) <= cfg::SERVO_MAX_ACCEL * dt * dt + 0.00004f);
      assert(fabsf(delta) * (cfg::MAX_US[i] - cfg::MIN_US[i]) / 180.0f <=
          cfg::SERVO_MAX_US_PER_SEC * dt + 0.002f);
      previousDelta[i] = delta;
    }
    assert(++count <= 100000);
  }
  assert(m.current.base == target.base);
  for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) assert(m.current.servo[i] == target.servo[i]);
}

int main() {
  Motion m;
  Pose low, high;
  low.base = cfg::BASE_MIN; high.base = cfg::BASE_MAX;
  for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) {
    low.servo[i] = cfg::MIN_DEG[i]; high.servo[i] = cfg::MAX_DEG[i];
  }
  runTo(m, low, 500); runTo(m, high, 500); runTo(m, low, 30000);
  runTo(m, low, 500); // zero-distance pose must finish, including for playback.
  for (int32_t base = cfg::BASE_MIN; base <= cfg::BASE_MAX; ++base) {
    Pose target = initialPose(); target.base = base;
    runTo(m, target, 500);
  }
  Pose bad = high; bad.base = cfg::BASE_MAX + 1;
  assert(!m.start(bad, 500));
  bad = high; bad.servo[0] = NAN;
  assert(!m.start(bad, 500));
  assert(!m.start(high, 0)); assert(!m.start(high, cfg::MAX_MOVE_MS + 1));
  assert(m.start(low, 500)); m.advance();
  m.stop(); const Pose stopped = m.current;
  for (int i = 0; i < 100; ++i) m.advance();
  assert(m.current.base == stopped.base && m.current.servo[0] == stopped.servo[0]);
  runTo(m, high, 500); // restart after a partial stop.
  Waypoint point;
  for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) point.servo[i] = cfg::START_DEG[i];
  assert(validWaypoint(point));
  point.holdMs = cfg::MAX_HOLD_MS + 1; assert(!validWaypoint(point));
  SavedProgram program;
  program.count = 1;
  point.holdMs = 0;
  program.points[0] = point;
  program.checksum = programChecksum(program);
  assert(validProgram(program));
  program.points[0].base = 1; assert(!validProgram(program)); // corrupted data
  program.checksum = programChecksum(program); assert(validProgram(program));
  program.calibration++; program.checksum = programChecksum(program);
  assert(!validProgram(program));
  program.calibration = cfg::CALIBRATION_VERSION;
  program.count = cfg::MAX_POINTS + 1; program.checksum = programChecksum(program);
  assert(!validProgram(program));
  program.count = 1; program.points[0].base = cfg::BASE_MAX + 1;
  program.checksum = programChecksum(program); assert(!validProgram(program));
  puts("PASS: motion limits, monotonic steps, servo speed/acceleration/pulse slew, endpoints, stop/restart");
  puts("PASS: program checksum, calibration version, capacity and stored pose validation");
}
