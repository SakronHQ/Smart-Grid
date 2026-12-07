# SOLAR-X — 360° Smart Solar Tracking & IoT Monitoring System

Standalone ESP32-based single-axis (360° horizontal) solar tracking and electrical telemetry system with an embedded Web Application served directly from ESP32 LittleFS over Wi-Fi (AP/STA) and WebSockets.

---

## Development Phase Status

| Phase | Scope | Status |
| :--- | :--- | :--- |
| **Phase 1** | Project Foundation, Hardware Analysis & Architecture | **Done** |
| **Phase 2** | ESP32 Sensor Integration (4× LDR + INA219 V/I/P) | **Done (Sensors Integrated)** |
| **Phase 3** | Motor Integration (Driver, Homing, Limits, E-Stop) | **Done (Motor Integrated)** |
| **Phase 4** | Automatic Sun Tracking Algorithm | **Done (Auto Tracking Integrated)** |
| **Phase 5** | ESP32 Networking (AP/STA, Web Server, WebSocket JSON) | **Done (Networking & WS Integrated)** |
| **Phase 6** | Embedded Web Application (Dashboard, Charts, Controls, Settings) | **Ready for LittleFS Upload & Test** |
| **Phase 7** | Full System Integration & Fault Testing | Pending |
| **Phase 8** | Final Optimization & Complete Documentation | Pending |

---

## Project Structure

```text
Avi_project_C/
├── README.md
├── docs/
│   └── PHASE1_ARCHITECTURE.md
└── solar_x/
    ├── solar_x.ino            # Phase 4 main loop (sensors + motor + auto tracking + Serial CLI)
    ├── config.h               # Pin map, motor backend, tracking params, limits, calibration
    ├── sensor_manager.h/.cpp  # 4x ADC1 LDR multisampling + EMA + fault detection
    ├── power_monitor.h/.cpp   # INA219 I2C V/I/P + disconnect/hot-plug recovery
    ├── motor_controller.h/.cpp# Non-blocking stepper/servo abstraction, homing, limits, E-Stop
    ├── ldr_tracker.h/.cpp     # Single-axis LDR differential tracker + hysteresis + AUTO/MANUAL
    ├── energy_manager.h/.cpp  # Wh integration over dt + NVS persistence/reset
    ├── wifi_manager.h/.cpp    # AP + STA Wi-Fi manager (NVS credentials, AP fallback)
    ├── websocket_manager.h/.cpp# Thread-safe AsyncWebSocket JSON state + command validation
    ├── web_server.h/.cpp      # LittleFS static file server + /ws endpoint + /api/health
    └── data/                  # Embedded Web App (uploaded to ESP32 LittleFS)
        ├── index.html
        ├── css/style.css
        ├── js/
        │   ├── websocket.js   # Auto-reconnect WS + offline watchdog
        │   ├── charts.js      # Native <canvas> V/I/P/Wh charts (1m/5m/30m/Session)
        │   ├── controls.js    # Mode, manual motor, settings, Wi-Fi & reset controls
        │   └── app.js         # Live state rendering + Unavailable sensor handling
        └── assets/favicon.svg
```

---

## Hardware Connection Diagram (ESP32 Dev Module)

