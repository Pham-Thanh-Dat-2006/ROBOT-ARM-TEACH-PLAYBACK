#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Wire.h>
#include <Preferences.h>
#include <Adafruit_PWMServoDriver.h>
#include <errno.h>
#include <stddef.h>
#include "Config.h"
#include "Motion.h"
#include "Program.h"
#include "WebUI.h"

WebServer server(80);
Adafruit_PWMServoDriver pwm(cfg::PCA_ADDRESS);
Preferences preferences;
Motion motion;
Waypoint points[cfg::MAX_POINTS];
uint16_t pointCount = 0, playIndex = 0;
bool armed = false, halted = false, playing = false, waiting = false;
bool repeatPlayback = false, pcaReady = false, storageReady = false, dirty = false;
uint32_t lastTick = 0, lastServoWrite = 0, lastContact = 0, waitStart = 0, revision = 0;
uint32_t controlEpoch = 0; // Invalidate delayed commands when STOP/release occurs.
uint32_t poseRevision = 0; // Lets every browser reset stale input targets after a command.
uint16_t lastPWM[cfg::SERVO_COUNT];
String notice = "Đặt đế tại mốc 0 rồi bật điều khiển.";

SavedProgram saved;

void reply(int code, const String &message) {
  // All messages are controlled strings, not reflected request data.
  server.sendHeader("Cache-Control", "no-store");
  server.send(code, "application/json; charset=utf-8", "{\"message\":\"" + message + "\"}");
}

bool numberArg(const char *name, long minValue, long maxValue, long &out) {
  if (!server.hasArg(name)) return false;
  String s = server.arg(name);
  if (!s.length() || s.length() > 12) return false;
  char *end;
  errno = 0;
  const long value = strtol(s.c_str(), &end, 10);
  if (errno || end == s.c_str() || *end || value < minValue || value > maxValue) return false;
  out = value;
  return true;
}

bool idleRequired() {
  if (motion.active || motion.live || playing) {
    reply(409, "Robot đang chạy. Hãy dừng trước.");
    return false;
  }
  return true;
}

bool epochRequired() {
  long epoch;
  if (!numberArg("epoch", 0, 2147483647L, epoch) || uint32_t(epoch) != controlEpoch) {
    reply(409, "Lệnh đã cũ sau khi dừng. Đợi cập nhật trạng thái rồi thử lại.");
    return false;
  }
  return true;
}

bool readyRequired() {
  if (!epochRequired()) return false;
  if (!armed || halted || !pcaReady) {
    reply(409, "Cần bật điều khiển hoặc mở khóa sau khi dừng.");
    return false;
  }
  return idleRequired();
}

void haltMotion(const String &reason) {
  ++controlEpoch;
  ++poseRevision;
  motion.stop();
  playing = waiting = false;
  halted = true;
  // Keep torque: do not detach loaded joints on normal stop/link loss.
  notice = reason;
}

bool disableOutputs() {
  ++controlEpoch;
  ++poseRevision;
  if (cfg::PCA_OE_PIN >= 0) digitalWrite(cfg::PCA_OE_PIN, HIGH);
  digitalWrite(cfg::ENABLE_PIN, HIGH);
  digitalWrite(cfg::STEP_PIN, LOW);
  armed = false;
  halted = false;
  playing = waiting = false;
  motion.stop();
  bool outputsOff = cfg::PCA_OE_PIN >= 0;
  if (pcaReady) {
    bool writesOk = true;
    for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) {
      if (pwm.setPWM(cfg::CHANNEL[i], 0, 4096) != 0) writesOk = false;
      lastPWM[i] = 0xFFFF;
    }
    outputsOff = outputsOff || writesOk;
    if (!writesOk) pcaReady = false;
  }
  return outputsOff;
}

bool writeServos() {
  for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) {
    float degrees = motion.current.servo[i];
    if (cfg::REVERSE_SERVO[i]) degrees = 180.0f - degrees;
    float us = cfg::MIN_US[i] + (cfg::MAX_US[i] - cfg::MIN_US[i]) * degrees / 180.0f;
    uint16_t ticks = uint16_t(lroundf(us * cfg::SERVO_HZ * 4096.0f / 1000000.0f));
    if (ticks == lastPWM[i]) continue;
    // Spread rising edges over the PWM period rather than starting all channels together.
    const uint16_t on = cfg::STAGGER_SERVO_PULSES ? i * 4096U / cfg::SERVO_COUNT : 0;
    const uint16_t off = (on + ticks) & 0x0FFF;
    if (pwm.setPWM(cfg::CHANNEL[i], on, off) != 0) {
      haltMotion("Lỗi I2C/PCA9685. Kiểm tra dây rồi khởi động lại.");
      pcaReady = false;
      // PCA retains its last PWM. Leave OE enabled to retain holding torque.
      return false;
    }
    lastPWM[i] = ticks;
  }
  lastServoWrite = micros();
  return true;
}

