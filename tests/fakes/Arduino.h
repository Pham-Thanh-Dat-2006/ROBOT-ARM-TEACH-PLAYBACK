#pragma once
// Host-only substitutes. These exercise application logic, not ESP32 drivers.
#include <stdint.h>
#include "../../robot_arm_web/Config.h"
#include <stdlib.h>
#include <string>
#include <sstream>
#include <iomanip>
#include <type_traits>
#define PROGMEM
#define HIGH 1
#define LOW 0
#define OUTPUT 1
class String {
 public:
  std::string value;
  String() = default;
  String(const char *s) : value(s) {}
  String(const std::string &s) : value(s) {}
  template<class T, typename std::enable_if<std::is_arithmetic<T>::value, int>::type = 0>
  String(T n) : value(std::to_string(n)) {}
  String(float n, int decimals) {
    std::ostringstream out; out << std::fixed << std::setprecision(decimals) << n; value = out.str();
  }
  const char *c_str() const { return value.c_str(); }
  size_t length() const { return value.size(); }
  void reserve(size_t n) { value.reserve(n); }
  String &operator+=(const String &s) { value += s.value; return *this; }
  String &operator+=(char c) { value += c; return *this; }
  friend String operator+(const String &a, const String &b) { return String(a.value + b.value); }
  bool operator!=(const char *s) const { return value != s; }
};
static uint64_t fakeUs = 0;
static int pins[40] = {};
static unsigned emittedSteps = 0;
inline uint32_t micros() { return uint32_t(fakeUs); }
inline uint32_t millis() { return uint32_t(fakeUs / 1000); }
inline void delay(uint32_t ms) { fakeUs += uint64_t(ms) * 1000; }
inline void delayMicroseconds(uint32_t us) { fakeUs += us; }
inline void pinMode(int, int) {}
inline void digitalWrite(int pin, int level) {
  if (pin == cfg::STEP_PIN && level == HIGH && pins[pin] == LOW) ++emittedSteps;
  pins[pin] = level;
}
struct FakeSerial {
  void begin(int) {}
  template<class T> void print(const T &) {}
  template<class T> void println(const T &) {}
} static Serial;
