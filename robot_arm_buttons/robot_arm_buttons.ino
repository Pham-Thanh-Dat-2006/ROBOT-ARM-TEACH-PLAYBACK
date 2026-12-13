// Robot arm: Teach bang tay + Playback bang 3 nut bam & 3 den LED, doc goc bang bien tro.
// Nut: TEACH(13) SAVE(14) REPEAT(25). LED: TEACH(26) SAVE(18) REPEAT(4). Xem README.
#include <Arduino.h>
#include <Wire.h>
#include <Preferences.h>
#include <Adafruit_PWMServoDriver.h>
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

SavedStream savedStream;

Adafruit_PWMServoDriver pwm(cfg::PCA_ADDRESS);
Preferences preferences;
Motion motion;
Waypoint points[cfg::MAX_POINTS];
StreamFrame streamBuf[cfg::MAX_STREAM_FRAMES];
SavedProgram saved;
PotCal potCal;
Button btnTeach(cfg::BTN_TEACH), btnSave(cfg::BTN_SAVE), btnRepeat(cfg::BTN_REPEAT);

Mode mode = TEACH;
uint16_t pointCount = 0, playIndex = 0, lastPWM[cfg::SERVO_COUNT];
uint16_t streamCount = 0;
bool streamRecording = false, streamPreMove = false;
uint32_t lastSampleAt = 0, streamPlayStart = 0;
float streamFiltered[cfg::SERVO_COUNT] = {};
float streamVel[cfg::SERVO_COUNT] = {};
float streamBasePos = 0.0f, streamBaseVel = 0.0f;
bool haveRef = false, hasCal = false, pcaReady = false, asReady = false, storageReady = false;
uint16_t asLastRaw = 0;
int32_t asMultiRaw = 0; // Dem da vong AS5600 (1 vong motor = 4096, 1 vong de = 4 x 4096)
uint32_t lastAsPoll = 0;

void initDefaultCal() {
  for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) {
    potCal.degA[i] = cfg::CAL_DEG_A[i];
    potCal.degB[i] = cfg::CAL_DEG_B[i];
    potCal.mvA[i] = cfg::CAL_MV_A[i];
    potCal.mvB[i] = cfg::CAL_MV_B[i];
  }
  potCal.checksum = potCalChecksum(potCal);
  hasCal = true;
  if (!cfg::HAS_BASE_POT) haveRef = true;
}
bool waiting = false, repeatPlayback = false;
uint16_t refRaw[cfg::SERVO_COUNT + 1];
uint32_t lastTick = 0, lastServoWrite = 0, waitStart = 0, lastPrint = 0;

// Trang thai nhay/sang cua den LED_SAVE (khong dung delay de tranh chan chuyen dong)
uint32_t saveLedUntil = 0;
uint8_t saveLedBlinks = 0;
uint32_t saveLedToggleAt = 0;
bool saveLedOn = false;

void say(const char *m) { Serial.println(m); }

void pulseSaveLed(uint32_t ms = cfg::SAVE_LED_MS) {
  saveLedBlinks = 0;
  saveLedOn = true;
  saveLedUntil = millis() + ms;
  digitalWrite(cfg::LED_SAVE, HIGH);
}

void blinkSaveLed(uint8_t times) {
  saveLedBlinks = times * 2;
  saveLedOn = false;
  saveLedUntil = 0;
  saveLedToggleAt = millis();
}

uint16_t readMv(uint8_t i) {
  // Lay mau trung binh sau khi bo 2 gia tri nhiễu cuc dai/cuc tieu (trimmed mean).
  uint32_t sum = 0;
  uint16_t mn = 65535, mx = 0;
  for (uint8_t n = 0; n < cfg::POT_SAMPLES; ++n) {
    const uint16_t v = analogReadMilliVolts(cfg::POT_PIN[i]);
    sum += v;
    if (v < mn) mn = v;
    if (v > mx) mx = v;
  }
  if (cfg::POT_SAMPLES > 2) return (sum - mn - mx) / (cfg::POT_SAMPLES - 2);
  return sum / cfg::POT_SAMPLES;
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

// Cap nhat bo dem da vong AS5600 lien tuc (bat ke 4 vong step = 1 vong de khong bi nhay moc 360).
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
  uint8_t st = 0;
  uint16_t raw = 0;
  if (!readAs5600Reg(0x0B, &st, 1) || !readAs5600Raw(raw)) {
    asReady = false;
    say("Khong tim thay AS5600 tai 0x36 (van chay binh thuong 5 servo).");
    return;
  }
  asReady = true;
  asLastRaw = raw;
  asMultiRaw = 0;
  Serial.print("AS5600 OK (0x36) | Nam cham: ");
  if (st & 0x10) say("QUA XA / YEU (dua nam cham lai gan ~1.5-2mm)");
  else if (st & 0x08) say("QUA GAN / MANH (noi ra chut ~2mm)");
  else if (st & 0x20) say("CHUAN (MD=1)");
  else say("CHUA PHAT HIEN NAM CHAM!");
}

