// Robot Arm: Teach & Playback (3 nut + 3 LED + AS5600 + 5 bien tro) DONG BO TRUC TIEP VOI ISAAC SIM (MQTT).
// - Che do TEACH (mac dinh): nha luc cam tay day -> Isaac Sim mua theo thoi gian thuc (Real -> Sim).
//   * Bam ngan SAVE: ghi tung diem (giu SAVE >1.5s luu NVS).
//   * Giu SAVE >1.5s (khi chua co diem): GHI CHUYEN DONG LIEN TUC (Spline + tu luu NVS).
// - Bam REPEAT:
//   * Neu da day (co diem / ghi lien tuc): robot that PHAT LAI dong thoi Isaac Sim CUNG PHAT LAI theo!
//   * Neu vua bam TEACH xoa trang (chua bam SAVE): tu bat che do SIM -> REAL (robot chay theo Isaac Sim)!
// - Giu TEACH >1.5s: ve cham vi tri bat dau (START_DEG) roi nha luc.
#include <Arduino.h>
#include <WiFi.h>
#include <Wire.h>
#include <Preferences.h>
#include <PubSubClient.h>
#include <Adafruit_PWMServoDriver.h>
#include <stdio.h>
#include <string.h>
#include "Config.h"
#include "Motion.h"
#include "Program.h"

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
        longSent = true;
        return LONG_PRESS;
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

Mode mode = TEACH;
bool simFollowMode = false; // true khi dang chay SIM -> REAL (nhan lenh MQTT tu Isaac Sim)
uint16_t pointCount = 0, playIndex = 0, streamCount = 0, lastPWM[cfg::SERVO_COUNT];
bool pcaReady = false, asReady = false, storageReady = false;
bool waiting = false, repeatPlayback = false, streamRecording = false, streamPreMove = false;
uint16_t asLastRaw = 0;
int32_t asMultiRaw = 0;
uint32_t lastTick = 0, lastServoWrite = 0, waitStart = 0, lastSampleAt = 0, streamPlayStart = 0;
uint32_t lastPub = 0, lastMqttLoop = 0, lastReconnect = 0, lastAsPoll = 0;
float streamFiltered[cfg::SERVO_COUNT] = {};
float streamVel[cfg::SERVO_COUNT] = {};
float liveFiltered[cfg::SERVO_COUNT] = {60, 120, 120, 90, 90};
float streamBasePos = 0.0f, streamBaseVel = 0.0f;
char topicState[64], topicCmd[64];

uint32_t saveLedUntil = 0, saveLedToggleAt = 0;
uint8_t saveLedBlinks = 0;
bool saveLedOn = false;

void say(const char *m) { Serial.println(m); }

void pulseSaveLed(uint32_t ms = cfg::SAVE_LED_MS) {
  saveLedBlinks = 0; saveLedOn = true; saveLedUntil = millis() + ms;
  digitalWrite(cfg::LED_SAVE, HIGH);
}
void blinkSaveLed(uint8_t times) {
  saveLedBlinks = times * 2; saveLedOn = false; saveLedUntil = 0; saveLedToggleAt = millis();
}

inline float applyAutoGrip(float deg) {
  if (cfg::GRIPPER_AUTO_CLOSE && deg >= cfg::GRIPPER_CLOSE_THRESHOLD)
    return float(cfg::GRIPPER_CLOSED_DEG);
  return deg;
}

bool readAs5600Reg(uint8_t reg, uint8_t *buf, uint8_t len) {
  Wire.beginTransmission(cfg::AS5600_ADDR);
  Wire.write(reg);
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
  if (diff > 2048) diff -= 4096;
  else if (diff < -2048) diff += 4096;
  asMultiRaw += diff;
  asLastRaw = raw;
}

int32_t baseStepsFromAs5600() {
  float steps = float(asMultiRaw) * cfg::STEP_PULSES_PER_REV / 4096.0f;
  if (cfg::AS5600_REVERSE) steps = -steps;
  return constrain(int32_t(lroundf(steps)), cfg::BASE_MIN, cfg::BASE_MAX);
}

