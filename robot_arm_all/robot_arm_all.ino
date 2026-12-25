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
PotCal potCal;
As5600Cal asCal;
bool asCalReady = false;
Button btnTeach(cfg::BTN_TEACH), btnSave(cfg::BTN_SAVE), btnRepeat(cfg::BTN_REPEAT);

// Che do tong: webOwner = true khi co dien thoai bat Wi-Fi AP cua ESP32.
bool webOwner = false;
bool debugRaw = false;
uint32_t apLostSince = 0, lastRawPrint = 0;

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
float streamTarget[cfg::SERVO_COUNT] = {};
float servoTrim[cfg::SERVO_COUNT] = {}; // Bu vong kin theo dien ap mV cho 4 khop tay
uint32_t lastTrimAt = 0;
bool inAutoCal = false;
float streamT = 0.0f, playRate = 0.0f; // Vi tri phat (don vi: frame) & he so toc do phat

// Bo dem ghi du lieu chan doan (Lenh vs Cam bien thuc te) de xuat CSV qua /api/diag
struct DiagSample {
  uint32_t ms;
  uint8_t modeTag;
  int16_t cmdBase, realBase;
  int16_t cmdD[cfg::SERVO_COUNT];
  int16_t realD[cfg::SERVO_COUNT];
  int8_t trimD[4];
};
constexpr uint16_t MAX_DIAG_SAMPLES = 150;
DiagSample diagBuf[MAX_DIAG_SAMPLES];
uint16_t diagCount = 0;
uint32_t diagStartMs = 0, lastDiagAt = 0;
void resetDiagLog() { diagCount = 0; diagStartMs = millis(); lastDiagAt = 0; }
bool readPose(Pose &out);
void sampleDiagLog() {
  if (webOwner || inAutoCal || diagCount >= MAX_DIAG_SAMPLES) return;
  if (mode != PLAY && mode != PLAY_STREAM && !(mode == HOLD && diagCount > 0 && uint32_t(millis() - diagStartMs) < 30000)) return;
  const uint32_t now = millis();
  if (diagCount > 0 && uint32_t(now - lastDiagAt) < 250) return;
  if (diagCount == 0) diagStartMs = now;
  lastDiagAt = now;
  Pose realP; readPose(realP);
  DiagSample &d = diagBuf[diagCount++];
  d.ms = now - diagStartMs;
  d.modeTag = uint8_t(mode);
  d.cmdBase = int16_t(constrain(motion.current.base, int32_t(-32000), int32_t(32000)));
  d.realBase = int16_t(constrain(realP.base, int32_t(-32000), int32_t(32000)));
  for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) {
    d.cmdD[i] = int16_t(lroundf(motion.current.servo[i] * 10.0f));
    d.realD[i] = int16_t(lroundf(realP.servo[i] * 10.0f));
  }
  for (uint8_t i = 0; i < 4; ++i)
    d.trimD[i] = int8_t(constrain(lroundf(servoTrim[i] * 10.0f), -125L, 125L));
}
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
bool readAs5600Corrected(uint16_t &corrOut) {
  uint16_t raw = 0;
  if (!readAs5600Raw(raw)) return false;
  if (!asCalReady) { corrOut = raw; return true; }
  const float pos = float(raw) * float(AS_LUT_SIZE) / 4096.0f;
  const uint8_t b0 = uint8_t(pos) & (AS_LUT_SIZE - 1);
  const uint8_t b1 = (b0 + 1) & (AS_LUT_SIZE - 1);
  const float frac = pos - floorf(pos);
  const int32_t corr = lroundf(asCal.errRaw[b0] + (asCal.errRaw[b1] - asCal.errRaw[b0]) * frac);
  corrOut = uint16_t((int32_t(raw) + corr + 4096) & 0x0FFF);
  return true;
}
void pollAs5600() {
  if (!cfg::USE_AS5600 || !asReady) return;
  const uint32_t now = millis();
  if (uint32_t(now - lastAsPoll) < 10) return;
  lastAsPoll = now;
  uint16_t raw = 0;
  if (!readAs5600Corrected(raw)) return;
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
  if (!readAs5600Reg(0x0B, &st, 1) || !readAs5600Corrected(raw)) { asReady = false; return; }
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
// Loc trung vi 3 mau theo thoi gian: triet 100% xung nhieu EMI (+30..45 deg) ma khong gay tre.
uint16_t mvHist[cfg::SERVO_COUNT][3] = {};
bool mvHistInit[cfg::SERVO_COUNT] = {};
uint16_t readMvClean(uint8_t s) {
  const uint16_t v = readMv(s);
  if (!mvHistInit[s]) {
    mvHist[s][0] = mvHist[s][1] = mvHist[s][2] = v;
    mvHistInit[s] = true;
    return v;
  }
  mvHist[s][0] = mvHist[s][1];
  mvHist[s][1] = mvHist[s][2];
  mvHist[s][2] = v;
  uint16_t a = mvHist[s][0], b = mvHist[s][1], c = mvHist[s][2];
  if (a > b) { uint16_t t = a; a = b; b = t; }
  if (b > c) { uint16_t t = b; b = c; c = t; }
  if (a > b) { uint16_t t = a; a = b; b = t; }
  return b;
}
uint16_t lastMeasMv[cfg::SERVO_COUNT] = {};
bool readPose(Pose &out) {
  bool ok = true;
  out.base = (cfg::USE_AS5600 && asReady) ? baseStepsFromAs5600() : 0;
  for (uint8_t s = 0; s < cfg::SERVO_COUNT; ++s) {
    const uint16_t mv = readMvClean(s);
    lastMeasMv[s] = mv;
    if (mv < cfg::POT_MV_MIN || mv > cfg::POT_MV_MAX) ok = false;
    const float slope = float(potCal.degB[s] - potCal.degA[s]) /
                        float(int(potCal.mvB[s]) - int(potCal.mvA[s]));
    out.servo[s] = constrain(potCal.degA[s] + (int(mv) - int(potCal.mvA[s])) * slope,
                             float(cfg::MIN_DEG[s]), float(cfg::MAX_DEG[s]));
  }
  return ok;
}
uint16_t mvFromDeg(uint8_t s, float deg) {
  const float slopeMvPerDeg = float(int(potCal.mvB[s]) - int(potCal.mvA[s])) /
                              float(potCal.degB[s] - potCal.degA[s]);
  const float mv = float(potCal.mvA[s]) + (deg - float(potCal.degA[s])) * slopeMvPerDeg;
  return uint16_t(constrain(lroundf(mv), long(cfg::POT_MV_MIN), long(cfg::POT_MV_MAX)));
}
float trimPrevCmd[cfg::SERVO_COUNT] = {};
uint8_t trimStillCnt[cfg::SERVO_COUNT] = {};
void resetServoTrim() {
  for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) {
    servoTrim[i] = 0.0f;
    trimPrevCmd[i] = motion.current.servo[i];
    trimStillCnt[i] = 0;
  }
}
bool writeServos();
void updateMvClosedLoop() {
  if (!cfg::ENABLE_MV_CLOSED_LOOP || webOwner || inAutoCal || simFollowMode || streamPreMove) return;
  if (mode != PLAY && mode != PLAY_STREAM && mode != HOLD) return;
  const uint32_t now = millis();
  if (uint32_t(now - lastTrimAt) < cfg::MV_TRIM_INTERVAL_MS) return;
  lastTrimAt = now;
  bool changed = false;
  // Chi bu 4 khop tay (0..3), BO QUA kep (4). KHONG bu khi khop dang chay nhanh (tranh danh nhau voi tre servo!).
  for (uint8_t s = 0; s + 1 < cfg::SERVO_COUNT; ++s) {
    const float dCmd = fabsf(motion.current.servo[s] - trimPrevCmd[s]);
    trimPrevCmd[s] = motion.current.servo[s];
    if (dCmd > 0.4f) {
      trimStillCnt[s] = 0;
      if (fabsf(servoTrim[s]) >= 0.1f) { servoTrim[s] *= 0.85f; changed = true; }
      else servoTrim[s] = 0.0f;
      continue;
    }
    if (trimStillCnt[s] < 1) { ++trimStillCnt[s]; continue; } // Doi 100ms cho servo on dinh roi bu ngay!
    if (motion.current.servo[s] <= cfg::MIN_DEG[s] + 1.0f ||
        motion.current.servo[s] >= cfg::MAX_DEG[s] - 1.0f) continue;
    const uint16_t actualMv = readMvClean(s);
    if (actualMv < cfg::POT_MV_MIN || actualMv > cfg::POT_MV_MAX) { servoTrim[s] = 0.0f; continue; }
    const uint16_t targetMv = mvFromDeg(s, motion.current.servo[s]);
    const int32_t errMv = int32_t(targetMv) - int32_t(actualMv);
    if (abs(errMv) <= int32_t(cfg::MV_DEADBAND)) continue;
    const float slopeDegPerMv = float(potCal.degB[s] - potCal.degA[s]) /
                                float(int(potCal.mvB[s]) - int(potCal.mvA[s]));
    const float errDeg = float(errMv) * slopeDegPerMv;
    if (fabsf(errDeg) > 25.0f) continue; // Bo qua xung nhieu EMI dot bien > 25 deg
    const float step = constrain(errDeg * cfg::MV_TRIM_GAIN, -cfg::MV_TRIM_MAX_STEP, cfg::MV_TRIM_MAX_STEP);
    const float next = constrain(servoTrim[s] + step, -cfg::MV_TRIM_MAX_DEG, cfg::MV_TRIM_MAX_DEG);
    if (fabsf(next - servoTrim[s]) >= 0.05f) { servoTrim[s] = next; changed = true; }
  }
  if (changed && mode == HOLD) writeServos();
}
void initDefaultPotCal() {
  potCal = PotCal{};
  for (uint8_t s = 0; s < cfg::SERVO_COUNT; ++s) {
    potCal.degA[s] = cfg::CAL_DEG_A[s];
    potCal.degB[s] = cfg::CAL_DEG_B[s];
    potCal.mvA[s] = cfg::CAL_MV_A[s];
    potCal.mvB[s] = cfg::CAL_MV_B[s];
  }
  potCal.checksum = potCalChecksum(potCal);
}

