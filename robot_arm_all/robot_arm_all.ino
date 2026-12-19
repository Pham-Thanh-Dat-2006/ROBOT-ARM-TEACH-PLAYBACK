// Robot Arm ALL-IN-ONE (3-trong-1):
// - Khong co dien thoai bat Wi-Fi "RobotArm-Teach" -> che do 3 NUT BAM (Teach & Playback + Spline + Auto-Grip) + ISAAC SIM (MQTT).
// - Co dien thoai bat Wi-Fi "RobotArm-Teach"       -> tu dong chuyen sang che do WEB (http://192.168.4.1), van dong bo len Isaac Sim!
#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Wire.h>
#include <Preferences.h>
#include <PubSubClient.h>
#include <Adafruit_PWMServoDriver.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include "Config.h"
#include "Motion.h"
#include "Program.h"
#include "WebUI.h"

class Button {
 public:
  explicit Button(uint8_t p) : pin(p) {}
  void begin() { pinMode(pin, INPUT_PULLUP); }
  BtnEvent update() {
    const bool down = digitalRead(pin) == LOW;
    const uint32_t now = millis();
    if (down != lastRead) { lastRead = down; changed = now; }
    if (uint32_t(now - changed) < cfg::DEBOUNCE_MS || down == stable) {
      if (stable && !longSent && uint32_t(now - pressedAt) >= cfg::LONG_PRESS_MS) {
        longSent = true; return LONG_PRESS;
      }
      return NONE;
    }
    stable = down;
    if (down) { pressedAt = now; longSent = false; return NONE; }
    return longSent ? NONE : SHORT_PRESS;
  }
 private:
  uint8_t pin;
  bool lastRead = false, stable = false, longSent = false;
  uint32_t changed = 0, pressedAt = 0;
};

WebServer server(80);
WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);
Adafruit_PWMServoDriver pwm(cfg::PCA_ADDRESS);
Preferences preferences;
Motion motion;
Waypoint points[cfg::MAX_POINTS];
StreamFrame streamBuf[cfg::MAX_STREAM_FRAMES];
SavedProgram saved;
SavedStream savedStream;
Button btnTeach(cfg::BTN_TEACH), btnSave(cfg::BTN_SAVE), btnRepeat(cfg::BTN_REPEAT);

// Che do tong: webOwner = true khi co dien thoai bat Wi-Fi AP cua ESP32.
bool webOwner = false;
uint32_t apLostSince = 0;

// Trang thai chung & nut bam / Isaac
Mode mode = TEACH;
bool simFollowMode = false;
uint16_t pointCount = 0, playIndex = 0, streamCount = 0, lastPWM[cfg::SERVO_COUNT];
bool pcaReady = false, asReady = false, storageReady = false;
bool waiting = false, repeatPlayback = false, streamRecording = false, streamPreMove = false;
uint16_t asLastRaw = 0;
int32_t asMultiRaw = 0;
uint32_t lastTick = 0, lastServoWrite = 0, waitStart = 0, lastSampleAt = 0, streamPlayStart = 0;
uint32_t lastPub = 0, lastMqttLoop = 0, lastReconnect = 0, lastAsPoll = 0;
bool staConnecting = false;
uint32_t staAttemptAt = 0, staNextRetryAt = 0;
float streamFiltered[cfg::SERVO_COUNT] = {};
float streamVel[cfg::SERVO_COUNT] = {};
float liveFiltered[cfg::SERVO_COUNT] = {60, 120, 120, 90, 90};
float streamBasePos = 0.0f, streamBaseVel = 0.0f;
char topicState[64], topicCmd[64];

// Trang thai rieng cho Web
bool armed = false, halted = false, playing = false, dirty = false;
uint32_t lastContact = 0, revision = 0, controlEpoch = 0, poseRevision = 0;
String notice = "Đặt đế tại mốc 0 rồi bật điều khiển.";

uint32_t saveLedUntil = 0, saveLedToggleAt = 0;
uint8_t saveLedBlinks = 0;
bool saveLedOn = false;

void say(const char *m) { Serial.println(m); }
void pulseSaveLed(uint32_t ms = cfg::SAVE_LED_MS) {
  saveLedBlinks = 0; saveLedOn = true; saveLedUntil = millis() + ms; digitalWrite(cfg::LED_SAVE, HIGH);
}
void blinkSaveLed(uint8_t times) {
  saveLedBlinks = times * 2; saveLedOn = false; saveLedUntil = 0; saveLedToggleAt = millis();
}
inline float applyAutoGrip(float deg) {
  return (cfg::GRIPPER_AUTO_CLOSE && deg >= cfg::GRIPPER_CLOSE_THRESHOLD) ? float(cfg::GRIPPER_CLOSED_DEG) : deg;
}

// ---- AS5600 + 5 bien tro ----
bool readAs5600Reg(uint8_t reg, uint8_t *buf, uint8_t len) {
  Wire.beginTransmission(cfg::AS5600_ADDR); Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(cfg::AS5600_ADDR, len) != len) return false;
  for (uint8_t i = 0; i < len; ++i) buf[i] = Wire.read();
  return true;
}
bool readAs5600Raw(uint16_t &rawOut) {
  uint8_t b[2];
  if (!readAs5600Reg(0x0C, b, 2)) return false;
  rawOut = (uint16_t(b[0] & 0x0F) << 8) | b[1];
  return true;
}
void pollAs5600() {
  if (!cfg::USE_AS5600 || !asReady) return;
  const uint32_t now = millis();
  if (uint32_t(now - lastAsPoll) < 5) return;
  lastAsPoll = now;
  uint16_t raw = 0;
  if (!readAs5600Raw(raw)) return;
  int16_t diff = int16_t(raw) - int16_t(asLastRaw);
  if (diff > 2048) diff -= 4096; else if (diff < -2048) diff += 4096;
  asMultiRaw += diff; asLastRaw = raw;
}
int32_t baseStepsFromAs5600() {
  float steps = float(asMultiRaw) * cfg::STEP_PULSES_PER_REV / 4096.0f;
  if (cfg::AS5600_REVERSE) steps = -steps;
  return constrain(int32_t(lroundf(steps)), cfg::BASE_MIN, cfg::BASE_MAX);
}
void initAs5600() {
  if (!cfg::USE_AS5600) return;
  uint8_t st = 0; uint16_t raw = 0;
  if (!readAs5600Reg(0x0B, &st, 1) || !readAs5600Raw(raw)) { asReady = false; return; }
  asReady = true; asLastRaw = raw; asMultiRaw = 0;
  say("AS5600 OK (0x36).");
}
uint16_t readMv(uint8_t s) {
  uint32_t sum = 0; uint16_t mn = 65535, mx = 0;
  for (uint8_t n = 0; n < cfg::POT_SAMPLES; ++n) {
    const uint16_t v = analogReadMilliVolts(cfg::POT_PIN[s]);
    sum += v; if (v < mn) mn = v; if (v > mx) mx = v;
  }
  return (cfg::POT_SAMPLES > 2) ? (sum - mn - mx) / (cfg::POT_SAMPLES - 2) : (sum / cfg::POT_SAMPLES);
}
bool readPose(Pose &out) {
  bool ok = true;
  out.base = (cfg::USE_AS5600 && asReady) ? baseStepsFromAs5600() : 0;
  for (uint8_t s = 0; s < cfg::SERVO_COUNT; ++s) {
    const uint16_t mv = readMv(s);
    if (mv < cfg::POT_MV_MIN || mv > cfg::POT_MV_MAX) ok = false;
    const float slope = float(cfg::CAL_DEG_B[s] - cfg::CAL_DEG_A[s]) /
                        float(int(cfg::CAL_MV_B[s]) - int(cfg::CAL_MV_A[s]));
    out.servo[s] = constrain(cfg::CAL_DEG_A[s] + (int(mv) - int(cfg::CAL_MV_A[s])) * slope,
                             float(cfg::MIN_DEG[s]), float(cfg::MAX_DEG[s]));
  }
  return ok;
}