// Doc dien ap (mV) 5 bien tro servo (+ truc de qua AS5600 hoac bien tro de).
bool readPose(Pose &out, uint16_t *mvOut = nullptr) {
  bool ok = true;
  out.base = (cfg::USE_AS5600 && asReady) ? baseStepsFromAs5600() : 0;
  if (mvOut) mvOut[0] = 0;
  const uint8_t startIdx = (!cfg::USE_AS5600 && cfg::HAS_BASE_POT) ? 0 : 1;
  for (uint8_t i = startIdx; i <= cfg::SERVO_COUNT; ++i) {
    const uint16_t mv = readMv(i);
    if (mvOut) mvOut[i] = mv;
    if (mv < cfg::POT_MV_MIN || mv > cfg::POT_MV_MAX) ok = false;
    if (i == 0) {
      float deg = (int(mv) - int(refRaw[0])) * cfg::POT_DEG_RANGE / 3300.0f;
      if (cfg::POT_REVERSE[0]) deg = -deg;
      out.base = lroundf(deg * cfg::BASE_PULSES_PER_DEG);
      if (out.base < cfg::BASE_MIN - 20 || out.base > cfg::BASE_MAX + 20) ok = false;
      out.base = constrain(out.base, cfg::BASE_MIN, cfg::BASE_MAX);
    } else {
      const uint8_t s = i - 1;
      const float slope = float(potCal.degB[s] - potCal.degA[s]) /
                          float(int(potCal.mvB[s]) - int(potCal.mvA[s]));
      float angle = potCal.degA[s] + (int(mv) - int(potCal.mvA[s])) * slope;
      // Luon kep an toan trong [MIN_DEG, MAX_DEG], khong tu choi SAVE khi gan 0/180 do.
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
  streamRecording = false;
  streamPreMove = false;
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
  lastServoWrite = micros();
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
    if (!motion.active || uint32_t(micros() - lastServoWrite) >= cfg::SERVO_UPDATE_US) {
      if (!writeServos()) return;
    }
    if (!motion.active) { waiting = true; waitStart = millis(); }
  }
  if (waiting && uint32_t(millis() - waitStart) >= points[playIndex].holdMs) {
    ++playIndex;
    if (playIndex >= pointCount) {
      if (repeatPlayback) playIndex = 0;
      else {
        say("Da chay het chuoi. Bam TEACH de nha luc hoac REPEAT de chay lai.");
        mode = HOLD;
        waiting = false;
        return;
      }
    }
    startLeg(points[playIndex].moveMs);
  }
}

void captureReference() {
  uint16_t mv[cfg::SERVO_COUNT + 1];
  Pose unused;
  readPose(unused, mv);
  const uint8_t startIdx = cfg::HAS_BASE_POT ? 0 : 1;
  for (uint8_t i = startIdx; i <= cfg::SERVO_COUNT; ++i) {
    if (mv[i] < cfg::POT_MV_MIN || mv[i] > cfg::POT_MV_MAX) {
      Serial.print("Bien tro kenh "); Serial.print(i);
      Serial.print(" ("); Serial.print(mv[i]);
      Serial.println(" mV) ngoai vung hop le -> kiem tra nguon 12V / day tin hieu.");
      return;
    }
  }
  for (uint8_t i = startIdx; i <= cfg::SERVO_COUNT; ++i) refRaw[i] = mv[i];
  haveRef = true;
  say("Da san sang che do TEACH: di chuyen khop bang tay, bam SAVE de ghi diem.");
}

inline float applyAutoGrip(float deg) {
  if (cfg::GRIPPER_AUTO_CLOSE && deg >= cfg::GRIPPER_CLOSE_THRESHOLD)
    return float(cfg::GRIPPER_CLOSED_DEG);
  return deg;
}

void recordPoint() {
  if (!haveRef) { say("Chua dat tu the bat dau. Dat robot vao tu the bat dau roi bam TEACH."); return; }
  if (pointCount >= cfg::MAX_POINTS) { say("Day danh sach diem."); return; }
  Pose pose;
  if (!readPose(pose)) { say("Doc bien tro ngoai gioi han hoac loi day. Khong ghi diem."); return; }
  pose.servo[cfg::SERVO_COUNT - 1] = applyAutoGrip(pose.servo[cfg::SERVO_COUNT - 1]);
  Waypoint p;
  p.base = pose.base;
  for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) p.servo[i] = lroundf(pose.servo[i]);
  p.moveMs = cfg::DEFAULT_MOVE_MS; p.holdMs = cfg::DEFAULT_HOLD_MS;
  points[pointCount++] = p;
  pulseSaveLed();
  Serial.print("Da ghi diem "); Serial.print(pointCount);
  Serial.println(". Giu SAVE > 1.5 s de luu vao bo nho.");
}

void persist() {
  if (!storageReady) { say("Bo nho NVS chua san sang."); return; }
  saved = SavedProgram{};
  saved.count = pointCount;
  for (uint16_t i = 0; i < pointCount; ++i) saved.points[i] = points[i];
  saved.checksum = programChecksum(saved);
  if (preferences.putBytes("program", &saved, sizeof(saved)) == sizeof(saved)) {
    preferences.remove("stream"); // Uu tien chuoi tung diem vua luu khi bat nguon lai.
    blinkSaveLed(3);
    say("Da luu chuoi tung diem vao bo nho ESP32.");
  } else {
    say("Luu that bai. Danh sach RAM van con.");
  }
}

float catmullRom(float p0, float p1, float p2, float p3, float u);
void resampleStreamFromKeyframes(const uint16_t *kfIdx, const StreamFrame *kfVal, uint16_t kfCount);

