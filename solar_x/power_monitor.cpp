#include "power_monitor.h"
#include "config.h"
#include <Wire.h>
#include <math.h>

namespace {
constexpr unsigned long kReconnectIntervalMs = 2000;
}  // namespace

PowerMonitor::PowerMonitor(uint8_t i2cAddr)
    : _ina219(i2cAddr), _i2cAddr(i2cAddr) {}

bool PowerMonitor::begin() {
    _vCal = VOLTAGE_CAL_FACTOR;
    _iCal = CURRENT_CAL_FACTOR;
    Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
    _sensorReady = isSensorPresent() && _ina219.begin(&Wire);
    if (!_sensorReady) {
        markUnavailable();
    }
    return _sensorReady;
}

bool PowerMonitor::isSensorPresent() const {
    Wire.beginTransmission(_i2cAddr);
    return (Wire.endTransmission() == 0);
}

void PowerMonitor::markUnavailable() {
    _readings.voltageV = NAN;
    _readings.currentA = NAN;
    _readings.powerW   = NAN;
    _readings.valid = false;
    _readings.overVoltage = false;
    _filterSeeded = false;
}

void PowerMonitor::setCalibration(float vFactor, float iFactor) {
    if (vFactor >= 0.5f && vFactor <= 2.0f) _vCal = vFactor;
    if (iFactor >= 0.5f && iFactor <= 2.0f) _iCal = iFactor;
}

void PowerMonitor::update() {
    const unsigned long now = millis();

    // Hot-reconnect if sensor was unplugged or missing at boot
    if (!_sensorReady || !isSensorPresent()) {
        _sensorReady = false;
        markUnavailable();
        if (now - _lastReconnectAttemptMs >= kReconnectIntervalMs) {
            _lastReconnectAttemptMs = now;
            if (isSensorPresent() && _ina219.begin(&Wire)) {
                _sensorReady = true;
            }
        }
        return;
    }

    // Panel-side terminal voltage = Bus (VIN-) + Shunt drop
    const float rawBusV   = _ina219.getBusVoltage_V();
    const float rawShuntV = _ina219.getShuntVoltage_mV() / 1000.0f;
    const float rawCurrA  = _ina219.getCurrent_mA() / 1000.0f;

    if (isnan(rawBusV) || isnan(rawCurrA)) {
        _sensorReady = false;
        markUnavailable();
        return;
    }

    float calV = (rawBusV + rawShuntV) * _vCal + VOLTAGE_OFFSET_V;
    float calA = rawCurrA * _iCal + CURRENT_OFFSET_A;

    if (calV < 0.0f) {
        calV = 0.0f;
    }
    if (fabsf(calA) < CURRENT_NOISE_FLOOR_A) {
        calA = 0.0f;
    }

    if (!_filterSeeded) {
        _readings.voltageV = calV;
        _readings.currentA = calA;
        _filterSeeded = true;
    } else {
        _readings.voltageV = POWER_EMA_ALPHA * calV + (1.0f - POWER_EMA_ALPHA) * _readings.voltageV;
        _readings.currentA = POWER_EMA_ALPHA * calA + (1.0f - POWER_EMA_ALPHA) * _readings.currentA;
    }

    _readings.powerW = _readings.voltageV * _readings.currentA;
    _readings.overVoltage = (_readings.voltageV >= PANEL_MAX_SAFE_VOLTAGE_V);
    _readings.valid = true;
}
