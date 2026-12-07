#include "wifi_manager.h"
#include "config.h"
#include <WiFi.h>
#include <Preferences.h>

namespace {
constexpr const char* kNvsNs = "solarx";
constexpr const char* kKeySsid = "sta_ssid";
constexpr const char* kKeyPass = "sta_pass";
constexpr const char* kKeyStaEn = "sta_en";
}  // namespace

void WifiManager::begin() {
    WiFi.persistent(false);
    WiFi.setAutoReconnect(true);

    Preferences prefs;
    if (prefs.begin(kNvsNs, true)) {
        _staConfigured = prefs.getBool(kKeyStaEn, false);
        prefs.getString(kKeySsid, _staSsid, sizeof(_staSsid));
        prefs.getString(kKeyPass, _staPass, sizeof(_staPass));
        prefs.end();
    }

    if (_staConfigured && _staSsid[0] != '\0') {
        startAp();        // Keep AP up until STA succeeds so user is never locked out
        startStaAttempt();
    } else {
        _staConfigured = false;
        startAp();
    }
}

void WifiManager::startAp() {
    WiFi.mode(_staConfigured ? WIFI_AP_STA : WIFI_AP);
    WiFi.softAP(WIFI_AP_SSID, WIFI_AP_PASS);
    _apActive = true;
}

void WifiManager::startStaAttempt() {
    if (_staSsid[0] == '\0') return;
    WiFi.mode(_apActive ? WIFI_AP_STA : WIFI_STA);
    WiFi.begin(_staSsid, _staPass);
    _staConnecting = true;
    _staAttemptStartMs = millis();
}

void WifiManager::update() {
    if (!_staConfigured) {
        return;
    }

    const unsigned long now = millis();
    if (WiFi.status() == WL_CONNECTED) {
        if (_staConnecting) {
            _staConnecting = false;
            // Drop fallback AP once STA is cleanly connected to reduce RF interference
            if (_apActive) {
                WiFi.softAPdisconnect(true);
                WiFi.mode(WIFI_STA);
                _apActive = false;
            }
            Serial.printf("[WIFI] STA connected: %s (IP: %s)\n",
                          _staSsid, WiFi.localIP().toString().c_str());
        }
        return;
    }

    // STA not connected
    if (_staConnecting) {
        if (now - _staAttemptStartMs >= WIFI_STA_TIMEOUT_MS) {
            _staConnecting = false;
            _lastRetryMs = now;
            if (!_apActive) {
                startAp();
            }
            Serial.printf("[WIFI] STA timeout; AP fallback active (%s @ %s)\n",
                          WIFI_AP_SSID, WiFi.softAPIP().toString().c_str());
        }
        return;
    }

    if (!_apActive) {
        startAp();
    }
    if (now - _lastRetryMs >= WIFI_RECONNECT_INTERVAL_MS) {
        _lastRetryMs = now;
        startStaAttempt();
    }
}

bool WifiManager::setStaCredentials(const char* ssid, const char* pass) {
    if (!ssid || ssid[0] == '\0' || strlen(ssid) > 32) {
        return false;
    }
    if (pass && strlen(pass) > 64) {
        return false;
    }

    strlcpy(_staSsid, ssid, sizeof(_staSsid));
    strlcpy(_staPass, pass ? pass : "", sizeof(_staPass));
    _staConfigured = true;

    Preferences prefs;
    if (prefs.begin(kNvsNs, false)) {
        prefs.putBool(kKeyStaEn, true);
        prefs.putString(kKeySsid, _staSsid);
        prefs.putString(kKeyPass, _staPass);
        prefs.end();
    }

    if (!_apActive) {
        startAp();
    }
    startStaAttempt();
    return true;
}

void WifiManager::enableApOnly() {
    _staConfigured = false;
    _staConnecting = false;
    WiFi.disconnect(true);

    Preferences prefs;
    if (prefs.begin(kNvsNs, false)) {
        prefs.putBool(kKeyStaEn, false);
        prefs.end();
    }

    startAp();
}

bool WifiManager::isStaConnected() const {
    return WiFi.status() == WL_CONNECTED;
}

const char* WifiManager::getModeName() const {
    if (isStaConnected() && _apActive) return "AP+STA";
    if (isStaConnected()) return "STA";
    return "AP";
}

void WifiManager::getIpString(char* out, size_t len) const {
    if (isStaConnected()) {
        strlcpy(out, WiFi.localIP().toString().c_str(), len);
    } else {
        strlcpy(out, WiFi.softAPIP().toString().c_str(), len);
    }
}

void WifiManager::getActiveSsid(char* out, size_t len) const {
    if (isStaConnected()) {
        strlcpy(out, _staSsid, len);
    } else {
        strlcpy(out, WIFI_AP_SSID, len);
    }
}

int32_t WifiManager::getRssi() const {
    return isStaConnected() ? WiFi.RSSI() : 0;
}
