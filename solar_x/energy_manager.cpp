#include "energy_manager.h"
#include "config.h"
#include <Preferences.h>
#include <math.h>

namespace {
constexpr const char* kNvsNamespace = "solarx";
constexpr const char* kNvsEnergyKey = "energy_wh";
}  // namespace

void EnergyManager::begin() {
    Preferences prefs;
    if (prefs.begin(kNvsNamespace, true)) {
        _energyWh = prefs.getDouble(kNvsEnergyKey, 0.0);
        if (isnan(_energyWh) || _energyWh < 0.0) {
            _energyWh = 0.0;
        }
        prefs.end();
    }
    _lastSavedWh = _energyWh;
    _lastUpdateMs = millis();
    _lastSaveMs = _lastUpdateMs;
}

void EnergyManager::update(const PowerReadings& pwr) {
    const unsigned long now = millis();
    const unsigned long dtMs = now - _lastUpdateMs;
    _lastUpdateMs = now;

    if (pwr.valid && !isnan(pwr.powerW) && pwr.powerW > 0.0f && dtMs > 0 && dtMs < 10000UL) {
        _energyWh += static_cast<double>(pwr.powerW) * (static_cast<double>(dtMs) / 3600000.0);
    }

    persistIfNeeded(false);
}

void EnergyManager::reset() {
    _energyWh = 0.0;
    persistIfNeeded(true);
}

void EnergyManager::persistIfNeeded(bool force) {
    const unsigned long now = millis();
    if (!force) {
        if (now - _lastSaveMs < ENERGY_SAVE_INTERVAL_MS) return;
        if (fabs(_energyWh - _lastSavedWh) < ENERGY_SAVE_MIN_DELTA_WH) return;
    }

    Preferences prefs;
    if (prefs.begin(kNvsNamespace, false)) {
        prefs.putDouble(kNvsEnergyKey, _energyWh);
        prefs.end();
        _lastSavedWh = _energyWh;
        _lastSaveMs = now;
    }
}
