# SOLAR-X — Phase 1: Architecture & Hardware Engineering Specification

**Project:** SOLAR-X — 360° Smart Solar Tracking & IoT Monitoring System  
**Phase:** 1 — Project Foundation (Awaiting Hardware Confirmation before Phase 2)

---

## 1. System Architecture Overview

SOLAR-X is a standalone, single-axis (horizontal azimuth, 0°–360°) solar tracker and electrical telemetry node hosted entirely on an **ESP32 DevKit V1**. No external backend, cloud service, database, or build toolchain is required.

```text
+-------------------------------------------------------------------+
|                        SOLAR-X HARDWARE                           |
|                                                                   |
|  [4x LDR + 10k Dividers] ---> ADC1 (GPIO 34,35,36,39)             |
|                                                                   |
|  [Solar Panel] ---> [INA219 / Alt Sensor] ---> I2C (GPIO 21,22)   |
|                        |                                          |
|                     [Load / Charge Controller]                    |
|                                                                   |
|  [ESP32 DevKit V1] ---> [Motor Driver] ---> [360° Actuator]       |
|       ^                                           |               |
|       |--- [Homing / Limit Switch] <--------------+               |
|       |--- [Emergency Stop Button (Optional/HW)]                  |
+-------------------------------------------------------------------+
        |  Wi-Fi (AP + STA) + HTTP + WebSocket (/ws)
        v
+-------------------------------------------------------------------+
|               BROWSER DASHBOARD (Served from LittleFS)            |
|  index.html | css/style.css | js/app.js, websocket, charts, ctrl  |
+-------------------------------------------------------------------+
```

---

## 2. Hardware Dependency & Compatibility Analysis

### 2.1 Main Controller: ESP32 DevKit V1 (ESP-WROOM-32)
Key silicon constraints that dictate pin selection:
1. **ADC2 + Wi-Fi Conflict:** On ESP32, `ADC2` channels (`GPIO 0, 2, 4, 12, 13, 14, 15, 25, 26, 27`) **cannot be read reliably with `analogRead()` while Wi-Fi is active**. All 4 LDRs **must** connect to `ADC1` pins (`GPIO 32, 33, 34, 35, 36, 39`).
2. **Input-Only ADC1 Pins:** `GPIO 34, 35, 36 (VP), 39 (VN)` are input-only and lack internal pull-up/pull-down resistors. This makes them ideal for external 10 kΩ LDR voltage dividers, preserving bidirectional GPIOs for motor control and switches.
3. **3.3 V Logic Limit:** ESP32 GPIOs are **not 5 V tolerant**. Never feed solar panel voltage, 5 V sensor outputs, or motor supply rails directly into any ESP32 pin.
4. **Boot Strapping & Flash Pins:**
   - **Never use `GPIO 6–11`** (connected to internal SPI flash; using them causes crashes).
   - **Avoid `GPIO 12` (MTDI)** (controls flash voltage at boot; external pull-up can prevent booting).
   - **Avoid `GPIO 0, 2, 5, 15`** for motor driver `STEP`/`DIR`/`EN` where boot glitches could pulse the motor.
   - **Reserve `GPIO 1 (TX0), GPIO 3 (RX0)`** for USB Serial flashing and debug logs.

---

### 2.2 Motor & 360° Actuator Evaluation

| Actuator Option | Positioning Capability | 360° Suitability | Pros | Cons / Risks |
| :--- | :--- | :--- | :--- | :--- |
| **Positional Servo** (e.g. MG996R 180°) | Closed-loop internal pot (typically 180°, max 270°) | **Not suitable** without external gearing | Simple 1-pin PWM | Cannot reach 360° directly; gearing reduces torque/speed |
| **360° Continuous Servo** | **Open-loop velocity only** (no angle feedback) | **Poor** for absolute angle | Simple 1-pin PWM | Cannot hold/command exact angle or reliable "Home" without external encoder |
| **NEMA 17 Stepper + Driver** (A4988 / DRV8825 / TMC2209) + Homing Switch | **Exact angular stepping** (1.8°/step; 0.1125° at 1/16 microstep) | **Recommended** | True 0°–360° positioning, high holding torque, smooth gradual stepping, deterministic homing | Requires separate 12–24 V motor supply, driver current tuning, and homing switch for zero reference |
| **28BYJ-48 + ULN2003** | Geared stepper (~2048 steps/rev) | **Bench / tiny panel only** | Low cost, 5 V | Very low torque; unsuitable for real outdoor panels or wind load |