void initAs5600() {
  if (!cfg::USE_AS5600) return;
  uint8_t st = 0; uint16_t raw = 0;
  if (!readAs5600Reg(0x0B, &st, 1) || !readAs5600Raw(raw)) {
    asReady = false; say("Khong tim thay AS5600 tai 0x36 (van chay 5 servo)."); return;
  }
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
    const float deg = cfg::CAL_DEG_A[s] + (int(mv) - int(cfg::CAL_MV_A[s])) * slope;
    out.servo[s] = constrain(deg, float(cfg::MIN_DEG[s]), float(cfg::MAX_DEG[s]));
  }
  return ok;
}

void servosOff() {
  if (!pcaReady) return;
  for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) {
    if (pwm.setPWM(cfg::CHANNEL[i], 0, 4096) != 0) pcaReady = false;
    lastPWM[i] = 0xFFFF;
  }
}

void releaseOutputs() {
  digitalWrite(cfg::ENABLE_PIN, HIGH);
  digitalWrite(cfg::STEP_PIN, LOW);
  motion.stop();
  waiting = false;
  streamRecording = false;
  streamPreMove = false;
  simFollowMode = false;
  servosOff();
  mode = TEACH;
}

bool writeServos() {
  for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) {
    float deg = motion.current.servo[i];
    if (cfg::REVERSE_SERVO[i]) deg = 180.0f - deg;
    const float us = cfg::MIN_US[i] + (cfg::MAX_US[i] - cfg::MIN_US[i]) * deg / 180.0f;
    const uint16_t ticks = uint16_t(lroundf(us * cfg::SERVO_HZ * 4096.0f / 1000000.0f));
    if (ticks == lastPWM[i]) continue;
    const uint16_t on = cfg::STAGGER_SERVO_PULSES ? i * 4096U / cfg::SERVO_COUNT : 0;
    if (pwm.setPWM(cfg::CHANNEL[i], on, (on + ticks) & 0x0FFF) != 0) {
      pcaReady = false; motion.stop(); mode = HOLD; simFollowMode = false;
      say("LOI I2C/PCA9685."); return false;
    }
    lastPWM[i] = ticks;
  }
  lastServoWrite = micros();
  return true;
}

void stepPulse(int32_t delta) {
  if (delta == 0) return;
  digitalWrite(cfg::DIR_PIN, (delta > 0) != cfg::REVERSE_STEP ? HIGH : LOW);
  delayMicroseconds(5);
  digitalWrite(cfg::STEP_PIN, HIGH);
  delayMicroseconds(5);
  digitalWrite(cfg::STEP_PIN, LOW);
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
      const float bVal = catmullRom(kfVal[j0].base, kfVal[j].base, kfVal[j + 1].base, kfVal[j3].base, u);
      streamBuf[k].base = int16_t(constrain(lroundf(bVal), cfg::BASE_MIN, cfg::BASE_MAX));
      for (uint8_t s = 0; s < cfg::SERVO_COUNT; ++s) {
        const float sVal = catmullRom(kfVal[j0].deciDeg[s], kfVal[j].deciDeg[s],
                                      kfVal[j + 1].deciDeg[s], kfVal[j3].deciDeg[s], u);
        int16_t clamped = int16_t(constrain(lroundf(sVal), long(cfg::MIN_DEG[s]) * 10L, long(cfg::MAX_DEG[s]) * 10L));
        if (s == cfg::SERVO_COUNT - 1 && cfg::GRIPPER_AUTO_CLOSE && clamped >= cfg::GRIPPER_CLOSE_THRESHOLD * 10)
          clamped = cfg::GRIPPER_CLOSED_DEG * 10;
        streamBuf[k].deciDeg[s] = clamped;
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
    --sp;
    const uint16_t a = stA[sp], b = stB[sp];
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
      keep[best] = true;
      stA[sp] = a; stB[sp] = best; ++sp;
      stA[sp] = best; stB[sp] = b; ++sp;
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
    preferences.remove("stream");
    blinkSaveLed(3);
    say("Da luu chuoi tung diem vao NVS.");
  }
}

