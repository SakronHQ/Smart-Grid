#include <Servo.h>

// Standalone MG996R bench test for NodeMCU ESP8266MOD (keeps solar_x/ untouched)
// Wiring: Signal -> D5 (GPIO 14), VCC -> Separate 5V-6V (>=2A), GND -> Common GND

Servo mg996r;
const uint8_t SERVO_PIN = D5;

int angle = 0;
int stepDir = 2;
bool autoSweep = true;
unsigned long lastMoveMs = 0;

void setup() {
  Serial.begin(115200);
  delay(200);
  mg996r.attach(SERVO_PIN, 500, 2500);
  mg996r.write(0);
  Serial.println("\n=== MG996R ESP8266 Test ===");
  Serial.println("Commands: 0..180 (set angle) | A (auto sweep) | S (stop/detach)");
}

void loop() {
  if (Serial.available()) {
    String cmd = Serial.readStringUntil('\n');
    cmd.trim();
    if (cmd.equalsIgnoreCase("S")) {
      autoSweep = false;
      mg996r.detach();
      Serial.println("Stopped");
    } else if (cmd.equalsIgnoreCase("A")) {
      mg996r.attach(SERVO_PIN, 500, 2500);
      autoSweep = true;
      Serial.println("Auto sweep ON");
    } else if (cmd.length() > 0) {
      int deg = constrain(cmd.toInt(), 0, 180);
      autoSweep = false;
      mg996r.attach(SERVO_PIN, 500, 2500);
      mg996r.write(deg);
      Serial.printf("Angle -> %d\n", deg);
    }
  }

  if (autoSweep && millis() - lastMoveMs >= 25) {
    lastMoveMs = millis();
    angle += stepDir;
    if (angle >= 180 || angle <= 0) {
      stepDir = -stepDir;
    }
    mg996r.write(angle);
  }
}
