#include "motor_controller.h"
#include "config.h"
#include <math.h>

namespace {
constexpr uint8_t kServoLedcChannel = 0;
constexpr uint32_t kServoFreqHz = 50;
constexpr uint8_t kServoResBits = 16;

long angleToSteps(float deg, long stepsPerRev) {
    return lroundf((deg / 360.0f) * static_cast<float>(stepsPerRev));
}

float stepsToAngle(long steps, long stepsPerRev) {
    if (stepsPerRev <= 0) return 0.0f;
    return (static_cast<float>(steps) / static_cast<float>(stepsPerRev)) * 360.0f;
}

float maxAllowedAngleDeg() {
#if MOTOR_BACKEND == MOTOR_BACKEND_SERVO_180
    return (MAX_ANGLE_DEG < 180.0f) ? MAX_ANGLE_DEG : 180.0f;
#else
    return MAX_ANGLE_DEG;
#endif
}

void writeServoPulseUs(float pulseUs) {
#if (MOTOR_BACKEND == MOTOR_BACKEND_SERVO_360) || (MOTOR_BACKEND == MOTOR_BACKEND_SERVO_180)
    const uint32_t duty = (pulseUs <= 0.0f)
        ? 0U
        : static_cast<uint32_t>(lroundf((pulseUs / 20000.0f) * 65535.0f));
    #if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
        ledcWrite(PIN_SERVO_PWM, duty);
    #else
        ledcWrite(kServoLedcChannel, duty);
    #endif
#else
    (void)pulseUs;
#endif
}
}  // namespace

void MotorController::begin() {
    _stepsPerRev = lroundf(STEPPER_FULL_STEPS * STEPPER_MICROSTEPS * MOTOR_GEAR_RATIO);
    if (_stepsPerRev < 1) _stepsPerRev = 1;

#if HAS_HOMING_SWITCH
    pinMode(PIN_HOMING_SWITCH, INPUT_PULLUP);
    _homed = false;
#else
    _homed = true;
#endif

#if HAS_HARDWARE_ESTOP
    pinMode(PIN_ESTOP_SWITCH, INPUT_PULLUP);
#endif

#if MOTOR_BACKEND == MOTOR_BACKEND_STEPPER
    pinMode(PIN_MOTOR_STEP, OUTPUT);
    pinMode(PIN_MOTOR_DIR, OUTPUT);
    pinMode(PIN_MOTOR_EN, OUTPUT);
    digitalWrite(PIN_MOTOR_STEP, LOW);
    digitalWrite(PIN_MOTOR_DIR, LOW);
    setDriverEnabled(false);
#elif (MOTOR_BACKEND == MOTOR_BACKEND_SERVO_360) || (MOTOR_BACKEND == MOTOR_BACKEND_SERVO_180)
    #if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
        ledcAttach(PIN_SERVO_PWM, kServoFreqHz, kServoResBits);
    #else
        ledcSetup(kServoLedcChannel, kServoFreqHz, kServoResBits);
        ledcAttachPin(PIN_SERVO_PWM, kServoLedcChannel);
    #endif
    writeServoPulseUs(0.0f);  // Safe startup: no PWM drive until commanded
#endif

    setSpeedPct(MOTOR_DEFAULT_SPEED_PCT);
    _state = MotorState::IDLE;
    _currentSteps = 0;
    _targetSteps = 0;
    _servoAngleDeg = 0.0f;
    _servoTargetDeg = 0.0f;
    setError("");
}

bool MotorController::supportsAbsoluteAngle() const {
#if (MOTOR_BACKEND == MOTOR_BACKEND_STEPPER) || (MOTOR_BACKEND == MOTOR_BACKEND_SERVO_180)
    return true;
#else
    return false;
#endif
}

float MotorController::getAngleDeg() const {
#if MOTOR_BACKEND == MOTOR_BACKEND_SERVO_180
    return _servoAngleDeg;
#else
    return stepsToAngle(_currentSteps, _stepsPerRev);
#endif
}

bool MotorController::isMoving() const {
    return _state == MotorState::MOVING_LEFT
        || _state == MotorState::MOVING_RIGHT
        || _state == MotorState::MOVING_TO_ANGLE
        || _state == MotorState::HOMING;
}

