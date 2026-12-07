#include "config.h"
#include "sensor_manager.h"
#include "power_monitor.h"
#include "energy_manager.h"
#include "motor_controller.h"
#include "ldr_tracker.h"
#include "wifi_manager.h"
#include "websocket_manager.h"
#include "web_server.h"

// =============================================================================
// SOLAR-X — Phase 5: Integrated Sensors + Motor + Tracking + Wi-Fi + WebSocket
// Serial Commands (115200 baud):
//   M AUTO / M MANUAL  = Switch operating mode
//   L / R / S / H      = Manual Jog Left, Right, Stop, Home
//   A <deg>            = Move to Angle (0..360)
//   V <1-100>          = Set speed %
//   T <threshold>      = Set LDR_THRESHOLD
//   E / C              = Emergency Stop / Clear E-Stop
//   W <ssid> <pass>    = Save STA Wi-Fi credentials & connect
//   W AP               = Switch to AP-only mode
//   Z                  = Reset Energy (Wh) counter
//   ?                  = Print full status + IP
// =============================================================================

SensorManager    sensorManager;
PowerMonitor     powerMonitor(INA219_I2C_ADDR);
EnergyManager    energyManager;
MotorController  motorController;
LdrTracker       ldrTracker;
WifiManager      wifiManager;
WebSocketManager wsManager;
WebServerManager webServer(HTTP_SERVER_PORT);

SystemContext sysCtx{
    sensorManager,
    powerMonitor,
    energyManager,
    motorController,
    ldrTracker,
    wifiManager
};

unsigned long lastSensorMs = 0;
unsigned long lastLogMs    = 0;
char cmdBuf[128];
uint8_t cmdLen = 0;

void printStatus() {
    const LdrReadings&   ldr = sensorManager.getReadings();
    const PowerReadings& pwr = powerMonitor.getReadings();

    char ipBuf[20];
    char ssidBuf[33];
    wifiManager.getIpString(ipBuf, sizeof(ipBuf));
    wifiManager.getActiveSsid(ssidBuf, sizeof(ssidBuf));

    Serial.printf(
        "[NET] Mode:%-6s | SSID:%s | IP:%s | WS:%u\n",
        wifiManager.getModeName(), ssidBuf, ipBuf, wsManager.getSocket().count()
    );

    Serial.printf(
        "[TRK] Mode:%-6s | Active:%s | Dir:%-7s | Thr:%u\n",
        ldrTracker.getModeName(),
        ldrTracker.isTrackingActive() ? "YES" : "NO",
        ldrTracker.getDirectionName(),
        ldrTracker.getThreshold()
    );

    Serial.printf(
        "[MOT] State:%-15s | Angle:%6.2f deg | Speed:%3u%% | Homed:%s\n",
        motorController.getStateName(),
        motorController.getAngleDeg(),
        motorController.getSpeedPct(),
        motorController.isHomed() ? "YES" : "NO"
    );

    Serial.printf(
        "[LDR] TL:%4u TR:%4u BL:%4u BR:%4u | dR-L:%+5d%s\n",
        ldr.topLeft, ldr.topRight, ldr.bottomLeft, ldr.bottomRight,
        ldr.azimuthDelta, ldr.faultDetected ? " [FAULT]" : ""
    );

    if (!pwr.valid) {
        Serial.printf("[PWR] INA219: UNAVAILABLE | Energy: %.3f Wh\n", energyManager.getEnergyWh());
    } else {
        Serial.printf(
            "[PWR] V:%6.3f V | I:%6.3f A | P:%6.3f W | E:%7.3f Wh\n",
            pwr.voltageV, pwr.currentA, pwr.powerW, energyManager.getEnergyWh()
        );
    }
}

void ensureManualMode() {
    if (ldrTracker.getMode() != OperatingMode::MANUAL) {
        ldrTracker.setMode(OperatingMode::MANUAL, motorController, sensorManager.getReadings());
        Serial.println(F("[MODE] Switched to MANUAL"));
    }
}