// ---- Dieu khien dong co chung ----
void stepPulse(int32_t delta) {
  if (delta == 0) return;
  digitalWrite(cfg::DIR_PIN, (delta > 0) != cfg::REVERSE_STEP ? HIGH : LOW);
  delayMicroseconds(5); digitalWrite(cfg::STEP_PIN, HIGH);
  delayMicroseconds(5); digitalWrite(cfg::STEP_PIN, LOW);
}
bool servosOff() {
  bool ok = true;
  if (pcaReady) {
    for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) {
      if (pwm.setPWM(cfg::CHANNEL[i], 0, 4096) != 0) ok = false;
      lastPWM[i] = 0xFFFF;
    }
    if (!ok) pcaReady = false;
  }
  return ok;
}
bool disableAllOutputs() {
  ++controlEpoch; ++poseRevision;
  digitalWrite(cfg::ENABLE_PIN, HIGH);
  digitalWrite(cfg::STEP_PIN, LOW);
  armed = false; halted = false; playing = false; waiting = false;
  streamRecording = false; streamPreMove = false; simFollowMode = false;
  motion.stop();
  mode = TEACH;
  return servosOff();
}
void haltWebMotion(const String &reason) {
  ++controlEpoch; ++poseRevision;
  motion.stop(); playing = waiting = false; halted = true;
  notice = reason;
}
bool writeServos() {
  const bool movingNow = motion.active || motion.live || (!webOwner && (mode == PLAY || mode == PLAY_STREAM));
  for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) {
    float deg = motion.current.servo[i];
    if (cfg::REVERSE_SERVO[i]) deg = 180.0f - deg;
    const float us = cfg::MIN_US[i] + (cfg::MAX_US[i] - cfg::MIN_US[i]) * deg / 180.0f;
    const uint16_t ticks = uint16_t(lroundf(us * cfg::SERVO_HZ * 4096.0f / 1000000.0f));
    if (movingNow) {
      if (ticks == lastPWM[i]) continue; // Xuat min tung 1 tick (~0.44 deg) khi dang chay
    } else if (lastPWM[i] != 0xFFFF && abs(int(ticks) - int(lastPWM[i])) <= 1) {
      continue; // Vung chet +-1 tick chong re khi dung yen
    }
    const uint16_t on = cfg::STAGGER_SERVO_PULSES ? i * 4096U / cfg::SERVO_COUNT : 0;
    if (pwm.setPWM(cfg::CHANNEL[i], on, (on + ticks) & 0x0FFF) != 0) {
      pcaReady = false;
      if (webOwner) haltWebMotion("Lỗi I2C/PCA9685. Kiểm tra dây rồi khởi động lại.");
      else { motion.stop(); mode = HOLD; simFollowMode = false; }
      return false;
    }
    lastPWM[i] = ticks;
  }
  lastServoWrite = micros();
  return true;
}

