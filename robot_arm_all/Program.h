#pragma once
#include "Motion.h"
#include <stddef.h>
#include <stdlib.h>

enum Mode { TEACH, PLAY, PLAY_STREAM, HOLD };
enum BtnEvent { NONE, SHORT_PRESS, LONG_PRESS };

struct SavedProgram {
  uint32_t magic = 0x5241524D;
  uint32_t format = 1;
  uint32_t calibration = cfg::CALIBRATION_VERSION;
  uint32_t count = 0;
  Waypoint points[cfg::MAX_POINTS];
  uint32_t checksum = 0;
};

inline uint32_t programChecksum(const SavedProgram &p) {
  const uint8_t *bytes = reinterpret_cast<const uint8_t *>(&p);
  uint32_t value = 2166136261UL;
  for (size_t i = 0; i < offsetof(SavedProgram, checksum); ++i)
    value = (value ^ bytes[i]) * 16777619UL;
  return value;
}

inline bool validProgram(const SavedProgram &p) {
  if (p.magic != 0x5241524D || p.format != 1 ||
      p.calibration != cfg::CALIBRATION_VERSION || p.count > cfg::MAX_POINTS ||
      p.checksum != programChecksum(p)) return false;
  for (uint32_t i = 0; i < p.count; ++i) if (!validWaypoint(p.points[i])) return false;
  return true;
}

struct PotCal {
  uint32_t magic = 0x5043414C;
  uint32_t version = 2;
  int16_t degA[cfg::SERVO_COUNT] = {};
  int16_t degB[cfg::SERVO_COUNT] = {};
  uint16_t mvA[cfg::SERVO_COUNT] = {};
  uint16_t mvB[cfg::SERVO_COUNT] = {};
  uint32_t checksum = 0;
};

inline uint32_t potCalChecksum(const PotCal &c) {
  const uint8_t *b = reinterpret_cast<const uint8_t *>(&c);
  uint32_t h = 2166136261UL;
  for (size_t i = 0; i < offsetof(PotCal, checksum); ++i) h = (h ^ b[i]) * 16777619UL;
  return h;
}

inline bool validPotCal(const PotCal &c) {
  if (c.magic != 0x5043414C || c.version != 2 || c.checksum != potCalChecksum(c)) return false;
  for (uint8_t i = 0; i < cfg::SERVO_COUNT; ++i) {
    if (c.degA[i] == c.degB[i]) return false;
    if (abs(int(c.mvB[i]) - int(c.mvA[i])) < 80) return false;
  }
  return true;
}

struct StreamFrame {
  int16_t base = 0;                      // Vi tri de (xung STEP)
  int16_t deciDeg[cfg::SERVO_COUNT] = {}; // Goc x 10 (vd: 90.5 deg = 905)
};

constexpr uint16_t MAX_SAVED_KF = 220;
struct SavedStream {
  uint32_t magic = 0x5354524D;
  uint32_t version = 1;
  uint16_t totalFrames = 0;
  uint16_t kfCount = 0;
  uint16_t kfIdx[MAX_SAVED_KF] = {};
  StreamFrame kfVal[MAX_SAVED_KF] = {};
  uint32_t checksum = 0;
};

inline uint32_t savedStreamChecksum(const SavedStream &s) {
  const uint8_t *b = reinterpret_cast<const uint8_t *>(&s);
  uint32_t h = 2166136261UL;
  for (size_t i = 0; i < offsetof(SavedStream, checksum); ++i) h = (h ^ b[i]) * 16777619UL;
  return h;
}

inline bool validSavedStream(const SavedStream &s) {
  if (s.magic != 0x5354524D || s.version != 1 || s.checksum != savedStreamChecksum(s)) return false;
  if (s.totalFrames < 2 || s.totalFrames > cfg::MAX_STREAM_FRAMES) return false;
  if (s.kfCount < 2 || s.kfCount > MAX_SAVED_KF) return false;
  if (s.kfIdx[0] != 0 || s.kfIdx[s.kfCount - 1] != s.totalFrames - 1) return false;
  for (uint16_t i = 1; i < s.kfCount; ++i) if (s.kfIdx[i] <= s.kfIdx[i - 1]) return false;
  return true;
}

constexpr uint8_t AS_LUT_SIZE = 32;
struct As5600Cal {
  uint32_t magic = 0x4153434C; // "ASCL"
  uint32_t version = 1;
  int16_t errRaw[AS_LUT_SIZE] = {}; // Bu sai so lech tam (don vi raw 0..4095)
  uint32_t checksum = 0;
};

inline uint32_t asCalChecksum(const As5600Cal &c) {
  const uint8_t *b = reinterpret_cast<const uint8_t *>(&c);
  uint32_t h = 2166136261UL;
  for (size_t i = 0; i < offsetof(As5600Cal, checksum); ++i) h = (h ^ b[i]) * 16777619UL;
  return h;
}

inline bool validAsCal(const As5600Cal &c) {
  if (c.magic != 0x4153434C || c.version != 1 || c.checksum != asCalChecksum(c)) return false;
  for (uint8_t i = 0; i < AS_LUT_SIZE; ++i)
    if (abs(int(c.errRaw[i])) > 1024) return false;
  return true;
}
