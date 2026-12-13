#pragma once
#include <stdint.h>

namespace cfg {
// ESP32 DevKit / WROOM-32. Teach bang tay + 3 nut bam + 3 den LED + 5 bien tro servo (ADC1).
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
constexpr int16_t START_DEG[SERVO_COUNT] = {60, 120, 120, 90, 90};
// 2 goc mau + dien ap (mV) da do thuc te bang dong ho tren dai rong:
// Vai(30->120: 0.60->1.71V), Khuyu(60->150: 0.95->2.08V),
// Co tay gap(30->150: 2.50->1.32V), Co tay xoay(30->150: 0.60->2.58V),
// Kep(10->180: 3.09->1.11V, mo to = 10 deg, kep het co = 180 deg).
constexpr int16_t CAL_DEG_A[SERVO_COUNT] = {30,   60,   30,   30,   10};
constexpr int16_t CAL_DEG_B[SERVO_COUNT] = {120,  150,  150,  150,  180};
constexpr uint16_t CAL_MV_A[SERVO_COUNT] = {600,  950,  2500, 600,  3090};
constexpr uint16_t CAL_MV_B[SERVO_COUNT] = {1710, 2080, 1320, 2580, 1110};
constexpr bool REVERSE_SERVO[SERVO_COUNT] = {false, false, false, false, false};
constexpr uint16_t MIN_US[SERVO_COUNT] = {500, 500, 500, 500, 500};
constexpr uint16_t MAX_US[SERVO_COUNT] = {2500, 2500, 2500, 2500, 2500};
constexpr uint16_t SERVO_HZ = 50;
constexpr bool STAGGER_SERVO_PULSES = true;

// Vi tri de tinh bang xung STEP. AS5600 gan truc tiep truc stepper (4.5 vong step = 1 vong de).
// Hien tai A4988 KHONG bat MS1/MS2/MS3 (Full step = 200 xung/vong motor, 900 xung/vong de).
constexpr float BASE_GEAR_RATIO = 4.5f;     // 4.5 vong motor = 1 vong khop de xoay
constexpr float STEP_PULSES_PER_REV = 200.0f;
constexpr bool USE_AS5600 = true;
constexpr uint8_t AS5600_ADDR = 0x36;
constexpr bool AS5600_REVERSE = false; // Doi true neu de quay nguoc chieu ban xoay tay.
constexpr int32_t BASE_MIN = -900, BASE_MAX = 900; // +-1 vong de (360 do = 4.5 vong step)
constexpr float BASE_PULSES_PER_DEG = STEP_PULSES_PER_REV / 360.0f;
constexpr uint32_t TICK_US = 2000;          // 500 Hz, du rong cho Full step
constexpr uint32_t SERVO_UPDATE_US = 20000; // 50 Hz: dong bo khung xung PCA9685 de chong rung.
constexpr uint16_t BASE_MAX_PPS = 180;      // ~81 do/giay cua de xoay (full step)
constexpr uint16_t BASE_MAX_ACCEL = 360;    // Gia toc em cho full step
// Gioi han toc do servo (do lenh). Tang neu van cham, giam neu servo giat/sut ap nguon.
constexpr uint16_t SERVO_MAX_DPS = 55;
constexpr uint16_t SERVO_MAX_ACCEL = 110;
constexpr uint16_t SERVO_MAX_US_PER_SEC = 620;
constexpr uint16_t MAX_POINTS = 60;
constexpr uint32_t MIN_MOVE_MS = 500, MAX_MOVE_MS = 30000, MAX_HOLD_MS = 30000;

// ---- Bien tro (chi dung chan ADC1: 32,33,34,35,36,39) ----
// Thu tu: 0 = de (VN/39), 1..5 = vai(34), khuyu(35), co tay gap(32), co tay xoay(33), kep(VP/36).
// Dat HAS_BASE_POT = true neu sau nay gan them bien tro cho truc de o chan VN (GPIO39).
constexpr bool HAS_BASE_POT = false;
constexpr uint8_t POT_PIN[SERVO_COUNT + 1] = {39, 34, 35, 32, 33, 36};
constexpr float POT_DEG_RANGE = 270.0f;  // Bien tro 1 vong: ~270 do.
// Thu tu: {de, Vai, Khuyu, Co tay gap, Co tay xoay, Kep}.
// Vai & Co tay gap: chieu thuan (false); Khuyu, Co tay xoay, Kep: nguoc lai (true).
constexpr bool POT_REVERSE[SERVO_COUNT + 1] = {false, false, true, false, true, true};
// Vung dien ap hop le (mV); chi chan khi tat nguon 12V (~0mV) hoac cham 3V3 (>3280mV).
constexpr uint16_t POT_MV_MIN = 15, POT_MV_MAX = 3280;
constexpr uint8_t POT_SAMPLES = 16;

// ---- 3 nut bam: noi GPIO -> nut -> GND (INPUT_PULLUP) ----
constexpr uint8_t BTN_TEACH = 13, BTN_SAVE = 14, BTN_REPEAT = 25;

// ---- 3 den LED bao trang thai: GPIO -> tro 220..330 ohm -> LED(+) -> LED(-) -> GND ----
constexpr uint8_t LED_TEACH = 26;   // Sang khi dang o che do TEACH
constexpr uint8_t LED_SAVE = 18;    // Sang len moi lan bam SAVE (nhay 3 lan khi luu NVS)
constexpr uint8_t LED_REPEAT = 4;   // Sang khi dang chay REPEAT

constexpr uint32_t LONG_PRESS_MS = 1500, DEBOUNCE_MS = 30;
constexpr uint32_t SAVE_LED_MS = 400;

// Thoi gian mac dinh cho moi diem khi bam SAVE.
constexpr uint32_t DEFAULT_MOVE_MS = 2000, DEFAULT_HOLD_MS = 500;
constexpr uint32_t RETURN_MS = 3000;       // Ve diem dau tien truoc khi chay chuoi.
constexpr uint32_t RETURN_START_MS = 7000; // Toc do cham khi ve tu the bat dau (bam TEACH).

// ---- Che do GHI CHUYEN DONG LIEN TUC (mua theo tay nguoi) ----
constexpr uint16_t MAX_STREAM_FRAMES = 400; // 400 khung x 80ms = toi da 32 giay lien tuc
constexpr uint32_t STREAM_SAMPLE_MS = 80;   // Lay mau moi 80ms (12.5 Hz), phat lai noi suy 50 Hz
constexpr float STREAM_EMA_ALPHA = 0.25f;   // Loc so bo gai nhieu ADC khi ghi
constexpr uint8_t STREAM_SMOOTH_PASSES = 3; // Lam min nhe truoc khi rut gon keyframe
constexpr float RDP_EPSILON_DEG = 3.0f;     // Bo het rung tay < 3 do khi rut gon keyframe (tang 4-5 neu van rung)
constexpr float STREAM_MAX_DPS = 65.0f;     // Gioi han van toc phat lai (deg/s)
constexpr float STREAM_MAX_ACCEL = 110.0f;  // Gioi han gia toc (deg/s^2) nhu che do tung diem!

// ---- Tu dong kep het co (Auto-Grip) cho khop Kep (servo index 4: 10 deg = mo, 180 deg = kep) ----
// Chi can bop kep khep qua nguong GRIPPER_CLOSE_THRESHOLD -> tu dong dat thanh GRIPPER_CLOSED_DEG.
constexpr bool GRIPPER_AUTO_CLOSE = true;
constexpr int16_t GRIPPER_CLOSE_THRESHOLD = 100; // Nguong kich hoat (do)
constexpr int16_t GRIPPER_CLOSED_DEG = 180;      // Goc kep het co (giam xuong 165-170 neu servo keu gan)

// Tang khi doi hieu chinh, kenh, microstep, bien tro. Chuoi cu se bi tu choi.
constexpr uint32_t CALIBRATION_VERSION = 4;
}