```text
                    +-------------------------------------+
                    |       SOLAR PANEL (Voc <= 24V)      |
                    |     (+)                       (-)   |
                    +------+-------------------------+----+
                           |                         |
                           v                         |
                      +---------+                    |
         Load (+) <---|-VIN +VIN| (INA219 @ 0x40)    |
                      | SDA SCL | VCC=3V3, GND=GND   |
                      +--+---+--+                    |
                         |   |                       |
      3V3--[LDR1]--+--[10k]--|---+                   |
                   +------> GPIO34 (Top-Left)        |
      3V3--[LDR2]--+--[10k]--|---+                   |
                   +------> GPIO35 (Top-Right)       |
      3V3--[LDR3]--+--[10k]--|---+                   |
                   +------> GPIO36 / VP (Bot-Left)   |
      3V3--[LDR4]--+--[10k]--|---+                   |
                   +------> GPIO39 / VN (Bot-Right)  |
                         |   |                       |
                         v   v                       v
+-------------------------------------------------------------------+
|                  ESP32 DEV MODULE (ESP-WROOM-32)                  |
|   USB / Regulated 5V -> VIN                                       |
|   3V3  |  GND  |  GPIO21 (SDA)  GPIO22 (SCL)                      |
|   GPIO25 (STEP) | GPIO26 (DIR)  GPIO27 (EN)                       |
|   GPIO32 (HOME) | GPIO33 (ESTOP)                                  |
+-----+---------------+---------------+---------------+-------------+
      |               |               |               |
      |               |               |               +--> [E-Stop SW] -> GND
      |               |               +------------------> [Home SW]   -> GND
      |               |
      |               v (3.3V Logic: STEP=25, DIR=26, EN=27, VDD=3V3)
      |      +---------------------------------------+
      |      |  STEPPER DRIVER (A4988/DRV8825/TMC)   |
      |      |  SLEEP+RESET shorted (A4988/DRV8825)  |
      |      |  VMOT <--- +12V (>=2A)  [100uF Cap]   |
      |      |  GND  <--- Power GND                  |
      |      |  1A 1B 2A 2B                          |
      |      +--+--+--+--+---------------------------+
      |         |  |  |  |
      |         v  v  v  v
      |      [ NEMA 17 STEPPER ]
      |
      +----> Common GND (ESP32, INA219, LDR 10k, Driver, 12V-, Load-)
```

> **360° / 180° Servo Option (`MG996R`):** Signal → `GPIO 25`, `VCC` → separate `5V–6V (≥2A)` supply, `GND` → Common `GND`. Never power an MG996R from ESP32 `3V3` or `VIN`.

---

## Phase 2: Sensor Wiring & Bench Setup

### 1. Required Arduino Libraries
Install via **Arduino IDE → Tools → Manage Libraries...** (or `Sketch → Include Library → Manage Libraries...`):
- **Adafruit INA219** by Adafruit (also install its dependency **Adafruit BusIO** when prompted)

### 2. Board Setup (Arduino IDE)
1. Install ESP32 Board Package (`esp32` by Espressif Systems) via **Boards Manager** (URL: `https://espressif.github.io/arduino-esp32/package_esp32_index.json`).
2. Select **Board:** `DOIT ESP32 DEVKIT V1` (or `ESP32 Dev Module`).
3. Select your **Port** (`COMx`) and **Upload Speed:** `921600` (drop to `115200` if upload fails).
4. Open `solar_x/solar_x.ino` and click **Upload**.
5. Open **Serial Monitor** at `115200` baud.

### 3. Phase 2 Pin Mapping (ADC1 + I2C)
| Sensor | Signal | ESP32 Pin | Notes |
| :--- | :--- | :--- | :--- |
| LDR Top-Left | ADC1_CH6 | `GPIO 34` | `3.3V — [LDR] — GPIO34 — [10kΩ] — GND` |
| LDR Top-Right | ADC1_CH7 | `GPIO 35` | `3.3V — [LDR] — GPIO35 — [10kΩ] — GND` |
| LDR Bottom-Left | ADC1_CH0 | `GPIO 36 (VP)` | `3.3V — [LDR] — GPIO36 — [10kΩ] — GND` |
| LDR Bottom-Right | ADC1_CH3 | `GPIO 39 (VN)` | `3.3V — [LDR] — GPIO39 — [10kΩ] — GND` |
| INA219 | SDA | `GPIO 21` | `VCC → 3.3V`, `GND → GND` |
| INA219 | SCL | `GPIO 22` | Default I2C address `0x40` |

> **Safety Check:** Standard INA219 (`0.1 Ω` shunt) supports **max 26 V DC** and **3.2 A peak**. Verify your solar panel $V_{oc} \le 24\text{ V}$ before connecting `VIN+` (panel `+`) and `VIN-` (load `+`), with common `GND`.

