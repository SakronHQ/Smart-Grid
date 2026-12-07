#include "web_server.h"
#include <LittleFS.h>

WebServerManager::WebServerManager(uint16_t port) : _server(port) {}

void WebServerManager::begin(WebSocketManager& wsManager) {
    _server.addHandler(&wsManager.getSocket());

    _fsMounted = LittleFS.begin(false);
    if (_fsMounted && LittleFS.exists("/index.html")) {
        _server.serveStatic("/", LittleFS, "/").setDefaultFile("index.html");
        Serial.println(F("[WEB] LittleFS mounted; serving /index.html"));
    } else {
        Serial.println(F("[WEB] LittleFS web files not found (upload data/ in Phase 6)"));
        _server.on("/", HTTP_GET, [](AsyncWebServerRequest* req) {
            req->send(200, "text/plain",
                      "SOLAR-X ESP32 Online. WebSocket endpoint: /ws (Upload LittleFS data/ for full UI)");
        });
    }

    _server.on("/api/health", HTTP_GET, [](AsyncWebServerRequest* req) {
        req->send(200, "application/json", "{\"status\":\"online\"}");
    });

    _server.onNotFound([](AsyncWebServerRequest* req) {
        req->send(404, "text/plain", "Not Found");
    });

    _server.begin();
}
