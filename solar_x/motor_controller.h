#pragma once

#include <Arduino.h>

enum class MotorState : uint8_t {
    IDLE = 0,
    MOVING_LEFT,
    MOVING_RIGHT,
    MOVING_TO_ANGLE,
    HOMING,
    EMERGENCY_STOP,
    FAULT
};

class MotorController {
public:
    void begin();
    void update();

    // Motion commands (return false if rejected by E-Stop / limit / unsupported mode)
    bool jogLeft();
    bool jogRight();
    bool moveToAngle(float angleDeg);
    bool home();
    void stop();

    // Safety & configuration
    void emergencyStop();
    bool clearEmergencyStop();
    bool setSpeedPct(uint8_t speedPct);

    // State queries
    float getAngleDeg() const;
    uint8_t getSpeedPct() const { return _speedPct; }
    MotorState getState() const { return _state; }
    const char* getStateName() const;
    bool isMoving() const;
    bool isHomed() const { return _homed; }
    bool isEmergencyStopped() const { return _state == MotorState::EMERGENCY_STOP; }
    bool supportsAbsoluteAngle() const;
    const char* getLastError() const { return _lastError; }

private:
    void applyDirection(bool right);
    void setDriverEnabled(bool enabled);
    void emitStepPulse();
    bool checkLimitsForStep(bool movingRight) const;
    void setError(const char* msg);

    MotorState _state = MotorState::IDLE;
    uint8_t _speedPct = 40;
    bool _homed = false;
    bool _movingRight = true;

    long _currentSteps = 0;
    long _targetSteps = 0;
    long _stepsPerRev = 3200;

    float _servoAngleDeg = 0.0f;
    float _servoTargetDeg = 0.0f;
    unsigned long _lastServoStepMs = 0;

    unsigned long _stepIntervalUs = 2000;
    unsigned long _lastStepUs = 0;
    unsigned long _motionStartMs = 0;

    char _lastError[48]{""};
};