void loadSaved() {
  initDefaultCal();
  if (!storageReady) return;
  PotCal tmp;
  if (preferences.getBytesLength("potcal") == sizeof(tmp) &&
      preferences.getBytes("potcal", &tmp, sizeof(tmp)) == sizeof(tmp) && validPotCal(tmp)) {
    potCal = tmp;
    say("Da nap bang hieu chinh 5 bien tro tu bo nho NVS.");
  } else {
    say("Dung bang hieu chinh dien ap (mV) trong Config.h.");
  }
  if (preferences.getBytesLength("stream") == sizeof(savedStream) &&
      preferences.getBytes("stream", &savedStream, sizeof(savedStream)) == sizeof(savedStream) &&
      validSavedStream(savedStream)) {
    streamCount = savedStream.totalFrames;
    resampleStreamFromKeyframes(savedStream.kfIdx, savedStream.kfVal, savedStream.kfCount);
    pointCount = 0;
    Serial.print("Da nap doan ghi lien tuc tu bo nho (");
    Serial.print(savedStream.kfCount);
    Serial.print(" keyframe, ~");
    Serial.print((streamCount * cfg::STREAM_SAMPLE_MS) / 1000.0f, 1);
    say("s). Bam REPEAT de chay lai!");
    return;
  }
  if (preferences.getBytesLength("program") != sizeof(saved) ||
      preferences.getBytes("program", &saved, sizeof(saved)) != sizeof(saved) || !validProgram(saved)) return;
  pointCount = saved.count;
  for (uint16_t i = 0; i < pointCount; ++i) points[i] = saved.points[i];
  Serial.print("Da nap "); Serial.print(pointCount); Serial.println(" diem da luu.");
}

// Chay muot 1 doan trong che do chan (dung cho tu hieu chinh).
bool moveBlocking(const Pose &target, uint32_t ms) {
  if (!motion.start(target, ms)) return false;
  lastTick = micros();
  while (motion.active) {
    pollAs5600();
    if (uint32_t(micros() - lastTick) >= cfg::TICK_US) {
      lastTick = micros();
      motion.advance();
      if (!motion.active || uint32_t(micros() - lastServoWrite) >= cfg::SERVO_UPDATE_US) {
        if (!writeServos()) return false;
      }
    }
    digitalWrite(cfg::LED_TEACH, (millis() / 120) % 2);
    delay(1);
  }
  return true;
}

void runAutoCal() {
  if (!pcaReady) { say("PCA9685 chua san sang. Khong the hieu chinh."); return; }
  say("=== BAT DAU TU HIEU CHINH 5 BIEN TRO SERVO ===");
  say("Giu tay robot khong bi vuong. Robot se lan luot quay tung khop qua 2 goc mau...");
  motion.stop();
  waiting = false;
  // Dua tung khop ve tu the bat dau an toan truoc khi do.
  motion.current = initialPose();
  for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) lastPWM[i] = 0xFFFF;
  for (int i = cfg::SERVO_COUNT - 1; i >= 0; --i) {
    float degrees = motion.current.servo[i];
    if (cfg::REVERSE_SERVO[i]) degrees = 180.0f - degrees;
    const float us = cfg::MIN_US[i] + (cfg::MAX_US[i] - cfg::MIN_US[i]) * degrees / 180.0f;
    const uint16_t ticks = uint16_t(lroundf(us * cfg::SERVO_HZ * 4096.0f / 1000000.0f));
    const uint16_t on = cfg::STAGGER_SERVO_PULSES ? i * 4096U / cfg::SERVO_COUNT : 0;
    if (pwm.setPWM(cfg::CHANNEL[i], on, (on + ticks) & 0x0FFF) != 0) { pcaReady = false; say("Loi I2C."); return; }
    lastPWM[i] = ticks;
    delay(450);
  }
  delay(600);

  PotCal cal;
  bool allOk = true;
  for (uint8_t s = 0; s < cfg::SERVO_COUNT; ++s) {
    cal.degA[s] = cfg::CAL_DEG_A[s];
    cal.degB[s] = cfg::CAL_DEG_B[s];
    Pose p = initialPose();
    p.servo[s] = cal.degA[s];
    if (!moveBlocking(p, 1800)) { releaseOutputs(); return; }
    delay(500);
    cal.mvA[s] = readMv(s + 1);

    p.servo[s] = cal.degB[s];
    if (!moveBlocking(p, 2000)) { releaseOutputs(); return; }
    delay(500);
    cal.mvB[s] = readMv(s + 1);

    p.servo[s] = cfg::START_DEG[s];
    if (!moveBlocking(p, 1500)) { releaseOutputs(); return; }

    Serial.print("Servo "); Serial.print(s + 1); Serial.print(" ("); Serial.print(cfg::SERVO_NAME[s]);
    Serial.print("): "); Serial.print(cal.degA[s]); Serial.print("deg->"); Serial.print(cal.mvA[s]);
    Serial.print("mV | "); Serial.print(cal.degB[s]); Serial.print("deg->"); Serial.print(cal.mvB[s]);
    Serial.println("mV");
    if (abs(int(cal.mvB[s]) - int(cal.mvA[s])) < 80) {
      Serial.print("  [LOI] Bien tro servo "); Serial.print(s + 1);
      say(" thay doi qua it (<80 mV) -> kiem tra day tin hieu hoac cu co khi!");
      allOk = false;
    }
  }
  releaseOutputs();
  if (!allOk) { say("Hieu chinh THAT BAI. Chua luu."); return; }
  cal.checksum = potCalChecksum(cal);
  potCal = cal;
  hasCal = true;
  if (!cfg::HAS_BASE_POT) haveRef = true;
  if (storageReady && preferences.putBytes("potcal", &potCal, sizeof(potCal)) == sizeof(potCal)) {
    blinkSaveLed(3);
    say("=== HIEU CHINH THANH CONG & DA LUU VAO BO NHO ESP32 ===");
  } else {
    say("Hieu chinh OK trong RAM nhung luu NVS that bai.");
  }
}