void startPoint() {
  waiting = false;
  motion.start(poseOf(points[playIndex]), points[playIndex].moveMs);
  ++poseRevision;
  lastTick = micros();
}

void serviceMotion() {
  if (!armed || halted) return;
  if ((motion.active || motion.live) && uint32_t(micros() - lastTick) >= cfg::TICK_US) {
    lastTick = micros();
    const int32_t previous = motion.current.base;
    if (motion.active) motion.advance(); else motion.advanceLive();
    const int32_t delta = motion.current.base - previous;
    if (delta != 0) {
      digitalWrite(cfg::DIR_PIN, (delta > 0) != cfg::REVERSE_STEP ? HIGH : LOW);
      delayMicroseconds(5); // Direction setup time.
      digitalWrite(cfg::STEP_PIN, HIGH);
      delayMicroseconds(5);
      digitalWrite(cfg::STEP_PIN, LOW);
    }
    if ((!motion.active && !motion.live) || uint32_t(micros() - lastServoWrite) >= cfg::SERVO_UPDATE_US) {
      if (!writeServos()) return;
    }
    if (!motion.active && !motion.live) {
      if (playing) { waiting = true; waitStart = millis(); }
      else notice = "Đã đến vị trí lệnh.";
    }
  }
  if (playing && waiting && uint32_t(millis() - waitStart) >= points[playIndex].holdMs) {
    ++playIndex;
    if (playIndex >= pointCount) {
      if (repeatPlayback) playIndex = 0;
      else {
        playing = waiting = false;
        notice = "Đã chạy hết chuỗi.";
        return;
      }
    }
    startPoint();
  }
}

void loadProgram() {
  if (!storageReady || preferences.getBytesLength("program") != sizeof(saved) ||
      preferences.getBytes("program", &saved, sizeof(saved)) != sizeof(saved)) {
    reply(404, "Chưa có chuỗi hợp lệ trong bộ nhớ.");
    return;
  }
  if (!validProgram(saved)) { reply(422, "Chuỗi không hợp lệ hoặc cấu hình hiệu chỉnh đã thay đổi."); return; }
  pointCount = saved.count;
  for (uint16_t i = 0; i < pointCount; ++i) points[i] = saved.points[i];
  dirty = false;
  ++revision;
  reply(200, "Đã nạp chuỗi từ bộ nhớ. Robot chưa chuyển động.");
}

void sendStatus() {
  lastContact = millis();
  String json;
  json.reserve(1800);
  json = "{\"armed\":" + String(armed ? "true" : "false");
  json += ",\"halted\":" + String(halted ? "true" : "false");
  json += ",\"moving\":" + String(motion.active ? "true" : "false");
  json += ",\"following\":" + String(motion.live ? "true" : "false");
  json += ",\"playing\":" + String(playing ? "true" : "false");
  json += ",\"pca\":" + String(pcaReady ? "true" : "false");
  json += ",\"storage\":" + String(storageReady ? "true" : "false");
  json += ",\"dirty\":" + String(dirty ? "true" : "false");
  json += ",\"base\":" + String(motion.current.base);
  json += ",\"targetBase\":" + String(motion.target().base);
  json += ",\"poseRevision\":" + String(poseRevision);
  json += ",\"baseMin\":" + String(cfg::BASE_MIN) + ",\"baseMax\":" + String(cfg::BASE_MAX);
  json += ",\"pointCount\":" + String(pointCount) + ",\"maxPoints\":" + String(cfg::MAX_POINTS);
  json += ",\"revision\":" + String(revision) + ",\"playIndex\":" + String(playIndex);
  json += ",\"epoch\":" + String(controlEpoch);
  json += ",\"notice\":\"" + notice + "\",\"servos\":[";
  for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) {
    if (i) json += ',';
    json += "{\"name\":\"" + String(cfg::SERVO_NAME[i]) + "\",\"value\":" + String(motion.current.servo[i], 1);
    json += ",\"min\":" + String(cfg::MIN_DEG[i]) + ",\"max\":" + String(cfg::MAX_DEG[i]);
    json += ",\"target\":" + String(motion.target().servo[i], 1);
    json += ",\"channel\":" + String(cfg::CHANNEL[i]);
    json += ",\"start\":" + String(cfg::START_DEG[i]) + "}";
  }
  json += "]}";
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json; charset=utf-8", json);
}

