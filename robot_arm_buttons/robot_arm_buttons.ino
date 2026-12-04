// Robot arm: Teach bang tay + Playback bang nut bam, doc goc bang bien tro.
// Nut: TEACH(13) LUU(14) PLAY(25) DUNG(26). Xem README.
#include <Arduino.h>
#include <Wire.h>
#include <Preferences.h>
#include <Adafruit_PWMServoDriver.h>
#include "Config.h"
#include "Motion.h"
#include "Program.h"

enum Mode { TEACH, PLAY, HOLD };
enum BtnEvent { NONE, SHORT_PRESS, LONG_PRESS };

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

Adafruit_PWMServoDriver pwm(cfg::PCA_ADDRESS);
Preferences preferences;
Motion motion;
Waypoint points[cfg::MAX_POINTS];
SavedProgram saved;
Button btnTeach(cfg::BTN_TEACH), btnSave(cfg::BTN_SAVE), btnPlay(cfg::BTN_PLAY), btnStop(cfg::BTN_STOP);

Mode mode = TEACH;
uint16_t pointCount = 0, playIndex = 0, lastPWM[cfg::SERVO_COUNT];
bool haveRef = false, pcaReady = false, storageReady = false;
bool waiting = false, repeatPlayback = false, firstLeg = false;
uint16_t refRaw[cfg::SERVO_COUNT + 1];
uint32_t lastTick = 0, waitStart = 0, lastPrint = 0;

void say(const char *m) { Serial.println(m); }

uint16_t readRaw(uint8_t i) {
  uint32_t sum = 0;
  for (uint8_t n = 0; n < cfg::POT_SAMPLES; ++n) sum += analogRead(cfg::POT_PIN[i]);
  return sum / cfg::POT_SAMPLES;
}

