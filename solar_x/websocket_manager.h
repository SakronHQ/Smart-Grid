#pragma once

#include <Arduino.h>
#include <ESPAsyncWebServer.h>
#include "config.h"
#include "sensor_manager.h"
#include "power_monitor.h"
#include "energy_manager.h"
#include "motor_controller.h"
#include "ldr_tracker.h"
#include "wifi_manager.h"

struct SystemContext {
    SensorManager&   sensors;
    PowerMonitor&    power;
    EnergyManager&   energy;
    MotorController& motor;
    LdrTracker&      tracker;
    WifiManager&     wifi;
};

class WebSocketManager {
public:
    void begin();
    void update(SystemContext& ctx);
    AsyncWebSocket& getSocket() { return _ws; }

private:
    struct CmdSlot {
        uint32_t clientId = 0;
        char payload[512]{};
        bool used = false;
    };

    static constexpr uint8_t kQueueSize = 4;

    void handleEvent(AsyncWebSocket* server, AsyncWebSocketClient* client,
                     AwsEventType type, void* arg, uint8_t* data, size_t len);
    void processCommand(uint32_t clientId, const char* jsonText, SystemContext& ctx);
    void sendAck(uint32_t clientId, bool ok, const char* action, const char* message);
    void buildStateJson(char* out, size_t outSize, const SystemContext& ctx) const;

    AsyncWebSocket _ws{WS_ENDPOINT_PATH};
    CmdSlot _queue[kQueueSize]{};
    portMUX_TYPE _mux = portMUX_INITIALIZER_UNLOCKED;

    volatile uint32_t _pendingSnapshotClient = 0;
    bool _broadcastDirty = false;
    unsigned long _lastBroadcastMs = 0;
};
