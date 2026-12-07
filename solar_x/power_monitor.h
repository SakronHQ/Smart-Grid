#pragma once

#include <Arduino.h>
#include <Adafruit_INA219.h>

struct PowerReadings {
    float voltageV;
    float currentA;
    float powerW;
    bool  valid;        // False when INA219 is disconnected or unresponsive
    bool  overVoltage;  // True when approaching INA219 26V ceiling
};

class PowerMonitor {
public:
    explicit PowerMonitor(uint8_t i2cAddr);

    bool begin();
    void update();
    const PowerReadings& getReadings() const { return _readings; }

    void setCalibration(float vFactor, float iFactor);
    float getVoltageCal() const { return _vCal; }
    float getCurrentCal() const { return _iCal; }

private:
    bool isSensorPresent() const;
    void markUnavailable();

    Adafruit_INA219 _ina219;
    uint8_t _i2cAddr;
    PowerReadings _readings{};
    float _vCal = 1.0f;
    float _iCal = 1.0f;
    bool _sensorReady = false;
    bool _filterSeeded = false;
    unsigned long _lastReconnectAttemptMs = 0;
};