// Doc 6 bien tro. Tra false neu day bi ngat / cham mass hoac vuot gioi han khop.
bool readPose(Pose &out, uint16_t *rawOut = nullptr) {
  bool ok = true;
  for (uint8_t i = 0; i <= cfg::SERVO_COUNT; ++i) {
    const uint16_t raw = readRaw(i);
    if (rawOut) rawOut[i] = raw;
    if (raw < cfg::POT_RAW_MIN || raw > cfg::POT_RAW_MAX) ok = false;
    float deg = (int(raw) - int(refRaw[i])) * cfg::POT_DEG_RANGE / 4095.0f;
    if (cfg::POT_REVERSE[i]) deg = -deg;
    if (i == 0) {
      out.base = lroundf(deg * cfg::BASE_PULSES_PER_DEG);
      if (out.base < cfg::BASE_MIN - 20 || out.base > cfg::BASE_MAX + 20) ok = false;
      out.base = constrain(out.base, cfg::BASE_MIN, cfg::BASE_MAX);
    } else {
      const uint8_t s = i - 1;
      float angle = cfg::START_DEG[s] + deg;
      if (angle < cfg::MIN_DEG[s] - 5 || angle > cfg::MAX_DEG[s] + 5) ok = false;
      out.servo[s] = constrain(angle, float(cfg::MIN_DEG[s]), float(cfg::MAX_DEG[s]));
    }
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

// Nha luc: servo tat xung, stepper nha -> co the xoay khop bang tay.
void releaseOutputs() {
  digitalWrite(cfg::ENABLE_PIN, HIGH);
  digitalWrite(cfg::STEP_PIN, LOW);
  motion.stop();
  waiting = false;
  servosOff();
  mode = TEACH;
}

bool writeServos() {
  for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) {
    float degrees = motion.current.servo[i];
    if (cfg::REVERSE_SERVO[i]) degrees = 180.0f - degrees;
    const float us = cfg::MIN_US[i] + (cfg::MAX_US[i] - cfg::MIN_US[i]) * degrees / 180.0f;
    const uint16_t ticks = uint16_t(lroundf(us * cfg::SERVO_HZ * 4096.0f / 1000000.0f));
    if (ticks == lastPWM[i]) continue;
    const uint16_t on = cfg::STAGGER_SERVO_PULSES ? i * 4096U / cfg::SERVO_COUNT : 0;
    if (pwm.setPWM(cfg::CHANNEL[i], on, (on + ticks) & 0x0FFF) != 0) {
      pcaReady = false;
      motion.stop();
      mode = HOLD;
      say("LOI I2C/PCA9685. Kiem tra day roi khoi dong lai.");
      return false;
    }
    lastPWM[i] = ticks;
  }
  return true;
}

void startLeg(uint32_t ms) {
  waiting = false;
  motion.start(poseOf(points[playIndex]), ms);
  lastTick = micros();
}

void serviceMotion() {
  if (mode != PLAY) return;
  if (motion.active && uint32_t(micros() - lastTick) >= cfg::TICK_US) {
    lastTick = micros();
    const int32_t previous = motion.current.base;
    motion.advance();
    const int32_t delta = motion.current.base - previous;
    if (delta != 0) {
      digitalWrite(cfg::DIR_PIN, (delta > 0) != cfg::REVERSE_STEP ? HIGH : LOW);
      delayMicroseconds(5);
      digitalWrite(cfg::STEP_PIN, HIGH);
      delayMicroseconds(5);
      digitalWrite(cfg::STEP_PIN, LOW);
    }
    if (!writeServos()) return;
    if (!motion.active) { waiting = true; waitStart = millis(); }
  }
  if (waiting && uint32_t(millis() - waitStart) >= points[playIndex].holdMs) {
    ++playIndex;
    if (playIndex >= pointCount) {
      if (repeatPlayback) playIndex = 0;
      else { say("Da chay het chuoi. Bam TEACH de nha luc hoac PLAY de chay lai."); mode = HOLD; waiting = false; return; }
    }
    startLeg(points[playIndex].moveMs);
  }
}

void captureReference() {
  uint16_t raw[cfg::SERVO_COUNT + 1];
  Pose unused;
  for (uint8_t i = 0; i <= cfg::SERVO_COUNT; ++i) refRaw[i] = 2048; // chi de readPose doc raw
  readPose(unused, raw);
  for (uint8_t i = 0; i <= cfg::SERVO_COUNT; ++i) {
    if (raw[i] < cfg::POT_RAW_MIN || raw[i] > cfg::POT_RAW_MAX) {
      Serial.print("Bien tro kenh "); Serial.print(i);
      Serial.println(" ngat day/cham mass hoac o sat cuoi hanh trinh. Chua dat tu the bat dau.");
      return;
    }
  }
  for (uint8_t i = 0; i <= cfg::SERVO_COUNT; ++i) refRaw[i] = raw[i];
  haveRef = true;
  say("Da dat TU THE BAT DAU tu vi tri tay hien tai. Che do TEACH: di chuyen khop bang tay, bam LUU de ghi diem.");
}

void recordPoint() {
  if (!haveRef) { say("Chua dat tu the bat dau. Dat robot vao tu the bat dau roi bam TEACH."); return; }
  if (pointCount >= cfg::MAX_POINTS) { say("Day danh sach diem."); return; }
  Pose pose;
  if (!readPose(pose)) { say("Doc bien tro ngoai gioi han hoac loi day. Khong ghi diem."); return; }
  Waypoint p;
  p.base = pose.base;
  for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) p.servo[i] = lroundf(pose.servo[i]);
  p.moveMs = cfg::DEFAULT_MOVE_MS; p.holdMs = cfg::DEFAULT_HOLD_MS;
  points[pointCount++] = p;
  Serial.print("Da ghi diem "); Serial.print(pointCount); Serial.println(". Giu LUU > 1.5 s de luu vao bo nho.");
}

void persist() {
  if (!storageReady) { say("Bo nho NVS chua san sang."); return; }
  saved = SavedProgram{};
  saved.count = pointCount;
  for (uint16_t i = 0; i < pointCount; ++i) saved.points[i] = points[i];
  saved.checksum = programChecksum(saved);
  say(preferences.putBytes("program", &saved, sizeof(saved)) == sizeof(saved)
          ? "Da luu chuoi vao bo nho ESP32." : "Luu that bai. Danh sach RAM van con.");
}

void loadSaved() {
  if (!storageReady || preferences.getBytesLength("program") != sizeof(saved) ||
      preferences.getBytes("program", &saved, sizeof(saved)) != sizeof(saved) || !validProgram(saved)) return;
  pointCount = saved.count;
  for (uint16_t i = 0; i < pointCount; ++i) points[i] = saved.points[i];
  Serial.print("Da nap "); Serial.print(pointCount); Serial.println(" diem da luu.");
}