void setupRoutes() {
  server.on("/", HTTP_GET, []() {
    server.sendHeader("Cache-Control", "no-store");
    server.send_P(200, "text/html; charset=utf-8", WEB_UI);
  });
  server.on("/api/status", HTTP_GET, sendStatus);
  server.on("/api/points", HTTP_GET, []() {
    String json = "[";
    for (uint16_t i = 0; i < pointCount; ++i) {
      if (i) json += ',';
      json += "{\"base\":" + String(points[i].base) + ",\"servo\":[";
      for (uint8_t j = 0; j < cfg::SERVO_COUNT; ++j) { if (j) json += ','; json += String(points[i].servo[j]); }
      json += "],\"moveMs\":" + String(points[i].moveMs) + ",\"holdMs\":" + String(points[i].holdMs) + "}";
    }
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json; charset=utf-8", json + "]");
  });
  server.on("/api/stop", HTTP_POST, []() {
    haltMotion("Đã dừng, giữ tư thế. Mở khóa để nhận lệnh mới.");
    reply(200, notice);
  });
  server.on("/api/release", HTTP_POST, []() {
    const bool outputsOff = disableOutputs();
    notice = outputsOff ? "Đã nhả động cơ. Cần đặt lại mốc đế trước lần bật tiếp theo."
        : "Lỗi I2C: chưa xác nhận tắt xung servo. Step đã tắt; cần kiểm tra nguồn và dây.";
    reply(outputsOff ? 200 : 503, notice);
  });
  server.on("/api/arm", HTTP_POST, []() {
    if (!epochRequired()) return;
    if (armed || !pcaReady || server.arg("zeroConfirmed") != "1") {
      reply(409, "Cần PCA9685 hoạt động và xác nhận đế đang tại mốc 0."); return;
    }
    motion.current = initialPose();
    for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) lastPWM[i] = 0xFFFF;
    if (!writeServos()) { reply(503, notice); return; }
    digitalWrite(cfg::ENABLE_PIN, LOW);
    if (cfg::PCA_OE_PIN >= 0) digitalWrite(cfg::PCA_OE_PIN, LOW);
    armed = true;
    halted = false;
    ++poseRevision;
    lastContact = millis();
    notice = "Đã bật điều khiển; đế = 0, servo nhận góc khởi tạo.";
    reply(200, notice);
  });
  server.on("/api/resume", HTTP_POST, []() {
    if (!epochRequired()) return;
    if (!armed || !pcaReady) { reply(409, "Cần bật điều khiển và kiểm tra PCA9685."); return; }
    halted = false;
    lastContact = millis();
    notice = "Đã mở khóa. Chọn lệnh mới hoặc chạy lại chuỗi từ đầu.";
    reply(200, notice);
  });
  server.on("/api/live", HTTP_POST, []() {
    // Dieu khien lien tuc: khong can ban Chay. Chi can armed, khong dung, khong dang playback/chay nhom.
    if (!epochRequired()) return;
    if (!armed || halted || !pcaReady) { reply(409, "Cần bật điều khiển hoặc mở khóa sau khi dừng."); return; }
    if (motion.active || playing) { reply(409, "Robot đang chạy chuỗi/nhóm. Hãy dừng trước."); return; }
    long mask;
    if (!numberArg("mask", 1, (1L << (cfg::SERVO_COUNT + 1)) - 1, mask)) { reply(400, "Chưa chọn khớp."); return; }
    Pose target = motion.target();
    for (uint8_t axis = 0; axis <= cfg::SERVO_COUNT; ++axis) {
      if (!(mask & (1L << axis))) continue;
      char key[] = "a0";
      key[1] = '0' + axis;
      long value;
      if (!numberArg(key, axis == 0 ? cfg::BASE_MIN : cfg::MIN_DEG[axis - 1],
                     axis == 0 ? cfg::BASE_MAX : cfg::MAX_DEG[axis - 1], value)) {
        reply(400, "Mục tiêu thiếu hoặc ngoài giới hạn."); return;
      }
      if (axis == 0) target.base = value; else target.servo[axis - 1] = value;
    }
    if (!motion.live) lastTick = micros();
    if (!motion.setLive(target)) { reply(400, "Tư thế không hợp lệ."); return; }
    lastContact = millis();
    reply(200, "OK");
  });
  server.on("/api/move", HTTP_POST, []() {
    if (!readyRequired()) return;
    long axis, value, ms;
    if (!numberArg("axis", 0, 5, axis) || !numberArg("ms", cfg::MIN_MOVE_MS, cfg::MAX_MOVE_MS, ms) ||
        !numberArg("value", axis == 0 ? cfg::BASE_MIN : cfg::MIN_DEG[axis - 1],
                    axis == 0 ? cfg::BASE_MAX : cfg::MAX_DEG[axis - 1], value)) {
      reply(400, "Trục, vị trí hoặc thời gian không hợp lệ."); return;
    }
    Pose target = motion.current;
    if (axis == 0) target.base = value; else target.servo[axis - 1] = value;
    motion.start(target, ms);
    ++poseRevision;
    lastTick = micros();
    lastContact = millis();
    notice = "Đang di chuyển tới vị trí lệnh.";
    reply(200, "Đang chạy; thời gian tối thiểu " + String(motion.durationMs()) + " ms.");
  });
  server.on("/api/move-group", HTTP_POST, []() {
    if (!readyRequired()) return;
    long mask, ms;
    if (!numberArg("mask", 1, (1L << (cfg::SERVO_COUNT + 1)) - 1, mask) ||
        !numberArg("ms", cfg::MIN_MOVE_MS, cfg::MAX_MOVE_MS, ms)) {
      reply(400, "Chọn ít nhất một khớp và thời gian hợp lệ."); return;
    }
    Pose target = motion.current;
    // Validate the entire request before starting ANY axis. Unselected joints hold.
    for (uint8_t axis = 0; axis <= cfg::SERVO_COUNT; ++axis) {
      if (!(mask & (1L << axis))) continue;
      char key[] = "a0";
      key[1] = '0' + axis;
      long value;
      if (!numberArg(key, axis == 0 ? cfg::BASE_MIN : cfg::MIN_DEG[axis - 1],
                     axis == 0 ? cfg::BASE_MAX : cfg::MAX_DEG[axis - 1], value)) {
        reply(400, "Có mục tiêu thiếu hoặc ngoài giới hạn. Chưa khớp nào nhận lệnh."); return;
      }
      if (axis == 0) target.base = value; else target.servo[axis - 1] = value;
    }
    if (!motion.start(target, ms)) { reply(400, "Tư thế không hợp lệ."); return; }
    ++poseRevision;
    lastTick = micros();
    lastContact = millis();
    notice = "Đang di chuyển đồng thời các khớp đã chọn.";
    reply(200, "Đã chạy nhóm; thời gian tối thiểu " + String(motion.durationMs()) + " ms.");
  });
  server.on("/api/start", HTTP_POST, []() {
    if (!readyRequired()) return;
    // Physically return using the existing reference. Never re-zero the step counter here.
    if (!motion.start(initialPose(), cfg::RETURN_START_MS)) {
      reply(422, "Góc khởi tạo nằm ngoài cấu hình giới hạn."); return;
    }
    ++poseRevision;
    lastTick = micros();
    lastContact = millis();
    notice = "Đang về vị trí bắt đầu: đế 0, servo theo góc khởi tạo.";
    reply(200, notice);
  });
  server.on("/api/record", HTTP_POST, []() {
    if (!readyRequired()) return;
    long moveMs, holdMs;
    if (pointCount >= cfg::MAX_POINTS) { reply(409, "Đã đầy danh sách điểm."); return; }
    if (!numberArg("ms", cfg::MIN_MOVE_MS, cfg::MAX_MOVE_MS, moveMs) ||
        !numberArg("hold", 0, cfg::MAX_HOLD_MS, holdMs)) {
      reply(400, "Thời gian không hợp lệ."); return;
    }
    Waypoint p;
    p.base = motion.current.base;
    for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) p.servo[i] = lroundf(motion.current.servo[i]);
    p.moveMs = moveMs; p.holdMs = holdMs;
    points[pointCount++] = p;
    dirty = true; ++revision;
    reply(200, "Đã ghi tư thế vào danh sách. Bấm Lưu bộ nhớ để giữ sau khi tắt nguồn.");
  });
  server.on("/api/delete", HTTP_POST, []() {
    if (!idleRequired()) return;
    long index;
    if (!pointCount || !numberArg("index", 0, pointCount - 1, index)) { reply(400, "Điểm không tồn tại."); return; }
    for (uint16_t i = index; i + 1 < pointCount; ++i) points[i] = points[i + 1];
    --pointCount; dirty = true; ++revision;
    reply(200, "Đã xóa điểm khỏi danh sách.");
  });
  server.on("/api/clear", HTTP_POST, []() {
    if (!idleRequired()) return;
    pointCount = 0; dirty = true; ++revision;
    reply(200, "Đã xóa danh sách RAM. Bấm Lưu bộ nhớ nếu muốn ghi đè bản đã lưu.");
  });
  server.on("/api/save", HTTP_POST, []() {
    if (!idleRequired()) return;
    if (!storageReady) { reply(503, "Bộ nhớ NVS chưa sẵn sàng."); return; }
    saved = SavedProgram{};
    saved.count = pointCount;
    for (uint16_t i = 0; i < pointCount; ++i) saved.points[i] = points[i];
    saved.checksum = programChecksum(saved);
    if (preferences.putBytes("program", &saved, sizeof(saved)) != sizeof(saved)) {
      reply(500, "Lưu thất bại. Danh sách RAM vẫn còn."); return;
    }
    dirty = false;
    reply(200, "Đã lưu chuỗi vào bộ nhớ ESP32.");
  });
  server.on("/api/load", HTTP_POST, []() { if (idleRequired()) loadProgram(); });
  server.on("/api/play", HTTP_POST, []() {
    if (!readyRequired()) return;
    long loop;
    if (!pointCount || !numberArg("loop", 0, 1, loop)) { reply(400, "Cần ít nhất một điểm và chế độ chạy hợp lệ."); return; }
    repeatPlayback = loop == 1;
    playIndex = 0; playing = true;
    lastContact = millis();
    startPoint();
    notice = "Đang playback.";
    reply(200, "Đang chạy chuỗi từ điểm đầu tiên.");
  });
  server.onNotFound([]() { reply(404, "Không tìm thấy đường dẫn."); });
}