// ---- Spline & NVS ----
float catmullRom(float p0, float p1, float p2, float p3, float u) {
  const float u2 = u * u, u3 = u2 * u;
  return 0.5f * ((2.0f * p1) + (-p0 + p2) * u +
                 (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * u2 +
                 (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * u3);
}
void smoothStreamBuffer() {
  if (streamCount < 3) return;
  for (uint8_t pass = 0; pass < cfg::STREAM_SMOOTH_PASSES; ++pass) {
    for (uint8_t s = 0; s < cfg::SERVO_COUNT; ++s) {
      int16_t prev = streamBuf[0].deciDeg[s];
      for (uint16_t k = 1; k + 1 < streamCount; ++k) {
        const int16_t cur = streamBuf[k].deciDeg[s], nxt = streamBuf[k + 1].deciDeg[s];
        streamBuf[k].deciDeg[s] = int16_t((int32_t(prev) + 2 * int32_t(cur) + int32_t(nxt) + 2) / 4);
        prev = cur;
      }
    }
    int16_t prevB = streamBuf[0].base;
    for (uint16_t k = 1; k + 1 < streamCount; ++k) {
      const int16_t curB = streamBuf[k].base, nxtB = streamBuf[k + 1].base;
      streamBuf[k].base = int16_t((int32_t(prevB) + 2 * int32_t(curB) + int32_t(nxtB) + 2) / 4);
      prevB = curB;
    }
  }
}
void resampleStreamFromKeyframes(const uint16_t *kfIdx, const StreamFrame *kfVal, uint16_t kfCount) {
  for (uint16_t j = 0; j + 1 < kfCount; ++j) {
    const uint16_t j0 = (j == 0) ? 0 : (j - 1);
    const uint16_t j3 = (j + 2 < kfCount) ? (j + 2) : (kfCount - 1);
    const uint16_t t1 = kfIdx[j], t2 = kfIdx[j + 1];
    const float span = float(t2 - t1);
    for (uint16_t k = t1; k <= t2; ++k) {
      const float u = (span > 0.0f) ? float(k - t1) / span : 0.0f;
      streamBuf[k].base = int16_t(constrain(lroundf(catmullRom(kfVal[j0].base, kfVal[j].base, kfVal[j + 1].base, kfVal[j3].base, u)), cfg::BASE_MIN, cfg::BASE_MAX));
      for (uint8_t s = 0; s < cfg::SERVO_COUNT; ++s) {
        int16_t c = int16_t(constrain(lroundf(catmullRom(kfVal[j0].deciDeg[s], kfVal[j].deciDeg[s], kfVal[j + 1].deciDeg[s], kfVal[j3].deciDeg[s], u)),
                                      long(cfg::MIN_DEG[s]) * 10L, long(cfg::MAX_DEG[s]) * 10L));
        if (s == cfg::SERVO_COUNT - 1 && cfg::GRIPPER_AUTO_CLOSE && c >= cfg::GRIPPER_CLOSE_THRESHOLD * 10)
          c = cfg::GRIPPER_CLOSED_DEG * 10;
        streamBuf[k].deciDeg[s] = c;
      }
    }
  }
}
uint16_t simplifyAndSplineStream() {
  if (streamCount < 4) return streamCount;
  smoothStreamBuffer();
  static bool keep[cfg::MAX_STREAM_FRAMES];
  static uint16_t stA[64], stB[64];
  for (uint16_t i = 0; i < streamCount; ++i) keep[i] = false;
  keep[0] = true; keep[streamCount - 1] = true;
  const float baseDegPerStep = 360.0f / (cfg::STEP_PULSES_PER_REV * cfg::BASE_GEAR_RATIO);
  int sp = 0; stA[sp] = 0; stB[sp] = streamCount - 1; ++sp;
  while (sp > 0) {
    --sp; const uint16_t a = stA[sp], b = stB[sp];
    if (b <= a + 1) continue;
    float maxErr = 0.0f; uint16_t best = a; const float span = float(b - a);
    for (uint16_t i = a + 1; i < b; ++i) {
      const float u = float(i - a) / span;
      float err = fabsf(streamBuf[i].base - (streamBuf[a].base + (streamBuf[b].base - streamBuf[a].base) * u)) * baseDegPerStep;
      for (uint8_t s = 0; s < cfg::SERVO_COUNT; ++s) {
        const float aD = streamBuf[a].deciDeg[s] / 10.0f, bD = streamBuf[b].deciDeg[s] / 10.0f;
        const float sErr = fabsf(streamBuf[i].deciDeg[s] / 10.0f - (aD + (bD - aD) * u));
        if (sErr > err) err = sErr;
      }
      if (err > maxErr) { maxErr = err; best = i; }
    }
    if (maxErr > cfg::RDP_EPSILON_DEG && sp + 2 <= 64) {
      keep[best] = true; stA[sp] = a; stB[sp] = best; ++sp; stA[sp] = best; stB[sp] = b; ++sp;
    }
  }
  static uint16_t kfIdx[cfg::MAX_STREAM_FRAMES];
  static StreamFrame kfVal[cfg::MAX_STREAM_FRAMES];
  uint16_t kfCount = 0;
  for (uint16_t i = 0; i < streamCount; ++i) if (keep[i]) { kfIdx[kfCount] = i; kfVal[kfCount] = streamBuf[i]; ++kfCount; }
  if (kfCount < 2) return kfCount;
  resampleStreamFromKeyframes(kfIdx, kfVal, kfCount);
  if (storageReady && kfCount <= MAX_SAVED_KF) {
    savedStream = SavedStream{}; savedStream.totalFrames = streamCount; savedStream.kfCount = kfCount;
    for (uint16_t i = 0; i < kfCount; ++i) { savedStream.kfIdx[i] = kfIdx[i]; savedStream.kfVal[i] = kfVal[i]; }
    savedStream.checksum = savedStreamChecksum(savedStream);
    preferences.putBytes("stream", &savedStream, sizeof(savedStream));
  }
  return kfCount;
}
void persistPoints() {
  if (!storageReady) return;
  saved = SavedProgram{}; saved.count = pointCount;
  for (uint16_t i = 0; i < pointCount; ++i) saved.points[i] = points[i];
  saved.checksum = programChecksum(saved);
  if (preferences.putBytes("program", &saved, sizeof(saved)) == sizeof(saved)) {
    preferences.remove("stream"); dirty = false; blinkSaveLed(3);
  }
}
void loadSavedAtBoot() {
  if (!storageReady) return;
  if (preferences.getBytesLength("stream") == sizeof(savedStream) &&
      preferences.getBytes("stream", &savedStream, sizeof(savedStream)) == sizeof(savedStream) &&
      validSavedStream(savedStream)) {
    streamCount = savedStream.totalFrames;
    resampleStreamFromKeyframes(savedStream.kfIdx, savedStream.kfVal, savedStream.kfCount);
    pointCount = 0; return;
  }
  if (preferences.getBytesLength("program") == sizeof(saved) &&
      preferences.getBytes("program", &saved, sizeof(saved)) == sizeof(saved) && validProgram(saved)) {
    pointCount = saved.count;
    for (uint16_t i = 0; i < pointCount; ++i) points[i] = saved.points[i];
    ++revision;
  }
}

// ======== PHAN 1: CHE DO WEB (KHI CO DIEN THOAI BAT WI-FI ESP) ========
void reply(int code, const String &message) {
  server.sendHeader("Cache-Control", "no-store");
  server.send(code, "application/json; charset=utf-8", "{\"message\":\"" + message + "\"}");
}
bool numberArg(const char *name, long minValue, long maxValue, long &out) {
  if (!server.hasArg(name)) return false;
  String s = server.arg(name);
  if (!s.length() || s.length() > 12) return false;
  char *end; errno = 0;
  const long v = strtol(s.c_str(), &end, 10);
  if (errno || end == s.c_str() || *end || v < minValue || v > maxValue) return false;
  out = v; return true;
}
bool floatArg(const char *name, float minValue, float maxValue, float &out) {
  if (!server.hasArg(name)) return false;
  String s = server.arg(name);
  if (!s.length() || s.length() > 12) return false;
  char *end; errno = 0;
  const float v = strtof(s.c_str(), &end);
  if (errno || end == s.c_str() || *end || !isfinite(v) || v < minValue || v > maxValue) return false;
  out = v; return true;
}
bool idleRequired() {
  if (motion.active || motion.live || playing) { reply(409, "Robot đang chạy. Hãy dừng trước."); return false; }
  return true;
}
bool epochRequired() {
  long epoch;
  if (!numberArg("epoch", 0, 2147483647L, epoch) || uint32_t(epoch) != controlEpoch) {
    reply(409, "Lệnh đã cũ sau khi dừng. Đợi cập nhật trạng thái rồi thử lại."); return false;
  }
  return true;
}
bool readyRequired() {
  if (!epochRequired()) return false;
  if (!armed || halted || !pcaReady) { reply(409, "Cần bật điều khiển hoặc mở khóa sau khi dừng."); return false; }
  return idleRequired();
}
void startWebPoint() {
  waiting = false;
  motion.start(poseOf(points[playIndex]), points[playIndex].moveMs);
  ++poseRevision; lastTick = micros();
}
void sendStatus() {
  lastContact = millis();
  String json; json.reserve(1800);
  json = "{\"armed\":" + String(armed ? "true" : "false") +
         ",\"halted\":" + String(halted ? "true" : "false") +
         ",\"moving\":" + String(motion.active ? "true" : "false") +
         ",\"following\":" + String(motion.live ? "true" : "false") +
         ",\"playing\":" + String(playing ? "true" : "false") +
         ",\"pca\":" + String(pcaReady ? "true" : "false") +
         ",\"storage\":" + String(storageReady ? "true" : "false") +
         ",\"dirty\":" + String(dirty ? "true" : "false") +
         ",\"base\":" + String(motion.current.base) +
         ",\"targetBase\":" + String(motion.target().base) +
         ",\"poseRevision\":" + String(poseRevision) +
         ",\"baseMin\":" + String(cfg::BASE_MIN) + ",\"baseMax\":" + String(cfg::BASE_MAX) +
         ",\"pointCount\":" + String(pointCount) + ",\"maxPoints\":" + String(cfg::MAX_POINTS) +
         ",\"revision\":" + String(revision) + ",\"playIndex\":" + String(playIndex) +
         ",\"epoch\":" + String(controlEpoch) + ",\"notice\":\"" + notice + "\",\"servos\":[";
  for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) {
    if (i) json += ',';
    json += "{\"name\":\"" + String(cfg::SERVO_NAME[i]) + "\",\"value\":" + String(motion.current.servo[i], 1) +
            ",\"min\":" + String(cfg::MIN_DEG[i]) + ",\"max\":" + String(cfg::MAX_DEG[i]) +
            ",\"target\":" + String(motion.target().servo[i], 1) +
            ",\"channel\":" + String(cfg::CHANNEL[i]) + ",\"start\":" + String(cfg::START_DEG[i]) + "}";
  }
  json += "]}";
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json; charset=utf-8", json);
}
void setupWebRoutes() {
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
  server.on("/api/stop", HTTP_POST, []() { haltWebMotion("Đã dừng, giữ tư thế. Mở khóa để nhận lệnh mới."); reply(200, notice); });
  server.on("/api/release", HTTP_POST, []() {
    const bool ok = disableAllOutputs();
    notice = ok ? "Đã nhả động cơ." : "Lỗi I2C khi tắt xung servo.";
    reply(ok ? 200 : 503, notice);
  });
  server.on("/api/arm", HTTP_POST, []() {
    if (!epochRequired()) return;
    if (armed || !pcaReady || server.arg("zeroConfirmed") != "1") {
      reply(409, "Cần PCA9685 hoạt động và xác nhận đế đang tại mốc 0."); return;
    }
    Pose startNow;
    const bool hasFeedback = readPose(startNow);
    startNow.base = 0; // Nguoi dung da xac nhan de dang tai moc 0
    motion.current = hasFeedback ? startNow : initialPose();
    for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) lastPWM[i] = 0xFFFF;
    if (!writeServos()) { reply(503, notice); return; }
    digitalWrite(cfg::ENABLE_PIN, LOW);
    armed = true; halted = false; ++poseRevision; lastContact = millis();
    if (hasFeedback) {
      motion.start(initialPose(), cfg::ARM_RETURN_MS);
      lastTick = micros();
      notice = "Đã bật điều khiển Web — đang đưa êm về vị trí bắt đầu.";
    } else {
      notice = "Đã bật điều khiển Web.";
    }
    reply(200, notice);
  });
  server.on("/api/resume", HTTP_POST, []() {
    if (!epochRequired()) return;
    if (!armed || !pcaReady) { reply(409, "Cần bật điều khiển trước."); return; }
    halted = false; lastContact = millis(); notice = "Đã mở khóa."; reply(200, notice);
  });
  server.on("/api/live", HTTP_POST, []() {
    if (!epochRequired()) return;
    if (!armed || halted || !pcaReady) { reply(409, "Cần bật điều khiển hoặc mở khóa."); return; }
    if (motion.active || playing) { reply(409, "Robot đang chạy chuỗi."); return; }
    long mask;
    if (!numberArg("mask", 1, (1L << (cfg::SERVO_COUNT + 1)) - 1, mask)) { reply(400, "Chưa chọn khớp."); return; }
    Pose target = motion.target();
    for (uint8_t axis = 0; axis <= cfg::SERVO_COUNT; ++axis) {
      if (!(mask & (1L << axis))) continue;
      char key[] = "a0"; key[1] = '0' + axis;
      if (axis == 0) {
        long value;
        if (!numberArg(key, cfg::BASE_MIN, cfg::BASE_MAX, value)) { reply(400, "Mục tiêu ngoài giới hạn."); return; }
        target.base = value;
      } else {
        float value;
        if (!floatArg(key, float(cfg::MIN_DEG[axis - 1]), float(cfg::MAX_DEG[axis - 1]), value)) {
          reply(400, "Mục tiêu ngoài giới hạn."); return;
        }
        target.servo[axis - 1] = value;
      }
    }
    if (!motion.live) lastTick = micros();
    if (!motion.setLive(target)) { reply(400, "Tư thế không hợp lệ."); return; }
    lastContact = millis(); reply(200, "OK");
  });
  server.on("/api/move", HTTP_POST, []() {
    if (!readyRequired()) return;
    long axis, value, ms;
    if (!numberArg("axis", 0, 5, axis) || !numberArg("ms", cfg::MIN_MOVE_MS, cfg::MAX_MOVE_MS, ms) ||
        !numberArg("value", axis == 0 ? cfg::BASE_MIN : cfg::MIN_DEG[axis - 1],
                    axis == 0 ? cfg::BASE_MAX : cfg::MAX_DEG[axis - 1], value)) {
      reply(400, "Tham số không hợp lệ."); return;
    }
    Pose target = motion.current;
    if (axis == 0) target.base = value; else target.servo[axis - 1] = value;
    motion.start(target, ms); ++poseRevision; lastTick = micros(); lastContact = millis();
    notice = "Đang di chuyển."; reply(200, "Đang chạy.");
  });
  server.on("/api/move-group", HTTP_POST, []() {
    if (!readyRequired()) return;
    long mask, ms;
    if (!numberArg("mask", 1, (1L << (cfg::SERVO_COUNT + 1)) - 1, mask) ||
        !numberArg("ms", cfg::MIN_MOVE_MS, cfg::MAX_MOVE_MS, ms)) { reply(400, "Tham số không hợp lệ."); return; }
    Pose target = motion.current;
    for (uint8_t axis = 0; axis <= cfg::SERVO_COUNT; ++axis) {
      if (!(mask & (1L << axis))) continue;
      char key[] = "a0"; key[1] = '0' + axis;
      if (axis == 0) {
        long value;
        if (!numberArg(key, cfg::BASE_MIN, cfg::BASE_MAX, value)) { reply(400, "Mục tiêu ngoài giới hạn."); return; }
        target.base = value;
      } else {
        float value;
        if (!floatArg(key, float(cfg::MIN_DEG[axis - 1]), float(cfg::MAX_DEG[axis - 1]), value)) {
          reply(400, "Mục tiêu ngoài giới hạn."); return;
        }
        target.servo[axis - 1] = value;
      }
    }
    if (!motion.start(target, ms)) { reply(400, "Tư thế không hợp lệ."); return; }
    ++poseRevision; lastTick = micros(); lastContact = millis();
    notice = "Đang chạy nhóm."; reply(200, "Đã chạy nhóm.");
  });
  server.on("/api/start", HTTP_POST, []() {
    if (!readyRequired()) return;
    if (!motion.start(initialPose(), cfg::RETURN_START_MS)) { reply(422, "Lỗi góc khởi tạo."); return; }
    ++poseRevision; lastTick = micros(); lastContact = millis();
    notice = "Đang về vị trí bắt đầu."; reply(200, notice);
  });
  server.on("/api/record", HTTP_POST, []() {
    if (!readyRequired()) return;
    long moveMs, holdMs;
    if (pointCount >= cfg::MAX_POINTS) { reply(409, "Đã đầy danh sách điểm."); return; }
    if (!numberArg("ms", cfg::MIN_MOVE_MS, cfg::MAX_MOVE_MS, moveMs) ||
        !numberArg("hold", 0, cfg::MAX_HOLD_MS, holdMs)) { reply(400, "Thời gian không hợp lệ."); return; }
    Waypoint p; p.base = motion.current.base;
    for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) p.servo[i] = lroundf(motion.current.servo[i]);
    p.moveMs = moveMs; p.holdMs = holdMs; points[pointCount++] = p;
    streamCount = 0; dirty = true; ++revision;
    reply(200, "Đã ghi tư thế.");
  });
  server.on("/api/delete", HTTP_POST, []() {
    if (!idleRequired()) return;
    long idx;
    if (!pointCount || !numberArg("index", 0, pointCount - 1, idx)) { reply(400, "Điểm không tồn tại."); return; }
    for (uint16_t i = idx; i + 1 < pointCount; ++i) points[i] = points[i + 1];
    --pointCount; dirty = true; ++revision; reply(200, "Đã xóa điểm.");
  });
  server.on("/api/clear", HTTP_POST, []() {
    if (!idleRequired()) return;
    pointCount = 0; streamCount = 0; dirty = true; ++revision; reply(200, "Đã xóa chuỗi RAM.");
  });
  server.on("/api/save", HTTP_POST, []() {
    if (!idleRequired()) return;
    if (!storageReady) { reply(503, "NVS chưa sẵn sàng."); return; }
    persistPoints(); reply(200, "Đã lưu chuỗi vào bộ nhớ ESP32.");
  });
  server.on("/api/load", HTTP_POST, []() {
    if (!idleRequired()) return;
    if (!storageReady || preferences.getBytesLength("program") != sizeof(saved) ||
        preferences.getBytes("program", &saved, sizeof(saved)) != sizeof(saved) || !validProgram(saved)) {
      reply(404, "Chưa có chuỗi điểm hợp lệ trong bộ nhớ."); return;
    }
    pointCount = saved.count;
    for (uint16_t i = 0; i < pointCount; ++i) points[i] = saved.points[i];
    dirty = false; ++revision; reply(200, "Đã nạp chuỗi từ bộ nhớ.");
  });
  server.on("/api/play", HTTP_POST, []() {
    if (!readyRequired()) return;
    long loop;
    if (!pointCount || !numberArg("loop", 0, 1, loop)) { reply(400, "Cần ít nhất 1 điểm."); return; }
    repeatPlayback = (loop == 1); playIndex = 0; playing = true; lastContact = millis();
    startWebPoint(); notice = "Đang playback."; reply(200, "Đang chạy chuỗi.");
  });
  server.onNotFound([]() { reply(404, "Không tìm thấy đường dẫn."); });
}

