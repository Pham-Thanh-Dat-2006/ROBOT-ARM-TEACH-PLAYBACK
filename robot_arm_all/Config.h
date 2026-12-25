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
// Chan GPIO xuat PWM 16-bit LEDC truc tiep tu ESP32 (0.027 deg/nac, min gap 16 lan PCA9685).
// Dat >= 0 de dung truc tiep GPIO ESP32 (chi rut day tin hieu vang/cam sang GPIO, giu day nguon tren PCA9685);
// Dat -1 de tiep tuc xuat qua PCA9685 nhu cu.
constexpr int8_t SERVO_LEDC_PIN[SERVO_COUNT] = {16, 17, -1, -1, -1}; // Vai=GPIO16(RX2), Khuyu=GPIO17(TX2)
constexpr uint8_t LEDC_BITS = 16;
constexpr char const *SERVO_NAME[SERVO_COUNT] = {
    "Vai", "Khuỷu", "Cổ tay gập", "Cổ tay xoay", "Kẹp"};

constexpr int16_t MIN_DEG[SERVO_COUNT] = {0, 0, 0, 0, 10};
constexpr int16_t MAX_DEG[SERVO_COUNT] = {180, 180, 180, 180, 160};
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
constexpr uint16_t BASE_MAX_PPS = 110;
constexpr uint16_t BASE_MAX_ACCEL = 140;
constexpr uint16_t SERVO_MAX_DPS = 48;
constexpr uint16_t SERVO_MAX_ACCEL = 65;
constexpr uint16_t SERVO_MAX_US_PER_SEC = 560;
constexpr uint16_t MAX_POINTS = 60;
constexpr uint32_t MIN_MOVE_MS = 180, MAX_MOVE_MS = 30000, MAX_HOLD_MS = 30000;
constexpr uint32_t LINK_TIMEOUT_MS = 15000;

// 5 bien tro servo (ADC1): D34, D35, D32, D33, VP(36).
constexpr uint8_t POT_PIN[SERVO_COUNT] = {34, 35, 32, 33, 36};
constexpr int16_t CAL_DEG_A[SERVO_COUNT] = {30,   60,   30,   30,   15};
constexpr int16_t CAL_DEG_B[SERVO_COUNT] = {120,  150,  150,  150,  155};
constexpr uint16_t CAL_MV_A[SERVO_COUNT] = {590,  940,  2494, 653,  3079};
constexpr uint16_t CAL_MV_B[SERVO_COUNT] = {1715, 2072, 1327, 2482, 1675};
constexpr uint16_t POT_MV_MIN = 15, POT_MV_MAX = 3280;
constexpr uint8_t POT_SAMPLES = 6;

// 3 nut bam + 3 den LED (khop mach hien tai).
constexpr uint8_t BTN_TEACH = 13, BTN_SAVE = 14, BTN_REPEAT = 25;
constexpr uint8_t LED_TEACH = 26, LED_SAVE = 18, LED_REPEAT = 4;
constexpr uint32_t LONG_PRESS_MS = 1500, DEBOUNCE_MS = 30, SAVE_LED_MS = 400;

// Thoi gian & ghi lien tuc (RDP + Catmull-Rom Spline + Auto-Grip).
constexpr uint32_t DEFAULT_MOVE_MS = 1600, DEFAULT_HOLD_MS = 400;
constexpr uint32_t RETURN_MS = 2200, RETURN_START_MS = 3500, ARM_RETURN_MS = 2800;
constexpr uint16_t MAX_STREAM_FRAMES = 2400;  // 2400 x 40ms = 96 giay ghi lien tuc (~28 KB RAM)
constexpr uint32_t STREAM_SAMPLE_MS = 40;     // 25 Hz: bat tron ven hanh dong nhanh
constexpr float STREAM_EMA_ALPHA = 0.70f;     // Tre cuc thap (~55ms) de khong mat dong tac nhanh
constexpr uint8_t STREAM_SMOOTH_PASSES = 1;   // 1 luot lam phang nhe, giu nguyen do sau diem gap
constexpr float RDP_EPSILON_DEG = 1.5f;
constexpr float STREAM_MAX_DPS = 60.0f;
constexpr float STREAM_MAX_ACCEL = 110.0f;
// Phat lai ghi lien tuc: giu dung hinh dang duong di, chi tu cham lai o doan tay di qua nhanh.
constexpr float STREAM_PLAY_SPEED = 1.0f;   // 1.0 = dung toc do luc day; 0.7 = cham hon 30%
constexpr float STREAM_RATE_ACCEL = 4.0f;   // Do muot khi tang/giam toc (1/s)
constexpr uint8_t STREAM_LOOKAHEAD = 15;    // 15 x 40ms = nhin truoc 0.6s (khong bi bop cham oan)
constexpr float GRIPPER_PLAY_DPS = 120.0f;  // Toc do rieng cua kep khi phat lai
constexpr float GRIPPER_PLAY_ACCEL = 400.0f;

constexpr bool GRIPPER_AUTO_CLOSE = true;
constexpr int16_t GRIPPER_CLOSE_THRESHOLD = 120;
constexpr int16_t GRIPPER_CLOSED_DEG = 155;
// Bu goc tinh rieng chi khi phat lai REPEAT (khong anh huong Web Manual & du lieu SAVE):
// Khuyu (s=1): so duong = nang cao hon (+2.5 deg ~ +1.3 cm); Co tay gap (s=2): so am = ngang len troi (-10 deg).
constexpr float REPEAT_ELBOW_OFFSET = 2.5f;
constexpr float REPEAT_WRIST_PITCH_OFFSET = -10.0f;
// Vong kin bu dien ap mV (chi bu em khi khop dung/cham, chong vong trong luc cho 4 khop tay).
constexpr bool ENABLE_MV_CLOSED_LOOP = true;
constexpr uint16_t MV_DEADBAND = 10;          // +-10 mV (~0.75 deg) bam diem chinh xac hon ma khong rung
constexpr uint32_t MV_TRIM_INTERVAL_MS = 100; // 10 Hz (cham hon tre co khi servo -> khong hunting)
constexpr float MV_TRIM_GAIN = 0.14f;         // He so bu em
constexpr float MV_TRIM_MAX_STEP = 0.35f;     // Toi da 0.35 deg moi 100ms
constexpr float MV_TRIM_MAX_DEG = 8.0f;       // Gioi han bu an toan +-8 deg
constexpr uint32_t CALIBRATION_VERSION = 4;
}