void loadSaved() {
  if (!storageReady) return;
  if (preferences.getBytesLength("stream") == sizeof(savedStream) &&
      preferences.getBytes("stream", &savedStream, sizeof(savedStream)) == sizeof(savedStream) &&
      validSavedStream(savedStream)) {
    streamCount = savedStream.totalFrames;
    resampleStreamFromKeyframes(savedStream.kfIdx, savedStream.kfVal, savedStream.kfCount);
    pointCount = 0;
    say("Da nap doan ghi lien tuc tu NVS.");
    return;
  }
  if (preferences.getBytesLength("program") == sizeof(saved) &&
      preferences.getBytes("program", &saved, sizeof(saved)) == sizeof(saved) && validProgram(saved)) {
    pointCount = saved.count;
    for (uint16_t i = 0; i < pointCount; ++i) points[i] = saved.points[i];
    say("Da nap chuoi tung diem tu NVS.");
  }
}

// ---- Teach & Playback ----
void recordPoint() {
  if (pointCount >= cfg::MAX_POINTS) { say("Day danh sach diem."); return; }
  Pose pose;
  if (!readPose(pose)) { say("Chua bat nguon 12V hoac loi day bien tro."); return; }
  pose.servo[cfg::SERVO_COUNT - 1] = applyAutoGrip(pose.servo[cfg::SERVO_COUNT - 1]);
  Waypoint p; p.base = pose.base;
  for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) p.servo[i] = lroundf(pose.servo[i]);
  p.moveMs = cfg::DEFAULT_MOVE_MS; p.holdMs = cfg::DEFAULT_HOLD_MS;
  points[pointCount++] = p;
  pulseSaveLed();
  Serial.print("Da ghi diem "); Serial.println(pointCount);
}

void startStreamRecording() {
  Pose now;
  if (!readPose(now)) { say("Chua bat 12V. Khong the ghi lien tuc."); return; }
  pointCount = 0; streamCount = 0;
  streamBuf[0].base = int16_t(constrain(now.base, int32_t(-32000), int32_t(32000)));
  for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) {
    const float v = (i == cfg::SERVO_COUNT - 1) ? applyAutoGrip(now.servo[i]) : now.servo[i];
    streamFiltered[i] = v;
    streamBuf[0].deciDeg[i] = int16_t(lroundf(v * 10.0f));
  }
  streamCount = 1; streamRecording = true; lastSampleAt = millis();
  say("=== BAT DAU GHI LIEN TUC (dong bo len Isaac Sim) ===");
}

void stopStreamRecording() {
  streamRecording = false;
  const uint16_t kf = simplifyAndSplineStream();
  blinkSaveLed(3);
  Serial.print("=== DUNG GHI LIEN TUC: "); Serial.print(streamCount);
  Serial.print(" khung -> "); Serial.print(kf); say(" keyframe (Spline).");
}

void serviceStreamRecord() {
  if (mode != TEACH || !streamRecording) return;
  const uint32_t nowMs = millis();
  if (uint32_t(nowMs - lastSampleAt) < cfg::STREAM_SAMPLE_MS) return;
  lastSampleAt = nowMs;
  Pose p;
  if (!readPose(p)) return;
  streamBuf[streamCount].base = int16_t(constrain(p.base, int32_t(-32000), int32_t(32000)));
  for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) {
    const float rawDeg = (i == cfg::SERVO_COUNT - 1) ? applyAutoGrip(p.servo[i]) : p.servo[i];
    streamFiltered[i] += cfg::STREAM_EMA_ALPHA * (rawDeg - streamFiltered[i]);
    streamBuf[streamCount].deciDeg[i] = int16_t(lroundf(streamFiltered[i] * 10.0f));
  }
  if (++streamCount >= cfg::MAX_STREAM_FRAMES) stopStreamRecording();
}