void handleSerial() {
  static char buf[16];
  static uint8_t len = 0;
  while (Serial.available()) {
    const char c = char(Serial.read());
    if (c == '\r' || c == '\n') {
      buf[len] = 0;
      if (len > 0) {
        if (strcmp(buf, "cal") == 0) runAutoCal();
        else if (strcmp(buf, "clearcal") == 0) {
          if (storageReady) preferences.remove("potcal");
          initDefaultCal();
          say("Da xoa NVS, quay ve bang dien ap mac dinh trong Config.h.");
        } else if (strcmp(buf, "zero") == 0) {
          asMultiRaw = 0;
          say("Da dat moc AS5600 = 0.");
        } else if (strcmp(buf, "teststep") == 0) {
          // Phat dung 200 xung STEP cham va do AS5600 de biet chinh xac microstep & chieu quay!
          pollAs5600();
          const int32_t beforeRaw = asMultiRaw;
          digitalWrite(cfg::ENABLE_PIN, LOW);
          digitalWrite(cfg::DIR_PIN, cfg::REVERSE_STEP ? LOW : HIGH);
          delay(20);
          for (int k = 0; k < 200; ++k) {
            digitalWrite(cfg::STEP_PIN, HIGH); delayMicroseconds(20);
            digitalWrite(cfg::STEP_PIN, LOW);  delay(4);
            pollAs5600();
          }
          delay(50); pollAs5600();
          digitalWrite(cfg::ENABLE_PIN, HIGH);
          const int32_t diff = asMultiRaw - beforeRaw;
          Serial.print("Phat 200 xung -> AS5600 doi: "); Serial.print(diff);
          Serial.print(" ticks ("); Serial.print(float(diff) / 4096.0f, 3);
          Serial.println(" vong motor)");
          if (abs(diff) > 20) {
            const float ppr = 200.0f * 4096.0f / float(abs(diff));
            Serial.print("=> STEP_PULSES_PER_REV thuc te ~ "); Serial.print(ppr, 0);
            Serial.print(" | AS5600_REVERSE nen dat: ");
            say(diff < 0 ? "true" : "false");
          } else {
            say("=> Motor khong quay! Kiem tra nguon 12V / Vref / day A4988.");
          }
        }
      }
      len = 0;
    } else if (size_t(len) + 1 < sizeof(buf)) {
      buf[len++] = c;
    }
  }
}

void startStreamRecording() {
  Pose now;
  if (!readPose(now)) {
    say("Loi doc bien tro (chua bat 12V?). Khong the bat dau ghi lien tuc.");
    return;
  }
  pointCount = 0;
  streamCount = 0;
  streamBuf[0].base = int16_t(constrain(now.base, int32_t(-32000), int32_t(32000)));
  for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) {
    const float v = (i == cfg::SERVO_COUNT - 1) ? applyAutoGrip(now.servo[i]) : now.servo[i];
    streamFiltered[i] = v;
    streamBuf[0].deciDeg[i] = int16_t(lroundf(v * 10.0f));
  }
  streamCount = 1;
  streamRecording = true;
  lastSampleAt = millis();
  say("=== BAT DAU GHI CHUYEN DONG LIEN TUC === Cam tay mua tu do, bam SAVE de dung ghi.");
}

void smoothStreamBuffer() {
  if (streamCount < 3) return;
  // Lam min quy dao 2 chieu [1, 2, 1]/4 (zero-phase): xoa gai nhieu & rung tay ma khong bi tre.
  for (uint8_t pass = 0; pass < cfg::STREAM_SMOOTH_PASSES; ++pass) {
    for (uint8_t s = 0; s < cfg::SERVO_COUNT; ++s) {
      int16_t prev = streamBuf[0].deciDeg[s];
      for (uint16_t k = 1; k + 1 < streamCount; ++k) {
        const int16_t cur = streamBuf[k].deciDeg[s];
        const int16_t nxt = streamBuf[k + 1].deciDeg[s];
        streamBuf[k].deciDeg[s] = int16_t((int32_t(prev) + 2 * int32_t(cur) + int32_t(nxt) + 2) / 4);
        prev = cur;
      }
    }
    int16_t prevB = streamBuf[0].base;
    for (uint16_t k = 1; k + 1 < streamCount; ++k) {
      const int16_t curB = streamBuf[k].base;
      const int16_t nxtB = streamBuf[k + 1].base;
      streamBuf[k].base = int16_t((int32_t(prevB) + 2 * int32_t(curB) + int32_t(nxtB) + 2) / 4);
      prevB = curB;
    }
  }
}

float catmullRom(float p0, float p1, float p2, float p3, float u) {
  const float u2 = u * u, u3 = u2 * u;
  return 0.5f * ((2.0f * p1) + (-p0 + p2) * u +
                 (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * u2 +
                 (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * u3);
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
        int16_t clamped = int16_t(constrain(lroundf(sVal),
                                            long(cfg::MIN_DEG[s]) * 10L,
                                            long(cfg::MAX_DEG[s]) * 10L));
        if (s == cfg::SERVO_COUNT - 1 && cfg::GRIPPER_AUTO_CLOSE &&
            clamped >= cfg::GRIPPER_CLOSE_THRESHOLD * 10) {
          clamped = cfg::GRIPPER_CLOSED_DEG * 10;
        }
        streamBuf[k].deciDeg[s] = clamped;
      }
    }
  }
}

void saveStreamToNvs(const uint16_t *kfIdx, const StreamFrame *kfVal, uint16_t kfCount) {
  if (!storageReady || kfCount < 2 || kfCount > MAX_SAVED_KF) return;
  savedStream = SavedStream{};
  savedStream.totalFrames = streamCount;
  savedStream.kfCount = kfCount;
  for (uint16_t i = 0; i < kfCount; ++i) {
    savedStream.kfIdx[i] = kfIdx[i];
    savedStream.kfVal[i] = kfVal[i];
  }
  savedStream.checksum = savedStreamChecksum(savedStream);
  if (preferences.putBytes("stream", &savedStream, sizeof(savedStream)) == sizeof(savedStream)) {
    say("Da tu dong luu doan ghi lien tuc vao bo nho ESP32 (tat nguon khong mat).");
  }
}