void executeSerialCommand(char* line) {
    while (*line == ' ' || *line == '\t') ++line;
    if (*line == '\0') return;

    const char op = toupper(static_cast<unsigned char>(line[0]));
    bool ok = true;

    switch (op) {
        case 'M': {
            char* arg = line + 1;
            while (*arg == ' ' || *arg == '\t') ++arg;
            if (strncasecmp(arg, "AUTO", 4) == 0) {
                sensorManager.update();
                ldrTracker.setMode(OperatingMode::AUTO, motorController, sensorManager.getReadings());
            } else if (strncasecmp(arg, "MANUAL", 6) == 0) {
                ldrTracker.setMode(OperatingMode::MANUAL, motorController, sensorManager.getReadings());
            } else {
                Serial.println(F("[CMD] Usage: M AUTO | M MANUAL"));
            }
            return;
        }
        case 'W': {
            char* arg = line + 1;
            while (*arg == ' ' || *arg == '\t') ++arg;
            if (strcasecmp(arg, "AP") == 0) {
                wifiManager.enableApOnly();
                Serial.println(F("[WIFI] Switched to AP mode"));
                return;
            }
            char* space = strchr(arg, ' ');
            if (!space) {
                Serial.println(F("[CMD] Usage: W <ssid> <password> | W AP"));
                return;
            }
            *space = '\0';
            const char* pass = space + 1;
            while (*pass == ' ') ++pass;
            ok = wifiManager.setStaCredentials(arg, pass);
            Serial.println(ok ? F("[WIFI] Credentials saved; connecting...") : F("[WIFI] Invalid SSID/pass"));
            return;
        }
        case 'L': ensureManualMode(); ok = motorController.jogLeft(); break;
        case 'R': ensureManualMode(); ok = motorController.jogRight(); break;
        case 'S': ensureManualMode(); motorController.stop(); break;
        case 'H': ensureManualMode(); ok = motorController.home(); break;
        case 'E': motorController.emergencyStop(); break;
        case 'C': ok = motorController.clearEmergencyStop(); break;
        case 'Z': energyManager.reset(); Serial.println(F("[PWR] Energy reset to 0 Wh")); return;
        case 'A': {
            char* endPtr = nullptr;
            const float deg = strtof(line + 1, &endPtr);
            if (endPtr == line + 1) {
                Serial.println(F("[CMD] Usage: A <0..360>"));
                return;
            }
            ensureManualMode();
            ok = motorController.moveToAngle(deg);
            break;
        }
        case 'V': {
            char* endPtr = nullptr;
            const long pct = strtol(line + 1, &endPtr, 10);
            if (endPtr == line + 1 || pct < 1 || pct > 100) {
                Serial.println(F("[CMD] Usage: V <1..100>"));
                return;
            }
            ok = motorController.setSpeedPct(static_cast<uint8_t>(pct));
            break;
        }
        case 'T': {
            char* endPtr = nullptr;
            const long thr = strtol(line + 1, &endPtr, 10);
            if (endPtr == line + 1 || thr < 20 || thr > 2000) {
                Serial.println(F("[CMD] Usage: T <20..2000>"));
                return;
            }
            ldrTracker.setThreshold(static_cast<uint16_t>(thr));
            return;
        }
        case '?':
            printStatus();
            return;
        default:
            Serial.println(F("[CMD] Unknown command. Send ? for status."));
            return;
    }

    if (!ok) {
        Serial.printf("[CMD] Rejected: %s\n", motorController.getLastError());
    } else {
        Serial.printf("[CMD] OK -> %s\n", motorController.getStateName());
    }
}

void pollSerialCommands() {
    while (Serial.available() > 0) {
        const char ch = static_cast<char>(Serial.read());
        if (ch == '\r' || ch == '\n') {
            if (cmdLen > 0) {
                cmdBuf[cmdLen] = '\0';
                executeSerialCommand(cmdBuf);
                cmdLen = 0;
            }
        } else if (cmdLen < sizeof(cmdBuf) - 1) {
            cmdBuf[cmdLen++] = ch;
        }
    }
}

void setup() {
    Serial.begin(SERIAL_BAUD_RATE);
    delay(200);

    Serial.println();
    Serial.println(F("=== SOLAR-X Phase 5: Networking & WebSocket ==="));

    sensorManager.begin();
    sensorManager.update();
    powerMonitor.begin();
    energyManager.begin();
    motorController.begin();
    ldrTracker.begin();

    wifiManager.begin();
    wsManager.begin();
    webServer.begin(wsManager);

    printStatus();
}

void loop() {
    motorController.update();
    pollSerialCommands();

    const unsigned long now = millis();
    if (now - lastSensorMs >= SENSOR_READ_INTERVAL_MS) {
        lastSensorMs = now;
        sensorManager.update();
        powerMonitor.update();
        energyManager.update(powerMonitor.getReadings());
    }

    ldrTracker.update(sensorManager.getReadings(), motorController);
    wifiManager.update();
    wsManager.update(sysCtx);

    if (now - lastLogMs >= 5000UL && !motorController.isMoving()) {
        lastLogMs = now;
        printStatus();
    }
}