const char* MotorController::getStateName() const {
    switch (_state) {
        case MotorState::IDLE:            return "IDLE";
        case MotorState::MOVING_LEFT:     return "MOVING_LEFT";
        case MotorState::MOVING_RIGHT:    return "MOVING_RIGHT";
        case MotorState::MOVING_TO_ANGLE: return "MOVING_TO_ANGLE";
        case MotorState::HOMING:          return "HOMING";
        case MotorState::EMERGENCY_STOP:  return "EMERGENCY_STOP";
        case MotorState::FAULT:           return "FAULT";
        default:                          return "UNKNOWN";
    }
}

void MotorController::setError(const char* msg) {
    strlcpy(_lastError, msg ? msg : "", sizeof(_lastError));
}

bool MotorController::setSpeedPct(uint8_t speedPct) {
    if (speedPct < 1) speedPct = 1;
    if (speedPct > 100) speedPct = 100;
    _speedPct = speedPct;

    const unsigned long span = MOTOR_MAX_STEP_DELAY_US - MOTOR_MIN_STEP_DELAY_US;
    _stepIntervalUs = MOTOR_MAX_STEP_DELAY_US - (span * (_speedPct - 1U)) / 99U;

#if MOTOR_BACKEND == MOTOR_BACKEND_SERVO_360
    if (_state == MotorState::MOVING_LEFT) applyDirection(false);
    else if (_state == MotorState::MOVING_RIGHT) applyDirection(true);
#endif
    return true;
}

void MotorController::applyDirection(bool right) {
    _movingRight = right;
#if MOTOR_BACKEND == MOTOR_BACKEND_STEPPER
    const bool pinLevel = MOTOR_DIR_INVERT ? !right : right;
    digitalWrite(PIN_MOTOR_DIR, pinLevel ? HIGH : LOW);
#elif MOTOR_BACKEND == MOTOR_BACKEND_SERVO_360
    const int dir = (MOTOR_DIR_INVERT ? !right : right) ? 1 : -1;
    const float offsetUs = dir * (500.0f * (_speedPct / 100.0f));
    writeServoPulseUs(1500.0f + offsetUs);
#endif
}

void MotorController::setDriverEnabled(bool enabled) {
#if MOTOR_BACKEND == MOTOR_BACKEND_STEPPER
    digitalWrite(PIN_MOTOR_EN, enabled ? LOW : HIGH);
#elif MOTOR_BACKEND == MOTOR_BACKEND_SERVO_360
    if (!enabled) {
        writeServoPulseUs(0.0f);  // Cut pulses to prevent 1500us neutral creep
    }
#elif MOTOR_BACKEND == MOTOR_BACKEND_SERVO_180
    if (!enabled) {
        writeServoPulseUs(0.0f);
    }
#endif
}

void MotorController::emitStepPulse() {
#if MOTOR_BACKEND == MOTOR_BACKEND_STEPPER
    digitalWrite(PIN_MOTOR_STEP, HIGH);
    delayMicroseconds(2);
    digitalWrite(PIN_MOTOR_STEP, LOW);
#endif
}

bool MotorController::checkLimitsForStep(bool movingRight) const {
#if MOTOR_BACKEND == MOTOR_BACKEND_SERVO_180
    if (movingRight && _servoAngleDeg >= maxAllowedAngleDeg()) return false;
    if (!movingRight && _servoAngleDeg <= MIN_ANGLE_DEG) return false;
    return true;
#elif CONTINUOUS_360_SLIP_RING
    (void)movingRight;
    return true;
#else
    const long minSteps = angleToSteps(MIN_ANGLE_DEG, _stepsPerRev);
    const long maxSteps = angleToSteps(maxAllowedAngleDeg(), _stepsPerRev);
    if (movingRight && _currentSteps >= maxSteps) return false;
    if (!movingRight && _currentSteps <= minSteps) return false;
    return true;
#endif
}

bool MotorController::jogLeft() {
    if (_state == MotorState::EMERGENCY_STOP) {
        setError("E-Stop active");
        return false;
    }
    if (!checkLimitsForStep(false)) {
        stop();
        setError("Min angle limit reached");
        return false;
    }
    setError("");
    applyDirection(false);
    setDriverEnabled(true);
    _state = MotorState::MOVING_LEFT;
    _motionStartMs = millis();
    _lastServoStepMs = _motionStartMs;
    return true;
}