void serviceWebMotion() {
  if (!armed || halted) return;
  if ((motion.active || motion.live) && uint32_t(micros() - lastTick) >= cfg::TICK_US) {
    lastTick = micros();
    const int32_t prev = motion.current.base;
    if (motion.active) motion.advance(); else motion.advanceLive();
    stepPulse(motion.current.base - prev);
    if ((!motion.active && !motion.live) || uint32_t(micros() - lastServoWrite) >= cfg::SERVO_UPDATE_US)
      if (!writeServos()) return;
    if (!motion.active && !motion.live) {
      if (playing) { waiting = true; waitStart = millis(); }
      else notice = "Đã đến vị trí lệnh.";
    }
  }
  if (playing && waiting && uint32_t(millis() - waitStart) >= points[playIndex].holdMs) {
    if (++playIndex >= pointCount) {
      if (repeatPlayback) playIndex = 0;
      else { playing = waiting = false; notice = "Đã chạy hết chuỗi."; return; }
    }
    startWebPoint();
  }
}

// ======== PHAN 2: CHE DO 3 NUT BAM + ISAAC SIM (KHI KHONG CO DIEN THOAI BAT AP) ========
void recordPointBtn() {
  if (pointCount >= cfg::MAX_POINTS) return;
  Pose pose;
  if (!readPose(pose)) return;
  pose.servo[cfg::SERVO_COUNT - 1] = applyAutoGrip(pose.servo[cfg::SERVO_COUNT - 1]);
  Waypoint p; p.base = pose.base;
  for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) p.servo[i] = lroundf(pose.servo[i]);
  p.moveMs = cfg::DEFAULT_MOVE_MS; p.holdMs = cfg::DEFAULT_HOLD_MS;
  points[pointCount++] = p; ++revision; pulseSaveLed();
}
void startStreamRecording() {
  Pose now;
  if (!readPose(now)) return;
  pointCount = 0; streamCount = 0;
  streamBuf[0].base = int16_t(constrain(now.base, int32_t(-32000), int32_t(32000)));
  for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) {
    const float v = (i == cfg::SERVO_COUNT - 1) ? applyAutoGrip(now.servo[i]) : now.servo[i];
    streamFiltered[i] = v; streamBuf[0].deciDeg[i] = int16_t(lroundf(v * 10.0f));
  }
  streamCount = 1; streamRecording = true; lastSampleAt = millis();
}
void stopStreamRecording() {
  streamRecording = false; simplifyAndSplineStream(); blinkSaveLed(3);
}
void serviceStreamRecord() {
  if (mode != TEACH || !streamRecording) return;
  const uint32_t nowMs = millis();
  if (uint32_t(nowMs - lastSampleAt) < cfg::STREAM_SAMPLE_MS) return;
  lastSampleAt = nowMs;
  Pose p; if (!readPose(p)) return;
  streamBuf[streamCount].base = int16_t(constrain(p.base, int32_t(-32000), int32_t(32000)));
  for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) {
    const float rawDeg = (i == cfg::SERVO_COUNT - 1) ? applyAutoGrip(p.servo[i]) : p.servo[i];
    streamFiltered[i] += cfg::STREAM_EMA_ALPHA * (rawDeg - streamFiltered[i]);
    streamBuf[streamCount].deciDeg[i] = int16_t(lroundf(streamFiltered[i] * 10.0f));
  }
  if (++streamCount >= cfg::MAX_STREAM_FRAMES) stopStreamRecording();
}
void startBtnLeg(uint32_t ms) { waiting = false; motion.start(poseOf(points[playIndex]), ms); lastTick = micros(); }
void startSimFollow() {
  if (!pcaReady) return;
  Pose now; motion.current = readPose(now) ? now : initialPose();
  for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) lastPWM[i] = 0xFFFF;
  if (!writeServos()) return;
  digitalWrite(cfg::ENABLE_PIN, LOW); simFollowMode = true; mode = HOLD; lastTick = micros();
}
void startStreamPlayback(bool loop) {
  if (streamCount < 2 || !pcaReady) return;
  if (mode == TEACH) {
    Pose now; if (!readPose(now)) return;
    motion.current = now;
    for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) lastPWM[i] = 0xFFFF;
    if (!writeServos()) return;
    digitalWrite(cfg::ENABLE_PIN, LOW);
  }
  simFollowMode = false; repeatPlayback = loop;
  Pose first = motion.current; first.base = streamBuf[0].base;
  for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) first.servo[i] = streamBuf[0].deciDeg[i] / 10.0f;
  motion.start(first, cfg::RETURN_MS); lastTick = micros(); streamPreMove = true; mode = PLAY_STREAM;
}
void startBtnPlayback(bool loop) {
  if (streamCount >= 2 && pointCount == 0) { startStreamPlayback(loop); return; }
  if (!pointCount) { startSimFollow(); return; }
  if (!pcaReady) return;
  if (mode == TEACH) {
    Pose now; if (!readPose(now)) return;
    motion.current = now;
    for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) lastPWM[i] = 0xFFFF;
    if (!writeServos()) return;
    digitalWrite(cfg::ENABLE_PIN, LOW);
  }
  simFollowMode = false; repeatPlayback = loop; playIndex = 0; mode = PLAY;
  startBtnLeg(cfg::RETURN_MS);
}
void goStartAndTeach() {
  if (!pcaReady) { disableAllOutputs(); return; }
  motion.stop(); waiting = false; simFollowMode = false;
  Pose cur; if (mode == TEACH && readPose(cur)) motion.current = cur;
  for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) lastPWM[i] = 0xFFFF;
  if (!writeServos()) return;
  digitalWrite(cfg::ENABLE_PIN, LOW);
  motion.start(initialPose(), cfg::RETURN_START_MS); lastTick = micros();
  while (motion.active) {
    pollAs5600();
    if (uint32_t(micros() - lastTick) >= cfg::TICK_US) {
      lastTick = micros(); const int32_t prev = motion.current.base; motion.advance();
      stepPulse(motion.current.base - prev);
      if (!motion.active || uint32_t(micros() - lastServoWrite) >= cfg::SERVO_UPDATE_US)
        if (!writeServos()) return;
    }
    digitalWrite(cfg::LED_TEACH, (millis() / 150) % 2); delay(1);
  }
  pointCount = 0; streamCount = 0; disableAllOutputs();
}
void serviceBtnMotion() {
  if (simFollowMode) {
    if (!motion.live || uint32_t(micros() - lastTick) < cfg::TICK_US) return;
    lastTick = micros(); const int32_t prev = motion.current.base; motion.advanceLive();
    stepPulse(motion.current.base - prev);
    if (!motion.live || uint32_t(micros() - lastServoWrite) >= cfg::SERVO_UPDATE_US) writeServos();
    return;
  }
  if (mode == PLAY) {
    if (motion.active && uint32_t(micros() - lastTick) >= cfg::TICK_US) {
      lastTick = micros(); const int32_t prev = motion.current.base; motion.advance();
      stepPulse(motion.current.base - prev);
      if (!motion.active || uint32_t(micros() - lastServoWrite) >= cfg::SERVO_UPDATE_US)
        if (!writeServos()) return;
      if (!motion.active) { waiting = true; waitStart = millis(); }
    }
    if (waiting && uint32_t(millis() - waitStart) >= points[playIndex].holdMs) {
      if (++playIndex >= pointCount) {
        if (repeatPlayback) playIndex = 0;
        else { mode = HOLD; waiting = false; return; }
      }
      startBtnLeg(points[playIndex].moveMs);
    }
    return;
  }
  if (mode == PLAY_STREAM) {
    if (streamPreMove) {
      if (motion.active && uint32_t(micros() - lastTick) >= cfg::TICK_US) {
        lastTick = micros(); const int32_t prev = motion.current.base; motion.advance();
        stepPulse(motion.current.base - prev);
        if (!motion.active || uint32_t(micros() - lastServoWrite) >= cfg::SERVO_UPDATE_US)
          if (!writeServos()) return;
      }
      if (!motion.active) {
        streamPreMove = false;
        for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) streamVel[i] = 0.0f;
        streamBasePos = float(motion.current.base); streamBaseVel = 0.0f;
        lastTick = micros(); streamPlayStart = millis();
      }
      return;
    }
    if (uint32_t(micros() - lastTick) >= cfg::TICK_US) {
      lastTick = micros();
      const uint32_t el = millis() - streamPlayStart, idxS = el / cfg::STREAM_SAMPLE_MS;
      if (idxS + 1 < streamCount) {
        const float fS = float(el % cfg::STREAM_SAMPLE_MS) / float(cfg::STREAM_SAMPLE_MS);
        const float targetB = streamBuf[idxS].base + (streamBuf[idxS + 1].base - streamBuf[idxS].base) * fS;
        const float dtS = cfg::TICK_US / 1000000.0f, errB = targetB - streamBasePos;
        const float desV = (errB >= 0 ? 1.0f : -1.0f) * fminf(float(cfg::BASE_MAX_PPS), sqrtf(2.0f * cfg::BASE_MAX_ACCEL * fabsf(errB)));
        const float dvB = cfg::BASE_MAX_ACCEL * dtS;
        streamBaseVel += fmaxf(-dvB, fminf(dvB, desV - streamBaseVel));
        streamBasePos = constrain(streamBasePos + streamBaseVel * dtS, float(cfg::BASE_MIN), float(cfg::BASE_MAX));
        const int32_t delta = int32_t(lroundf(streamBasePos)) - motion.current.base;
        if (delta != 0) { motion.current.base += (delta > 0 ? 1 : -1); stepPulse(delta); }
      }
    }
    if (uint32_t(micros() - lastServoWrite) < cfg::SERVO_UPDATE_US) return;
    const float dt = cfg::SERVO_UPDATE_US / 1000000.0f;
    const uint32_t el = millis() - streamPlayStart, idx = el / cfg::STREAM_SAMPLE_MS;
    if (idx + 1 >= streamCount) {
      for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) {
        motion.current.servo[i] = streamBuf[streamCount - 1].deciDeg[i] / 10.0f; streamVel[i] = 0.0f;
      }
      if (!writeServos()) return;
      if (repeatPlayback) {
        Pose first = motion.current; first.base = streamBuf[0].base;
        for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) first.servo[i] = streamBuf[0].deciDeg[i] / 10.0f;
        motion.start(first, 2000); lastTick = micros(); streamPreMove = true;
      } else mode = HOLD;
      return;
    }
    const float frac = float(el % cfg::STREAM_SAMPLE_MS) / float(cfg::STREAM_SAMPLE_MS);
    for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) {
      const float target = (streamBuf[idx].deciDeg[i] + (streamBuf[idx + 1].deciDeg[i] - streamBuf[idx].deciDeg[i]) * frac) / 10.0f;
      const float err = target - motion.current.servo[i];
      const float desV = (err >= 0 ? 1.0f : -1.0f) * fminf(cfg::STREAM_MAX_DPS, sqrtf(2.0f * cfg::STREAM_MAX_ACCEL * fabsf(err)));
      const float dv = cfg::STREAM_MAX_ACCEL * dt;
      streamVel[i] += fmaxf(-dv, fminf(dv, desV - streamVel[i]));
      motion.current.servo[i] = constrain(motion.current.servo[i] + streamVel[i] * dt, float(cfg::MIN_DEG[i]), float(cfg::MAX_DEG[i]));
    }
    writeServos();
  }
}

