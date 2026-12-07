#pragma once

#include <Arduino.h>
#include "sensor_manager.h"
#include "motor_controller.h"

enum class OperatingMode : uint8_t {
    AUTO = 0,
    MANUAL
};

class LdrTracker {
public:
    void begin();
    void update(const LdrReadings& ldr, MotorController& motor);

    // Mode & safety controls
    void setMode(OperatingMode mode, MotorController& motor, const LdrReadings& ldr);
    OperatingMode getMode() const { return _mode; }
    const char* getModeName() const { return _mode == OperatingMode::AUTO ? "AUTO" : "MANUAL"; }

    void setAutoEnabled(bool enabled, MotorController& motor);
    bool isAutoEnabled() const { return _autoEnabled; }

    // Tunable parameters (clamped)
    void setThreshold(uint16_t threshold);
    void setDeadband(uint16_t deadband);
    void setTrackingIntervalMs(unsigned long intervalMs);

    uint16_t getThreshold() const { return _threshold; }
    uint16_t getDeadband() const { return _deadband; }
    unsigned long getTrackingIntervalMs() const { return _trackingIntervalMs; }

    // Status
    bool isTrackingActive() const { return _trackingActive; }
    const char* getDirectionName() const { return _direction; }

private:
    void evaluateAndMove(const LdrReadings& ldr, MotorController& motor);

    OperatingMode _mode = OperatingMode::AUTO;
    bool _autoEnabled = true;
    bool _seeking = false;
    bool _trackingActive = false;
    bool _needsFreshEval = true;

    uint16_t _threshold = 150;
    uint16_t _deadband = 80;
    unsigned long _trackingIntervalMs = 500;
    unsigned long _lastEvalMs = 0;
    unsigned long _lastMoveMs = 0;

    const char* _direction = "IDLE";
};