bool MotorController::jogRight() {
    if (_state == MotorState::EMERGENCY_STOP) {
        setError("E-Stop active");
        return false;
    }
    if (!checkLimitsForStep(true)) {
        stop();
        setError("Max angle limit reached");
        return false;
    }
    setError("");
    applyDirection(true);
    setDriverEnabled(true);
    _state = MotorState::MOVING_RIGHT;
    _motionStartMs = millis();
    _lastServoStepMs = _motionStartMs;
    return true;
}

bool MotorController::moveToAngle(float angleDeg) {
    if (_state == MotorState::EMERGENCY_STOP) {
        setError("E-Stop active");
        return false;
    }
    if (!supportsAbsoluteAngle()) {
        setError("Angle control unsupported by motor");
        return false;
    }

#if MOTOR_BACKEND == MOTOR_BACKEND_SERVO_180
    const float maxDeg = maxAllowedAngleDeg();
    if (angleDeg < MIN_ANGLE_DEG || angleDeg > maxDeg) {
        setError("Angle out of 0..180 servo limits");
        return false;
    }
    _servoTargetDeg = angleDeg;
    if (fabsf(_servoTargetDeg - _servoAngleDeg) < 0.5f) {
        stop();
        return true;
    }
    setError("");
    applyDirection(_servoTargetDeg > _servoAngleDeg);
    _state = MotorState::MOVING_TO_ANGLE;
    _motionStartMs = millis();
    _lastServoStepMs = _motionStartMs;
    return true;
#else
#if CONTINUOUS_360_SLIP_RING
    while (angleDeg < 0.0f) angleDeg += 360.0f;
    while (angleDeg >= 360.0f) angleDeg -= 360.0f;
    long desired = angleToSteps(angleDeg, _stepsPerRev);
    long diff = desired - _currentSteps;
    if (diff > (_stepsPerRev / 2)) diff -= _stepsPerRev;
    if (diff < -(_stepsPerRev / 2)) diff += _stepsPerRev;
    _targetSteps = _currentSteps + diff;
#else
    if (angleDeg < MIN_ANGLE_DEG || angleDeg > maxAllowedAngleDeg()) {
        setError("Angle out of limits");
        return false;
    }
    _targetSteps = angleToSteps(angleDeg, _stepsPerRev);
#endif

    if (_targetSteps == _currentSteps) {
        stop();
        return true;
    }

    setError("");
    applyDirection(_targetSteps > _currentSteps);
    setDriverEnabled(true);
    _state = MotorState::MOVING_TO_ANGLE;
    _motionStartMs = millis();
    return true;
#endif
}

bool MotorController::home() {
    if (_state == MotorState::EMERGENCY_STOP) {
        setError("E-Stop active");
        return false;
    }
    if (!supportsAbsoluteAngle()) {
        setError("Homing unsupported by motor");
        return false;
    }
    setError("");
#if HAS_HOMING_SWITCH && (MOTOR_BACKEND == MOTOR_BACKEND_STEPPER)
    if (digitalRead(PIN_HOMING_SWITCH) == LOW) {
        _currentSteps = 0;
        _targetSteps = 0;
        _homed = true;
        stop();
        return true;
    }
    applyDirection(false);
    setDriverEnabled(true);
    _state = MotorState::HOMING;
    _motionStartMs = millis();
    return true;
#else
    return moveToAngle(0.0f);
#endif
}

void MotorController::stop() {
    if (_state == MotorState::EMERGENCY_STOP) return;
    _state = MotorState::IDLE;
    _targetSteps = _currentSteps;
    _servoTargetDeg = _servoAngleDeg;
#if !MOTOR_HOLD_WHEN_IDLE || (MOTOR_BACKEND == MOTOR_BACKEND_SERVO_360)
    setDriverEnabled(false);
#endif
}

void MotorController::emergencyStop() {
    _state = MotorState::EMERGENCY_STOP;
    _targetSteps = _currentSteps;
    _servoTargetDeg = _servoAngleDeg;
    setDriverEnabled(false);
    setError("Emergency stop triggered");
}

