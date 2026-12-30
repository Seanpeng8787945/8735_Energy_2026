/*
 * Local-only four-SG90 wiring test for HUB-8735 Ultra.
 * Signal pins: IO21, IO22, IO23, IO12.
 * Use an external 5V servo supply and connect its GND to board GND.
 */
#include <AmebaServo.h>

static constexpr int SERVO_COUNT = 4;
static constexpr int SERVO_PINS[SERVO_COUNT] = {21, 22, 23, 12};
static constexpr const char *SERVO_NAMES[SERVO_COUNT] = {"IO21", "IO22", "IO23", "IO12"};

AmebaServo servos[SERVO_COUNT];

void moveAll(int angle) {
  for (int i = 0; i < SERVO_COUNT; ++i) servos[i].write(angle);
  Serial.print("All servos -> "); Serial.print(angle); Serial.println(" degrees");
  delay(2000);
}

void testOne(int i) {
  Serial.print("Testing servo "); Serial.print(i + 1); Serial.print(" ("); Serial.print(SERVO_NAMES[i]); Serial.println(")");
  servos[i].write(0);   delay(2000);
  servos[i].write(90);  delay(2000);
  servos[i].write(0);   delay(2000);
  Serial.print("Completed "); Serial.println(SERVO_NAMES[i]);
  delay(2000);
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\r\n=== SG90 QUAD TEST (LOCAL ONLY) ===");
  Serial.println("Signals: IO21, IO22, IO23, IO12");
  Serial.println("External 5V supply + common GND required");

  for (int i = 0; i < SERVO_COUNT; ++i) {
    Serial.print("Attach "); Serial.print(SERVO_NAMES[i]); Serial.print(": ");
    if (servos[i].attach(SERVO_PINS[i])) Serial.println("OK");
    else Serial.println("FAILED");
  }

  moveAll(90);
  Serial.println("Starting individual sweep...");
}

void loop() {
  for (int i = 0; i < SERVO_COUNT; ++i) testOne(i);
  Serial.println("Cycle complete; repeating in 2 seconds");
  delay(2000);
}