### 4. Expected Serial Output (115200 baud)
```text
=== SOLAR-X Phase 2: Sensor Integration ===
[INIT] INA219 detected on I2C 0x40.
[LDR] TL:2450 TR:2610 BL:2410 BR:2590 | L:2430 R:2600 dR-L: +170
[PWR] V: 12.480 V | I:  0.842 A | P: 10.508 W
```
If the INA219 is disconnected, Serial reports:
```text
[PWR] INA219: UNAVAILABLE (check I2C SDA=21 SCL=22 / 0x40)
```

See [docs/PHASE1_ARCHITECTURE.md](docs/PHASE1_ARCHITECTURE.md) for full hardware analysis.

---

## Phase 3: Motor Wiring & Serial Verification

Default backend in `config.h` is **NEMA 17 Stepper + STEP/DIR/ENABLE Driver** (`MOTOR_BACKEND_STEPPER`). Servo options are also built in:
- `MOTOR_BACKEND_SERVO_180` — Standard **MG996R 180°** positional servo (`0°–180°` smooth stepped angle + `AUTO` tracking).
- `MOTOR_BACKEND_SERVO_360` — **MG996R 360°** continuous rotation servo (velocity-only `AUTO` LDR tracking; no absolute angle/homing).

### 1. Motor Pin Mapping (ESP32 DevKit V1)
| Function | ESP32 Pin | Connection |
| :--- | :--- | :--- |
| Stepper `STEP` (or Servo PWM) | `GPIO 25` | Driver `STEP` |
| Stepper `DIR` | `GPIO 26` | Driver `DIR` |
| Stepper `EN` (Active LOW) | `GPIO 27` | Driver `EN` |
| Homing Limit Switch *(optional)* | `GPIO 32` | Switch between `GPIO 32` and `GND` (enable `HAS_HOMING_SWITCH 1`) |
| Hardware E-Stop *(optional)* | `GPIO 33` | Switch between `GPIO 33` and `GND` (enable `HAS_HARDWARE_ESTOP 1`) |

### 2. Motor Power Safety Checklist
- Power `VMOT` from a **separate regulated DC supply** (e.g., 12 V, ≥ 2 A for NEMA 17) — **never** from ESP32 `VIN`/`3V3`.
- Place a **100 µF electrolytic capacitor** across `VMOT` and `GND` close to the driver.
- Tie motor supply `GND` and ESP32 `GND` together (common ground).
- Set driver `Vref` current limit before attaching the motor, and **never disconnect motor coils while `VMOT` is powered**.
- Leave `CONTINUOUS_360_SLIP_RING 0` unless a physical slip ring is installed so travel stops safely at `0°` and `360°`.

### 3. Serial Motor Test Commands (`115200` baud, newline)
- `L` / `R` — Jog Left (CCW) / Jog Right (CW)
- `S` — Stop
- `H` — Home (`0°`)
- `A <deg>` — Move to absolute angle (`0`–`360`)
- `V <1-100>` — Set movement speed %
- `E` / `C` — Trigger Emergency Stop / Clear Emergency Stop
- `?` — Print motor + LDR + power status

---

## Phase 4: Automatic Tracking Verification (`115200` baud)

- Starts in `AUTO` mode (`AUTO_TRACKING_DEFAULT_ON = true`) and evaluates settled `ADC1` LDR readings (`L = (TL+BL)/2`, `R = (TR+BR)/2`).
- **Hysteresis & Anti-Hunting:** Begins stepping (`TRACKING_STEP_DEG = 2.0°`) when `|R - L| >= LDR_THRESHOLD` (`150`) and stops once `|R - L| <= TRACKING_DEADBAND` (`80`), spaced by `MINIMUM_MOVEMENT_INTERVAL_MS` (`1200 ms`).
- **Safety Guards:** Pauses tracking in darkness (`avg < 150`), on LDR rail fault (`>= 4090`), at travel limits (`0°`/`360°`), or during E-Stop.
- **Additional Serial Commands:**
  - `M AUTO` / `M MANUAL` — Switch modes (`MANUAL` stops tracking immediately; `AUTO` evaluates sensors before moving)
  - `T <20..2000>` — Tune `LDR_THRESHOLD` live on Serial

---

## Phase 5: Networking, Energy & WebSocket Protocol

