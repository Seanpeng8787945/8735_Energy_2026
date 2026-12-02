/*
 * V9_trash_classification - HC-SR04 gated four-class waste detector.
 * Model order: metal, paper, plastic, trash.
 * Model is loaded from the SD card at sd:/NN_MDL/yolov7_tiny.nb.
 */
#include <WiFi.h>
#include <Wire.h>
#include <U8g2lib.h>
#include <AmebaServo.h>
#include "StreamIO.h"
#include "VideoStream.h"
#include "RTSP.h"
#include "NNObjectDetection.h"
#include "VideoStreamOverlay.h"

static constexpr int VIDEO_CHANNEL = 0;
static constexpr int NN_CHANNEL = 3;
static constexpr int NN_WIDTH = 416;
static constexpr int NN_HEIGHT = 416;
static constexpr int CLASS_COUNT = 4;
static constexpr int SERVO_COUNT = 4;
static constexpr int SERVO_PINS[SERVO_COUNT] = {21, 22, 23, 12};
static constexpr int BUZZER_PIN = 11;
static constexpr int YELLOW_LED_PIN = 18;
static constexpr int GREEN_LED_PIN = 19;
static constexpr int HC_TRIG_PIN = 5;
static constexpr int HC_ECHO_PIN = 6;
static constexpr int HC_GATE_LED_PIN = 20;
static constexpr float HC_TRIGGER_DISTANCE_CM = 15.0f;
static constexpr unsigned long HC_ACTIVE_TIME_MS = 20000UL;
static constexpr unsigned long HC_ECHO_TIMEOUT_US = 30000UL;
static constexpr char MODEL_PATH[] = "sd:/NN_MDL/yolov7_tiny.nb";

static constexpr float DISPLAY_CONFIDENCE_THRESHOLD = 0.60f;
static constexpr float SERVO_TRIGGER_CONFIDENCE = 0.70f;
static constexpr float MAX_BOX_AREA = 0.50f;
// Central test-object region, expressed as normalized image coordinates.
static constexpr float ROI_X_MIN = 0.20f;
static constexpr float ROI_X_MAX = 0.90f;
static constexpr float ROI_Y_MIN = 0.05f;
static constexpr float ROI_Y_MAX = 0.98f;
static constexpr unsigned long SERVO_HOLD_MS = 5000UL;
static constexpr unsigned long SERVO_COOLDOWN_MS = 3000UL;
// Keep the same class timer through brief detector dropouts.
static constexpr unsigned long TRACK_TIMEOUT_MS = 3000UL;
static constexpr int SERVO_HOME_ANGLE = 180;
static constexpr int SERVO_TRIGGER_ANGLE = 90;

char WIFI_SSID[] = "Seanpeng8787";
const char WIFI_PASSWORD[] = "0968709788";
const char *const CLASS_NAMES[CLASS_COUNT] = {"metal", "paper", "plastic", "trash"};

VideoSetting videoConfig(VIDEO_HD, CAM_FPS, VIDEO_H264, 0);
VideoSetting nnConfig(NN_WIDTH, NN_HEIGHT, 10, VIDEO_RGB, 0);
NNObjectDetection objectDetection;
StreamIO videoStreamer(1, 1), videoStreamerNN(1, 1);
RTSP rtsp;
U8G2_SSD1306_128X64_NONAME_F_HW_I2C oled(U8G2_R0, U8X8_PIN_NONE);
AmebaServo servos[SERVO_COUNT];
struct ClassTrack {
  bool seen;
  bool triggered;
  unsigned long firstSeen;
  unsigned long lastSeen;
};
struct ServoAction {
  bool active;
  int type;
  unsigned long started;
  unsigned long cooldownUntil;
};
ClassTrack tracks[CLASS_COUNT] = {};
ServoAction servoAction = {false, -1, 0, 0};
bool buzzerActive = false;
unsigned long buzzerStarted = 0;
bool recognitionActive = false;
bool proximityInRange = false;
unsigned long recognitionUntil = 0;
int rtspPort = 0;

static uint32_t classColor(int type) {
  switch (type) {
    case 0: return OSD_COLOR_YELLOW;                    // metal
    case 1: return ARGB(0xff, 0x80, 0xd8, 0xff);        // paper, light blue
    case 2: return ARGB(0xff, 0xff, 0x80, 0xc0);        // plastic, pink
    case 3: return OSD_COLOR_GREEN;                     // trash, keep proven VLC color
    default: return OSD_COLOR_WHITE;
  }
}

