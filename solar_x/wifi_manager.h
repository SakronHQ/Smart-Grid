#pragma once

#include <Arduino.h>

class WifiManager {
public:
    void begin();
    void update();

    bool setStaCredentials(const char* ssid, const char* pass);
    void enableApOnly();

    bool isStaConnected() const;
    bool isApActive() const { return _apActive; }
    const char* getModeName() const;
    void getIpString(char* out, size_t len) const;
    void getActiveSsid(char* out, size_t len) const;
    int32_t getRssi() const;

private:
    void startAp();
    void startStaAttempt();

    char _staSsid[33]{""};
    char _staPass[65]{""};
    bool _staConfigured = false;
    bool _apActive = false;
    bool _staConnecting = false;
    unsigned long _staAttemptStartMs = 0;
    unsigned long _lastRetryMs = 0;
};
