#pragma once

// =============================================================================
// SOLAR-X Configuration (Phase 2: Sensor Integration)
// =============================================================================
// IMPORTANT HARDWARE NOTES:
// 1. All 4 LDR pins MUST remain on ADC1 (GPIO 32,33,34,35,36,39). ADC2 pins
//    cannot be read reliably once Wi-Fi is enabled in Phase 5.
// 2. GPIO 34, 35, 36 (VP), 39 (VN) are input-only with no internal pull-ups;
//    wire each as: 3.3V --- [LDR] --- ADC_PIN --- [10kOhm] --- GND.
// 3. Standard INA219 (0.1 Ohm shunt) absolute limits: 26V DC bus, 3.2A peak.
//    Verify your solar panel Voc <= 24V before connecting!
// =============================================================================

// --- Serial Debug ---
#define SERIAL_BAUD_RATE          115200

// --- LDR Pin Mapping (ESP32 DevKit V1, ADC1 only) ---
#define PIN_LDR_TOP_LEFT          34
#define PIN_LDR_TOP_RIGHT         35
#define PIN_LDR_BOTTOM_LEFT       36  // VP
#define PIN_LDR_BOTTOM_RIGHT      39  // VN

// --- LDR Sampling & Filtering ---
#define SENSOR_AVERAGE_COUNT      16      // Multisamples per read
#define LDR_EMA_ALPHA             0.35f   // 0..1 (higher = faster response)
#define LDR_SHORT_HIGH_THRESHOLD  4090    // Likely open GND leg / 3.3V short

// --- I2C / Power Sensor (INA219) ---
#define PIN_I2C_SDA               21
#define PIN_I2C_SCL               22
#define INA219_I2C_ADDR           0x40

// --- Electrical Calibration & Safety ---
// Adjust after comparing Serial output against a calibrated multimeter.
#define VOLTAGE_CAL_FACTOR        1.000f
#define VOLTAGE_OFFSET_V          0.000f
#define CURRENT_CAL_FACTOR        1.000f
#define CURRENT_OFFSET_A          0.000f
#define CURRENT_NOISE_FLOOR_A     0.005f  // Clamp |I| < 5 mA to 0 A
#define POWER_EMA_ALPHA           0.30f
#define PANEL_MAX_SAFE_VOLTAGE_V  25.0f   // Warn before INA219 26V limit

// --- Scheduling Intervals (ms) ---
#define SENSOR_READ_INTERVAL_MS   200     // 5 Hz sensor sampling
#define SERIAL_LOG_INTERVAL_MS    1000    // 1 Hz Serial diagnostic printout

// --- Phase 3: Motor Hardware Configuration ---
// Select ONE backend:
//   1 = Stepper (NEMA 17 + A4988 / DRV8825 / TMC2209) [Recommended for 360 deg]
//   2 = 360 Continuous Rotation Servo (e.g. MG996R 360, velocity-only, NO absolute angle)
//   3 = 180 Positional Servo (e.g. standard MG996R, 0..180 deg absolute angle)
#define MOTOR_BACKEND_STEPPER     1
#define MOTOR_BACKEND_SERVO_360   2
#define MOTOR_BACKEND_SERVO_180   3
#define MOTOR_BACKEND             MOTOR_BACKEND_STEPPER

// Stepper Pin Mapping (ESP32 DevKit V1, safe non-strapping GPIOs)
#define PIN_MOTOR_STEP            25
#define PIN_MOTOR_DIR             26
#define PIN_MOTOR_EN              27      // Active LOW on A4988/DRV8825/TMC2209
#define PIN_SERVO_PWM             25      // Used when MOTOR_BACKEND == 2 or 3

// Positional Servo (MG996R 180) Pulse & Ramp Tuning
#define SERVO_180_MIN_US          500.0f
#define SERVO_180_MAX_US          2500.0f
#define SERVO_180_MIN_STEP_MS     8UL     // Fastest smooth step (ms/deg at 100%)
#define SERVO_180_MAX_STEP_MS     50UL    // Slowest smooth step (ms/deg at 1%)

// Homing & Safety Switches (Active LOW to GND with internal INPUT_PULLUP)
#define HAS_HOMING_SWITCH         0       // Set 1 once physical home switch is wired
#define PIN_HOMING_SWITCH         32
#define HAS_HARDWARE_ESTOP        0       // Set 1 once physical E-Stop button is wired
#define PIN_ESTOP_SWITCH          33

// Mechanical & Travel Limits
#define CONTINUOUS_360_SLIP_RING  0       // 0 = 0..360 deg limits (no wire twist), 1 = slip ring installed
#define MIN_ANGLE_DEG             0.0f
#define MAX_ANGLE_DEG             360.0f
#define MOTOR_DIR_INVERT          false   // Flip if Left/Right directions are reversed

// Stepper Geometry & Speed (200 full steps * 16 microsteps = 3200)
#define STEPPER_FULL_STEPS        200.0f
#define STEPPER_MICROSTEPS        16.0f
#define MOTOR_GEAR_RATIO          1.0f    // >1.0 if belt/gear reduction is used
#define MOTOR_MIN_STEP_DELAY_US   800UL   // Fastest speed (100%)
#define MOTOR_MAX_STEP_DELAY_US   4000UL  // Slowest speed (1%)
#define MOTOR_DEFAULT_SPEED_PCT   40      // Safe default speed (1..100%)
#define MOTOR_HOLD_WHEN_IDLE      0       // 0 = disable coils when stopped (cool on bench), 1 = hold torque

// Safety Timeouts (ms)
#define HOMING_TIMEOUT_MS         20000UL
#define MOTOR_MAX_RUN_MS          30000UL

// --- Phase 4: Automatic LDR Sun Tracking Parameters ---
#define LDR_THRESHOLD                150     // |R - L| diff required to start tracking
#define TRACKING_DEADBAND            80      // Stop moving once |R - L| <= deadband (hysteresis)
#define LDR_MIN_AMBIENT_LIGHT        150     // Ignore tracking in darkness/night
#define TRACKING_INTERVAL_MS         500UL   // Evaluation period (ms)
#define MINIMUM_MOVEMENT_INTERVAL_MS 1200UL  // Cooldown between tracking steps (ms)
#define TRACKING_STEP_DEG            2.0f    // Gradual step size (deg) per nudge
#define TRACKING_SPEED_PCT           30      // Default speed % during auto tracking
#define AUTO_TRACKING_DEFAULT_ON     true    // Safe startup: evaluate sensors before moving

// --- Phase 5: Energy & Networking ---
#define ENERGY_SAVE_INTERVAL_MS      60000UL // Persist Wh to NVS at most every 60s
#define ENERGY_SAVE_MIN_DELTA_WH     0.01    // Min Wh change before NVS write

// Default Access Point (never hardcode private STA Wi-Fi credentials here)
#define WIFI_AP_SSID                 "SOLAR-X-AP"
#define WIFI_AP_PASS                 "solarx1234"  // >= 8 chars for WPA2
#define WIFI_STA_TIMEOUT_MS          12000UL
#define WIFI_RECONNECT_INTERVAL_MS   30000UL

#define HTTP_SERVER_PORT             80
#define WS_ENDPOINT_PATH             "/ws"
#define WS_BROADCAST_INTERVAL_MS     500UL   // 2 Hz live telemetry push
#define WS_MAX_CLIENTS               4