// Ho tro LEDC 16-bit tren ca ESP32 Arduino Core 3.x va 2.x
inline void ledcServoInit(uint8_t idx, int8_t pin) {
  if (pin < 0) return;
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  (void)idx;
  ledcAttach(uint8_t(pin), cfg::SERVO_HZ, cfg::LEDC_BITS);
  ledcWrite(uint8_t(pin), 0);
#else
  ledcSetup(idx, cfg::SERVO_HZ, cfg::LEDC_BITS);
  ledcAttachPin(uint8_t(pin), idx);
  ledcWrite(idx, 0);
#endif
}
inline void ledcServoWrite(uint8_t idx, int8_t pin, uint32_t duty) {
  if (pin < 0) return;
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  (void)idx;
  ledcWrite(uint8_t(pin), duty);
#else
  (void)pin;
  ledcWrite(idx, duty);
#endif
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
  for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) {
    if (cfg::SERVO_LEDC_PIN[i] >= 0) {
      ledcServoWrite(i, cfg::SERVO_LEDC_PIN[i], 0);
      lastPWM[i] = 0xFFFF;
    } else if (pcaReady) {
      if (pwm.setPWM(cfg::CHANNEL[i], 0, 4096) != 0) ok = false;
      lastPWM[i] = 0xFFFF;
    }
  }
  if (!ok) pcaReady = false;
  return ok;
}
// ======== DONG HOC & CHAY MUOT TRUC TIEP TREN ESP32 (500 Hz, KHONG GIAT WI-FI) ========
enum WebJogKind : uint8_t { JOG_NONE = 0, JOG_JOINT = 1, JOG_XYZ = 2, JOG_MOVEL = 3 };
WebJogKind webJogKind = JOG_NONE;
uint8_t webJogAxis = 0;
float webJogTargetVel = 0.0f, webJogMidVel = 0.0f, webJogCurVel = 0.0f, webJogBasePos = 0.0f;
float xyzCurX = 12.0f, xyzCurY = 0.0f, xyzCurZ = 44.8f, xyzCurPitch = 0.0f;
float xyzVxTarget = 0.0f, xyzVyTarget = 0.0f, xyzVzTarget = 0.0f;
float xyzVxMid = 0.0f, xyzVyMid = 0.0f, xyzVzMid = 0.0f;
float xyzVxCur = 0.0f, xyzVyCur = 0.0f, xyzVzCur = 0.0f;
float movelX0 = 0, movelY0 = 0, movelZ0 = 0, movelX1 = 0, movelY1 = 0, movelZ1 = 0, movelP0 = 0, movelP1 = 0;
uint32_t movelStartMs = 0, movelDurMs = 1500, lastJogPingMs = 0;
constexpr uint32_t JOG_WATCHDOG_MS = 4000;
constexpr float IK_H0 = 10.7f, IK_L1 = 13.92f, IK_L2 = 13.92f, IK_L3 = 17.0f;
// Bu vong trong luc nhe khi vuon xa theo truc X (cm nang bu cho moi 1 cm vuon qua 12 cm).
constexpr float IK_SAG_Z_PER_CM = 0.06f;
constexpr float IK_SH_ZERO = 62.0f, IK_EL_ZERO = 49.0f, IK_EL_OFF = 90.0f, IK_WP_ZERO = 42.0f;
constexpr float IK_BASE_SIGN = -1.0f, IK_SH_SIGN = 1.0f, IK_EL_SIGN = -1.0f, IK_WP_SIGN = 1.0f;
uint32_t jogMinStopMs = 0; // Dam bao cham nhanh 1 phat van nhich du ro, khong mat lenh!
bool jogStopPending = false;