bool MotorController::clearEmergencyStop() {
#if HAS_HARDWARE_ESTOP
    if (digitalRead(PIN_ESTOP_SWITCH) == LOW) {
        setError("Hardware E-Stop still pressed");
        return false;
    }
#endif
    if (_state == MotorState::EMERGENCY_STOP) {
        _state = MotorState::IDLE;
        setError("");
    }
    return true;
}

void MotorController::update() {
#if HAS_HARDWARE_ESTOP
    if (digitalRead(PIN_ESTOP_SWITCH) == LOW && _state != MotorState::EMERGENCY_STOP) {
        emergencyStop();
        return;
    }
#endif

    if (!isMoving()) {
        return;
    }

    const unsigned long nowMs = millis();
    const unsigned long maxMs = (_state == MotorState::HOMING) ? HOMING_TIMEOUT_MS : MOTOR_MAX_RUN_MS;
    if (nowMs - _motionStartMs >= maxMs) {
        setDriverEnabled(false);
        _state = MotorState::FAULT;
        setError("Motor timeout protection triggered");
        return;
    }

#if MOTOR_BACKEND == MOTOR_BACKEND_SERVO_180
    const unsigned long spanMs = SERVO_180_MAX_STEP_MS - SERVO_180_MIN_STEP_MS;
    const unsigned long stepMs = SERVO_180_MAX_STEP_MS - (spanMs * (_speedPct - 1U)) / 99U;
    if (nowMs - _lastServoStepMs < stepMs) {
        return;
    }
    _lastServoStepMs = nowMs;

    if (_state == MotorState::MOVING_TO_ANGLE) {
        const float diff = _servoTargetDeg - _servoAngleDeg;
        if (fabsf(diff) <= 1.0f) {
            _servoAngleDeg = _servoTargetDeg;
        } else {
            _servoAngleDeg += (diff > 0.0f) ? 1.0f : -1.0f;
        }
    } else {
        if (!checkLimitsForStep(_movingRight)) {
            stop();
            setError("Travel limit reached");
            return;
        }
        _servoAngleDeg += _movingRight ? 1.0f : -1.0f;
    }

    const float clamped = fminf(fmaxf(_servoAngleDeg, 0.0f), 180.0f);
    _servoAngleDeg = clamped;
    const float cmdDeg = MOTOR_DIR_INVERT ? (180.0f - clamped) : clamped;
    const float pulseUs = SERVO_180_MIN_US + (cmdDeg / 180.0f) * (SERVO_180_MAX_US - SERVO_180_MIN_US);
    writeServoPulseUs(pulseUs);

    if (_state == MotorState::MOVING_TO_ANGLE && fabsf(_servoTargetDeg - _servoAngleDeg) < 0.1f) {
        stop();
    }
    return;
#endif

#if HAS_HOMING_SWITCH && (MOTOR_BACKEND == MOTOR_BACKEND_STEPPER)
    if (_state == MotorState::HOMING && digitalRead(PIN_HOMING_SWITCH) == LOW) {
        _currentSteps = 0;
        _targetSteps = 0;
        _homed = true;
        stop();
        return;
    }
#endif

#if MOTOR_BACKEND == MOTOR_BACKEND_STEPPER
    const unsigned long nowUs = micros();
    if (nowUs - _lastStepUs < _stepIntervalUs) {
        return;
    }
    _lastStepUs = nowUs;

    if (_state == MotorState::MOVING_TO_ANGLE && _currentSteps == _targetSteps) {
        stop();
        return;
    }

    if (_state != MotorState::HOMING && !checkLimitsForStep(_movingRight)) {
        stop();
        setError("Travel limit reached");
        return;
    }

    emitStepPulse();
    _currentSteps += _movingRight ? 1L : -1L;

#if CONTINUOUS_360_SLIP_RING
    if (_currentSteps >= _stepsPerRev) {
        _currentSteps -= _stepsPerRev;
        _targetSteps -= _stepsPerRev;
    } else if (_currentSteps < 0) {
        _currentSteps += _stepsPerRev;
        _targetSteps += _stepsPerRev;
    }
#endif

    if (_state == MotorState::MOVING_TO_ANGLE && _currentSteps == _targetSteps) {
        stop();
    }
#endif
}
