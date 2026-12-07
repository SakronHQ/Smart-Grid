#include "ldr_tracker.h"
#include "config.h"

void LdrTracker::begin() {
    _threshold = LDR_THRESHOLD;
    _deadband = (TRACKING_DEADBAND < _threshold) ? TRACKING_DEADBAND : (_threshold / 2U);
    _trackingIntervalMs = TRACKING_INTERVAL_MS;
    _autoEnabled = AUTO_TRACKING_DEFAULT_ON;
    _mode = _autoEnabled ? OperatingMode::AUTO : OperatingMode::MANUAL;
    _seeking = false;
    _trackingActive = false;
    _needsFreshEval = true;
    _lastEvalMs = 0;
    _lastMoveMs = 0;
    _direction = "IDLE";
}

void LdrTracker::setMode(OperatingMode mode, MotorController& motor, const LdrReadings& ldr) {
    if (_mode == mode) {
        return;
    }
    _mode = mode;

    if (_mode == OperatingMode::MANUAL) {
        // Manual mode must stop automatic tracking completely
        motor.stop();
        _seeking = false;
        _trackingActive = false;
        _direction = "MANUAL";
        return;
    }

    // Switching back to AUTO: evaluate sensors before moving
    motor.stop();
    _seeking = false;
    _needsFreshEval = true;
    _lastEvalMs = 0;
    evaluateAndMove(ldr, motor);
}

void LdrTracker::setAutoEnabled(bool enabled, MotorController& motor) {
    _autoEnabled = enabled;
    if (!enabled && _mode == OperatingMode::AUTO) {
        motor.stop();
        _seeking = false;
        _trackingActive = false;
        _direction = "PAUSED";
    }
}

void LdrTracker::setThreshold(uint16_t threshold) {
    if (threshold < 20) threshold = 20;
    if (threshold > 2000) threshold = 2000;
    _threshold = threshold;
    if (_deadband >= _threshold) {
        _deadband = _threshold / 2U;
    }
}

void LdrTracker::setDeadband(uint16_t deadband) {
    if (deadband >= _threshold) {
        deadband = (_threshold > 10) ? (_threshold - 10) : (_threshold / 2U);
    }
    _deadband = deadband;
}

void LdrTracker::setTrackingIntervalMs(unsigned long intervalMs) {
    if (intervalMs < 100UL) intervalMs = 100UL;
    if (intervalMs > 60000UL) intervalMs = 60000UL;
    _trackingIntervalMs = intervalMs;
}

void LdrTracker::update(const LdrReadings& ldr, MotorController& motor) {
    if (_mode != OperatingMode::AUTO || !_autoEnabled) {
        _trackingActive = false;
        _direction = (_mode == OperatingMode::MANUAL) ? "MANUAL" : "PAUSED";
        return;
    }

    if (motor.isEmergencyStopped()) {
        _seeking = false;
        _trackingActive = false;
        _direction = "E_STOP";
        return;
    }

    // Discrete-step motors finish their 2 deg move automatically; continuous servos need live stop checks
    if (motor.supportsAbsoluteAngle() && motor.isMoving()) {
        _trackingActive = true;
        return;
    }

    const unsigned long now = millis();
    if (!_needsFreshEval && (now - _lastEvalMs < _trackingIntervalMs)) {
        return;
    }
    _lastEvalMs = now;
    _needsFreshEval = false;

    evaluateAndMove(ldr, motor);
}

void LdrTracker::evaluateAndMove(const LdrReadings& ldr, MotorController& motor) {
    if (ldr.faultDetected) {
        if (motor.isMoving()) motor.stop();
        _seeking = false;
        _trackingActive = false;
        _direction = "FAULT";
        return;
    }

    const uint16_t avgAmbient = static_cast<uint16_t>((ldr.leftAvg + ldr.rightAvg) / 2U);
    if (avgAmbient < LDR_MIN_AMBIENT_LIGHT) {
        if (motor.isMoving()) motor.stop();
        _seeking = false;
        _trackingActive = false;
        _direction = "DARK";
        return;
    }

    const int16_t delta = ldr.azimuthDelta;  // rightAvg - leftAvg
    const uint16_t absDelta = static_cast<uint16_t>(delta < 0 ? -delta : delta);

    // Hysteresis: start on >= _threshold, stop once <= _deadband
    if (!_seeking) {
        if (absDelta < _threshold) {
            if (motor.isMoving()) motor.stop();
            _trackingActive = false;
            _direction = "ALIGNED";
            return;
        }
        _seeking = true;
    } else if (absDelta <= _deadband) {
        if (motor.isMoving()) motor.stop();
        _seeking = false;
        _trackingActive = false;
        _direction = "ALIGNED";
        return;
    }

    const bool moveRight = (delta > 0);
    const unsigned long now = millis();

    if (!motor.supportsAbsoluteAngle()) {
        // Continuous servo: keep running if already turning the right way; otherwise switch/start
        const MotorState wanted = moveRight ? MotorState::MOVING_RIGHT : MotorState::MOVING_LEFT;
        if (motor.getState() == wanted) {
            _trackingActive = true;
            _direction = moveRight ? "RIGHT" : "LEFT";
            return;
        }
        if (motor.isMoving()) {
            motor.stop();
        }
        if (now - _lastMoveMs < MINIMUM_MOVEMENT_INTERVAL_MS) {
            _trackingActive = false;
            return;
        }
        motor.setSpeedPct(TRACKING_SPEED_PCT);
        const bool started = moveRight ? motor.jogRight() : motor.jogLeft();
        if (started) {
            _lastMoveMs = now;
            _trackingActive = true;
            _direction = moveRight ? "RIGHT" : "LEFT";
        } else {
            _seeking = false;
            _trackingActive = false;
            _direction = "LIMIT";
        }
        return;
    }

    if (now - _lastMoveMs < MINIMUM_MOVEMENT_INTERVAL_MS) {
        return;
    }

    motor.setSpeedPct(TRACKING_SPEED_PCT);
    const float maxAngle = (MOTOR_BACKEND == MOTOR_BACKEND_SERVO_180 && MAX_ANGLE_DEG > 180.0f)
        ? 180.0f
        : MAX_ANGLE_DEG;
    float target = motor.getAngleDeg() + (moveRight ? TRACKING_STEP_DEG : -TRACKING_STEP_DEG);

#if !CONTINUOUS_360_SLIP_RING || (MOTOR_BACKEND == MOTOR_BACKEND_SERVO_180)
    if (target < MIN_ANGLE_DEG) target = MIN_ANGLE_DEG;
    if (target > maxAngle) target = maxAngle;
    if ((moveRight && motor.getAngleDeg() >= maxAngle - 0.05f) ||
        (!moveRight && motor.getAngleDeg() <= MIN_ANGLE_DEG + 0.05f)) {
        _seeking = false;
        _trackingActive = false;
        _direction = "LIMIT";
        return;
    }
#endif

    if (motor.moveToAngle(target)) {
        _lastMoveMs = now;
        _trackingActive = true;
        _direction = moveRight ? "RIGHT" : "LEFT";
    } else {
        _seeking = false;
        _trackingActive = false;
        _direction = "LIMIT";
    }
}