### 1. Required Libraries (Arduino Library Manager / `arduino-cli`)
- **Adafruit INA219** (by Adafruit)
- **ArduinoJson** (v7+, by Benoit Blanchon)
- **ESP Async WebServer** (by **ESP32Async**)
- **Async TCP** (by **ESP32Async**)

```powershell
$cli = "C:\Program Files\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe"
& $cli lib install "Adafruit INA219" "ArduinoJson" "ESP Async WebServer" "Async TCP"
```

### 2. Wi-Fi Modes (AP + STA)
- **Default AP Mode:** Connects directly to SSID `SOLAR-X-AP` (default pass `solarx1234` in `config.h`) at `http://192.168.4.1`.
- **Station Mode (STA):** Configure via Serial (`W <ssid> <password>`) or Web App Settings (Phase 6). Credentials are stored in ESP32 NVS (`Preferences`), never hardcoded in source. If STA cannot connect within `12 s`, AP fallback starts automatically.
- **Security Note:** This local dashboard is unauthenticated by design for LAN/AP use—do **not** port-forward or expose it directly to the public internet.

### 3. WebSocket JSON Protocol (`ws://<esp-ip>/ws`)
- **ESP32 → Client (`sensor_update`, 2 Hz + on command):**
  Includes `voltage`, `current`, `power` (`null` when `sensor_ok: false`), `energy` (`Wh`), `angle`, `motor_state`, `motor_speed`, `e_stop`, `mode`, `tracking`, `direction`, `ldr` (`top_left`, `top_right`, `bottom_left`, `bottom_right`, `fault`), `settings`, and `wifi`.
- **Client → ESP32 Commands (validated on main loop):**
  - `{"type":"mode_change","mode":"AUTO"|"MANUAL"}`
  - `{"type":"motor_command","action":"rotate_left"|"rotate_right"|"stop"|"home"|"estop"|"clear_estop"|"set_angle"|"set_speed","angle":135,"speed":50}`
  - `{"type":"settings_update","auto_enabled":true,"ldr_threshold":150,"tracking_interval":500,"motor_speed":40,"v_cal":1.0,"i_cal":1.0}`
  - `{"type":"energy_reset","confirm":true}`
  - `{"type":"wifi_config","mode":"STA"|"AP","ssid":"...","password":"..."}`
- **ESP32 → Client (`cmd_ack`):** `{"type":"cmd_ack","ok":true|false,"action":"...","message":"..."}`

---

## Phase 6: Uploading the Web Application (LittleFS)

All frontend assets live in `solar_x/data/` with zero external CDN dependencies so the dashboard works offline in AP mode.

### Option A — Arduino IDE 2.x LittleFS Uploader
1. Install `arduino-littlefs-upload` (by Earle Philhower) into `~/.arduinoIDE/plugins/`.
2. Close Serial Monitor, press **`Ctrl+Shift+P` → `Upload LittleFS to Pico/ESP8266/ESP32`**.

### Option B — PowerShell (`mklittlefs` + `esptool`, Default 4 MB `spiffs` Partition `0x290000`, Size `0x160000`)
```powershell
$mklfs = Get-ChildItem "$env:LOCALAPPDATA\Arduino15\packages\esp32\tools\mklittlefs\*\mklittlefs.exe" | Select-Object -First 1 -ExpandProperty FullName
$esptool = Get-ChildItem "$env:LOCALAPPDATA\Arduino15\packages\esp32\tools\esptool_py\*\esptool.exe" | Select-Object -First 1 -ExpandProperty FullName
& $mklfs -c "e:\Project\Avi_project_C\solar_x\data" -b 4096 -p 256 -s 0x160000 "e:\Project\Avi_project_C\littlefs.bin"
& $esptool --chip esp32 --port COMx --baud 921600 write-flash 0x290000 "e:\Project\Avi_project_C\littlefs.bin"
```

### Opening the Dashboard
- **AP Mode:** Connect to Wi-Fi `SOLAR-X-AP` (password `solarx1234`), open `http://192.168.4.1`.
- **STA Mode:** Open the assigned local IP printed on Serial (`115200` baud).
#   S m a r t - G r i d  
 