void stopWebJog() {
  webJogKind = JOG_NONE;
  jogStopPending = false;
  webJogTargetVel = webJogMidVel = webJogCurVel = 0.0f;
  xyzVxTarget = xyzVyTarget = xyzVzTarget = 0.0f;
  xyzVxMid = xyzVyMid = xyzVzMid = 0.0f;
  xyzVxCur = xyzVyCur = xyzVzCur = 0.0f;
}
void fkArm(const Pose &p, float &x, float &y, float &z, float &pitch) {
  constexpr float kRad = 0.0174532925f;
  const float t1Deg = (p.servo[0] - IK_SH_ZERO) * IK_SH_SIGN;
  const float t2Deg = t1Deg + IK_EL_OFF + (p.servo[1] - IK_EL_ZERO) * IK_EL_SIGN;
  const float t3Deg = t2Deg + (p.servo[2] - IK_WP_ZERO) * IK_WP_SIGN;
  const float t1 = t1Deg * kRad, t2 = t2Deg * kRad, t3 = t3Deg * kRad;
  const float r = IK_L1 * sinf(t1) + IK_L2 * sinf(t2) + IK_L3 * sinf(t3);
  const float zRaw = IK_H0 + IK_L1 * cosf(t1) + IK_L2 * cosf(t2) + IK_L3 * cosf(t3);
  z = zRaw - IK_SAG_Z_PER_CM * fmaxf(0.0f, r - 12.0f);
  const float yaw = (float(p.base) * 0.4f * IK_BASE_SIGN) * kRad;
  x = r * cosf(yaw);
  y = r * sinf(yaw);
  pitch = 90.0f - t3Deg;
}
bool ikExactArm(float x, float y, float z, float pitchDeg, Pose &out) {
  constexpr float kRad = 0.0174532925f, kDeg = 57.2957795f;
  const float r = hypotf(x, y);
  if (r < 1.0f) return false;
  const float zComp = z + IK_SAG_Z_PER_CM * fmaxf(0.0f, r - 12.0f);
  const float yawDeg = atan2f(y, x) * kDeg;
  const int32_t base = int32_t(lroundf((yawDeg / 0.4f) * IK_BASE_SIGN));
  const float t3 = (90.0f - pitchDeg) * kRad;
  const float rw = r - IK_L3 * sinf(t3);
  const float zw = (zComp - IK_H0) - IK_L3 * cosf(t3);
  const float d = hypotf(rw, zw);
  if (d > IK_L1 + IK_L2 - 0.05f || d < fabsf(IK_L1 - IK_L2) + 0.5f) return false;
  const float cA = constrain((IK_L1 * IK_L1 + d * d - IK_L2 * IK_L2) / (2.0f * IK_L1 * d), -1.0f, 1.0f);
  const float cB = constrain((IK_L1 * IK_L1 + IK_L2 * IK_L2 - d * d) / (2.0f * IK_L1 * IK_L2), -1.0f, 1.0f);
  const float phi = atan2f(rw, zw);
  const float t1 = phi - acosf(cA);
  const float t2 = t1 + (3.14159265f - acosf(cB));
  const float s0 = IK_SH_ZERO + (t1 * kDeg) * IK_SH_SIGN;
  const float s1 = IK_EL_ZERO + ((t2 - t1) * kDeg - IK_EL_OFF) * IK_EL_SIGN;
  const float s2 = IK_WP_ZERO + ((t3 - t2) * kDeg) * IK_WP_SIGN;
  if (base < cfg::BASE_MIN || base > cfg::BASE_MAX) return false;
  if (s0 < cfg::MIN_DEG[0] || s0 > cfg::MAX_DEG[0]) return false;
  if (s1 < cfg::MIN_DEG[1] || s1 > cfg::MAX_DEG[1]) return false;
  if (s2 < cfg::MIN_DEG[2] || s2 > cfg::MAX_DEG[2]) return false;
  out.base = base; out.servo[0] = s0; out.servo[1] = s1; out.servo[2] = s2;
  return true;
}
bool ikSolveArm(float x, float y, float z, float pitchDeg, Pose &out, float &usedPitch, int maxDeltaPitch = 160) {
  if (ikExactArm(x, y, z, pitchDeg, out)) { usedPitch = pitchDeg; return true; }
  for (int dp = 1; dp <= maxDeltaPitch; dp += (dp < 12 ? 1 : 2)) {
    for (int sgn = 1; sgn >= -1; sgn -= 2) {
      const float p = pitchDeg + float(sgn * dp);
      if (p < -175.0f || p > 85.0f) continue;
      if (ikExactArm(x, y, z, p, out)) { usedPitch = p; return true; }
    }
  }
  return false;
}
// Chong giat tuyet doi: tu choi neu nghiem IK nhay vot (> 12 deg) va gioi han toc do toi da moi tick.
// Tra ve true neu hop le; clampedOut = true neu co khop servo bi ham toc do.
bool applySafeIkPose(const Pose &nextPose, float dt, bool &clampedOut) {
  clampedOut = false;
  if (abs(nextPose.base - motion.current.base) > 12) return false;
  for (uint8_t i = 0; i < 3; ++i) {
    if (fabsf(nextPose.servo[i] - motion.current.servo[i]) > 12.0f) return false;
  }
  const float maxStepDeg = float(cfg::SERVO_MAX_DPS) * dt * 1.5f;
  const int32_t dBase = constrain(nextPose.base - motion.current.base, -1L, 1L);
  motion.current.base += dBase;
  for (uint8_t i = 0; i < 3; ++i) {
    const float rawD = nextPose.servo[i] - motion.current.servo[i];
    if (fabsf(rawD) > maxStepDeg) clampedOut = true;
    const float d = constrain(rawD, -maxStepDeg, maxStepDeg);
    motion.current.servo[i] = constrain(motion.current.servo[i] + d,
                                        float(cfg::MIN_DEG[i]), float(cfg::MAX_DEG[i]));
  }
  return true;
}