// Rut gon 400 khung thanh cac diem chinh (Ramer-Douglas-Peucker) roi noi lai bang duong cong Catmull-Rom Spline.
uint16_t simplifyAndSplineStream() {
  if (streamCount < 4) return streamCount;
  smoothStreamBuffer();

  static bool keep[cfg::MAX_STREAM_FRAMES];
  static uint16_t stA[64], stB[64];
  for (uint16_t i = 0; i < streamCount; ++i) keep[i] = false;
  keep[0] = true;
  keep[streamCount - 1] = true;

  const float baseDegPerStep = 360.0f / (cfg::STEP_PULSES_PER_REV * cfg::BASE_GEAR_RATIO);
  int sp = 0;
  stA[sp] = 0; stB[sp] = streamCount - 1; ++sp;

  while (sp > 0) {
    --sp;
    const uint16_t a = stA[sp], b = stB[sp];
    if (b <= a + 1) continue;
    float maxErr = 0.0f;
    uint16_t best = a;
    const float span = float(b - a);
    for (uint16_t i = a + 1; i < b; ++i) {
      const float u = float(i - a) / span;
      const float baseInterp = streamBuf[a].base + (streamBuf[b].base - streamBuf[a].base) * u;
      float err = fabsf(streamBuf[i].base - baseInterp) * baseDegPerStep;
      for (uint8_t s = 0; s < cfg::SERVO_COUNT; ++s) {
        const float aDeg = streamBuf[a].deciDeg[s] / 10.0f;
        const float bDeg = streamBuf[b].deciDeg[s] / 10.0f;
        const float sErr = fabsf(streamBuf[i].deciDeg[s] / 10.0f - (aDeg + (bDeg - aDeg) * u));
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
  for (uint16_t i = 0; i < streamCount; ++i) {
    if (keep[i]) { kfIdx[kfCount] = i; kfVal[kfCount] = streamBuf[i]; ++kfCount; }
  }
  if (kfCount < 2) return kfCount;

  resampleStreamFromKeyframes(kfIdx, kfVal, kfCount);
  saveStreamToNvs(kfIdx, kfVal, kfCount);
  return kfCount;
}

void stopStreamRecording() {
  streamRecording = false;
  const uint16_t kfCount = simplifyAndSplineStream();
  blinkSaveLed(3);
  Serial.print("=== DA DUNG GHI LIEN TUC: ");
  Serial.print(streamCount);
  Serial.print(" khung -> rut gon con ");
  Serial.print(kfCount);
  Serial.print(" keyframe (Spline ~");
  Serial.print((streamCount * cfg::STREAM_SAMPLE_MS) / 1000.0f, 1);
  say("s). Bam REPEAT de phat lai!");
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
  ++streamCount;
  if (streamCount >= cfg::MAX_STREAM_FRAMES) {
    say("Da day bo nho ghi lien tuc (32 giay). Tu dong dung ghi.");
    stopStreamRecording();
  }
}

void serviceStreamPlayback() {
  if (mode != PLAY_STREAM) return;
  if (streamPreMove) {
    if (motion.active && uint32_t(micros() - lastTick) >= cfg::TICK_US) {
      lastTick = micros();
      const int32_t prev = motion.current.base;
      motion.advance();
      const int32_t delta = motion.current.base - prev;
      if (delta != 0) {
        digitalWrite(cfg::DIR_PIN, (delta > 0) != cfg::REVERSE_STEP ? HIGH : LOW);
        delayMicroseconds(5);
        digitalWrite(cfg::STEP_PIN, HIGH);
        delayMicroseconds(5);
        digitalWrite(cfg::STEP_PIN, LOW);
      }
      if (!motion.active || uint32_t(micros() - lastServoWrite) >= cfg::SERVO_UPDATE_US) {
        if (!writeServos()) return;
      }
    }
    if (!motion.active) {
      streamPreMove = false;
      for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) streamVel[i] = 0.0f;
      streamBasePos = float(motion.current.base);
      streamBaseVel = 0.0f;
      lastTick = micros();
      streamPlayStart = millis();
      say("Dang phat lai chuyen dong lien tuc...");
    }
    return;
  }

  // Phat xung STEP muot cho truc de o chu ky TICK_US (500 Hz).
  if (uint32_t(micros() - lastTick) >= cfg::TICK_US) {
    lastTick = micros();
    const uint32_t elapsedStep = millis() - streamPlayStart;
    const uint32_t idxS = elapsedStep / cfg::STREAM_SAMPLE_MS;
    if (idxS + 1 < streamCount) {
      const float fS = float(elapsedStep % cfg::STREAM_SAMPLE_MS) / float(cfg::STREAM_SAMPLE_MS);
      const float targetB = streamBuf[idxS].base + (streamBuf[idxS + 1].base - streamBuf[idxS].base) * fS;
      const float dtS = cfg::TICK_US / 1000000.0f;
      const float errB = targetB - streamBasePos;
      const float desV = (errB >= 0 ? 1.0f : -1.0f) *
                         fminf(float(cfg::BASE_MAX_PPS), sqrtf(2.0f * cfg::BASE_MAX_ACCEL * fabsf(errB)));
      const float dvB = cfg::BASE_MAX_ACCEL * dtS;
      streamBaseVel += fmaxf(-dvB, fminf(dvB, desV - streamBaseVel));
      streamBasePos = constrain(streamBasePos + streamBaseVel * dtS, float(cfg::BASE_MIN), float(cfg::BASE_MAX));
      const int32_t nextBase = int32_t(lroundf(streamBasePos));
      const int32_t delta = nextBase - motion.current.base;
      if (delta != 0) {
        motion.current.base += (delta > 0 ? 1 : -1);
        digitalWrite(cfg::DIR_PIN, (delta > 0) != cfg::REVERSE_STEP ? HIGH : LOW);
        delayMicroseconds(5);
        digitalWrite(cfg::STEP_PIN, HIGH);
        delayMicroseconds(5);
        digitalWrite(cfg::STEP_PIN, LOW);
      }
    }
  }

  if (uint32_t(micros() - lastServoWrite) < cfg::SERVO_UPDATE_US) return;
  const float dt = cfg::SERVO_UPDATE_US / 1000000.0f; // 0.02 s (50 Hz)
  const uint32_t elapsed = millis() - streamPlayStart;
  const uint32_t idx = elapsed / cfg::STREAM_SAMPLE_MS;
  if (idx + 1 >= streamCount) {
    for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) {
      motion.current.servo[i] = streamBuf[streamCount - 1].deciDeg[i] / 10.0f;
      streamVel[i] = 0.0f;
    }
    if (!writeServos()) return;
    if (repeatPlayback) {
      // Ve em khung dau tien trong 2 giay roi phat lap lai (khong bi giat).
      Pose first = motion.current;
      first.base = streamBuf[0].base;
      for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) first.servo[i] = streamBuf[0].deciDeg[i] / 10.0f;
      motion.start(first, 2000);
      lastTick = micros();
      streamPreMove = true;
    } else {
      say("Da phat het chuyen dong lien tuc. Bam REPEAT de chay lai hoac TEACH de nha luc.");
      mode = HOLD;
    }
    return;
  }

  // Bam quy dao co gioi han van toc + gia toc lien tuc (giong che do tung diem -> khong giat khop khuyu).
  const float frac = float(elapsed % cfg::STREAM_SAMPLE_MS) / float(cfg::STREAM_SAMPLE_MS);
  for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) {
    const float a = streamBuf[idx].deciDeg[i] / 10.0f;
    const float b = streamBuf[idx + 1].deciDeg[i] / 10.0f;
    const float target = a + (b - a) * frac;
    const float err = target - motion.current.servo[i];
    const float desiredVel = (err >= 0 ? 1.0f : -1.0f) *
                             fminf(cfg::STREAM_MAX_DPS, sqrtf(2.0f * cfg::STREAM_MAX_ACCEL * fabsf(err)));
    const float dv = cfg::STREAM_MAX_ACCEL * dt;
    streamVel[i] += fmaxf(-dv, fminf(dv, desiredVel - streamVel[i]));
    motion.current.servo[i] = constrain(motion.current.servo[i] + streamVel[i] * dt,
                                        float(cfg::MIN_DEG[i]), float(cfg::MAX_DEG[i]));
  }
  writeServos();
}