void setup() {
  Serial.begin(115200);
  digitalWrite(cfg::ENABLE_PIN, HIGH); pinMode(cfg::ENABLE_PIN, OUTPUT);
  if (cfg::PCA_OE_PIN >= 0) {
    digitalWrite(cfg::PCA_OE_PIN, HIGH); pinMode(cfg::PCA_OE_PIN, OUTPUT);
  }
  pinMode(cfg::STEP_PIN, OUTPUT); pinMode(cfg::DIR_PIN, OUTPUT);
  disableOutputs();
  Wire.begin(cfg::SDA_PIN, cfg::SCL_PIN);
  Wire.setTimeOut(20);
  pcaReady = pwm.begin();
  if (pcaReady) {
    pwm.setPWMFreq(cfg::SERVO_HZ);
    for (uint8_t i = 0; i < 16; ++i) if (pwm.setPWM(i, 0, 4096) != 0) pcaReady = false;
  }
  if (!pcaReady) notice = "Không tìm thấy PCA9685 tại 0x40. Kiểm tra VCC, SDA, SCL và GND.";
  storageReady = preferences.begin("robotarm", false);
  WiFi.mode(WIFI_AP);
  if (!WiFi.softAP(cfg::WIFI_NAME, cfg::WIFI_PASSWORD)) {
    Serial.println("Cannot start Wi-Fi AP; outputs remain disabled.");
    return;
  }
  Serial.print("Wi-Fi: "); Serial.println(cfg::WIFI_NAME);
  Serial.print("Open http://"); Serial.println(WiFi.softAPIP());
  setupRoutes();
  server.begin();
}

void loop() {
  // Check before and after HTTP: never advance motion on an expired heartbeat.
  if (armed && !halted && uint32_t(millis() - lastContact) > cfg::LINK_TIMEOUT_MS)
    haltMotion("Mất kết nối web. Đã dừng và giữ tư thế.");
  server.handleClient();
  if (armed && !halted && uint32_t(millis() - lastContact) > cfg::LINK_TIMEOUT_MS)
    haltMotion("Mất kết nối web. Đã dừng và giữ tư thế.");
  serviceMotion();
  delay(1);
}
