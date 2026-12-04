#pragma once
#include <stdint.h>

namespace cfg {
// ESP32 DevKit / WROOM-32. Teach bang tay + 4 nut bam + 6 bien tro (ADC1).
constexpr uint8_t STEP_PIN = 22, DIR_PIN = 23, ENABLE_PIN = 27;
constexpr uint8_t SDA_PIN = 21, SCL_PIN = 19;
constexpr uint8_t PCA_ADDRESS = 0x40;
constexpr bool REVERSE_STEP = false;
constexpr uint8_t SERVO_COUNT = 5;
constexpr uint8_t CHANNEL[SERVO_COUNT] = {0, 1, 2, 3, 4};
constexpr char const *SERVO_NAME[SERVO_COUNT] = {
    "Vai", "Khuyu", "Co tay gap", "Co tay xoay", "Kep"};
constexpr int16_t MIN_DEG[SERVO_COUNT] = {0, 0, 0, 0, 0};
constexpr int16_t MAX_DEG[SERVO_COUNT] = {180, 180, 180, 180, 180};
// Goc cua tu the bat dau (ban dat tay robot vao tu the nay khi bam TEACH lan dau).
constexpr int16_t START_DEG[SERVO_COUNT] = {90, 90, 90, 90, 90};
constexpr bool REVERSE_SERVO[SERVO_COUNT] = {false, false, false, false, false};
constexpr uint16_t MIN_US[SERVO_COUNT] = {600, 600, 600, 600, 600};
constexpr uint16_t MAX_US[SERVO_COUNT] = {2400, 2400, 2400, 2400, 2400};
constexpr uint16_t SERVO_HZ = 50;
constexpr bool STAGGER_SERVO_PULSES = true;

// Vi tri de tinh bang xung STEP. Doi microstep/ti so truyen thi doi hang so nay.
constexpr int32_t BASE_MIN = -200, BASE_MAX = 200;
constexpr float BASE_PULSES_PER_DEG = 3200.0f / 360.0f; // 200 buoc x 16 microstep
constexpr uint32_t TICK_US = 4000;
constexpr uint16_t BASE_MAX_PPS = 200;
constexpr uint16_t BASE_MAX_ACCEL = 200;
// Gioi han toc do servo (do lenh). Tang neu van cham, giam neu servo giat/sut ap nguon.
// Toc do hieu dung = min(SERVO_MAX_DPS, SERVO_MAX_US_PER_SEC * 180 / (MAX_US - MIN_US)).
constexpr uint16_t SERVO_MAX_DPS = 90;
constexpr uint16_t SERVO_MAX_ACCEL = 240;
constexpr uint16_t SERVO_MAX_US_PER_SEC = 900;
constexpr uint16_t MAX_POINTS = 60;
constexpr uint32_t MIN_MOVE_MS = 500, MAX_MOVE_MS = 30000, MAX_HOLD_MS = 30000;

// ---- Bien tro (potentiometer), chi dung chan ADC1: 32,33,34,35,36,39 ----
// Thu tu: 0 = de (stepper), 1..5 = vai, khuyu, co tay gap, co tay xoay, kep.
// Cap bien tro 3V3 / GND (KHONG cap 5V). Them tu 0.1uF o moi chan ADC.
constexpr uint8_t POT_PIN[SERVO_COUNT + 1] = {36, 39, 34, 35, 32, 33};
constexpr float POT_DEG_RANGE = 270.0f;  // Bien tro 1 vong: ~270 do.
// Dat true neu xoay khop theo chieu tang goc ma gia tri bien tro giam.
constexpr bool POT_REVERSE[SERVO_COUNT + 1] = {false, false, false, false, false, false};
// Vung ADC hop le; ngoai vung nay coi nhu bien tro bi ngat day / cham mass.
constexpr uint16_t POT_RAW_MIN = 60, POT_RAW_MAX = 4035;
constexpr uint8_t POT_SAMPLES = 16;

// ---- Nut bam: noi GPIO -> nut -> GND (INPUT_PULLUP) ----
constexpr uint8_t BTN_TEACH = 13, BTN_SAVE = 14, BTN_PLAY = 25, BTN_STOP = 26;
constexpr uint8_t LED_PIN = 2;
constexpr uint32_t LONG_PRESS_MS = 1500, CLEAR_PRESS_MS = 3000, DEBOUNCE_MS = 30;

// Thoi gian mac dinh cho moi diem khi bam LUU.
constexpr uint32_t DEFAULT_MOVE_MS = 2000, DEFAULT_HOLD_MS = 500;
constexpr uint32_t RETURN_MS = 3000; // Ve diem dau tien truoc khi chay chuoi.

// Tang khi doi hieu chinh, kenh, microstep, bien tro. Chuoi cu se bi tu choi.
constexpr uint32_t CALIBRATION_VERSION = 3;
}

