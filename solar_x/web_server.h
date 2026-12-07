#pragma once

#include <Arduino.h>
#include <ESPAsyncWebServer.h>
#include "websocket_manager.h"

class WebServerManager {
public:
    explicit WebServerManager(uint16_t port);

    void begin(WebSocketManager& wsManager);
    bool isLittleFsMounted() const { return _fsMounted; }

private:
    AsyncWebServer _server;
    bool _fsMounted = false;
};
