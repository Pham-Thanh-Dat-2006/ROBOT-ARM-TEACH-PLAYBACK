#pragma once
#include <stdint.h>

namespace cfg {
// Classic ESP32 DevKit / WROOM-32. Verify wiring before enabling motors.
constexpr char WIFI_NAME[] = "RobotArm-Teach";
constexpr char WIFI_PASSWORD[] = "robotarm123";
constexpr uint8_t STEP_PIN = 22, DIR_PIN = 23, ENABLE_PIN = 27;
constexpr uint8_t SDA_PIN = 21, SCL_PIN = 19;
constexpr int8_t PCA_OE_PIN = -1; // Not connected: disable PWM over I2C instead.
static_assert(PCA_OE_PIN < 0 || (STEP_PIN != PCA_OE_PIN && DIR_PIN != PCA_OE_PIN),
              "Stepper signals must not share the PCA9685 OE pin");
constexpr uint8_t PCA_ADDRESS = 0x40;
constexpr bool REVERSE_STEP = false;
constexpr uint8_t SERVO_COUNT = 5;
constexpr uint8_t CHANNEL[SERVO_COUNT] = {0, 1, 2, 3, 4};
// Provisional assignment: shoulder, elbow, wrist pitch, wrist roll, gripper.
constexpr char const *SERVO_NAME[SERVO_COUNT] = {
    "Vai", "Khuỷu", "Cổ tay gập", "Cổ tay xoay", "Kẹp"};
constexpr int16_t MIN_DEG[SERVO_COUNT] = {0, 0, 0, 0, 0};
constexpr int16_t MAX_DEG[SERVO_COUNT] = {180, 180, 180, 180, 180};
constexpr int16_t START_DEG[SERVO_COUNT] = {60, 120, 120, 90, 90};
constexpr bool REVERSE_SERVO[SERVO_COUNT] = {false, false, false, false, false};
// Wide pulse range (500..2500 us) for full travel on MG996R / MG90S.
// Test each joint from START_DEG outward and narrow MIN_DEG/MAX_DEG if any joint binds.
constexpr uint16_t MIN_US[SERVO_COUNT] = {500, 500, 500, 500, 500};
constexpr uint16_t MAX_US[SERVO_COUNT] = {2500, 2500, 2500, 2500, 2500};
constexpr uint16_t SERVO_HZ = 50;
constexpr bool STAGGER_SERVO_PULSES = true;
constexpr uint32_t RETURN_START_MS = 7000;
// Position is measured in driver STEP pulses, NOT degrees or motor full steps.
// Defaults are a small test envelope. Match microstepping / gear ratio yourself.
constexpr int32_t BASE_MIN = -900, BASE_MAX = 900;
constexpr uint32_t TICK_US = 2000;  // At most one step pulse per motion tick (max 500 pulses/s).
constexpr uint32_t SERVO_UPDATE_US = 20000; // 50 Hz: match PCA9685 PWM frame to avoid mid-cycle jitter.
constexpr uint16_t BASE_MAX_PPS = 180;
constexpr uint16_t BASE_MAX_ACCEL = 360; // STEP pulses / second squared.
constexpr uint16_t SERVO_MAX_DPS = 55;
constexpr uint16_t SERVO_MAX_ACCEL = 110; // Logical degrees / second squared.
constexpr uint16_t SERVO_MAX_US_PER_SEC = 620; // Slew limit independent of calibration span.
constexpr uint16_t MAX_POINTS = 60;
constexpr uint32_t MIN_MOVE_MS = 500, MAX_MOVE_MS = 30000, MAX_HOLD_MS = 30000;
constexpr uint32_t LINK_TIMEOUT_MS = 3000;
// Increment when changing pulse calibration, microstep settings or channel mapping.
// Widening logical limits alone preserves the meaning of previously saved poses.
constexpr uint32_t CALIBRATION_VERSION = 3;
}
