#include <assert.h>
#include <stdio.h>
#include "../robot_arm_web/robot_arm_web.ino"

void post(const char *path, std::map<std::string, String> args = {}) {
  args["epoch"] = String(controlEpoch);
  server.args = args;
  server.code = 0;
  server.routes.at(std::string("1/api/") + path)();
}

void tickFor(uint32_t ms, bool heartbeat = true) {
  const uint32_t started = millis();
  while (uint32_t(millis() - started) < ms) {
    if (heartbeat) lastContact = millis();
    loop();
  }
}

int main() {
  setup();
  assert(!armed && pins[cfg::ENABLE_PIN] == HIGH);
  for (uint8_t ch : cfg::CHANNEL) assert(fakeOff[ch] == 4096);
  post("start"); assert(server.code == 409 && !motion.active);
  post("move", {{"axis", "0"}, {"value", "10"}, {"ms", "500"}});
  assert(server.code == 409 && !motion.active);
  post("arm"); assert(server.code == 409 && !armed);
  post("arm", {{"zeroConfirmed", "1"}});
  assert(server.code == 200 && armed);
  for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) {
    const uint8_t channel = cfg::CHANNEL[i];
    const float us = cfg::MIN_US[i] + (cfg::MAX_US[i] - cfg::MIN_US[i]) * cfg::START_DEG[i] / 180.0f;
    const uint16_t expectedTicks = uint16_t(lroundf(us * cfg::SERVO_HZ * 4096.0f / 1000000.0f));
    assert(fakeOn[channel] == i * 4096U / cfg::SERVO_COUNT);
    assert(((fakeOff[channel] - fakeOn[channel]) & 0xFFF) == expectedTicks);
  }
  // Full logical servo range must work through the API, including the gripper.
  for (uint8_t axis = 1; axis <= cfg::SERVO_COUNT; ++axis) {
    for (const char *edge : {"0", "180"}) {
      post("move", {{"axis",String(axis)}, {"value",edge}, {"ms","2000"}});
      assert(server.code == 200 && motion.active);
      assert(motion.target().servo[axis - 1] == atoi(edge));
      post("stop"); post("resume");
    }
    for (const char *invalid : {"-1", "181"}) {
      post("move", {{"axis",String(axis)}, {"value",invalid}, {"ms","2000"}});
      assert(server.code == 400 && !motion.active);
    }
  }
  for (const char *bad : {"", "abc", "1x", "999999999999999", "901"}) {
    post("move", {{"axis", "0"}, {"value", bad}, {"ms", "500"}});
    assert(server.code == 400 && !motion.active);
  }
  post("move", {{"axis", "6"}, {"value", "90"}, {"ms", "500"}});
  assert(server.code == 400);
  post("move", {{"axis", "0"}, {"value", "20"}, {"ms", "500"}});
  assert(server.code == 200 && motion.active);
  post("record", {{"ms", "500"}, {"hold", "100"}}); assert(server.code == 409);
  tickFor(1500); assert(!motion.active && motion.current.base == 20 && emittedSteps == 20);
  post("record", {{"ms", "500"}, {"hold", "100"}}); assert(server.code == 200 && pointCount == 1);
  post("move", {{"axis", "0"}, {"value", "-20"}, {"ms", "500"}});
  tickFor(1500); assert(motion.current.base == -20 && emittedSteps == 60);
  post("record", {{"ms", "500"}, {"hold", "100"}}); assert(pointCount == 2);
  post("save"); assert(server.code == 200 && !dirty);
  post("clear"); assert(pointCount == 0 && dirty);
  post("load"); assert(server.code == 200 && pointCount == 2 && !dirty && !motion.active);
  preferences.data[0] ^= 1;
  post("load"); assert(server.code == 422 && pointCount == 2);
  preferences.data[0] ^= 1;
  post("play", {{"loop", "0"}}); assert(playing);
  tickFor(3500); assert(!playing && !motion.active && motion.current.base == -20);
  post("play", {{"loop", "1"}}); tickFor(3500); assert(playing);
  const uint32_t oldEpoch = controlEpoch;
  post("stop"); assert(halted && !playing && !motion.active);
  const unsigned stoppedCount = emittedSteps;
  tickFor(500); assert(emittedSteps == stoppedCount && pins[cfg::ENABLE_PIN] == LOW);
  post("resume"); assert(!halted);
  server.args = {{"axis", "0"}, {"value", "20"}, {"ms", "500"}, {"epoch", String(oldEpoch)}};
  server.routes.at("1/api/move")(); assert(server.code == 409 && !motion.active);
  post("move", {{"axis", "0"}, {"value", "200"}, {"ms", "10000"}});
  tickFor(cfg::LINK_TIMEOUT_MS + 50, false);
  assert(halted && !motion.active && pins[cfg::ENABLE_PIN] == LOW);
  sendStatus(); assert(halted); // reconnect must not resume automatically
  post("release"); assert(server.code == 200 && !armed);
  for (uint8_t ch : cfg::CHANNEL) assert(fakeOff[ch] == 4096);
  post("arm", {{"zeroConfirmed", "1"}}); assert(armed && motion.current.base == 0);
  for (uint8_t ch : cfg::CHANNEL) assert(fakeOff[ch] != 4096);
  // Start-position return must physically move, not silently reset the step counter.
  post("move", {{"axis", "0"}, {"value", "20"}, {"ms", "500"}});
  tickFor(1500);
  post("move", {{"axis", "1"}, {"value", "120"}, {"ms", "500"}});
  tickFor(4500);
  assert(motion.current.base == 20 && motion.current.servo[0] == 120);
  const auto beforeHomeRevision = poseRevision;
  const auto beforeHomeSteps = emittedSteps;
  post("start"); assert(server.code == 200 && motion.active);
  assert(motion.current.base == 20 && motion.current.servo[0] == 120);
  assert(motion.target().base == 0 && motion.target().servo[0] == cfg::START_DEG[0]);
  assert(poseRevision > beforeHomeRevision);
  sendStatus();
  assert(server.body.value.find("\"targetBase\":0") != std::string::npos);
  post("start"); assert(server.code == 409); // no overlapping commands
  tickFor(8000);
  assert(!motion.active && motion.current.base == 0 && motion.current.servo[0] == cfg::START_DEG[0]);
  assert(emittedSteps - beforeHomeSteps == 20);
  // Stop mid-return preserves the interpolated pose and locks further commands.
  post("move", {{"axis", "0"}, {"value", "80"}, {"ms", "500"}});
  tickFor(2500); assert(motion.current.base == 80);
  post("start"); tickFor(1000); post("stop");
  const auto heldBase = motion.current.base;
  assert(heldBase > 0 && heldBase < 80);
  post("start"); assert(server.code == 409 && motion.current.base == heldBase);
  tickFor(1000); assert(motion.current.base == heldBase);
  post("resume");
  // Group requests are atomic, and unselected axes must hold their current pose.
  const Pose beforeGroup = motion.current;
  post("move-group", {{"mask","0"},{"ms","2000"}}); assert(server.code == 400);
  post("move-group", {{"mask","64"},{"ms","2000"}}); assert(server.code == 400);
  post("move-group", {{"mask","10"},{"a1","105"},{"ms","2000"}}); assert(server.code == 400);
  post("move-group", {{"mask","10"},{"a1","105"},{"a3","999"},{"ms","2000"}});
  assert(server.code == 400 && !motion.active && motion.current.servo[0] == beforeGroup.servo[0]);
  post("move-group", {{"mask","10"},{"a1","105"},{"a3","75"},{"ms","2000"}});
  assert(server.code == 200 && motion.active);
  assert(motion.target().base == beforeGroup.base && motion.target().servo[0] == 105 && motion.target().servo[2] == 75);
  tickFor(500);
  assert(motion.current.servo[0] > beforeGroup.servo[0] && motion.current.servo[0] < 105);
  assert(motion.current.servo[2] < beforeGroup.servo[2] && motion.current.servo[2] > 75);
  assert(motion.current.base == beforeGroup.base && motion.current.servo[1] == beforeGroup.servo[1]);
  post("move-group", {{"mask","1"},{"a0","20"},{"ms","2000"}}); assert(server.code == 409);
  tickFor(4000);
  assert(!motion.active && motion.current.servo[0] == 105 && motion.current.servo[2] == 75);
  post("move-group", {{"mask","63"},{"a0","20"},{"a1","90"},{"a2","100"},
                      {"a3","80"},{"a4","100"},{"a5","60"},{"ms","3000"}});
  assert(server.code == 200 && motion.active);
  tickFor(5000);
  assert(!motion.active && motion.current.base == 20 && motion.current.servo[0] == 90 &&
      motion.current.servo[1] == 100 && motion.current.servo[2] == 80 &&
      motion.current.servo[3] == 100 && motion.current.servo[4] == 60);
  post("record", {{"ms","3000"},{"hold","500"}});
  assert(server.code == 200 && points[pointCount-1].base == 20 && points[pointCount-1].servo[4] == 60);
  post("move-group", {{"mask","63"},{"a0","0"},{"a1","90"},{"a2","90"},
                      {"a3","90"},{"a4","90"},{"a5","90"},{"ms","4000"}});
  tickFor(500); post("stop");
  const Pose stoppedGroup = motion.current;
  post("move-group", {{"mask","1"},{"a0","20"},{"ms","2000"}}); assert(server.code == 409);
  tickFor(500); assert(motion.current.servo[4] == stoppedGroup.servo[4] && motion.current.base == stoppedGroup.base);
  post("resume");
  // Dieu khien truc tiep: dat muc tieu la robot tu chay, khong can lenh Chay.
  post("live", {{"mask","3"},{"a0","40"},{"a1","90"}}); assert(server.code == 200 && motion.live && !motion.active);
  tickFor(8000);
  assert(!motion.live && motion.current.base == 40 && motion.current.servo[0] == 90);
  post("live", {{"mask","2"},{"a1","150"}}); assert(server.code == 200 && motion.live);
  assert(motion.target().servo[0] == 150);
  tickFor(300);
  assert(motion.current.servo[0] > 90 && motion.current.servo[0] < 150);
  post("record", {{"ms","1000"},{"hold","0"}}); assert(server.code == 409);  // dang bam theo
  post("live", {{"mask","2"},{"a1","60"}}); assert(server.code == 200);      // doi chieu giua chung
  tickFor(300);
  assert(motion.current.servo[0] < 150);
  post("live", {{"mask","2"},{"a1","181"}}); assert(server.code == 400);
  post("live", {{"mask","1"},{"a0","9999"}}); assert(server.code == 400);
  post("live", {{"mask","2"}}); assert(server.code == 400);
  tickFor(10000);
  assert(!motion.live && motion.current.servo[0] == 60 && motion.current.base == 40);
  post("live", {{"mask","2"},{"a1","120"}}); tickFor(200);
  post("stop"); assert(!motion.live);
  const float stoppedLive = motion.current.servo[0];
  tickFor(500); assert(motion.current.servo[0] == stoppedLive);
  post("live", {{"mask","2"},{"a1","90"}}); assert(server.code == 409);     // khoa sau dung
  post("resume");
  post("live", {{"mask","2"},{"a1","90"}}); tickFor(5000);
  assert(motion.current.servo[0] == 90);
  puts("PASS: live control follows targets, retargets mid-motion, rejects bad input, STOP cancels");
  fakePCAFailure = true;
  post("move", {{"axis", "1"}, {"value", "120"}, {"ms", "500"}});
  tickFor(1000);
  assert(halted && !pcaReady && !motion.active);
  post("release"); assert(server.code == 503 && !armed && pins[cfg::ENABLE_PIN] == HIGH);
  puts("PASS: boot outputs, input validation, teach, record, flash save/load, playback/loop,");
  puts("      STOP latch, stale commands, connection timeout, manual reference, I2C fault");
  puts("PASS: staggered pulse widths, start-position physical return, target status, stop during return");
  puts("PASS: release/re-arm without OE; report I2C failure instead of claiming outputs are off");
  puts("PASS: atomic group validation, simultaneous selected joints, full pose, record and group stop");
}

