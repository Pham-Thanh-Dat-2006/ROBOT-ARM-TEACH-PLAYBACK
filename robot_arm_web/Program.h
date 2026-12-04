#pragma once
#include "Motion.h"
#include <stddef.h>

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