**Engineering Decision:**
- **Primary Target:** **NEMA 17 Stepper + Stepper Driver (TMC2209 / DRV8825 / A4988) + Homing Switch**.
- **Abstraction Boundary:** Firmware isolates all hardware actuation behind `motor_controller` (`init`, `update`, `moveToAngle`, `jog`, `stop`, `emergencyStop`, `home`, `getAngle`, `supportsAbsoluteAngle`). Only the confirmed motor backend will be compiled and tuned—no speculative unused drivers.

#### Mechanical & Cable-Twist Protection
- **Single-Turn 0°–360° (No Slip Ring):** Firmware enforces soft limits `[0°, 360°]` with a cable service loop and rewinds cleanly instead of wrapping wires endlessly. **Mandatory** if no slip ring is installed.
- **Unlimited Continuous 360° (With Slip Ring):** Requires a multi-channel slip ring rated for full solar panel current (`I_sc`) and signal wires (or mounting the ESP32 + LDRs on the rotating head and passing only motor/power through the slip ring).

---

### 2.3 Four-LDR Single-Axis Tracking Geometry

Because SOLAR-X is a **single-axis horizontal (360° azimuth) tracker**, the 4 LDRs do **not** drive a tilt motor. Instead, they map to horizontal azimuth while preserving diagnostic awareness:

**Option A — 2×2 Face Mount with Central Vertical Shadow Fin (Default):**
- Sensors mounted on the panel plane as `top_left`, `top_right`, `bottom_left`, `bottom_right` separated by an opaque central vertical baffle (and optional horizontal cross-baffle).
- **Azimuth Algorithm:**
  - `left_avg  = (top_left + bottom_left) / 2`
  - `right_avg = (top_right + bottom_right) / 2`
  - `delta = right_avg - left_avg`
  - If `|delta| > LDR_THRESHOLD` (and outside `TRACKING_DEADBAND`), rotate toward the brighter side.
- **Why 4 sensors on 1 axis?** Rejects partial shading (leaf/spot shadow), enables cross-check fault detection (`|top_left - bottom_left|` divergence), and logs vertical imbalance without driving a second axis.

**Option B — 4-Quadrant 360° Ring (Front-L, Front-R, Rear-L, Rear-R):**
- Resolves 180° rear-sun ambiguity (e.g., morning East reset when panel faces West) by checking rear sensors to pick the shortest rotation path.

**LDR Divider Wiring (3.3 V Safe):**
```text
3.3V ---[ LDR ]---+---[ 10 kOhm ]--- GND
                  |
            ESP32 ADC1 Pin
```
*(Higher light intensity → lower LDR resistance → higher ADC reading, 0–4095.)*

---

### 2.4 Solar Electrical Monitoring & Safety

**CRITICAL:** Never connect solar panel positive (`+`) directly to an ESP32 GPIO.

#### INA219 Compatibility Check
Standard INA219 breakout modules (with `0.1 Ω / R100` shunt resistor) have strict limits:
- **Maximum Bus Voltage (`V_bus`):** **26 V DC absolute max** (must check panel **Open-Circuit Voltage $V_{oc}$**, NOT nominal 12 V!).
  - Typical 12 V nominal panel: $V_{oc} \approx 21\text{–}22.5\text{ V}$ → **Safe** with INA219 (watch cold-weather $V_{oc}$ spike margin).
  - Typical 24 V nominal panel: $V_{oc} \approx 36\text{–}44\text{ V}$ → **UNSAFE — will destroy INA219.**