bool disableAllOutputs() {
  ++controlEpoch; ++poseRevision;
  digitalWrite(cfg::ENABLE_PIN, HIGH);
  digitalWrite(cfg::STEP_PIN, LOW);
  armed = false; halted = false; playing = false; waiting = false;
  streamRecording = false; streamPreMove = false; simFollowMode = false;
  resetServoTrim();
  stopWebJog();
  motion.stop();
  mode = TEACH;
  return servosOff();
}
void haltWebMotion(const String &reason) {
  ++controlEpoch; ++poseRevision;
  stopWebJog();
  motion.stop(); playing = waiting = false; halted = true;
  notice = reason;
}
bool writeServos() {
  const bool movingNow = motion.active || motion.live || (webOwner && webJogKind != JOG_NONE) ||
                         (!webOwner && (mode == PLAY || mode == PLAY_STREAM));
  const bool useTrim = cfg::ENABLE_MV_CLOSED_LOOP && !webOwner && !inAutoCal && !simFollowMode &&
                       (mode == PLAY || mode == PLAY_STREAM || mode == HOLD);
  for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) {
    float deg = motion.current.servo[i];
    if (useTrim && i + 1 < cfg::SERVO_COUNT)
      deg = constrain(deg + servoTrim[i], float(cfg::MIN_DEG[i]), float(cfg::MAX_DEG[i]));
    if (cfg::REVERSE_SERVO[i]) deg = 180.0f - deg;
    const float us = cfg::MIN_US[i] + (cfg::MAX_US[i] - cfg::MIN_US[i]) * deg / 180.0f;
    if (cfg::SERVO_LEDC_PIN[i] >= 0) {
      constexpr float kMaxDuty = float((1UL << cfg::LEDC_BITS) - 1UL);
      const uint16_t duty = uint16_t(lroundf(us * cfg::SERVO_HZ * kMaxDuty / 1000000.0f));
      if (movingNow) {
        if (duty == lastPWM[i]) continue; // Xuat min 16-bit (~0.027 deg) khi dang chay
      } else if (lastPWM[i] != 0xFFFF && abs(int(duty) - int(lastPWM[i])) <= 2) {
        continue;
      }
      ledcServoWrite(i, cfg::SERVO_LEDC_PIN[i], duty);
      lastPWM[i] = duty;
      continue;
    }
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
  // 1) Lam muot nhe 1 luot ngay tren buffer 25 Hz (giu nguyen 100% hanh dong nhanh trong RAM).
  smoothStreamBuffer();
  if (!storageReady) return streamCount;

  // 2) Nen keyframe thich ung de LUON luu duoc vao Flash (ke ca ban ghi dai 96 giay).
  static bool keep[cfg::MAX_STREAM_FRAMES];
  static uint16_t stA[128], stB[128];
  const float baseDegPerStep = 360.0f / (cfg::STEP_PULSES_PER_REV * cfg::BASE_GEAR_RATIO);
  float eps = cfg::RDP_EPSILON_DEG;
  uint16_t kfCount = 0;

  for (uint8_t attempt = 0; attempt < 12; ++attempt) {
    for (uint16_t i = 0; i < streamCount; ++i) keep[i] = false;
    keep[0] = true; keep[streamCount - 1] = true;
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
      if (maxErr > eps && sp + 2 <= 128) {
        keep[best] = true; stA[sp] = a; stB[sp] = best; ++sp; stA[sp] = best; stB[sp] = b; ++sp;
      }
    }
    kfCount = 0;
    for (uint16_t i = 0; i < streamCount; ++i) if (keep[i]) ++kfCount;
    if (kfCount <= MAX_SAVED_KF) break;
    eps += 0.8f;
  }

  if (kfCount >= 2 && kfCount <= MAX_SAVED_KF) {
    savedStream = SavedStream{}; savedStream.totalFrames = streamCount; savedStream.kfCount = kfCount;
    uint16_t w = 0;
    for (uint16_t i = 0; i < streamCount; ++i) {
      if (keep[i]) { savedStream.kfIdx[w] = i; savedStream.kfVal[w] = streamBuf[i]; ++w; }
    }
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
  initDefaultPotCal();
  if (!storageReady) return;
  PotCal loadedCal;
  if (preferences.getBytesLength("potcal") == sizeof(PotCal) &&
      preferences.getBytes("potcal", &loadedCal, sizeof(PotCal)) == sizeof(PotCal) &&
      validPotCal(loadedCal)) {
    potCal = loadedCal;
    say("Da nap hieu chinh bien tro (potcal) tu Flash.");
  }
  As5600Cal loadedAs;
  if (preferences.getBytesLength("ascal") == sizeof(As5600Cal) &&
      preferences.getBytes("ascal", &loadedAs, sizeof(As5600Cal)) == sizeof(As5600Cal) &&
      validAsCal(loadedAs)) {
    asCal = loadedAs;
    asCalReady = true;
    uint16_t cRaw = 0;
    if (asReady && readAs5600Corrected(cRaw)) { asLastRaw = cRaw; asMultiRaw = 0; }
    say("Da nap bang bu lech tam AS5600 (ascal) tu Flash.");
  }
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
  Pose meas = motion.current;
  // Chi doc 60 mau ADC khi robot dang dung yen de KHONG lam khung chuyen dong (500ms) nhu luc chay!
  if (!motion.active && !motion.live && webJogKind == JOG_NONE) readPose(meas);
  String json; json.reserve(2100);
  json = "{\"armed\":" + String(armed ? "true" : "false") +
         ",\"halted\":" + String(halted ? "true" : "false") +
         ",\"moving\":" + String(motion.active ? "true" : "false") +
         ",\"following\":" + String((motion.live || webJogKind != JOG_NONE) ? "true" : "false") +
         ",\"playing\":" + String(playing ? "true" : "false") +
         ",\"pca\":" + String(pcaReady ? "true" : "false") +
         ",\"storage\":" + String(storageReady ? "true" : "false") +
         ",\"dirty\":" + String(dirty ? "true" : "false") +
         ",\"base\":" + String(motion.current.base) +
         ",\"measBase\":" + String(meas.base) +
         ",\"targetBase\":" + String(motion.target().base) +
         ",\"poseRevision\":" + String(poseRevision) +
         ",\"baseMin\":" + String(cfg::BASE_MIN) + ",\"baseMax\":" + String(cfg::BASE_MAX) +
         ",\"pointCount\":" + String(pointCount) + ",\"maxPoints\":" + String(cfg::MAX_POINTS) +
         ",\"revision\":" + String(revision) + ",\"playIndex\":" + String(playIndex) +
         ",\"epoch\":" + String(controlEpoch) + ",\"notice\":\"" + notice + "\",\"servos\":[";
  for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) {
    if (i) json += ',';
    json += "{\"name\":\"" + String(cfg::SERVO_NAME[i]) + "\",\"value\":" + String(motion.current.servo[i], 1) +
            ",\"meas\":" + String(meas.servo[i], 1) + ",\"mv\":" + String(lastMeasMv[i]) +
            ",\"min\":" + String(cfg::MIN_DEG[i]) + ",\"max\":" + String(cfg::MAX_DEG[i]) +
            ",\"target\":" + String(motion.target().servo[i], 1) +
            ",\"channel\":" + String(cfg::CHANNEL[i]) + ",\"start\":" + String(cfg::START_DEG[i]) + "}";
  }
  json += "]}";
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json; charset=utf-8", json);
}
bool runAutoCal(String &reportOut);
bool runAs5600Cal(String &reportOut);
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
    for (uint8_t n = 0; n < 3; ++n) readPose(startNow); // Lam sach bo loc trung vi 3 mau truoc khi bat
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
    stopWebJog();
    long mask;
    if (!numberArg("mask", 1, (1L << (cfg::SERVO_COUNT + 1)) - 1, mask)) { reply(400, "Chưa chọn khớp."); return; }
    if (server.arg("brake") == "1") {
      motion.brakeMask(uint32_t(mask));
      ++poseRevision;
      lastContact = millis();
      reply(200, "OK");
      return;
    }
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
    stopWebJog();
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
  server.on("/api/calibrate", HTTP_POST, []() {
    if (!idleRequired()) return;
    if (!pcaReady) { reply(503, "PCA9685 chưa sẵn sàng."); return; }
    String rep;
    const bool ok = runAutoCal(rep);
    lastContact = millis();
    notice = rep;
    reply(ok ? 200 : 422, rep);
  });
  server.on("/api/cal-base", HTTP_POST, []() {
    if (!idleRequired()) return;
    if (!asReady) { reply(503, "Cảm biến AS5600 chưa sẵn sàng."); return; }
    String rep;
    const bool ok = runAs5600Cal(rep);
    lastContact = millis();
    notice = rep;
    reply(ok ? 200 : 422, rep);
  });
  server.on("/api/diag", HTTP_GET, []() {
    String csv; csv.reserve(diagCount * 90 + 4000);
    csv = "# TEACH_RECORDED (streamCount=" + String(streamCount) + ")\n";
    csv += "ms,phase,cmdBase,realBase,cmd0,real0,trim0,cmd1,real1,trim1,cmd2,real2,trim2,cmd3,real3,trim3,cmd4,real4\n";
    if (streamCount > 0) {
      const uint16_t step = (streamCount > 80) ? (streamCount / 80) : 1;
      for (uint16_t k = 0; k < streamCount; k += step) {
        const StreamFrame &f = streamBuf[k];
        char row[140];
        snprintf(row, sizeof(row),
                 "%lu,SAVE,%d,%d,%.1f,%.1f,0.0,%.1f,%.1f,0.0,%.1f,%.1f,0.0,%.1f,%.1f,0.0,%.1f,%.1f\n",
                 (unsigned long)(k * cfg::STREAM_SAMPLE_MS), f.base, f.base,
                 f.deciDeg[0] / 10.0f, f.deciDeg[0] / 10.0f,
                 f.deciDeg[1] / 10.0f, f.deciDeg[1] / 10.0f,
                 f.deciDeg[2] / 10.0f, f.deciDeg[2] / 10.0f,
                 f.deciDeg[3] / 10.0f, f.deciDeg[3] / 10.0f,
                 f.deciDeg[4] / 10.0f, f.deciDeg[4] / 10.0f);
        csv += row;
      }
    }
    csv += "# REPEAT_PLAYBACK (diagCount=" + String(diagCount) + ")\n";
    for (uint16_t k = 0; k < diagCount; ++k) {
      const DiagSample &d = diagBuf[k];
      char row[140];
      snprintf(row, sizeof(row),
               "%lu,REP%u,%d,%d,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f\n",
               (unsigned long)d.ms, d.modeTag, d.cmdBase, d.realBase,
               d.cmdD[0] / 10.0f, d.realD[0] / 10.0f, d.trimD[0] / 10.0f,
               d.cmdD[1] / 10.0f, d.realD[1] / 10.0f, d.trimD[1] / 10.0f,
               d.cmdD[2] / 10.0f, d.realD[2] / 10.0f, d.trimD[2] / 10.0f,
               d.cmdD[3] / 10.0f, d.realD[3] / 10.0f, d.trimD[3] / 10.0f,
               d.cmdD[4] / 10.0f, d.realD[4] / 10.0f);
      csv += row;
    }
    server.sendHeader("Cache-Control", "no-store");
    server.sendHeader("Content-Disposition", "attachment; filename=\"robotarm_diag.csv\"");
    server.send(200, "text/csv; charset=utf-8", csv);
  });
  server.on("/api/jog", HTTP_POST, []() {
    if (!epochRequired()) return;
    if (!armed || halted || !pcaReady) { reply(409, "Cần bật điều khiển hoặc mở khóa."); return; }
    if (motion.active || playing) { reply(409, "Robot đang chạy chuỗi."); return; }
    const String kind = server.arg("kind");
    lastContact = millis();
    if (kind == "stop") {
      if (webJogKind == JOG_MOVEL) { stopWebJog(); ++poseRevision; reply(200, "OK"); return; }
      webJogTargetVel = 0.0f;
      xyzVxTarget = xyzVyTarget = xyzVzTarget = 0.0f;
      jogStopPending = false;
      reply(200, "OK");
      return;
    }
    if (kind == "nudge") {
      // Nhap nhanh 1 phat: De xoay DUNG 1 xung (0.4 deg), Servo chay S-curve 260ms cuc em!
      long ax = 0; float delta = 0.0f;
      if (!numberArg("ax", 0, cfg::SERVO_COUNT, ax) || !floatArg("delta", -15.0f, 15.0f, delta)) {
        reply(400, "Tham số nudge không hợp lệ."); return;
      }
      stopWebJog();
      if (ax == 0) {
        const int32_t nextB = constrain(motion.current.base + int32_t(lroundf(delta)), cfg::BASE_MIN, cfg::BASE_MAX);
        const int32_t diff = nextB - motion.current.base;
        if (diff != 0) {
          stepPulse(diff > 0 ? 1 : -1);
          motion.current.base += (diff > 0 ? 1 : -1);
          ++poseRevision;
        }
        reply(200, "OK");
        return;
      }
      Pose t = motion.current;
      const uint8_t s = uint8_t(ax - 1);
      t.servo[s] = constrain(t.servo[s] + delta, float(cfg::MIN_DEG[s]), float(cfg::MAX_DEG[s]));
      motion.start(t, 260);
      ++poseRevision;
      lastTick = micros();
      reply(200, "OK");
      return;
    }
    if (kind == "nudge-xyz") {
      float dx = 0, dy = 0, dz = 0;
      if (!floatArg("dx", -5.0f, 5.0f, dx) || !floatArg("dy", -5.0f, 5.0f, dy) || !floatArg("dz", -5.0f, 5.0f, dz)) {
        reply(400, "Tham số nudge XYZ không hợp lệ."); return;
      }
      stopWebJog();
      motion.live = false;
      fkArm(motion.current, movelX0, movelY0, movelZ0, movelP0);
      movelX1 = movelX0 + dx; movelY1 = movelY0 + dy; movelZ1 = movelZ0 + dz;
      Pose chk = motion.current; float usedP = movelP0;
      if (!ikSolveArm(movelX1, movelY1, movelZ1, movelP0, chk, usedP, 20)) {
        reply(422, "Đã tới giới hạn tầm với XYZ."); return;
      }
      movelP1 = usedP;
      movelDurMs = 260;
      movelStartMs = millis();
      webJogKind = JOG_MOVEL;
      lastTick = micros();
      reply(200, "OK");
      return;
    }
    motion.live = false;
    jogStopPending = false;
    lastJogPingMs = millis();
    if (kind == "joint") {
      long ax = 0; float vel = 0.0f;
      if (!numberArg("ax", 0, cfg::SERVO_COUNT, ax) || !floatArg("vel", -120.0f, 120.0f, vel)) {
        reply(400, "Tham số jog khớp không hợp lệ."); return;
      }
      if (webJogKind != JOG_JOINT || webJogAxis != uint8_t(ax)) {
        // Bat dau tu 0 tuyet doi -> tang/giam toc S-curve bac 2 cuc em (khong giat, khong rung!)
        webJogMidVel = webJogCurVel = 0.0f;
        webJogBasePos = float(motion.current.base);
      }
      webJogKind = JOG_JOINT;
      webJogAxis = uint8_t(ax);
      webJogTargetVel = vel;
      lastTick = micros();
      reply(200, "OK");
      return;
    }
    if (kind == "xyz") {
      float vx = 0, vy = 0, vz = 0, pitch = 0;
      if (!floatArg("vx", -15.0f, 15.0f, vx) || !floatArg("vy", -15.0f, 15.0f, vy) ||
          !floatArg("vz", -15.0f, 15.0f, vz) || !floatArg("pitch", -175.0f, 85.0f, pitch)) {
        reply(400, "Tham số jog XYZ không hợp lệ."); return;
      }
      if (webJogKind != JOG_XYZ) {
        fkArm(motion.current, xyzCurX, xyzCurY, xyzCurZ, xyzCurPitch);
        xyzVxMid = xyzVyMid = xyzVzMid = 0.0f;
        xyzVxCur = xyzVyCur = xyzVzCur = 0.0f;
      }
      (void)pitch;
      xyzVxTarget = vx; xyzVyTarget = vy; xyzVzTarget = vz;
      webJogKind = JOG_XYZ;
      lastTick = micros();
      reply(200, "OK");
      return;
    }
    reply(400, "Loại jog không hợp lệ.");
  });
  server.on("/api/xyz-go", HTTP_POST, []() {
    if (!epochRequired()) return;
    if (!armed || halted || !pcaReady) { reply(409, "Cần bật điều khiển hoặc mở khóa."); return; }
    if (motion.active || playing) { reply(409, "Robot đang chạy chuỗi."); return; }
    float tx = 0, ty = 0, tz = 0, pitch = 0;
    if (!floatArg("x", -50.0f, 50.0f, tx) || !floatArg("y", -50.0f, 50.0f, ty) ||
        !floatArg("z", -10.0f, 60.0f, tz) || !floatArg("pitch", -175.0f, 85.0f, pitch)) {
      reply(400, "Tọa độ XYZ không hợp lệ."); return;
    }
    Pose endCheck = motion.current; float usedP = pitch;
    if (!ikSolveArm(tx, ty, tz, pitch, endCheck, usedP)) {
      reply(422, "Tọa độ nằm ngoài tầm với cánh tay."); return;
    }
    stopWebJog();
    motion.live = false;
    fkArm(motion.current, movelX0, movelY0, movelZ0, movelP0);
    movelX1 = tx; movelY1 = ty; movelZ1 = tz; movelP1 = usedP;
    const float dist = sqrtf((tx - movelX0) * (tx - movelX0) +
                             (ty - movelY0) * (ty - movelY0) +
                             (tz - movelZ0) * (tz - movelZ0));
    movelDurMs = uint32_t(constrain(lroundf(dist / 10.0f * 1000.0f), 450L, 5000L));
    movelStartMs = millis();
    webJogKind = JOG_MOVEL;
    lastTick = micros();
    lastContact = millis();
    notice = "Đang đi đường thẳng MoveL tới (X, Y, Z)...";
    reply(200, notice);
  });
  server.onNotFound([]() { reply(404, "Không tìm thấy đường dẫn."); });
}

