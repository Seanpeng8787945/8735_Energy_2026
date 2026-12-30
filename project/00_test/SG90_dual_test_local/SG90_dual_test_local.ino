/*
 * Local-only dual SG90 test for HUB-8735 Ultra.
 * Servo 1 signal: IO21 / PF8
 * Servo 2 signal: IO12 / PF15
 * Motion: 0 -> 90 -> 0 degrees, 2 seconds between steps.
 */
#include <AmebaServo.h>

static const int SERVO_IO21 = 21;
static const int SERVO_IO12 = 12;
AmebaServo servo21;
AmebaServo servo12;

void setBoth(int angle)
{
  servo21.write(angle);
  servo12.write(angle);
  Serial.print("both servos: ");
  Serial.print(angle);
  Serial.println(" degrees");
}

void setup()
{
  Serial.begin(115200);
  delay(300);
  Serial.println("Dual SG90 test: IO21 + IO12");
  Serial.println(servo21.attach(SERVO_IO21) ? "IO21 attached" : "IO21 attach failed");
  Serial.println(servo12.attach(SERVO_IO12) ? "IO12 attached" : "IO12 attach failed");
  setBoth(0);
}

void loop()
{
  setBoth(0);
  delay(2000);
  setBoth(90);
  delay(2000);
  setBoth(0);
  delay(2000);
}
