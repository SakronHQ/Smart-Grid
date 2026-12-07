#pragma once

#include <Arduino.h>
#include "power_monitor.h"

class EnergyManager {
public:
    void begin();
    void update(const PowerReadings& pwr);
    void reset();

    double getEnergyWh() const { return _energyWh; }

private:
    void persistIfNeeded(bool force);

    double _energyWh = 0.0;
    double _lastSavedWh = 0.0;
    unsigned long _lastUpdateMs = 0;
    unsigned long _lastSaveMs = 0;
};