void serviceWebMotion() {
  if (!armed || halted) return;
  const uint32_t nowUs = micros();
  if (webJogKind != JOG_NONE && uint32_t(nowUs - lastTick) >= cfg::TICK_US) {
    const uint32_t elapsedUs = uint32_t(nowUs - lastTick);
    lastTick = nowUs;
    // Dung dt thuc te nhung chan <= 7.5ms (110 xung/s * 7.5ms = 0.82 < 1 xung) de KHONG BAO GIO mat xung STEP!
    const float dt = constrain(float(elapsedUs) / 1000000.0f, 0.0005f, 0.0075f);
    if (jogStopPending && int32_t(millis() - jogMinStopMs) >= 0) {
      webJogTargetVel = 0.0f;
      xyzVxTarget = xyzVyTarget = xyzVzTarget = 0.0f;
      jogStopPending = false;
    }
    if ((webJogKind == JOG_JOINT || webJogKind == JOG_XYZ) &&
        uint32_t(millis() - lastJogPingMs) > JOG_WATCHDOG_MS) {
      webJogTargetVel = 0.0f;
      xyzVxTarget = xyzVyTarget = xyzVzTarget = 0.0f;
    }
    const int32_t prevBase = motion.current.base;
    if (webJogKind == JOG_JOINT) {
      // Bo loc van toc S-curve bac 2 (2 tang tau=55ms -> tang/giam toc cuc em ~0.25s, KHONG rung lac!)
      const float kAlpha = dt / (0.055f + dt);
      webJogMidVel += (webJogTargetVel - webJogMidVel) * kAlpha;
      webJogCurVel += (webJogMidVel - webJogCurVel) * kAlpha;
      if (webJogAxis == 0) {
        webJogBasePos = constrain(webJogBasePos + webJogCurVel * dt, float(cfg::BASE_MIN), float(cfg::BASE_MAX));
        motion.current.base = int32_t(lroundf(webJogBasePos));
      } else {
        const uint8_t s = webJogAxis - 1;
        motion.current.servo[s] = constrain(motion.current.servo[s] + webJogCurVel * dt,
                                            float(cfg::MIN_DEG[s]), float(cfg::MAX_DEG[s]));
      }
      stepPulse(motion.current.base - prevBase);
      if (uint32_t(micros() - lastServoWrite) >= cfg::SERVO_UPDATE_US)
        if (!writeServos()) return;
      if (webJogTargetVel == 0.0f && fabsf(webJogCurVel) < 0.25f && fabsf(webJogMidVel) < 0.25f) {
        stopWebJog();
        ++poseRevision;
        if (!writeServos()) return;
      }
    } else if (webJogKind == JOG_XYZ) {
      // Bo loc van toc S-curve bac 2 cho XYZ (~0.25s tang/phanh sieu em!)
      const float kAlpha = dt / (0.055f + dt);
      xyzVxMid += (xyzVxTarget - xyzVxMid) * kAlpha;
      xyzVyMid += (xyzVyTarget - xyzVyMid) * kAlpha;
      xyzVzMid += (xyzVzTarget - xyzVzMid) * kAlpha;
      xyzVxCur += (xyzVxMid - xyzVxCur) * kAlpha;
      xyzVyCur += (xyzVyMid - xyzVyCur) * kAlpha;
      xyzVzCur += (xyzVzMid - xyzVzCur) * kAlpha;
      const float nx = xyzCurX + xyzVxCur * dt;
      const float ny = xyzCurY + xyzVyCur * dt;
      const float nz = xyzCurZ + xyzVzCur * dt;
      Pose nextPose = motion.current; float usedP = xyzCurPitch; bool clamped = false;
      if (ikSolveArm(nx, ny, nz, xyzCurPitch, nextPose, usedP, 30) && applySafeIkPose(nextPose, dt, clamped)) {
        if (clamped) {
          float fx = nx, fy = ny, fz = nz, fp = usedP;
          fkArm(motion.current, fx, fy, fz, fp);
          xyzCurX = fx; xyzCurZ = fz; xyzCurPitch = fp;
          xyzCurY = ny;
        } else {
          xyzCurX = nx; xyzCurY = ny; xyzCurZ = nz; xyzCurPitch = usedP;
        }
        stepPulse(motion.current.base - prevBase);
        if (uint32_t(micros() - lastServoWrite) >= cfg::SERVO_UPDATE_US)
          if (!writeServos()) return;
      } else {
        stopWebJog();
        ++poseRevision;
        notice = "Đã tới giới hạn tầm với XYZ.";
        return;
      }
      if (xyzVxTarget == 0.0f && xyzVyTarget == 0.0f && xyzVzTarget == 0.0f &&
          fabsf(xyzVxCur) < 0.08f && fabsf(xyzVyCur) < 0.08f && fabsf(xyzVzCur) < 0.08f &&
          fabsf(xyzVxMid) < 0.08f && fabsf(xyzVyMid) < 0.08f && fabsf(xyzVzMid) < 0.08f) {
        stopWebJog();
        ++poseRevision;
        if (!writeServos()) return;
      }
    } else if (webJogKind == JOG_MOVEL) {
      const uint32_t el = uint32_t(millis() - movelStartMs);
      const float t = (el >= movelDurMs) ? 1.0f : (float(el) / float(movelDurMs));
      const float u = t * t * t * (10.0f + t * (-15.0f + 6.0f * t)); // Quintic S-curve
      const float nx = movelX0 + (movelX1 - movelX0) * u;
      const float ny = movelY0 + (movelY1 - movelY0) * u;
      const float nz = movelZ0 + (movelZ1 - movelZ0) * u;
      const float np = movelP0 + (movelP1 - movelP0) * u;
      Pose nextPose = motion.current; float usedP = np; bool clamped = false;
      if (ikSolveArm(nx, ny, nz, np, nextPose, usedP, 20) && applySafeIkPose(nextPose, dt, clamped)) {
        stepPulse(motion.current.base - prevBase);
        if (t >= 1.0f || uint32_t(micros() - lastServoWrite) >= cfg::SERVO_UPDATE_US)
          if (!writeServos()) return;
      } else {
        stopWebJog();
        ++poseRevision;
        notice = "Đường thẳng MoveL chạm giới hạn tầm với.";
        return;
      }
      if (t >= 1.0f) {
        stopWebJog();
        ++poseRevision;
        notice = "Đã đến tọa độ (X, Y, Z).";
      }
    }
    return;
  }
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
bool framesClose(const StreamFrame &a, const StreamFrame &b) {
  if (abs(int(a.base) - int(b.base)) > 1) return false;
  for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i)
    if (abs(int(a.deciDeg[i]) - int(b.deciDeg[i])) > 6) return false; // 0.6 deg
  return true;
}
// Cat bo doan dung yen o dau/cuoi ban ghi (luc vua giu SAVE va luc tay roi de bam nut).
void trimIdleEnds() {
  if (streamCount < 6) return;
  uint16_t first = 0;
  while (first + 3 < streamCount && framesClose(streamBuf[first + 1], streamBuf[0])) ++first;
  uint16_t last = streamCount - 1;
  while (last > first + 3 && framesClose(streamBuf[last - 1], streamBuf[streamCount - 1])) --last;
  first = first > 6 ? first - 6 : 0;                          // giu ~0.24 s dung yen de khoi dong em
  last = (last + 6 < streamCount) ? last + 6 : streamCount - 1;
  const uint16_t n = last - first + 1;
  if (first) memmove(streamBuf, streamBuf + first, n * sizeof(StreamFrame));
  streamCount = n;
}
void stopStreamRecording() {
  streamRecording = false;
  // Them 1 frame tho (khong qua EMA) de diem cuoi dung y vi tri tay vua dat.
  Pose p;
  if (streamCount < cfg::MAX_STREAM_FRAMES && readPose(p)) {
    streamBuf[streamCount].base = int16_t(constrain(p.base, int32_t(-32000), int32_t(32000)));
    for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) {
      const float v = (i == cfg::SERVO_COUNT - 1) ? applyAutoGrip(p.servo[i]) : p.servo[i];
      streamBuf[streamCount].deciDeg[i] = int16_t(lroundf(v * 10.0f));
    }
    ++streamCount;
  }
  trimIdleEnds();
  simplifyAndSplineStream(); blinkSaveLed(3);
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
inline float withRepeatOffset(uint8_t i, float deg) {
  if (i == 1) deg += cfg::REPEAT_ELBOW_OFFSET;
  else if (i == 2) deg += cfg::REPEAT_WRIST_PITCH_OFFSET;
  return constrain(deg, float(cfg::MIN_DEG[i]), float(cfg::MAX_DEG[i]));
}
void startBtnLeg(uint32_t ms) {
  waiting = false;
  Pose dst = poseOf(points[playIndex]);
  for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) dst.servo[i] = withRepeatOffset(i, dst.servo[i]);
  // Giam dan / reset luong bu cu khi doi diem de khong bi vot lo (overshoot) khi thu tay ve.
  for (uint8_t i = 0; i + 1 < cfg::SERVO_COUNT; ++i) {
    if (fabsf(dst.servo[i] - motion.current.servo[i]) > 25.0f) servoTrim[i] = 0.0f;
    else servoTrim[i] *= 0.5f;
  }
  motion.start(dst, ms); lastTick = micros();
}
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
  } else if (cfg::USE_AS5600 && asReady) {
    // Dong bo lai vi tri de that tu AS5600 de khong bao gio tich luy sai so giua cac lan REPEAT.
    pollAs5600();
    motion.current.base = baseStepsFromAs5600();
  }
  simFollowMode = false; repeatPlayback = loop;
  Pose first = motion.current;
  first.base = constrain(int32_t(streamBuf[0].base), cfg::BASE_MIN, cfg::BASE_MAX);
  for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i)
    first.servo[i] = withRepeatOffset(i, streamBuf[0].deciDeg[i] / 10.0f);
  if (!motion.start(first, cfg::RETURN_MS)) return;
  resetDiagLog();
  lastTick = micros(); streamPreMove = true; waiting = false; mode = PLAY_STREAM;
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
  } else if (cfg::USE_AS5600 && asReady) {
    pollAs5600();
    motion.current.base = baseStepsFromAs5600();
  }
  simFollowMode = false; repeatPlayback = loop; playIndex = 0; mode = PLAY;
  resetDiagLog();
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
// He so toc do toi da cho phep cua doan k -> k+1 (1.0 = dung toc do luc day).
// Kep duoc bo qua: kep tu chay theo toc do rieng, khong lam cham ca canh tay.
float segmentRateLimit(uint16_t k) {
  const float segS = cfg::STREAM_SAMPLE_MS / 1000.0f;
  float lim = cfg::STREAM_PLAY_SPEED;
  const float vb = fabsf(float(streamBuf[k + 1].base - streamBuf[k].base)) / segS;
  if (vb > 1e-3f) lim = fminf(lim, float(cfg::BASE_MAX_PPS) / vb);
  for (uint8_t i = 0; i + 1 < cfg::SERVO_COUNT; ++i) {
    const float v = fabsf(float(streamBuf[k + 1].deciDeg[i] - streamBuf[k].deciDeg[i])) / 10.0f / segS;
    if (v > 1e-3f) lim = fminf(lim, cfg::STREAM_MAX_DPS / v);
  }
  return lim;
}
// Nhin truoc de giam toc tu som truoc doan nhanh va dung em o cuoi (r^2 = r_j^2 + 2*A*d).
float streamRateTarget() {
  const float segS = cfg::STREAM_SAMPLE_MS / 1000.0f, A = cfg::STREAM_RATE_ACCEL;
  float best = cfg::STREAM_PLAY_SPEED;
  uint16_t k = uint16_t(streamT);
  for (uint8_t n = 0; k + 1 < streamCount && n <= cfg::STREAM_LOOKAHEAD; ++k, ++n) {
    const float d = fmaxf(0.0f, float(k) - streamT) * segS;
    const float r = segmentRateLimit(k);
    best = fminf(best, sqrtf(r * r + 2.0f * A * d));
  }
  const float dEnd = fmaxf(0.0f, float(streamCount - 1) - streamT) * segS;
  return fminf(best, sqrtf(2.0f * A * dEnd) + 0.03f);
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
        if (!waiting) { waiting = true; waitStart = millis(); return; }
        if (uint32_t(millis() - waitStart) < 300) return;
        waiting = false;
        streamPreMove = false;
        streamT = 0.0f; playRate = 0.0f;
        for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) { streamVel[i] = 0.0f; streamTarget[i] = motion.current.servo[i]; }
        lastTick = micros();
      }
      return;
    }
    const uint8_t G = cfg::SERVO_COUNT - 1; // kep
    // 1) Moi tick >= 2 ms: dung dt thuc te (<= 7.5ms) de phat dung toc do luc day, KHONG bi cham/do!
    const uint32_t nowUs = micros();
    if (uint32_t(nowUs - lastTick) >= cfg::TICK_US) {
      const float dtR = constrain(float(uint32_t(nowUs - lastTick)) / 1000000.0f, 0.0005f, 0.0075f);
      lastTick = nowUs;
      const float segS = cfg::STREAM_SAMPLE_MS / 1000.0f;
      const float lastIdx = float(streamCount - 1);
      if (streamT < lastIdx) {
        playRate = fminf(playRate + cfg::STREAM_RATE_ACCEL * dtR, streamRateTarget());
        playRate = fmaxf(playRate, 0.03f);
        streamT = fminf(streamT + playRate * dtR / segS, lastIdx);
      }
      uint16_t idx = uint16_t(streamT);
      if (idx > streamCount - 2) idx = streamCount - 2;
      const float frac = streamT - float(idx);
      const float tb = streamBuf[idx].base + (streamBuf[idx + 1].base - streamBuf[idx].base) * frac;
      const int32_t delta = int32_t(lroundf(tb)) - motion.current.base;
      if (delta != 0) { motion.current.base += (delta > 0 ? 1 : -1); stepPulse(delta); }
      for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) {
        const float deg = (streamBuf[idx].deciDeg[i] + (streamBuf[idx + 1].deciDeg[i] - streamBuf[idx].deciDeg[i]) * frac) / 10.0f;
        streamTarget[i] = withRepeatOffset(i, deg);
      }
    }
    // 2) Moi 20 ms: 4 khop tay bam thang quy dao (da gioi han toc do o buoc 1), kep chay rieng.
    if (uint32_t(micros() - lastServoWrite) < cfg::SERVO_UPDATE_US) return;
    const float dt = cfg::SERVO_UPDATE_US / 1000000.0f;
    for (uint8_t i = 0; i < G; ++i)
      motion.current.servo[i] = constrain(streamTarget[i], float(cfg::MIN_DEG[i]), float(cfg::MAX_DEG[i]));
    {
      const float err = streamTarget[G] - motion.current.servo[G];
      const float desV = (err >= 0 ? 1.0f : -1.0f) * fminf(cfg::GRIPPER_PLAY_DPS, sqrtf(2.0f * cfg::GRIPPER_PLAY_ACCEL * fabsf(err)));
      const float dv = cfg::GRIPPER_PLAY_ACCEL * dt;
      streamVel[G] += fmaxf(-dv, fminf(dv, desV - streamVel[G]));
      motion.current.servo[G] = constrain(motion.current.servo[G] + streamVel[G] * dt, float(cfg::MIN_DEG[G]), float(cfg::MAX_DEG[G]));
    }
    if (!writeServos()) return;
    const bool done = streamT >= float(streamCount - 1) &&
                      motion.current.base == streamBuf[streamCount - 1].base &&
                      fabsf(streamTarget[G] - motion.current.servo[G]) < 0.5f;
    if (done) {
      if (repeatPlayback) {
        Pose first = motion.current;
        first.base = constrain(int32_t(streamBuf[0].base), cfg::BASE_MIN, cfg::BASE_MAX);
        for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i)
          first.servo[i] = withRepeatOffset(i, streamBuf[0].deciDeg[i] / 10.0f);
        if (motion.start(first, 2500)) { lastTick = micros(); streamPreMove = true; waiting = false; }
        else mode = HOLD;
      } else mode = HOLD;
    }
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

