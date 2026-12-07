#include "websocket_manager.h"
#include "config.h"
#include <ArduinoJson.h>
#include <math.h>

void WebSocketManager::begin() {
    _ws.onEvent([this](AsyncWebSocket* server, AsyncWebSocketClient* client,
                       AwsEventType type, void* arg, uint8_t* data, size_t len) {
        this->handleEvent(server, client, type, arg, data, len);
    });
}

void WebSocketManager::handleEvent(AsyncWebSocket* server, AsyncWebSocketClient* client,
                                   AwsEventType type, void* arg, uint8_t* data, size_t len) {
    (void)server;
    if (type == WS_EVT_CONNECT) {
        _ws.cleanupClients(WS_MAX_CLIENTS);
        _pendingSnapshotClient = client->id();
        return;
    }

    if (type != WS_EVT_DATA) {
        return;
    }

    auto* info = static_cast<AwsFrameInfo*>(arg);
    if (!info->final || info->index != 0 || info->len != len || info->opcode != WS_TEXT) {
        return;
    }
    if (len == 0 || len >= sizeof(CmdSlot::payload)) {
        return;
    }

    portENTER_CRITICAL(&_mux);
    for (uint8_t i = 0; i < kQueueSize; ++i) {
        if (!_queue[i].used) {
            _queue[i].clientId = client->id();
            memcpy(_queue[i].payload, data, len);
            _queue[i].payload[len] = '\0';
            _queue[i].used = true;
            break;
        }
    }
    portEXIT_CRITICAL(&_mux);
}

void WebSocketManager::sendAck(uint32_t clientId, bool ok, const char* action, const char* message) {
    JsonDocument doc;
    doc["type"] = "cmd_ack";
    doc["ok"] = ok;
    doc["action"] = action ? action : "";
    doc["message"] = message ? message : "";

    char buf[192];
    const size_t n = serializeJson(doc, buf, sizeof(buf));
    if (n > 0) {
        _ws.text(clientId, buf, n);
    }
}