- **Maximum Current (`I`):** ±320 mV shunt drop across `0.1 Ω` = **3.2 A theoretical max** ($1.02\text{ W}$ heat in shunt; clone `R100` SMD resistors often overheat above **1.5–2.0 A** continuous).
- **Standard "25V Voltage Sensor Module" Warning:** Those modules use a 5:1 divider (`30 kΩ / 7.5 kΩ`). At 25 V input, output is **5.0 V**, which **destroys an ESP32 GPIO** (max safe input on a 5:1 divider for 3.3 V ADC is **16.5 V**).
- **Alternatives if Panel Exceeds INA219 Limits:**
  - $V_{oc} \le 36\text{ V}$ or $I > 2\text{ A}$: **INA226** (up to 36 V bus) with an appropriately rated external shunt (e.g., `0.02 Ω` or `0.01 Ω`).
  - $V_{oc} > 36\text{ V}$: Custom high-ratio resistor divider scaled so $V_{oc,\max} \times 1.25 \le 3.0\text{ V}$ (+ 3.3 V Zener clamp) + Hall-effect current sensor (e.g. ACS712/ACS724 with 3.3 V output scaling).
- **Battery Distinction:** The measured node is explicitly **Solar Panel Output** (`V_panel`, `I_panel`), measured upstream of any MPPT/PWM charge controller or resistive test load. If a battery is added later, it must use a separate channel so panel voltage is never confused with battery voltage.
- **Disconnection / Fault Handling:** If I2C communication with INA219 fails (`Wire.endTransmission() != 0`) or readings fall outside physical bounds, firmware flags `sensor_ok = false` and the UI displays `Unavailable` (`--`), never fake zeros.

---

### 2.5 Power Architecture

- **Supply 1 — ESP32 Logic Rail:** Regulated **5 V DC** (USB or dedicated buck converter to `VIN`/`5V`, ≥ 1 A peak for Wi-Fi TX bursts).
- **Supply 2 — Motor Power Rail:** Separate regulated DC supply matching the actuator (e.g., **12 V DC, ≥ 2 A** for NEMA 17 stepper driver; **5–6 V DC, ≥ 2 A** if servo). Add a **100 µF electrolytic capacitor** across `VMOT` and `GND` directly at the stepper driver pins.
- **Common Ground:** Logic `GND`, Motor `GND`, and INA219 `GND` share a single star ground reference. *(Note: if using a low-side-switching solar charge controller, verify ground topology before tying panel `-` to ESP32 `GND`.)*

---

## 3. Provisional Pin Mapping (ESP32 DevKit V1)

> **Status: PROVISIONAL** — Do not wire until hardware specifications (board variant, motor driver, homing switch, panel ratings) are confirmed.

| Function | Signal | Provisional ESP32 Pin | Electrical / Boot Notes |
| :--- | :--- | :--- | :--- |
| LDR 1 (Top-Left) | Analog In | `GPIO 34` (ADC1_CH6) | Input-only, Wi-Fi safe, external 10 kΩ divider to 3.3 V |
| LDR 2 (Top-Right) | Analog In | `GPIO 35` (ADC1_CH7) | Input-only, Wi-Fi safe, external 10 kΩ divider to 3.3 V |
| LDR 3 (Bottom-Left) | Analog In | `GPIO 36` / `VP` (ADC1_CH0) | Input-only, Wi-Fi safe, external 10 kΩ divider to 3.3 V |
| LDR 4 (Bottom-Right) | Analog In | `GPIO 39` / `VN` (ADC1_CH3) | Input-only, Wi-Fi safe, external 10 kΩ divider to 3.3 V |
| Power Sensor (INA219) | I2C SDA | `GPIO 21` | Default ESP32 SDA; 3.3 V pull-up on module |
| Power Sensor (INA219) | I2C SCL | `GPIO 22` | Default ESP32 SCL; 3.3 V pull-up on module |
| Stepper `STEP` *(if NEMA17)* | Digital Out | `GPIO 25` | Safe non-strapping output |
| Stepper `DIR` *(if NEMA17)* | Digital Out | `GPIO 26` | Safe non-strapping output |
| Stepper `ENABLE` *(active LOW)* | Digital Out | `GPIO 27` | Safe non-strapping output; pull-up keeps driver disabled at boot |
| Homing / Limit Switch | Digital In | `GPIO 32` | Internal `INPUT_PULLUP` supported; active LOW switch to GND |
| Hardware E-Stop *(optional)* | Digital In | `GPIO 33` | Internal `INPUT_PULLUP` supported; active LOW NC/NO switch |
| **Reserved / Avoid** | — | `GPIO 6–11, 12, 0, 2, 1, 3` | SPI flash, strapping, and USB UART0 |