bool runAutoCal(String &reportOut) {
  if (!pcaReady) { reportOut = "LOI: PCA9685 chua san sang!"; say(reportOut.c_str()); return false; }
  inAutoCal = true;
  disableAllOutputs();
  say("=== BAT DAU TU DONG HIEU CHINH 5 BIEN TRO SERVO ===");
  say("Giu vung tay robot, khong cham vao cac khop trong ~10 giay...");
  PotCal nc = potCal;
  Pose pA, pB; pA.base = 0; pB.base = 0;
  for (uint8_t s = 0; s < cfg::SERVO_COUNT; ++s) {
    nc.degA[s] = cfg::CAL_DEG_A[s];
    nc.degB[s] = cfg::CAL_DEG_B[s];
    pA.servo[s] = float(nc.degA[s]);
    pB.servo[s] = float(nc.degB[s]);
  }
  auto glideTo = [&](const Pose &dst) {
    motion.start(dst, 2500);
    lastTick = micros();
    while (motion.active) {
      if (uint32_t(micros() - lastTick) >= cfg::TICK_US) {
        lastTick = micros();
        motion.advance();
        if (!motion.active || uint32_t(micros() - lastServoWrite) >= cfg::SERVO_UPDATE_US) writeServos();
      }
      delay(1);
    }
    writeServos();
    delay(1200);
  };
  Pose now;
  motion.current = readPose(now) ? now : initialPose();
  motion.current.base = 0;
  for (uint8_t s = 0; s < cfg::SERVO_COUNT; ++s) lastPWM[s] = 0xFFFF;
  writeServos();

  say("1/2: Di chuyen toi diem A...");
  glideTo(pA);
  for (uint8_t s = 0; s < cfg::SERVO_COUNT; ++s) {
    uint32_t acc = 0;
    for (uint8_t k = 0; k < 4; ++k) { acc += readMv(s); delay(15); }
    nc.mvA[s] = uint16_t(acc / 4);
  }
  say("2/2: Di chuyen toi diem B...");
  glideTo(pB);
  for (uint8_t s = 0; s < cfg::SERVO_COUNT; ++s) {
    uint32_t acc = 0;
    for (uint8_t k = 0; k < 4; ++k) { acc += readMv(s); delay(15); }
    nc.mvB[s] = uint16_t(acc / 4);
  }
  glideTo(initialPose());
  disableAllOutputs();
  inAutoCal = false;

  bool allOk = true;
  String badList;
  for (uint8_t s = 0; s < cfg::SERVO_COUNT; ++s) {
    const int diff = abs(int(nc.mvB[s]) - int(nc.mvA[s]));
    char buf[96];
    snprintf(buf, sizeof(buf), "  Khop %u (%s): %d deg = %u mV | %d deg = %u mV %s",
             s, cfg::SERVO_NAME[s], nc.degA[s], nc.mvA[s], nc.degB[s], nc.mvB[s],
             diff >= 80 ? "[OK]" : "[LOI: bien tro khong doi ap!]");
    say(buf);
    if (diff < 80) {
      allOk = false;
      if (badList.length()) badList += ", ";
      badList += cfg::SERVO_NAME[s];
    }
  }
  if (!allOk) {
    reportOut = "Hiệu chỉnh thất bại (lỏng/đứt dây biến trở hoặc chưa bật nguồn servo): " + badList;
    say(reportOut.c_str());
    return false;
  }
  nc.checksum = potCalChecksum(nc);
  potCal = nc;
  if (storageReady) preferences.putBytes("potcal", &potCal, sizeof(PotCal));
  say("DA LUU HIEU CHINH VAO FLASH! Bay gio test Teach & Playback se cuc chuan.");
  char summary[220];
  snprintf(summary, sizeof(summary),
           "Đã hiệu chỉnh & lưu Flash! mV(A→B): Vai %u→%u | Khuỷu %u→%u | Cổ gập %u→%u | Cổ xoay %u→%u | Kẹp %u→%u",
           nc.mvA[0], nc.mvB[0], nc.mvA[1], nc.mvB[1], nc.mvA[2], nc.mvB[2],
           nc.mvA[3], nc.mvB[3], nc.mvA[4], nc.mvB[4]);
  reportOut = summary;
  return true;
}
void runAutoCal() { String ignored; runAutoCal(ignored); }