void handleButtons() {
  const BtnEvent teach = btnTeach.update(), save = btnSave.update(), rep = btnRepeat.update();
  if (teach != NONE) {
    if (teach == LONG_PRESS) goStartAndTeach();
    else { pointCount = 0; streamCount = 0; disableAllOutputs(); }
    return;
  }
  if (save != NONE && mode == TEACH) {
    if (streamRecording) stopStreamRecording();
    else if (save == LONG_PRESS) { if (pointCount > 0) persistPoints(); else startStreamRecording(); }
    else { streamCount = 0; recordPointBtn(); }
    return;
  }
  if (rep != NONE) {
    if (streamRecording) { stopStreamRecording(); startStreamPlayback(rep == LONG_PRESS); }
    else if (mode == PLAY || mode == PLAY_STREAM || simFollowMode) {
      motion.stop(); waiting = false; streamPreMove = false; simFollowMode = false; mode = HOLD;
    } else startBtnPlayback(rep == LONG_PRESS);
  }
}

// ---- MQTT & Tu dong chuyen AP (Web) <-> STA (Nut bam + Isaac Sim) ----
void onMqttMessage(char *topic, byte *payload, unsigned int length) {
  if (webOwner || !simFollowMode || strcmp(topic, topicCmd) != 0 || length >= 96) return;
  char msg[96]; memcpy(msg, payload, length); msg[length] = 0;
  long b = 0; float s[cfg::SERVO_COUNT] = {};
  if (sscanf(msg, "%ld,%f,%f,%f,%f,%f", &b, &s[0], &s[1], &s[2], &s[3], &s[4]) != 6) return;
  Pose target; target.base = constrain(int32_t(b), cfg::BASE_MIN, cfg::BASE_MAX);
  for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) target.servo[i] = constrain(s[i], float(cfg::MIN_DEG[i]), float(cfg::MAX_DEG[i]));
  if (!motion.live) lastTick = micros();
  motion.setLive(target);
}
void ensureMqtt() {
  if ((!webOwner && (mode == PLAY || mode == PLAY_STREAM)) || (webOwner && (armed || motion.active || motion.live || playing))) return;
  if (WiFi.status() != WL_CONNECTED || mqtt.connected()) return;
  if (uint32_t(millis() - lastReconnect) < 4000) return;
  lastReconnect = millis();
  char clientId[40];
  snprintf(clientId, sizeof(clientId), "esp32_all_%lu", (unsigned long)(millis() & 0xFFFF));
  if (mqtt.connect(clientId)) {
    wifiClient.setNoDelay(true);
    mqtt.subscribe(topicCmd);
  }
}
const char *currentRobotStateTag() {
  if (webOwner) {
    if (halted) return "WEB_STOP";
    if (!armed) return "WEB_IDLE";
    if (playing) return "WEB_REPEAT";
    if (motion.live || motion.active) return "WEB_LIVE";
    return "WEB_READY";
  }
  if (simFollowMode) return "SIM_TO_REAL";
  if (streamRecording) return "RECORDING";
  if (mode == TEACH) return "TEACH";
  if (mode == PLAY) return repeatPlayback ? "REPEAT_LOOP" : "REPEAT_PTS";
  if (mode == PLAY_STREAM) return repeatPlayback ? "REPEAT_SPLINE_LOOP" : "REPEAT_SPLINE";
  return "HOLD";
}
void publishState() {
  if (!mqtt.connected() || (!webOwner && simFollowMode) || uint32_t(millis() - lastPub) < cfg::MQTT_PUB_MS) return;
  lastPub = millis();
  Pose p = motion.current;
  if (!webOwner && mode == TEACH) {
    Pose raw; if (!readPose(raw)) return;
    p.base = raw.base;
    for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) {
      liveFiltered[i] += 0.75f * (raw.servo[i] - liveFiltered[i]);
      p.servo[i] = liveFiltered[i];
    }
  }
  char out[112];
  snprintf(out, sizeof(out), "%ld,%.1f,%.1f,%.1f,%.1f,%.1f,%s",
           (long)p.base, p.servo[0], p.servo[1], p.servo[2], p.servo[3], p.servo[4], currentRobotStateTag());
  mqtt.publish(topicState, out);
}