void startPlayback(bool loop) {
  if (!pointCount) { say("Chua co diem nao. Bam LUU truoc."); return; }
  if (!pcaReady) { say("PCA9685 chua san sang."); return; }
  if (mode == TEACH) {
    if (!haveRef) { say("Chua dat tu the bat dau."); return; }
    Pose now;
    if (!readPose(now)) { say("Doc bien tro ngoai gioi han hoac loi day. Khong chay."); return; }
    motion.current = now;
    for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) lastPWM[i] = 0xFFFF;
    if (!writeServos()) return;  // Servo nhan dung goc tay vua dat -> khong giat.
    digitalWrite(cfg::ENABLE_PIN, LOW);
  }
  repeatPlayback = loop;
  playIndex = 0;
  mode = PLAY;
  startLeg(cfg::RETURN_MS);
  say(loop ? "PLAY (lap lai)." : "PLAY.");
}

void handleButtons() {
  const BtnEvent teach = btnTeach.update(), save = btnSave.update();
  const BtnEvent play = btnPlay.update(), stop = btnStop.update();
  if (stop != NONE) {
    if (stop == SHORT_PRESS) {
      if (mode == PLAY) { motion.stop(); waiting = false; mode = HOLD; say("DUNG. Giu luc. Bam DUNG/TEACH de nha luc, PLAY de chay lai."); }
      else if (mode == HOLD) { releaseOutputs(); say("Da nha luc. Che do TEACH."); }
    } else if (mode == TEACH) { pointCount = 0; say("Da xoa danh sach RAM. Giu LUU de ghi de len bo nho."); }
    return;
  }
  if (teach != NONE) {
    if (mode != TEACH) { releaseOutputs(); say("Da nha luc. Che do TEACH."); }
    else if (teach == LONG_PRESS || !haveRef) { captureReference(); }
    else say("Dang o che do TEACH.");
    return;
  }
  if (save != NONE && mode == TEACH) { if (save == LONG_PRESS) persist(); else recordPoint(); return; }
  if (play != NONE && mode != PLAY) startPlayback(play == LONG_PRESS);
}

void updateLed() {
  uint16_t period = 0;
  if (mode == TEACH && !haveRef) period = 100;
  else if (mode == PLAY) period = 500;
  else if (mode == HOLD) period = 250;
  digitalWrite(cfg::LED_PIN, period ? (millis() / period) % 2 : HIGH);
}

void printPose() {
  if (mode != TEACH || uint32_t(millis() - lastPrint) < 500) return;
  lastPrint = millis();
  Pose p;
  uint16_t raw[cfg::SERVO_COUNT + 1];
  const bool ok = readPose(p, raw);
  Serial.print(haveRef ? "Pose" : "RAW ");
  for (uint8_t i = 0; i <= cfg::SERVO_COUNT; ++i) {
    Serial.print(' ');
    if (!haveRef) Serial.print(raw[i]);
    else if (i == 0) Serial.print(p.base);
    else Serial.print(p.servo[i - 1], 1);
  }
  Serial.println(ok ? "" : "  [NGOAI GIOI HAN/LOI DAY]");
}

void setup() {
  Serial.begin(115200);
  digitalWrite(cfg::ENABLE_PIN, HIGH); pinMode(cfg::ENABLE_PIN, OUTPUT);
  pinMode(cfg::STEP_PIN, OUTPUT); pinMode(cfg::DIR_PIN, OUTPUT);
  pinMode(cfg::LED_PIN, OUTPUT);
  analogReadResolution(12);
  for (uint8_t i = 0; i <= cfg::SERVO_COUNT; ++i) {
    pinMode(cfg::POT_PIN[i], INPUT);
    analogSetPinAttenuation(cfg::POT_PIN[i], ADC_11db);
  }
  btnTeach.begin(); btnSave.begin(); btnPlay.begin(); btnStop.begin();
  Wire.begin(cfg::SDA_PIN, cfg::SCL_PIN);
  Wire.setTimeOut(20);
  pcaReady = pwm.begin();
  if (pcaReady) {
    pwm.setPWMFreq(cfg::SERVO_HZ);
    for (uint8_t i = 0; i < 16; ++i) if (pwm.setPWM(i, 0, 4096) != 0) pcaReady = false;
  }
  if (!pcaReady) say("Khong tim thay PCA9685 tai 0x40. Kiem tra VCC, SDA, SCL, GND.");
  storageReady = preferences.begin("robotarm_btn", false);
  loadSaved();
  say("San sang. Dat robot vao TU THE BAT DAU bang tay roi bam TEACH.");
}

void loop() {
  handleButtons();
  serviceMotion();
  printPose();
  updateLed();
  delay(1);
}