bool runAs5600Cal(String &reportOut) {
  if (!cfg::USE_AS5600 || !asReady) { reportOut = "Lỗi: AS5600 chưa sẵn sàng."; return false; }
  inAutoCal = true;
  disableAllOutputs();
  digitalWrite(cfg::ENABLE_PIN, LOW);
  delay(150);

  const int N = int(lroundf(cfg::STEP_PULSES_PER_REV)); // 200 buoc = 1 vong truc motor (80 deg de)
  static uint16_t raws[205];
  static int32_t unw[205];
  if (N > 200 || !readAs5600Raw(raws[0])) {
    digitalWrite(cfg::ENABLE_PIN, HIGH); inAutoCal = false;
    reportOut = "Lỗi đọc AS5600."; return false;
  }
  unw[0] = raws[0];
  for (int k = 1; k <= N; ++k) {
    stepPulse(1);
    delay(12); // ~83 pps, quay em khong truot buoc
    uint16_t r = 0;
    if (!readAs5600Raw(r)) {
      digitalWrite(cfg::ENABLE_PIN, HIGH); inAutoCal = false;
      reportOut = "Lỗi I2C khi đang đọc AS5600."; return false;
    }
    int16_t diff = int16_t(r) - int16_t(raws[k - 1]);
    if (diff > 2048) diff -= 4096; else if (diff < -2048) diff += 4096;
    raws[k] = r;
    unw[k] = unw[k - 1] + diff;
  }
  // Quay tra lai dung vi tri ban dau (-N buoc)
  delay(150);
  for (int k = 0; k < N; ++k) { stepPulse(-1); delay(12); }
  digitalWrite(cfg::ENABLE_PIN, HIGH);
  inAutoCal = false;

  const int32_t totalSpan = unw[N] - unw[0];
  if (abs(totalSpan) < 3400 || abs(totalSpan) > 4800) {
    char msg[120];
    snprintf(msg, sizeof(msg), "Hiệu chỉnh AS5600 thất bại (độ quay đo được %ld/4096). Kiểm tra nguồn Stepper hoặc nam châm.", (long)totalSpan);
    reportOut = msg; say(msg); return false;
  }
  const float dirSign = (totalSpan >= 0) ? 1.0f : -1.0f;
  int32_t binSum[AS_LUT_SIZE] = {};
  uint16_t binCnt[AS_LUT_SIZE] = {};
  int32_t meanSum = 0;
  static int16_t errAt[205];
  for (int k = 0; k < N; ++k) {
    const float ideal = float(unw[0]) + dirSign * float(k) * 4096.0f / float(N);
    errAt[k] = int16_t(lroundf(ideal - float(unw[k])));
    meanSum += errAt[k];
  }
  const int16_t meanErr = int16_t(lroundf(float(meanSum) / float(N)));
  int16_t maxAbsRaw = 0;
  for (int k = 0; k < N; ++k) {
    const int16_t e = errAt[k] - meanErr;
    if (abs(e) > maxAbsRaw) maxAbsRaw = abs(e);
    const uint8_t b = uint8_t((raws[k] * AS_LUT_SIZE) / 4096) & (AS_LUT_SIZE - 1);
    binSum[b] += e; ++binCnt[b];
  }
  As5600Cal nc;
  for (uint8_t b = 0; b < AS_LUT_SIZE; ++b) {
    if (binCnt[b] > 0) nc.errRaw[b] = int16_t(lroundf(float(binSum[b]) / float(binCnt[b])));
    else {
      uint8_t p = (b + AS_LUT_SIZE - 1) & (AS_LUT_SIZE - 1), q = (b + 1) & (AS_LUT_SIZE - 1);
      while (!binCnt[p] && p != b) p = (p + AS_LUT_SIZE - 1) & (AS_LUT_SIZE - 1);
      while (!binCnt[q] && q != b) q = (q + 1) & (AS_LUT_SIZE - 1);
      nc.errRaw[b] = int16_t(((binCnt[p] ? binSum[p] / int32_t(binCnt[p]) : 0) +
                              (binCnt[q] ? binSum[q] / int32_t(binCnt[q]) : 0)) / 2);
    }
  }
  nc.checksum = asCalChecksum(nc);
  if (!validAsCal(nc)) { reportOut = "Sai số nam châm quá lớn (>90°), cần chỉnh lại nam châm cơ khí."; return false; }
  asCal = nc; asCalReady = true;
  if (storageReady) preferences.putBytes("ascal", &asCal, sizeof(As5600Cal));
  uint16_t cRaw = 0;
  if (readAs5600Corrected(cRaw)) { asLastRaw = cRaw; asMultiRaw = 0; }

  const float maxSteps = float(maxAbsRaw) * cfg::STEP_PULSES_PER_REV / 4096.0f;
  char msg[160];
  snprintf(msg, sizeof(msg), "Đã hiệu chỉnh AS5600 & lưu Flash! Khử sóng lệch tâm ±%.1f xung (±%.1f°).",
           maxSteps, maxSteps * 0.4f);
  reportOut = msg; say(msg);
  return true;
}

