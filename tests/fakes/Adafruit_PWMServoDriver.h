#pragma once
#include <stdint.h>
static bool fakePCAFailure = false;
static uint16_t fakeOn[16] = {}, fakeOff[16] = {};
class Adafruit_PWMServoDriver {
 public:
  explicit Adafruit_PWMServoDriver(uint8_t) {}
  bool begin() { return !fakePCAFailure; }
  void setPWMFreq(float) {}
  uint8_t setPWM(uint8_t channel, uint16_t on, uint16_t off) {
    if (fakePCAFailure) return 1;
    fakeOn[channel] = on; fakeOff[channel] = off;
    return 0;
  }
};