static void oledStatus(const char *a, const char *b = nullptr, const char *c = nullptr) {
  oled.clearBuffer();
  oled.setFont(u8g2_font_wqy12_t_gb2312);
  oled.drawUTF8(0, 10, "YOLOv7 V8");
  if (a) oled.drawUTF8(0, 28, a);
  if (b) oled.drawUTF8(0, 44, b);
  if (c) oled.drawUTF8(0, 60, c);
  oled.sendBuffer();
}

static void ipText(char *out, size_t outSize) {
  IPAddress ip = WiFi.localIP();
  snprintf(out, outSize, "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
}

static void connectWiFi() {
  oledStatus("WiFi connecting...", WIFI_SSID);
  while (WiFi.status() != WL_CONNECTED) {
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    unsigned long start = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - start < 15000UL) delay(250);
    if (WiFi.status() != WL_CONNECTED) { oledStatus("WiFi retrying...", WIFI_SSID); delay(1000); }
  }
  char ip[20];
  ipText(ip, sizeof(ip));
  Serial.print("WiFi IP: "); Serial.println(ip);
  oledStatus("Identifying", ip);
  delay(3000);
}

static void showReadyStatus() {
  char ip[20];
  ipText(ip, sizeof(ip));
  oledStatus("Standby", ip, "HC04 READY");
}

static void setIdleLights();

static void showRecognitionStatus() {
  char ip[20];
  ipText(ip, sizeof(ip));
  oledStatus("Identifying", ip, "ACTIVE 20 SEC");
}