void updateModeSwitch() {
  const uint8_t clients = WiFi.softAPgetStationNum();
  if (clients > 0) {
    apLostSince = 0;
    if (!webOwner) {
      disableAllOutputs();
      webOwner = true;
      notice = "Đã chuyển sang chế độ WEB (điện thoại đang nối RobotArm-Teach).";
      say("-> Chuyen sang che do WEB (192.168.4.1)");
    }
  } else if (webOwner) {
    if (apLostSince == 0) apLostSince = millis();
    else if (uint32_t(millis() - apLostSince) >= 2000) {
      disableAllOutputs();
      webOwner = false;
      apLostSince = 0;
      say("-> Khong con dien thoai noi AP: quay ve che do 3 NUT BAM + ISAAC SIM.");
    }
  }
}

void updateLeds() {
  const uint32_t now = millis();
  if (mqtt.connected()) digitalWrite(2, HIGH);
  else if (WiFi.status() == WL_CONNECTED) digitalWrite(2, (now / 150) % 2);
  else digitalWrite(2, LOW);

  if (webOwner) {
    digitalWrite(cfg::LED_TEACH, armed ? LOW : ((now / 500) % 2));
    digitalWrite(cfg::LED_SAVE, LOW);
    digitalWrite(cfg::LED_REPEAT, (armed && !halted) ? HIGH : LOW);
    return;
  }
  digitalWrite(cfg::LED_TEACH, mode == TEACH ? HIGH : LOW);
  if (streamRecording) digitalWrite(cfg::LED_SAVE, (now / 200) % 2);
  else if (saveLedBlinks > 0) {
    if (int32_t(now - saveLedToggleAt) >= 0) {
      saveLedOn = !saveLedOn; digitalWrite(cfg::LED_SAVE, saveLedOn ? HIGH : LOW);
      --saveLedBlinks; saveLedToggleAt = now + 120;
    }
  } else if (saveLedOn && int32_t(now - saveLedUntil) >= 0) {
    saveLedOn = false; digitalWrite(cfg::LED_SAVE, LOW);
  } else if (!saveLedOn) {
    digitalWrite(cfg::LED_SAVE, LOW);
  }
  if (mode == PLAY || mode == PLAY_STREAM || simFollowMode) digitalWrite(cfg::LED_REPEAT, HIGH);
  else if (mode == HOLD) digitalWrite(cfg::LED_REPEAT, (now / 300) % 2);
  else digitalWrite(cfg::LED_REPEAT, LOW);
}

