#include "sensor_manager.h"
#include "config.h"

namespace {
constexpr uint8_t kLdrPins[4] = {
    PIN_LDR_TOP_LEFT,
    PIN_LDR_TOP_RIGHT,
    PIN_LDR_BOTTOM_LEFT,
    PIN_LDR_BOTTOM_RIGHT
};
}  // namespace

void SensorManager::begin() {
    analogReadResolution(12);
    for (uint8_t pin : kLdrPins) {
        pinMode(pin, INPUT);
        analogSetPinAttenuation(pin, ADC_11db);
    }
    _initialized = false;
}

uint16_t SensorManager::readAveragedAdc(uint8_t pin) const {
    uint32_t sum = 0;
    for (uint16_t i = 0; i < SENSOR_AVERAGE_COUNT; ++i) {
        sum += static_cast<uint32_t>(analogRead(pin));
    }
    return static_cast<uint16_t>(sum / SENSOR_AVERAGE_COUNT);
}

void SensorManager::update() {
    bool fault = false;

    for (uint8_t i = 0; i < 4; ++i) {
        const uint16_t sample = readAveragedAdc(kLdrPins[i]);
        if (sample >= LDR_SHORT_HIGH_THRESHOLD) {
            fault = true;
        }
        if (!_initialized) {
            _ema[i] = static_cast<float>(sample);
        } else {
            _ema[i] = LDR_EMA_ALPHA * static_cast<float>(sample)
                    + (1.0f - LDR_EMA_ALPHA) * _ema[i];
        }
    }
    _initialized = true;

    _readings.topLeft     = static_cast<uint16_t>(_ema[0] + 0.5f);
    _readings.topRight    = static_cast<uint16_t>(_ema[1] + 0.5f);
    _readings.bottomLeft  = static_cast<uint16_t>(_ema[2] + 0.5f);
    _readings.bottomRight = static_cast<uint16_t>(_ema[3] + 0.5f);

    _readings.leftAvg  = static_cast<uint16_t>((_readings.topLeft + _readings.bottomLeft) / 2U);
    _readings.rightAvg = static_cast<uint16_t>((_readings.topRight + _readings.bottomRight) / 2U);
    _readings.azimuthDelta = static_cast<int16_t>(_readings.rightAvg)
                           - static_cast<int16_t>(_readings.leftAvg);
    _readings.faultDetected = fault;
}