static float readHcDistanceCm() {
  digitalWrite(HC_TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(HC_TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(HC_TRIG_PIN, LOW);
  unsigned long duration = pulseIn(HC_ECHO_PIN, HIGH, HC_ECHO_TIMEOUT_US);
  if (duration == 0) return -1.0f;
  return duration * 0.0343f * 0.5f;
}

static void resetRecognitionTracks() {
  for (int i = 0; i < CLASS_COUNT; ++i) tracks[i] = {};
  if (servoAction.active && servoAction.type >= 0 && servoAction.type < SERVO_COUNT) {
    servos[servoAction.type].write(SERVO_HOME_ANGLE);
  }
  servoAction = {false, -1, 0, 0};
  noTone(BUZZER_PIN);
  buzzerActive = false;
  setIdleLights();
}

static void updateHcGate(unsigned long now) {
  float distanceCm = readHcDistanceCm();
  bool inRange = distanceCm >= 0.0f && distanceCm <= HC_TRIGGER_DISTANCE_CM;
  if (inRange && !proximityInRange && !recognitionActive) {
    recognitionActive = true;
    recognitionUntil = now + HC_ACTIVE_TIME_MS;
    digitalWrite(HC_GATE_LED_PIN, HIGH);
    Serial.print("HC-SR04 trigger: "); Serial.print(distanceCm, 1);
    Serial.println(" cm; recognition active for 20 sec");
    showRecognitionStatus();
  }
  proximityInRange = inRange;
  if (recognitionActive && now >= recognitionUntil) {
    recognitionActive = false;
    recognitionUntil = 0;
    digitalWrite(HC_GATE_LED_PIN, LOW);
    resetRecognitionTracks();
    Serial.println("HC-SR04 recognition window complete; standby");
    showReadyStatus();
  }
}

static void setIdleLights() {
  digitalWrite(YELLOW_LED_PIN, HIGH);
  digitalWrite(GREEN_LED_PIN, LOW);
}

static void setTriggeredLights() {
  digitalWrite(YELLOW_LED_PIN, LOW);
  digitalWrite(GREEN_LED_PIN, HIGH);
}

static void updateBuzzer(unsigned long now) {
  if (buzzerActive && now - buzzerStarted >= 120UL) {
    noTone(BUZZER_PIN);
    buzzerActive = false;
  }
}

static void updateServoAction(unsigned long now) {
  if (servoAction.active && now - servoAction.started >= SERVO_HOLD_MS) {
    servos[servoAction.type].write(SERVO_HOME_ANGLE);
    Serial.print("servo "); Serial.print(SERVO_PINS[servoAction.type]);
    Serial.print(" -> "); Serial.print(SERVO_HOME_ANGLE); Serial.println(" degrees");
    servoAction.active = false;
    servoAction.cooldownUntil = now + SERVO_COOLDOWN_MS;
    oledStatus("SERVO DONE", CLASS_NAMES[servoAction.type], "cooldown 3 sec");
  }
  if (!servoAction.active && servoAction.cooldownUntil != 0 &&
      now >= servoAction.cooldownUntil) {
    servoAction.cooldownUntil = 0;
    Serial.println("servo cooldown complete");
    setIdleLights();
    if (recognitionActive) showRecognitionStatus();
    else showReadyStatus();
  }
}

static bool servoAvailable(unsigned long now) {
  return !servoAction.active &&
         (servoAction.cooldownUntil == 0 || now >= servoAction.cooldownUntil);
}

static void triggerServo(int type, int score, unsigned long now) {
  if (type < 0 || type >= CLASS_COUNT || !servoAvailable(now)) return;
  servos[type].write(SERVO_TRIGGER_ANGLE);
  setTriggeredLights();
  tone(BUZZER_PIN, 1000);
  buzzerActive = true;
  buzzerStarted = now;
  servoAction.active = true;
  servoAction.type = type;
  servoAction.started = now;
  Serial.print("trigger "); Serial.print(CLASS_NAMES[type]);
  Serial.print(" score="); Serial.print(score);
  Serial.print(" 5 sec; servo "); Serial.print(SERVO_PINS[type]);
  Serial.println(" -> 90 degrees");
  char detected[24];
  snprintf(detected, sizeof(detected), "%s %d", CLASS_NAMES[type], score);
  oledStatus("DETECTED:", detected, "SERVO 90 DEG");
}

void setup() {
  Serial.begin(115200);
  delay(500);
  oled.setI2CAddress(0x3C << 1);
  oled.begin();
  oledStatus("Starting...", "V9 recognition");
  Serial.println("\r\n=== V9_trash_classification ===");
  Serial.println("Model labels: metal, paper, plastic, trash");
  Serial.println("Frame: metal=yellow paper=light-blue plastic=pink trash=green");
  Serial.println("Display confidence=0.60, servo trigger confidence=0.70");
  Serial.println("Max box area=50%, central ROI");
  Serial.println("Servo map: IO21 metal, IO22 paper, IO23 plastic, IO12 trash");
  Serial.println("Servo action: 180 -> 90 (5 sec) -> 180 degrees");
  Serial.println("Trigger=immediate, dropout buffer=3 sec, cooldown=3 sec");
  Serial.println("Buzzer=IO11 one beep; yellow=IO18; green=IO19");
  Serial.println("HC-SR04: TRIG=IO5, ECHO=IO6, gate LED=IO20, range<=15cm, active=20 sec");
  Serial.print("SD model: "); Serial.println(MODEL_PATH);
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(YELLOW_LED_PIN, OUTPUT);
  pinMode(GREEN_LED_PIN, OUTPUT);
  pinMode(HC_TRIG_PIN, OUTPUT);
  pinMode(HC_ECHO_PIN, INPUT);
  pinMode(HC_GATE_LED_PIN, OUTPUT);
  digitalWrite(HC_TRIG_PIN, LOW);
  digitalWrite(HC_GATE_LED_PIN, LOW);
  noTone(BUZZER_PIN);
  setIdleLights();
  for (int i = 0; i < SERVO_COUNT; ++i) {
    bool attached = servos[i].attach(SERVO_PINS[i]);
    Serial.print("servo attach IO"); Serial.print(SERVO_PINS[i]);
    Serial.print(": "); Serial.println(attached ? "OK" : "FAILED");
    servos[i].write(SERVO_HOME_ANGLE);
  }
  connectWiFi();

  videoConfig.setRotation(0);
  videoConfig.setBitrate(2 * 1024 * 1024);
  Camera.configVideoChannel(VIDEO_CHANNEL, videoConfig);
  Camera.configVideoChannel(NN_CHANNEL, nnConfig);
  Camera.videoInit();
  rtsp.configVideo(videoConfig);
  rtsp.begin();
  rtspPort = rtsp.getPort();
  objectDetection.configVideo(nnConfig);
  // Keep raw candidates for diagnostics; the application applies the 0.40 gate.
  objectDetection.configThreshold(0.30, 0.30);
  objectDetection.modelSelect(OBJECT_DETECTION, CUSTOMIZED_YOLOV7TINY, NA_MODEL, NA_MODEL);
  objectDetection.begin();

  videoStreamer.registerInput(Camera.getStream(VIDEO_CHANNEL));
  videoStreamer.registerOutput(rtsp);
  if (videoStreamer.begin() != 0) { oledStatus("RTSP FAILED"); return; }
  videoStreamerNN.registerInput(Camera.getStream(NN_CHANNEL));
  videoStreamerNN.setStackSize();
  videoStreamerNN.setTaskPriority();
  videoStreamerNN.registerOutput(objectDetection);
  if (videoStreamerNN.begin() != 0) { oledStatus("NN LINK FAILED"); return; }
  Camera.channelBegin(VIDEO_CHANNEL);
  Camera.channelBegin(NN_CHANNEL);
  OSD.configVideo(VIDEO_CHANNEL, videoConfig);
  OSD.begin();
  char ip[20]; ipText(ip, sizeof(ip));
  oledStatus("Standby", ip, "HC04 READY");
  Serial.print("RTSP URL: rtsp://"); Serial.print(ip); Serial.print(":"); Serial.println(rtspPort);
  Serial.println("V9 READY - standby until HC-SR04 trigger");
}

void loop() {
  const unsigned long now = millis();
  updateHcGate(now);
  updateServoAction(now);
  updateBuzzer(now);
  if (!recognitionActive) {
    OSD.createBitmap(VIDEO_CHANNEL);
    OSD.drawText(VIDEO_CHANNEL, 8, 24, "STANDBY", OSD_COLOR_WHITE);
    OSD.update(VIDEO_CHANNEL);
    delay(50);
    return;
  }
  std::vector<ObjectDetectionResult> results = objectDetection.getResult();
  const int resultCount = objectDetection.getResultCount();
  const int imageWidth = videoConfig.width();
  const int imageHeight = videoConfig.height();
  bool found[CLASS_COUNT] = {};
  float bestScore[CLASS_COUNT] = {-1, -1, -1, -1};
  ObjectDetectionResult best[CLASS_COUNT];

  OSD.createBitmap(VIDEO_CHANNEL);
  for (int i = 0; i < resultCount; ++i) {
    ObjectDetectionResult item = results[i];
    const int type = item.type();
    if (type < 0 || type >= CLASS_COUNT ||
        item.score() < (int)(DISPLAY_CONFIDENCE_THRESHOLD * 100.0f)) continue;
    float xmin = fmaxf(0.0f, fminf(1.0f, item.xMin()));
    float ymin = fmaxf(0.0f, fminf(1.0f, item.yMin()));
    float xmax = fmaxf(0.0f, fminf(1.0f, item.xMax()));
    float ymax = fmaxf(0.0f, fminf(1.0f, item.yMax()));
    if (xmax <= xmin || ymax <= ymin) continue;
    if ((xmax - xmin) * (ymax - ymin) > MAX_BOX_AREA) continue;
    float cx = (xmin + xmax) * 0.5f, cy = (ymin + ymax) * 0.5f;
    if (cx < ROI_X_MIN || cx > ROI_X_MAX || cy < ROI_Y_MIN || cy > ROI_Y_MAX) continue;
    if (!found[type] || item.score() > bestScore[type]) {
      found[type] = true; bestScore[type] = item.score(); best[type] = item;
    }
  }

  for (int type = 0; type < CLASS_COUNT; ++type) {
    ClassTrack &track = tracks[type];
    if (found[type]) {
      if (!track.seen || now - track.lastSeen > TRACK_TIMEOUT_MS) {
        track.firstSeen = now;
        track.triggered = false;
        Serial.print("track start "); Serial.println(CLASS_NAMES[type]);
      }
      track.seen = true;
      track.lastSeen = now;
      if (!track.triggered && servoAvailable(now) &&
          bestScore[type] >= (SERVO_TRIGGER_CONFIDENCE * 100.0f)) {
        triggerServo(type, (int)bestScore[type], now);
        track.triggered = true;
      }
    } else if (track.seen && now - track.lastSeen > TRACK_TIMEOUT_MS) {
      track.seen = false;
      track.triggered = false;
      Serial.print("track timeout "); Serial.println(CLASS_NAMES[type]);
    }
  }

  OSD.drawRect(VIDEO_CHANNEL, ROI_X_MIN * imageWidth, ROI_Y_MIN * imageHeight,
               ROI_X_MAX * imageWidth, ROI_Y_MAX * imageHeight, 2, OSD_COLOR_WHITE);
  int shown = 0;
  for (int type = 0; type < CLASS_COUNT; ++type) {
    if (!found[type]) continue;
    ObjectDetectionResult item = best[type];
    int px = item.xMin() * imageWidth, py = item.yMin() * imageHeight;
    int qx = item.xMax() * imageWidth, qy = item.yMax() * imageHeight;
    OSD.drawRect(VIDEO_CHANNEL, px, py, qx, qy, 4, classColor(type));
    char label[40]; snprintf(label, sizeof(label), "%s %d", CLASS_NAMES[type], item.score());
    OSD.drawText(VIDEO_CHANNEL, px, py - OSD.getTextHeight(VIDEO_CHANNEL), label,
                 type == 3 ? OSD_COLOR_WHITE : classColor(type));
    ++shown;
  }
  char count[24]; snprintf(count, sizeof(count), "objects:%d", shown);
  OSD.drawText(VIDEO_CHANNEL, 8, 24, count, OSD_COLOR_RED);
  OSD.update(VIDEO_CHANNEL);
  delay(50);
}