void WebSocketManager::processCommand(uint32_t clientId, const char* jsonText, SystemContext& ctx) {
    JsonDocument doc;
    if (deserializeJson(doc, jsonText) != DeserializationError::Ok || !doc.is<JsonObject>()) {
        sendAck(clientId, false, "parse", "Invalid JSON payload");
        return;
    }

    const char* type = doc["type"] | "";

    if (strcmp(type, "mode_change") == 0) {
        const char* mode = doc["mode"] | "";
        if (strcmp(mode, "AUTO") == 0) {
            ctx.sensors.update();
            ctx.tracker.setMode(OperatingMode::AUTO, ctx.motor, ctx.sensors.getReadings());
            _broadcastDirty = true;
            sendAck(clientId, true, "mode_change", "Switched to AUTO");
        } else if (strcmp(mode, "MANUAL") == 0) {
            ctx.tracker.setMode(OperatingMode::MANUAL, ctx.motor, ctx.sensors.getReadings());
            _broadcastDirty = true;
            sendAck(clientId, true, "mode_change", "Switched to MANUAL");
        } else {
            sendAck(clientId, false, "mode_change", "Invalid mode (use AUTO or MANUAL)");
        }
        return;
    }

    if (strcmp(type, "motor_command") == 0) {
        const char* action = doc["action"] | "";

        if (strcmp(action, "estop") == 0) {
            ctx.motor.emergencyStop();
            _broadcastDirty = true;
            sendAck(clientId, true, action, "Emergency stop engaged");
            return;
        }
        if (strcmp(action, "clear_estop") == 0) {
            const bool ok = ctx.motor.clearEmergencyStop();
            _broadcastDirty = true;
            sendAck(clientId, ok, action, ok ? "E-Stop cleared" : ctx.motor.getLastError());
            return;
        }
        if (strcmp(action, "stop") == 0) {
            ctx.motor.stop();
            _broadcastDirty = true;
            sendAck(clientId, true, action, "Motor stopped");
            return;
        }
        if (strcmp(action, "set_speed") == 0) {
            if (!doc["speed"].is<int>()) {
                sendAck(clientId, false, action, "Missing integer speed (1..100)");
                return;
            }
            const int spd = doc["speed"].as<int>();
            if (spd < 1 || spd > 100) {
                sendAck(clientId, false, action, "Speed must be 1..100");
                return;
            }
            ctx.motor.setSpeedPct(static_cast<uint8_t>(spd));
            _broadcastDirty = true;
            sendAck(clientId, true, action, "Speed updated");
            return;
        }

        // Prevent conflicting automatic and manual commands
        if (ctx.tracker.getMode() != OperatingMode::MANUAL) {
            sendAck(clientId, false, action, "Rejected: switch to MANUAL mode first");
            return;
        }

        bool ok = false;
        if (strcmp(action, "rotate_left") == 0) {
            ok = ctx.motor.jogLeft();
        } else if (strcmp(action, "rotate_right") == 0) {
            ok = ctx.motor.jogRight();
        } else if (strcmp(action, "home") == 0) {
            ok = ctx.motor.home();
        } else if (strcmp(action, "set_angle") == 0) {
            if (!doc["angle"].is<float>() && !doc["angle"].is<int>()) {
                sendAck(clientId, false, action, "Missing numeric angle");
                return;
            }
            ok = ctx.motor.moveToAngle(doc["angle"].as<float>());
        } else {
            sendAck(clientId, false, action, "Unknown motor action");
            return;
        }

        _broadcastDirty = true;
        sendAck(clientId, ok, action, ok ? "Command accepted" : ctx.motor.getLastError());
        return;
    }

    if (strcmp(type, "settings_update") == 0) {
        if (doc["auto_enabled"].is<bool>()) {
            ctx.tracker.setAutoEnabled(doc["auto_enabled"].as<bool>(), ctx.motor);
        }
        if (doc["ldr_threshold"].is<int>()) {
            ctx.tracker.setThreshold(static_cast<uint16_t>(doc["ldr_threshold"].as<int>()));
        }
        if (doc["tracking_interval"].is<unsigned long>()) {
            ctx.tracker.setTrackingIntervalMs(doc["tracking_interval"].as<unsigned long>());
        }
        if (doc["motor_speed"].is<int>()) {
            const int spd = doc["motor_speed"].as<int>();
            if (spd >= 1 && spd <= 100) {
                ctx.motor.setSpeedPct(static_cast<uint8_t>(spd));
            }
        }
        if (doc["v_cal"].is<float>() || doc["i_cal"].is<float>()) {
            const float vCal = doc["v_cal"] | ctx.power.getVoltageCal();
            const float iCal = doc["i_cal"] | ctx.power.getCurrentCal();
            ctx.power.setCalibration(vCal, iCal);
        }
        _broadcastDirty = true;
        sendAck(clientId, true, "settings_update", "Settings updated");
        return;
    }

    if (strcmp(type, "energy_reset") == 0) {
        if (!(doc["confirm"] | false)) {
            sendAck(clientId, false, "energy_reset", "Confirmation required");
            return;
        }
        ctx.energy.reset();
        _broadcastDirty = true;
        sendAck(clientId, true, "energy_reset", "Energy counter reset");
        return;
    }

    if (strcmp(type, "wifi_config") == 0) {
        const char* mode = doc["mode"] | "";
        if (strcmp(mode, "AP") == 0) {
            ctx.wifi.enableApOnly();
            _broadcastDirty = true;
            sendAck(clientId, true, "wifi_config", "Switched to AP mode");
            return;
        }
        if (strcmp(mode, "STA") == 0) {
            const char* ssid = doc["ssid"] | "";
            const char* pass = doc["password"] | "";
            const bool ok = ctx.wifi.setStaCredentials(ssid, pass);
            _broadcastDirty = true;
            sendAck(clientId, ok, "wifi_config", ok ? "Connecting to Wi-Fi..." : "Invalid SSID/password");
            return;
        }
        sendAck(clientId, false, "wifi_config", "Invalid Wi-Fi mode");
        return;
    }

    sendAck(clientId, false, type, "Unknown command type");
}

