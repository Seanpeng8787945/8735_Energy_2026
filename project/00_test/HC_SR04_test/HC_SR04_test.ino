/*
 * HC_SR04_test - standalone HC-SR04 distance test for HUB-8735 Ultra.
 * Wiring used for this test:
 *   HC-SR04 TRIG -> IO5
 *   HC-SR04 ECHO -> IO6
 *   HC-SR04 VCC  -> 5V
 *   HC-SR04 GND  -> HUB-8735 GND
 *
 * This test intentionally contains no camera, OLED, NN, SG90, buzzer or LED code.
 */

static constexpr int TRIG_PIN = 5;
static constexpr int ECHO_PIN = 6;
static constexpr int LED_PIN = 7;
static constexpr float LED_DISTANCE_CM = 15.0f;
static constexpr unsigned long LED_HOLD_MS = 5000UL;
static constexpr unsigned long ECHO_TIMEOUT_US = 30000UL;

bool objectInRange = false;
bool ledActive = false;
unsigned long ledOffAt = 0;

void setup() {
  Serial.begin(115200);
  delay(500);
  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(TRIG_PIN, LOW);
  digitalWrite(LED_PIN, LOW);
  Serial.println("\r\n=== HC-SR04 standalone test ===");
  Serial.println("TRIG=IO5, ECHO=IO6, LED=IO7");
  Serial.println("LED on for 5 sec when object first enters <= 15.0 cm");
  Serial.println("Serial: 115200 baud");
}

void loop() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);

  unsigned long duration = pulseIn(ECHO_PIN, HIGH, ECHO_TIMEOUT_US);
  unsigned long now = millis();
  if (ledActive && now >= ledOffAt) {
    digitalWrite(LED_PIN, LOW);
    ledActive = false;
    Serial.println("LED OFF (5 sec hold complete)");
  }
  if (duration == 0) {
    objectInRange = false;
    Serial.println("No echo / out of range");
  } else {
    float distanceCm = duration * 0.0343f * 0.5f;
    bool inRange = distanceCm <= LED_DISTANCE_CM;
    if (inRange && !objectInRange) {
      digitalWrite(LED_PIN, HIGH);
      ledActive = true;
      ledOffAt = now + LED_HOLD_MS;
      Serial.println("LED ON (5 sec)");
    }
    objectInRange = inRange;
    Serial.print("Distance: ");
    Serial.print(distanceCm, 1);
    Serial.println(" cm");
  }
  delay(500);
}