void startStaConnect() {
  if (cfg::WIFI_SSID[0] == '\0' || strcmp(cfg::WIFI_SSID, "TEN-WIFI") == 0) return;
  if (cfg::WIFI_PASS[0] == '\0') WiFi.begin(cfg::WIFI_SSID);
  else WiFi.begin(cfg::WIFI_SSID, cfg::WIFI_PASS);
  staConnecting = true;
  staAttemptAt = millis();
}
void serviceStaWifi() {
  if (cfg::WIFI_SSID[0] == '\0' || strcmp(cfg::WIFI_SSID, "TEN-WIFI") == 0) return;
  const uint32_t now = millis();
  if (WiFi.status() == WL_CONNECTED) {
    staConnecting = false;
    return;
  }
  if (staConnecting) {
    // Sau 6 giay khong thay Wi-Fi nha -> dung quet STA de AP RobotArm-Teach on dinh 100%.
    if (uint32_t(now - staAttemptAt) >= 6000) {
      WiFi.disconnect(false, false);
      staConnecting = false;
      staNextRetryAt = now + 30000;
    }
  } else if (!webOwner && int32_t(now - staNextRetryAt) >= 0) {
    startStaConnect();
  }
}

void setup() {
  Serial.begin(115200);
  snprintf(topicState, sizeof(topicState), "robotarm/%s/state", cfg::MQTT_ROOM);
  snprintf(topicCmd, sizeof(topicCmd), "robotarm/%s/cmd", cfg::MQTT_ROOM);
  digitalWrite(cfg::ENABLE_PIN, HIGH); pinMode(cfg::ENABLE_PIN, OUTPUT);
  pinMode(cfg::STEP_PIN, OUTPUT); pinMode(cfg::DIR_PIN, OUTPUT);
  pinMode(cfg::LED_TEACH, OUTPUT); pinMode(cfg::LED_SAVE, OUTPUT); pinMode(cfg::LED_REPEAT, OUTPUT);
  pinMode(2, OUTPUT); digitalWrite(2, LOW);
  btnTeach.begin(); btnSave.begin(); btnRepeat.begin();

  analogReadResolution(12);
  for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) {
    pinMode(cfg::POT_PIN[i], INPUT);
    analogSetPinAttenuation(cfg::POT_PIN[i], ADC_11db);
  }
  Wire.begin(cfg::SDA_PIN, cfg::SCL_PIN);
  Wire.setTimeOut(20);
  pcaReady = pwm.begin();
  if (pcaReady) {
    pwm.setPWMFreq(cfg::SERVO_HZ);
    for (uint8_t i = 0; i < 16; ++i) if (pwm.setPWM(i, 0, 4096) != 0) pcaReady = false;
  }
  initAs5600();
  storageReady = preferences.begin("robotarm_btn", false);
  loadSavedAtBoot();
  disableAllOutputs();

  // Che do kep: vua phat AP (RobotArm-Teach cho Web) vua noi STA (Wi-Fi nha/4G cho Isaac Sim).
  WiFi.mode(WIFI_AP_STA);
  WiFi.setSleep(false);
  WiFi.setAutoReconnect(false);
  WiFi.softAP(cfg::WIFI_NAME, cfg::WIFI_PASSWORD, 1, 0, 4);
  startStaConnect();
  setupWebRoutes();
  server.begin();
  mqtt.setServer(cfg::MQTT_HOST, cfg::MQTT_PORT);
  mqtt.setCallback(onMqttMessage);
  say("ALL-IN-ONE san sang! Khong noi AP = 3 nut + Isaac Sim | Noi AP RobotArm-Teach = Web 192.168.4.1.");
}

void loop() {
  if (!webOwner) pollAs5600();
  updateModeSwitch();
  serviceStaWifi();
  ensureMqtt();
  if (uint32_t(millis() - lastMqttLoop) >= 5) {
    lastMqttLoop = millis();
    mqtt.loop();
  }
  if (webOwner) {
    if (armed && !halted && uint32_t(millis() - lastContact) > cfg::LINK_TIMEOUT_MS)
      haltWebMotion("Mất kết nối web. Đã dừng và giữ tư thế.");
    server.handleClient();
    serviceWebMotion();
  } else {
    handleButtons();
    serviceStreamRecord();
    serviceBtnMotion();
  }
  publishState();
  updateLeds();
  delay(1);
}
