/*
 * Local-only SG90 wiring test for HUB-8735 Ultra.
 * Signal: IO21 / PF8
 * Power: external regulated 5V recommended; GND must be common with 8735.
 */
#include <AmebaServo.h>

static const int SERVO_PIN = 21;
static const int ANGLES[] = {0, 90, 180, 90};
static const int ANGLE_COUNT = sizeof(ANGLES) / sizeof(ANGLES[0]);
AmebaServo sg90;

void setup()
{
  Serial.begin(115200);
  delay(300);
  Serial.println("SG90 test: IO21");
  if (!sg90.attach(SERVO_PIN)) {
    Serial.println("SG90 attach failed");
  } else {
    Serial.println("SG90 attached");
  }
  sg90.write(0);
}

void loop()
{
  for (int i = 0; i < ANGLE_COUNT; ++i) {
    Serial.print("servo angle: ");
    Serial.println(ANGLES[i]);
    sg90.write(ANGLES[i]);
    delay(1500);
  }
  delay(3000);
}