void startStreamPlayback(bool loop) {
  if (streamCount < 2) { say("Chua co du lieu ghi lien tuc."); return; }
  if (!pcaReady) { say("PCA9685 chua san sang."); return; }
  if (mode == TEACH) {
    Pose now;
    if (!readPose(now)) { say("Doc bien tro ngoai gioi han. Khong chay."); return; }
    motion.current = now;
    for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) lastPWM[i] = 0xFFFF;
    if (!writeServos()) return;
    digitalWrite(cfg::ENABLE_PIN, LOW);
  }
  repeatPlayback = loop;
  Pose first = motion.current;
  first.base = streamBuf[0].base;
  for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) first.servo[i] = streamBuf[0].deciDeg[i] / 10.0f;
  motion.start(first, cfg::RETURN_MS);
  lastTick = micros();
  streamPreMove = true;
  mode = PLAY_STREAM;
  say(loop ? "PHAT LIEN TUC (lap lai)." : "PHAT LIEN TUC (1 luot).");
}

void startPlayback(bool loop) {
  if (streamCount >= 2 && pointCount == 0) {
    startStreamPlayback(loop);
    return;
  }
  if (!pointCount) { say("Chua co diem nao. Bam SAVE truoc."); return; }
  if (!pcaReady) { say("PCA9685 chua san sang."); return; }
  if (mode == TEACH) {
    if (!haveRef) { say("Chua dat tu the bat dau."); return; }
    Pose now;
    if (!readPose(now)) { say("Doc bien tro ngoai gioi han hoac loi day. Khong chay."); return; }
    motion.current = now;
    for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) lastPWM[i] = 0xFFFF;
    if (!motion.active || uint32_t(micros() - lastServoWrite) >= cfg::SERVO_UPDATE_US) {
      if (!writeServos()) return;
    }  // Servo nhan dung goc tay vua dat -> khong giat.
    digitalWrite(cfg::ENABLE_PIN, LOW);
  }
  repeatPlayback = loop;
  playIndex = 0;
  mode = PLAY;
  startLeg(cfg::RETURN_MS);
  say(loop ? "REPEAT (chay lap lai)." : "REPEAT (chay 1 luot).");
}

void logButton(const char *name, BtnEvent ev) {
  if (ev == NONE) return;
  Serial.print("[NUT OK] ");
  Serial.print(name);
  Serial.println(ev == LONG_PRESS ? ": giu lau (>1.5s)" : ": bam ngan");
}