void startLeg(uint32_t ms) {
  waiting = false;
  motion.start(poseOf(points[playIndex]), ms);
  lastTick = micros();
}

void startSimFollow() {
  if (!pcaReady) { say("PCA9685 chua san sang."); return; }
  Pose now;
  motion.current = readPose(now) ? now : initialPose();
  for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) lastPWM[i] = 0xFFFF;
  if (!writeServos()) return;
  digitalWrite(cfg::ENABLE_PIN, LOW);
  simFollowMode = true;
  mode = HOLD;
  lastTick = micros();
  say("[SIM -> REAL] Robot that dang nghe lenh truc tiep tu Isaac Sim!");
}

void startStreamPlayback(bool loop) {
  if (streamCount < 2 || !pcaReady) return;
  if (mode == TEACH) {
    Pose now;
    if (!readPose(now)) { say("Loi bien tro."); return; }
    motion.current = now;
    for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) lastPWM[i] = 0xFFFF;
    if (!writeServos()) return;
    digitalWrite(cfg::ENABLE_PIN, LOW);
  }
  simFollowMode = false; repeatPlayback = loop;
  Pose first = motion.current; first.base = streamBuf[0].base;
  for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) first.servo[i] = streamBuf[0].deciDeg[i] / 10.0f;
  motion.start(first, cfg::RETURN_MS);
  lastTick = micros(); streamPreMove = true; mode = PLAY_STREAM;
  say(loop ? "PLAYBACK LIEN TUC (lap lai) + dong bo Isaac Sim." : "PLAYBACK LIEN TUC (1 luot) + dong bo Isaac Sim.");
}

void startPlayback(bool loop) {
  if (streamCount >= 2 && pointCount == 0) { startStreamPlayback(loop); return; }
  if (!pointCount) { startSimFollow(); return; } // Khong co diem -> chuyen sang SIM -> REAL!
  if (!pcaReady) { say("PCA9685 chua san sang."); return; }
  if (mode == TEACH) {
    Pose now;
    if (!readPose(now)) { say("Loi bien tro."); return; }
    motion.current = now;
    for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) lastPWM[i] = 0xFFFF;
    if (!writeServos()) return;
    digitalWrite(cfg::ENABLE_PIN, LOW);
  }
  simFollowMode = false; repeatPlayback = loop; playIndex = 0; mode = PLAY;
  startLeg(cfg::RETURN_MS);
  say(loop ? "PLAYBACK TUNG DIEM (lap lai) + dong bo Isaac Sim." : "PLAYBACK TUNG DIEM (1 luot) + dong bo Isaac Sim.");
}

void goStartAndTeach() {
  if (!pcaReady) { releaseOutputs(); return; }
  motion.stop(); waiting = false; simFollowMode = false;
  Pose cur;
  if (mode == TEACH && readPose(cur)) motion.current = cur;
  for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) lastPWM[i] = 0xFFFF;
  if (!writeServos()) return;
  digitalWrite(cfg::ENABLE_PIN, LOW);
  motion.start(initialPose(), cfg::RETURN_START_MS);
  lastTick = micros();
  while (motion.active) {
    pollAs5600();
    if (uint32_t(micros() - lastTick) >= cfg::TICK_US) {
      lastTick = micros();
      const int32_t prev = motion.current.base;
      motion.advance();
      stepPulse(motion.current.base - prev);
      if (!motion.active || uint32_t(micros() - lastServoWrite) >= cfg::SERVO_UPDATE_US)
        if (!writeServos()) return;
    }
    digitalWrite(cfg::LED_TEACH, (millis() / 150) % 2);
    delay(1);
  }
  pointCount = 0; streamCount = 0;
  releaseOutputs();
  say("Da ve vi tri bat dau & nha luc (TEACH).");
}

