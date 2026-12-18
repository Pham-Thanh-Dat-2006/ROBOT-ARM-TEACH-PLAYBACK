#pragma once
#include <stdint.h>

namespace cfg {
// ======== 1. WI-FI PHAT RA DE DIEN THOAI VAO WEB (192.168.4.1) ========
// Khi KHONG co dien thoai bat Wi-Fi nay -> che do 3 nut bam (Teach & Playback) + Isaac Sim.
// Khi CO dien thoai bat Wi-Fi nay       -> tu dong chuyen sang dieu khien WEB!
constexpr char WIFI_NAME[] = "RobotArm-Teach";
constexpr char WIFI_PASSWORD[] = "robotarm123";

// ======== 2. WI-FI NHA / 4G DE KET NOI ISAAC SIM (MQTT) ========
constexpr char WIFI_SSID[] = "TEN-WIFI";
constexpr char WIFI_PASS[] = "khanhduy"; // De "" neu Wi-Fi khong co mat khau
constexpr char MQTT_HOST[] = "broker.emqx.io";
constexpr uint16_t MQTT_PORT = 1883;
constexpr char MQTT_ROOM[] = "duy_robotarm_01";
constexpr uint32_t MQTT_PUB_MS = 25; // 40 Hz dong bo Real <-> Isaac Sim

// ======== 3. PHAN CUNG (6 TRUC: STEPPER + AS5600 + 5 SERVO + 5 BIEN TRO) ========
constexpr uint8_t STEP_PIN = 22, DIR_PIN = 23, ENABLE_PIN = 27;
constexpr uint8_t SDA_PIN = 21, SCL_PIN = 19;
constexpr int8_t PCA_OE_PIN = -1;
constexpr uint8_t PCA_ADDRESS = 0x40;
constexpr bool REVERSE_STEP = false;
constexpr uint8_t SERVO_COUNT = 5;
constexpr uint8_t CHANNEL[SERVO_COUNT] = {0, 1, 2, 3, 4};
constexpr char const *SERVO_NAME[SERVO_COUNT] = {
    "Vai", "Khuỷu", "Cổ tay gập", "Cổ tay xoay", "Kẹp"};

constexpr int16_t MIN_DEG[SERVO_COUNT] = {0, 0, 0, 0, 0};
constexpr int16_t MAX_DEG[SERVO_COUNT] = {180, 180, 180, 180, 180};
constexpr int16_t START_DEG[SERVO_COUNT] = {60, 120, 120, 90, 90};
constexpr bool REVERSE_SERVO[SERVO_COUNT] = {false, false, false, false, false};
constexpr uint16_t MIN_US[SERVO_COUNT] = {500, 500, 500, 500, 500};
constexpr uint16_t MAX_US[SERVO_COUNT] = {2500, 2500, 2500, 2500, 2500};
constexpr uint16_t SERVO_HZ = 50;
constexpr bool STAGGER_SERVO_PULSES = true;

// Truc de: 4.5 vong step = 1 vong de, A4988 Full step (200 xung/vong motor, 900 xung/vong de).
constexpr float BASE_GEAR_RATIO = 4.5f;
constexpr float STEP_PULSES_PER_REV = 200.0f;
constexpr bool USE_AS5600 = true;
constexpr uint8_t AS5600_ADDR = 0x36;
constexpr bool AS5600_REVERSE = false;
constexpr int32_t BASE_MIN = -900, BASE_MAX = 900;
constexpr uint32_t TICK_US = 2000;
constexpr uint32_t SERVO_UPDATE_US = 20000; // 50 Hz chong rung PCA9685
constexpr uint16_t BASE_MAX_PPS = 120;
constexpr uint16_t BASE_MAX_ACCEL = 180;
constexpr uint16_t SERVO_MAX_DPS = 32;
constexpr uint16_t SERVO_MAX_ACCEL = 45;
constexpr uint16_t SERVO_MAX_US_PER_SEC = 380;
constexpr uint16_t MAX_POINTS = 60;
constexpr uint32_t MIN_MOVE_MS = 500, MAX_MOVE_MS = 30000, MAX_HOLD_MS = 30000;
constexpr uint32_t LINK_TIMEOUT_MS = 15000;

// 5 bien tro servo (ADC1): D34, D35, D32, D33, VP(36).
constexpr uint8_t POT_PIN[SERVO_COUNT] = {34, 35, 32, 33, 36};
constexpr int16_t CAL_DEG_A[SERVO_COUNT] = {30,   60,   30,   30,   10};
constexpr int16_t CAL_DEG_B[SERVO_COUNT] = {120,  150,  150,  150,  180};
constexpr uint16_t CAL_MV_A[SERVO_COUNT] = {600,  950,  2500, 600,  3090};
constexpr uint16_t CAL_MV_B[SERVO_COUNT] = {1710, 2080, 1320, 2580, 1110};
constexpr uint16_t POT_MV_MIN = 15, POT_MV_MAX = 3280;
constexpr uint8_t POT_SAMPLES = 12;

// 3 nut bam + 3 den LED (khop mach hien tai).
constexpr uint8_t BTN_TEACH = 13, BTN_SAVE = 14, BTN_REPEAT = 25;
constexpr uint8_t LED_TEACH = 26, LED_SAVE = 18, LED_REPEAT = 4;
constexpr uint32_t LONG_PRESS_MS = 1500, DEBOUNCE_MS = 30, SAVE_LED_MS = 400;

// Thoi gian & ghi lien tuc (RDP + Catmull-Rom Spline + Auto-Grip).
constexpr uint32_t DEFAULT_MOVE_MS = 2500, DEFAULT_HOLD_MS = 500;
constexpr uint32_t RETURN_MS = 3500, RETURN_START_MS = 3500, ARM_RETURN_MS = 2800;
constexpr uint16_t MAX_STREAM_FRAMES = 400;
constexpr uint32_t STREAM_SAMPLE_MS = 80;
constexpr float STREAM_EMA_ALPHA = 0.18f;
constexpr uint8_t STREAM_SMOOTH_PASSES = 6;
constexpr float RDP_EPSILON_DEG = 4.5f;
constexpr float STREAM_MAX_DPS = 38.0f;
constexpr float STREAM_MAX_ACCEL = 50.0f;

constexpr bool GRIPPER_AUTO_CLOSE = true;
constexpr int16_t GRIPPER_CLOSE_THRESHOLD = 100;
constexpr int16_t GRIPPER_CLOSED_DEG = 180;
constexpr uint32_t CALIBRATION_VERSION = 4;
}