void goStartAndTeach() {
  if (!pcaReady) {
    releaseOutputs();
    say("PCA9685 chua san sang. Khong the ve vi tri bat dau.");
    return;
  }
  say("Dang dua tay robot CHAM ve vi tri bat dau (START_DEG)...");
  motion.stop();
  waiting = false;

  // Neu da biet goc hien tai (tu PLAY/HOLD hoac da co moc bien tro) -> noi suy muot, cham 7 giay.
  Pose cur;
  bool knownPose = (mode != TEACH);
  if (!knownPose && haveRef && readPose(cur)) {
    motion.current = cur;
    knownPose = true;
  }

  if (knownPose) {
    for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) lastPWM[i] = 0xFFFF;
    if (!motion.active || uint32_t(micros() - lastServoWrite) >= cfg::SERVO_UPDATE_US) {
      if (!writeServos()) return;
    }
    digitalWrite(cfg::ENABLE_PIN, LOW);
    motion.start(initialPose(), cfg::RETURN_START_MS);
    lastTick = micros();
    while (motion.active) {
      pollAs5600();
      if (uint32_t(micros() - lastTick) >= cfg::TICK_US) {
        lastTick = micros();
        const int32_t prev = motion.current.base;
        motion.advance();
        const int32_t delta = motion.current.base - prev;
        if (delta != 0) {
          digitalWrite(cfg::DIR_PIN, (delta > 0) != cfg::REVERSE_STEP ? HIGH : LOW);
          delayMicroseconds(5);
          digitalWrite(cfg::STEP_PIN, HIGH);
          delayMicroseconds(5);
          digitalWrite(cfg::STEP_PIN, LOW);
        }
        if (!motion.active || uint32_t(micros() - lastServoWrite) >= cfg::SERVO_UPDATE_US) {
      if (!writeServos()) return;
    }
      }
      digitalWrite(cfg::LED_TEACH, (millis() / 150) % 2);
      delay(1);
    }
  } else {
    // Lan dau moi bat nguon (chua biet goc): dua tung khop mot ve START_DEG de tranh giat dong loat.
    motion.current = initialPose();
    for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) lastPWM[i] = 0xFFFF;
    for (int i = cfg::SERVO_COUNT - 1; i >= 0; --i) {
      float degrees = motion.current.servo[i];
      if (cfg::REVERSE_SERVO[i]) degrees = 180.0f - degrees;
      const float us = cfg::MIN_US[i] + (cfg::MAX_US[i] - cfg::MIN_US[i]) * degrees / 180.0f;
      const uint16_t ticks = uint16_t(lroundf(us * cfg::SERVO_HZ * 4096.0f / 1000000.0f));
      const uint16_t on = cfg::STAGGER_SERVO_PULSES ? i * 4096U / cfg::SERVO_COUNT : 0;
      if (pwm.setPWM(cfg::CHANNEL[i], on, (on + ticks) & 0x0FFF) != 0) {
        pcaReady = false;
        say("LOI I2C/PCA9685.");
        return;
      }
      lastPWM[i] = ticks;
      const uint32_t stepEnd = millis() + 450;
      while (int32_t(millis() - stepEnd) < 0) {
        digitalWrite(cfg::LED_TEACH, (millis() / 150) % 2);
        delay(10);
      }
    }
  }

  // Giu yen 0.6s de khop on dinh, doc moc bien tro, bao do tay roi moi nha luc.
  const uint32_t settleUntil = millis() + 600;
  while (int32_t(millis() - settleUntil) < 0) {
    pollAs5600();
    digitalWrite(cfg::LED_TEACH, (millis() / 100) % 2);
    delay(10);
  }
  captureReference();
  pointCount = 0;
  streamCount = 0;
  say("Da xoa chuoi cu trong RAM. Bam SAVE ghi diem, hoac GIU SAVE (>1.5s) de ghi lien tuc.");
  releaseOutputs();
}

void handleButtons() {
  const BtnEvent teach = btnTeach.update();
  const BtnEvent save = btnSave.update();
  const BtnEvent rep = btnRepeat.update();
  logButton("TEACH (D13)", teach);
  logButton("SAVE (D14)", save);
  logButton("REPEAT (D25)", rep);

  if (teach != NONE) {
    if (teach == LONG_PRESS) {
      goStartAndTeach();
    } else {
      pointCount = 0;
      streamCount = 0;
      releaseOutputs();
      say("Che do TEACH (tai cho): bam SAVE ghi tung diem, hoac GIU SAVE (>1.5s) de ghi lien tuc.");
    }
    return;
  }

  if (save != NONE && mode == TEACH) {
    if (streamRecording) {
      stopStreamRecording();
    } else if (save == LONG_PRESS) {
      if (pointCount > 0) persist();
      else startStreamRecording();
    } else {
      streamCount = 0; // Chuyen sang che do ghi tung diem
      recordPoint();
    }
    return;
  }

  if (rep != NONE) {
    if (streamRecording) {
      stopStreamRecording();
      startStreamPlayback(rep == LONG_PRESS);
    } else if (mode == PLAY || mode == PLAY_STREAM) {
      // Bam lai REPEAT khi dang chay -> dung ngay va giu luc.
      motion.stop();
      waiting = false;
      streamPreMove = false;
      mode = HOLD;
      say("DUNG. Giu luc. Bam TEACH de nha luc hoac REPEAT de chay lai.");
    } else {
      startPlayback(rep == LONG_PRESS);
    }
  }
}