void WebSocketManager::buildStateJson(char* out, size_t outSize, const SystemContext& ctx) const {
    const LdrReadings&   ldr = ctx.sensors.getReadings();
    const PowerReadings& pwr = ctx.power.getReadings();

    JsonDocument doc;
    doc["type"] = "sensor_update";

    if (pwr.valid && !isnan(pwr.voltageV)) {
        doc["voltage"] = roundf(pwr.voltageV * 100.0f) / 100.0f;
        doc["current"] = roundf(pwr.currentA * 1000.0f) / 1000.0f;
        doc["power"]   = roundf(pwr.powerW * 100.0f) / 100.0f;
    } else {
        doc["voltage"] = nullptr;
        doc["current"] = nullptr;
        doc["power"]   = nullptr;
    }

    doc["energy"]         = round(ctx.energy.getEnergyWh() * 100.0) / 100.0;
    doc["sensor_ok"]      = pwr.valid;
    doc["over_voltage"]   = pwr.overVoltage;
    doc["angle"]          = roundf(ctx.motor.getAngleDeg() * 10.0f) / 10.0f;
    doc["supports_angle"] = ctx.motor.supportsAbsoluteAngle();
    doc["homed"]          = ctx.motor.isHomed();
    doc["motor_state"]    = ctx.motor.getStateName();
    doc["motor_speed"]    = ctx.motor.getSpeedPct();
    doc["e_stop"]         = ctx.motor.isEmergencyStopped();
    doc["mode"]           = ctx.tracker.getModeName();
    doc["auto_enabled"]   = ctx.tracker.isAutoEnabled();
    doc["tracking"]       = ctx.tracker.isTrackingActive();
    doc["direction"]      = ctx.tracker.getDirectionName();

    JsonObject ldrObj = doc["ldr"].to<JsonObject>();
    ldrObj["top_left"]     = ldr.topLeft;
    ldrObj["top_right"]    = ldr.topRight;
    ldrObj["bottom_left"]  = ldr.bottomLeft;
    ldrObj["bottom_right"] = ldr.bottomRight;
    ldrObj["fault"]        = ldr.faultDetected;

    JsonObject cfgObj = doc["settings"].to<JsonObject>();
    cfgObj["ldr_threshold"]     = ctx.tracker.getThreshold();
    cfgObj["tracking_interval"] = ctx.tracker.getTrackingIntervalMs();
    cfgObj["v_cal"]             = ctx.power.getVoltageCal();
    cfgObj["i_cal"]             = ctx.power.getCurrentCal();

    char ipBuf[20];
    char ssidBuf[33];
    ctx.wifi.getIpString(ipBuf, sizeof(ipBuf));
    ctx.wifi.getActiveSsid(ssidBuf, sizeof(ssidBuf));

    JsonObject wifiObj = doc["wifi"].to<JsonObject>();
    wifiObj["mode"]          = ctx.wifi.getModeName();
    wifiObj["ssid"]          = ssidBuf;
    wifiObj["ip"]            = ipBuf;
    wifiObj["rssi"]          = ctx.wifi.getRssi();
    wifiObj["sta_connected"] = ctx.wifi.isStaConnected();

    serializeJson(doc, out, outSize);
}

void WebSocketManager::update(SystemContext& ctx) {
    // 1. Drain commands queued from AsyncTCP task safely on main loop
    for (uint8_t i = 0; i < kQueueSize; ++i) {
        CmdSlot slot{};
        portENTER_CRITICAL(&_mux);
        if (_queue[i].used) {
            slot = _queue[i];
            _queue[i].used = false;
        }
        portEXIT_CRITICAL(&_mux);

        if (slot.used) {
            processCommand(slot.clientId, slot.payload, ctx);
        }
    }

    // 2. Send immediate snapshot on fresh WebSocket connect
    if (_pendingSnapshotClient != 0) {
        const uint32_t targetId = _pendingSnapshotClient;
        _pendingSnapshotClient = 0;
        char buf[768];
        buildStateJson(buf, sizeof(buf), ctx);
        _ws.text(targetId, buf);
    }

    // 3. Broadcast telemetry at configured cadence or immediately after a command
    const unsigned long now = millis();
    if (_ws.count() > 0 && (_broadcastDirty || now - _lastBroadcastMs >= WS_BROADCAST_INTERVAL_MS)) {
        _lastBroadcastMs = now;
        _broadcastDirty = false;
        char buf[768];
        buildStateJson(buf, sizeof(buf), ctx);
        _ws.textAll(buf);
    }
}