*(If a servo or H-bridge motor is confirmed instead of a stepper driver, `GPIO 25–27` will be reassigned accordingly.)*

---

## 4. Firmware & Web Application Structure

### 4.1 Folder Structure
```text
Avi_project_C/
├── README.md
├── docs/
│   └── PHASE1_ARCHITECTURE.md
└── solar_x/                          # Arduino IDE Sketch Folder
    ├── solar_x.ino                   # Setup + non-blocking millis() scheduler
    ├── config.h                      # Pin map, tracking thresholds, motor limits
    ├── sensor_manager.h / .cpp       # Averaged ADC1 LDR reads + fault check
    ├── ldr_tracker.h / .cpp          # Single-axis differential tracking + deadband
    ├── motor_controller.h / .cpp     # Non-blocking motor abstraction + homing/limits
    ├── power_monitor.h / .cpp        # INA219 I2C voltage/current/power + disconnect detect
    ├── energy_manager.h / .cpp       # Wh integration over dt + NVS persistence/reset
    ├── wifi_manager.h / .cpp         # AP + STA modes via NVS Preferences
    ├── websocket_manager.h / .cpp    # JSON state broadcast + validated command dispatch
    ├── web_server.h / .cpp           # AsyncHTTP static LittleFS serving + /ws endpoint
    └── data/                         # Uploaded to ESP32 LittleFS
        ├── index.html
        ├── css/style.css
        ├── js/
        │   ├── app.js
        │   ├── websocket.js
        │   ├── charts.js             # Lightweight native <canvas> time-series charts
        │   └── controls.js
        └── assets/
```

### 4.2 Communication & Timing Strategy
- **Non-blocking Execution:** Zero `delay()` in `loop()`. Motor stepping uses hardware timer / `micros()` scheduling; sensors, tracking, power integration, and WebSocket broadcasts run on independent `millis()` intervals.
- **Single HTTP + WebSocket Port (80):** `ESPAsyncWebServer` + `AsyncWebSocket("/ws")` serves both LittleFS static files and real-time JSON telemetry/commands, eliminating multi-port firewall/CORS friction.
- **Zero-External-Dependency Frontend:** Vanilla HTML/CSS/JS + custom `<canvas>` charts so the dashboard loads completely offline in ESP32 Access Point mode.
- **Security Posture:** Local-network-only device (AP or trusted LAN). No public internet exposure without an external reverse proxy/VPN, strict JSON schema/range validation on incoming WebSocket commands, and Wi-Fi credentials stored in NVS (or local gitignored `secrets.h`) rather than source control.

---

## 5. Missing Hardware Specifications (Required Before Phase 2)

Please confirm the following before finalizing pin mappings and writing Phase 2 sensor firmware:

1. **Solar Panel Ratings:** What are the panel's **Open-Circuit Voltage ($V_{oc}$)**, **Short-Circuit Current ($I_{sc}$)**, and **Wattage**?
2. **Current/Voltage Sensor:** Do you have an **INA219** (0.1 Ω shunt, max 26 V / ~2–3 A), an **INA226**, or a separate voltage divider module?
3. **Motor & Driver:** Which exact motor and driver will be used (e.g., **NEMA 17 + A4988 / DRV8825 / TMC2209**, **360° servo**, **180° positional servo**, or **DC geared motor**)?
4. **360° Mechanical Setup:** Will you use a **slip ring** (unlimited rotation) or **0°–360° soft/hard travel limits** with a cable loop? Do you have a **homing/limit switch**?
5. **ESP32 Board Variant & LDR Geometry:** Confirm **ESP32 DevKit V1 (30-pin or 38-pin)** and preferred 4-LDR layout (**2×2 face mount with vertical fin** vs **360° quadrant ring**).