void updateLeds() {
  const uint32_t now = millis();

  // 1. LED_TEACH: sang lien tuc khi dang o che do TEACH (nhay cham neu chua bam lay goc).
  if (mode == TEACH) {
    digitalWrite(cfg::LED_TEACH, haveRef ? HIGH : ((now / 300) % 2));
  } else {
    digitalWrite(cfg::LED_TEACH, LOW);
  }

  // 2. LED_SAVE: nhay deu 200ms khi dang GHI LIEN TUC; sang len khi ghi diem; nhay 3 lan khi xong/luu.
  if (streamRecording) {
    digitalWrite(cfg::LED_SAVE, (now / 200) % 2);
  } else if (saveLedBlinks > 0) {
    if (int32_t(now - saveLedToggleAt) >= 0) {
      saveLedOn = !saveLedOn;
      digitalWrite(cfg::LED_SAVE, saveLedOn ? HIGH : LOW);
      --saveLedBlinks;
      saveLedToggleAt = now + 120;
    }
  } else if (saveLedOn && int32_t(now - saveLedUntil) >= 0) {
    saveLedOn = false;
    digitalWrite(cfg::LED_SAVE, LOW);
  }

  // 3. LED_REPEAT: sang lien tuc khi dang chay REPEAT; nhay cham khi tam dung giu luc.
  if (mode == PLAY || mode == PLAY_STREAM) {
    digitalWrite(cfg::LED_REPEAT, HIGH);
  } else if (mode == HOLD) {
    digitalWrite(cfg::LED_REPEAT, (now / 300) % 2);
  } else {
    digitalWrite(cfg::LED_REPEAT, LOW);
  }
}

void printPose() {
  if (mode != TEACH || uint32_t(millis() - lastPrint) < 250) return;
  lastPrint = millis();
  Pose p;
  uint16_t mv[cfg::SERVO_COUNT + 1];
  const bool ok = readPose(p, mv);
  if (cfg::USE_AS5600 && asReady) {
    const float turns = float(asMultiRaw) / 4096.0f;
    const float baseDeg = turns * (360.0f / cfg::BASE_GEAR_RATIO);
    Serial.print("AS5600 RAW:"); Serial.print(asLastRaw);
    Serial.print(" | Vong:"); Serial.print(turns, 2);
    Serial.print(" | De(deg):"); Serial.print(baseDeg, 1);
    Serial.print(" | Xung:"); Serial.print(p.base);
  } else {
    Serial.print("AS5600:CHUA_THAY | Xung:"); Serial.print(p.base);
  }
  Serial.print(" || Servo:");
  for (uint8_t i = 1; i <= cfg::SERVO_COUNT; ++i) {
    Serial.print(' ');
    Serial.print(p.servo[i - 1], 1);
  }
  Serial.println(ok ? "" : "  [12V OFF]");
}

void setup() {
  Serial.begin(115200);
  digitalWrite(cfg::ENABLE_PIN, HIGH); pinMode(cfg::ENABLE_PIN, OUTPUT);
  pinMode(cfg::STEP_PIN, OUTPUT); pinMode(cfg::DIR_PIN, OUTPUT);
  pinMode(cfg::LED_TEACH, OUTPUT); digitalWrite(cfg::LED_TEACH, LOW);
  pinMode(cfg::LED_SAVE, OUTPUT); digitalWrite(cfg::LED_SAVE, LOW);
  pinMode(cfg::LED_REPEAT, OUTPUT); digitalWrite(cfg::LED_REPEAT, LOW);
  analogReadResolution(12);
  const uint8_t startIdx = cfg::HAS_BASE_POT ? 0 : 1;
  for (uint8_t i = startIdx; i <= cfg::SERVO_COUNT; ++i) {
    pinMode(cfg::POT_PIN[i], INPUT);
    analogSetPinAttenuation(cfg::POT_PIN[i], ADC_11db);
  }
  btnTeach.begin(); btnSave.begin(); btnRepeat.begin();
  // Tu kiem tra 3 den LED va 3 nut bam luc khoi dong (chay duoc ca khi chi cam USB).
  say("=== KIEM TRA DEN LED & NUT BAM ===");
  const uint8_t leds[3] = {cfg::LED_TEACH, cfg::LED_SAVE, cfg::LED_REPEAT};
  for (uint8_t i = 0; i < 3; ++i) {
    digitalWrite(leds[i], HIGH); delay(200); digitalWrite(leds[i], LOW);
  }
  Serial.print("Nut TEACH (D13): ");  say(digitalRead(cfg::BTN_TEACH)  == LOW ? "DANG BI NHAN / CHAP MASS!" : "OK");
  Serial.print("Nut SAVE (D14): ");   say(digitalRead(cfg::BTN_SAVE)   == LOW ? "DANG BI NHAN / CHAP MASS!" : "OK");
  Serial.print("Nut REPEAT (D25): "); say(digitalRead(cfg::BTN_REPEAT) == LOW ? "DANG BI NHAN / CHAP MASS!" : "OK");
  Wire.begin(cfg::SDA_PIN, cfg::SCL_PIN);
  Wire.setTimeOut(20);
  pcaReady = pwm.begin();
  if (pcaReady) {
    pwm.setPWMFreq(cfg::SERVO_HZ);
    for (uint8_t i = 0; i < 16; ++i) if (pwm.setPWM(i, 0, 4096) != 0) pcaReady = false;
  }
  if (!pcaReady) say("Khong tim thay PCA9685 tai 0x40. Kiem tra VCC, SDA, SCL, GND.");
  initAs5600();
  storageReady = preferences.begin("robotarm_btn", false);
  loadSaved();
  if (!hasCal) say("Chua hieu chinh bien tro. Bat nguon 12V roi go 'cal' trong Serial de tu do 5 servo.");
  say("San sang. Bam TEACH de ve vi tri bat dau va day bang tay.");
}

void loop() {
  pollAs5600();
  handleSerial();
  handleButtons();
  serviceStreamRecord();
  serviceMotion();
  serviceStreamPlayback();
  printPose();
  updateLeds();
  if (mode != PLAY && mode != PLAY_STREAM) delay(1);
}
