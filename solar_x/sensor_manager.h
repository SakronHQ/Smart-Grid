#pragma once

#include <Arduino.h>

struct LdrReadings {
    uint16_t topLeft;
    uint16_t topRight;
    uint16_t bottomLeft;
    uint16_t bottomRight;
    uint16_t leftAvg;
    uint16_t rightAvg;
    int16_t  azimuthDelta;  // rightAvg - leftAvg (>0 means brighter on right)
    bool     faultDetected; // True if any pin appears shorted to 3.3V / open GND leg
};

class SensorManager {
public:
    void begin();
    void update();
    const LdrReadings& getReadings() const { return _readings; }

private:
    uint16_t readAveragedAdc(uint8_t pin) const;

    LdrReadings _readings{};
    float _ema[4]{0.0f, 0.0f, 0.0f, 0.0f};
    bool _initialized = false;
};