void handleSerial() {
  if (Serial.available()) {
    String cmd = Serial.readStringUntil('\n');
    cmd.trim(); cmd.toLowerCase();
    if (cmd == "cal") runAutoCal();
    else if (cmd == "calbase") { String r; runAs5600Cal(r); }
    else if (cmd == "raw") { debugRaw = !debugRaw; say(debugRaw ? "Bat in truc tiep mV/goc (go 'raw' de tat)." : "Tat in truc tiep."); }
    else if (cmd == "zero") {
      if (asReady) { uint16_t r = 0; if (readAs5600Corrected(r)) { asLastRaw = r; asMultiRaw = 0; say("Da dat moc AS5600 = 0."); } }
      else say("AS5600 chua san sang.");
    } else if (cmd == "clearcal") {
      if (storageReady) { preferences.remove("potcal"); preferences.remove("ascal"); }
      asCalReady = false;
      initDefaultPotCal();
      say("Da xoa hieu chinh Flash (potcal + ascal) -> quay ve mac dinh.");
    } else if (cmd.length()) {
      say("Lenh ho tro: cal (tu hieu chinh 5 servo) | raw (xem goc/mV) | zero (moc 0 de) | clearcal");
    }
  }
  if (debugRaw && uint32_t(millis() - lastRawPrint) >= 500) {
    lastRawPrint = millis();
    Pose p; readPose(p);
    char line[140];
    snprintf(line, sizeof(line), "Base:%ld step (%.1f deg) | S0:%.1f(%umV) S1:%.1f(%umV) S2:%.1f(%umV) S3:%.1f(%umV) S4:%.1f(%umV)",
             (long)p.base, p.base * 0.4f,
             p.servo[0], readMv(0), p.servo[1], readMv(1), p.servo[2], readMv(2),
             p.servo[3], readMv(3), p.servo[4], readMv(4));
    say(line);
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
  for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) ledcServoInit(i, cfg::SERVO_LEDC_PIN[i]);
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
  const bool movingFast = motion.active || motion.live || (webOwner && webJogKind != JOG_NONE) ||
                          (!webOwner && (mode == PLAY || mode == PLAY_STREAM));
  handleSerial();
  pollAs5600();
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
    updateMvClosedLoop();
    sampleDiagLog();
  }
  publishState();
  updateLeds();
  // KHONG delay(1) khi robot dang chuyen dong -> nhip 500 Hz deu tam tap!
  if (movingFast) yield(); else delay(1);
}