void serviceMotion() {
  if (simFollowMode) {
    if (!motion.live || uint32_t(micros() - lastTick) < cfg::TICK_US) return;
    lastTick = micros();
    const int32_t prev = motion.current.base;
    motion.advanceLive();
    stepPulse(motion.current.base - prev);
    if (!motion.live || uint32_t(micros() - lastServoWrite) >= cfg::SERVO_UPDATE_US) writeServos();
    return;
  }
  if (mode == PLAY) {
    if (motion.active && uint32_t(micros() - lastTick) >= cfg::TICK_US) {
      lastTick = micros();
      const int32_t prev = motion.current.base;
      motion.advance();
      stepPulse(motion.current.base - prev);
      if (!motion.active || uint32_t(micros() - lastServoWrite) >= cfg::SERVO_UPDATE_US)
        if (!writeServos()) return;
      if (!motion.active) { waiting = true; waitStart = millis(); }
    }
    if (waiting && uint32_t(millis() - waitStart) >= points[playIndex].holdMs) {
      if (++playIndex >= pointCount) {
        if (repeatPlayback) playIndex = 0;
        else { mode = HOLD; waiting = false; say("Da chay het chuoi."); return; }
      }
      startLeg(points[playIndex].moveMs);
    }
    return;
  }
  if (mode == PLAY_STREAM) {
    if (streamPreMove) {
      if (motion.active && uint32_t(micros() - lastTick) >= cfg::TICK_US) {
        lastTick = micros();
        const int32_t prev = motion.current.base;
        motion.advance();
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
      const uint32_t el = millis() - streamPlayStart;
      const uint32_t idxS = el / cfg::STREAM_SAMPLE_MS;
      if (idxS + 1 < streamCount) {
        const float fS = float(el % cfg::STREAM_SAMPLE_MS) / float(cfg::STREAM_SAMPLE_MS);
        const float targetB = streamBuf[idxS].base + (streamBuf[idxS + 1].base - streamBuf[idxS].base) * fS;
        const float dtS = cfg::TICK_US / 1000000.0f;
        const float errB = targetB - streamBasePos;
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
    const uint32_t el = millis() - streamPlayStart;
    const uint32_t idx = el / cfg::STREAM_SAMPLE_MS;
    if (idx + 1 >= streamCount) {
      for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) {
        motion.current.servo[i] = streamBuf[streamCount - 1].deciDeg[i] / 10.0f;
        streamVel[i] = 0.0f;
      }
      if (!writeServos()) return;
      if (repeatPlayback) {
        Pose first = motion.current; first.base = streamBuf[0].base;
        for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) first.servo[i] = streamBuf[0].deciDeg[i] / 10.0f;
        motion.start(first, 2000); lastTick = micros(); streamPreMove = true;
      } else { mode = HOLD; say("Da phat het doan ghi lien tuc."); }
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

// ---- MQTT 2 chieu ----
void onMqttMessage(char *topic, byte *payload, unsigned int length) {
  if (!simFollowMode || strcmp(topic, topicCmd) != 0 || length >= 96) return;
  char msg[96]; memcpy(msg, payload, length); msg[length] = 0;
  long b = 0; float s[cfg::SERVO_COUNT] = {};
  if (sscanf(msg, "%ld,%f,%f,%f,%f,%f", &b, &s[0], &s[1], &s[2], &s[3], &s[4]) != 6) return;
  Pose target; target.base = constrain(int32_t(b), cfg::BASE_MIN, cfg::BASE_MAX);
  for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) target.servo[i] = constrain(s[i], float(cfg::MIN_DEG[i]), float(cfg::MAX_DEG[i]));
  if (!motion.live) lastTick = micros();
  motion.setLive(target);
}

void ensureMqtt() {
  if (mode == PLAY || mode == PLAY_STREAM) return; // Khong chan chuyen dong khi dang playback!
  if (WiFi.status() != WL_CONNECTED || mqtt.connected()) return;
  if (uint32_t(millis() - lastReconnect) < 4000) return;
  lastReconnect = millis();
  char clientId[40];
  snprintf(clientId, sizeof(clientId), "esp32_arm_%lu", (unsigned long)(millis() & 0xFFFF));
  if (mqtt.connect(clientId)) {
    wifiClient.setNoDelay(true); // Tat TCP Nagle de gui goi MQTT nho ngay lap tuc (giam tre 40-150ms)
    mqtt.subscribe(topicCmd);
    Serial.print("MQTT OK -> "); Serial.println(topicState);
  }
}

void publishState() {
  if (!mqtt.connected() || simFollowMode || uint32_t(millis() - lastPub) < cfg::MQTT_PUB_MS) return;
  lastPub = millis();
  Pose p = motion.current;
  if (mode == TEACH) {
    Pose raw;
    if (!readPose(raw)) return;
    p.base = raw.base;
    for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) {
      liveFiltered[i] += 0.75f * (raw.servo[i] - liveFiltered[i]);
      p.servo[i] = liveFiltered[i];
    }
  }
  char out[80];
  snprintf(out, sizeof(out), "%ld,%.1f,%.1f,%.1f,%.1f,%.1f",
           (long)p.base, p.servo[0], p.servo[1], p.servo[2], p.servo[3], p.servo[4]);
  mqtt.publish(topicState, out);
}

void handleButtons() {
  const BtnEvent teach = btnTeach.update(), save = btnSave.update(), rep = btnRepeat.update();
  if (teach != NONE) {
    if (teach == LONG_PRESS) goStartAndTeach();
    else { pointCount = 0; streamCount = 0; releaseOutputs(); say("Che do TEACH (Real -> Sim)."); }
    return;
  }
  if (save != NONE && mode == TEACH) {
    if (streamRecording) stopStreamRecording();
    else if (save == LONG_PRESS) { if (pointCount > 0) persistPoints(); else startStreamRecording(); }
    else { streamCount = 0; recordPoint(); }
    return;
  }
  if (rep != NONE) {
    if (streamRecording) { stopStreamRecording(); startStreamPlayback(rep == LONG_PRESS); }
    else if (mode == PLAY || mode == PLAY_STREAM || simFollowMode) {
      motion.stop(); waiting = false; streamPreMove = false; simFollowMode = false; mode = HOLD;
      say("DUNG (giu luc).");
    } else {
      startPlayback(rep == LONG_PRESS);
    }
  }
}

void updateLeds() {
  const uint32_t now = millis();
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
    // Khi khong ghi/luu: LED_SAVE sang mo/nhay cham neu chua vao MQTT, tat/sang nhe khi da vao
    digitalWrite(cfg::LED_SAVE, mqtt.connected() ? LOW : ((now / 600) % 2));
  }
  // Den xanh duong co san tren board ESP32 (GPIO2): tat = chua Wi-Fi, nhay = dang noi MQTT, sang dung = MQTT OK!
  if (mqtt.connected()) digitalWrite(2, HIGH);
  else if (WiFi.status() == WL_CONNECTED) digitalWrite(2, (now / 150) % 2);
  else digitalWrite(2, LOW);
  if (mode == PLAY || mode == PLAY_STREAM || simFollowMode) digitalWrite(cfg::LED_REPEAT, HIGH);
  else if (mode == HOLD) digitalWrite(cfg::LED_REPEAT, (now / 300) % 2);
  else digitalWrite(cfg::LED_REPEAT, LOW);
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
  loadSaved();
  releaseOutputs();

  WiFi.mode(WIFI_STA);
  if (cfg::WIFI_PASS[0] == '\0') WiFi.begin(cfg::WIFI_SSID);
  else WiFi.begin(cfg::WIFI_SSID, cfg::WIFI_PASS);
  mqtt.setServer(cfg::MQTT_HOST, cfg::MQTT_PORT);
  mqtt.setCallback(onMqttMessage);
  say("San sang: Teach & Playback (3 nut) + dong bo Isaac Sim (MQTT).");
}

void loop() {
  pollAs5600();
  handleButtons();
  serviceStreamRecord();
  ensureMqtt();
  if (uint32_t(millis() - lastMqttLoop) >= 5) {
    lastMqttLoop = millis();
    mqtt.loop();
  }
  serviceMotion();
  publishState();
  updateLeds();
  delay(1);
}
