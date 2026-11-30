/*
 * V7_yolov7_4sg90 - clean recognition + four-servo controller.
 * Model order: metal, paper, plastic, trash.
 * Servo mapping: IO21=metal, IO22=paper, IO23=plastic, IO12=trash.
 * Local firmware is also synchronized to GitHub at the user's request.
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
static constexpr char MODEL_PATH[] = "sd:/NN_MDL/yolov7_tiny.nb";

static constexpr float CONFIDENCE_THRESHOLD = 0.35f;
static constexpr float MAX_BOX_AREA = 0.50f;
static constexpr float ROI_X_MIN = 0.30f;
static constexpr float ROI_X_MAX = 0.82f;
static constexpr float ROI_Y_MIN = 0.08f;
static constexpr float ROI_Y_MAX = 0.95f;
static constexpr float TRACK_SMOOTH_ALPHA = 0.25f;
static constexpr float MIN_TRACK_IOU = 0.15f;
static constexpr unsigned long STABLE_TIME_MS = 5000UL;
static constexpr unsigned long TRACK_TIMEOUT_MS = 1500UL;
static constexpr unsigned long SERVO_HOLD_MS = 5000UL;
static constexpr float TRACK_MATCH_DISTANCE = 0.18f;

char WIFI_SSID[] = "Seanpeng8787";
const char WIFI_PASSWORD[] = "0968709788";
const char *const CLASS_NAMES[CLASS_COUNT] = {"metal", "paper", "plastic", "trash"};
const int SERVO_PINS[SERVO_COUNT] = {21, 22, 23, 12};

struct ClassTrack {
  bool seen;
  bool triggered;
  float centerX, centerY;
  float xmin, ymin, xmax, ymax;
  unsigned long firstSeen;
  unsigned long lastSeen;
};

static float boxIoU(float ax1, float ay1, float ax2, float ay2,
                    float bx1, float by1, float bx2, float by2) {
  float ix1 = fmaxf(ax1, bx1), iy1 = fmaxf(ay1, by1);
  float ix2 = fminf(ax2, bx2), iy2 = fminf(ay2, by2);
  if (ix2 <= ix1 || iy2 <= iy1) return 0.0f;
  float inter = (ix2 - ix1) * (iy2 - iy1);
  float ua = (ax2 - ax1) * (ay2 - ay1) + (bx2 - bx1) * (by2 - by1) - inter;
  return ua > 0.0f ? inter / ua : 0.0f;
}

struct ServoAction {
  bool active;
  unsigned long started;
};

VideoSetting videoConfig(VIDEO_HD, CAM_FPS, VIDEO_H264, 0);
VideoSetting nnConfig(NN_WIDTH, NN_HEIGHT, 10, VIDEO_RGB, 0);
NNObjectDetection objectDetection;
StreamIO videoStreamer(1, 1), videoStreamerNN(1, 1);
RTSP rtsp;
U8G2_SSD1306_128X64_NONAME_F_HW_I2C oled(U8G2_R0, U8X8_PIN_NONE);
AmebaServo servos[SERVO_COUNT];
ClassTrack tracks[CLASS_COUNT] = {};
ServoAction servoActions[SERVO_COUNT] = {};
int rtspPort = 0;

static uint32_t classColor(int type) {
  switch (type) {
    case 0: return OSD_COLOR_YELLOW;
    case 1: return ARGB(0xff, 0x80, 0xd8, 0xff);
    case 2: return ARGB(0xff, 0xff, 0x80, 0xc0);
    case 3: return OSD_COLOR_GREEN;
    default: return OSD_COLOR_WHITE;
  }
}

static void oledStatus(const char *a, const char *b = nullptr, const char *c = nullptr) {
  oled.clearBuffer();
  oled.setFont(u8g2_font_6x10_tf);
  oled.drawStr(0, 10, "YOLOv7 V7");
  if (a) oled.drawStr(0, 28, a);
  if (b) oled.drawStr(0, 44, b);
  if (c) oled.drawStr(0, 60, c);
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
  oledStatus("IP ADDRESS:", ip);
  delay(3000);
}

static void updateServoActions(unsigned long now) {
  for (int i = 0; i < SERVO_COUNT; ++i) {
    if (servoActions[i].active && now - servoActions[i].started >= SERVO_HOLD_MS) {
      servos[i].write(0);
      servoActions[i].active = false;
      Serial.print("servo "); Serial.print(SERVO_PINS[i]); Serial.println(" -> 0 degrees");
    }
  }
}

static void triggerServo(int type, unsigned long now) {
  if (type < 0 || type >= SERVO_COUNT || servoActions[type].active) return;
  servos[type].write(90);
  servoActions[type].active = true;
  servoActions[type].started = now;
  Serial.print("stable "); Serial.print(CLASS_NAMES[type]); Serial.print(" 5 sec; servo ");
  Serial.print(SERVO_PINS[type]); Serial.println(" -> 90 degrees");
}

void setup() {
  Serial.begin(115200);
  delay(500);
  oled.setI2CAddress(0x3C << 1);
  oled.begin();
  oledStatus("Starting...", "V7 recognition");
  Serial.println("\r\n=== V7_yolov7_4sg90 ===");
  Serial.println("Model labels: metal, paper, plastic, trash");
  Serial.println("Servo map: IO21 metal, IO22 paper, IO23 plastic, IO12 trash");
  Serial.println("Confidence=0.35, max box area=50%, ROI center, stable=5 sec");
  Serial.print("SD model: "); Serial.println(MODEL_PATH);

  for (int i = 0; i < SERVO_COUNT; ++i) {
    bool attached = servos[i].attach(SERVO_PINS[i]);
    Serial.print("servo attach IO"); Serial.print(SERVO_PINS[i]); Serial.print(": "); Serial.println(attached ? "OK" : "FAILED");
    servos[i].write(0);
  }
  connectWiFi();

  // Clean baseline: native coordinates, no ROI and no manual rotation transform.
  videoConfig.setRotation(0);
  videoConfig.setBitrate(2 * 1024 * 1024);
  Camera.configVideoChannel(VIDEO_CHANNEL, videoConfig);
  Camera.configVideoChannel(NN_CHANNEL, nnConfig);
  Camera.videoInit();
  rtsp.configVideo(videoConfig);
  rtsp.begin();
  rtspPort = rtsp.getPort();
  objectDetection.configVideo(nnConfig);
  // Keep low-confidence raw candidates for diagnosis; apply the 0.50 gate below.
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
  oledStatus("IP ADDRESS:", ip, "V7 READY");
  Serial.print("RTSP URL: rtsp://"); Serial.print(ip); Serial.print(":"); Serial.println(rtspPort);
  Serial.println("V7 READY");
}

void loop() {
  const unsigned long now = millis();
  updateServoActions(now);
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
    if (type < 0 || type >= CLASS_COUNT) continue;
    Serial.print("raw "); Serial.print(CLASS_NAMES[type]); Serial.print(" score="); Serial.println(item.score());
    if (item.score() < 35) continue;
    float xmin = fmaxf(0.0f, fminf(1.0f, item.xMin()));
    float ymin = fmaxf(0.0f, fminf(1.0f, item.yMin()));
    float xmax = fmaxf(0.0f, fminf(1.0f, item.xMax()));
    float ymax = fmaxf(0.0f, fminf(1.0f, item.yMax()));
    if (xmax <= xmin || ymax <= ymin) { Serial.println("reject invalid box"); continue; }
    const float area = (xmax - xmin) * (ymax - ymin);
    if (area > MAX_BOX_AREA) { Serial.print("reject "); Serial.print(CLASS_NAMES[type]); Serial.print(" score="); Serial.print(item.score()); Serial.print(" area="); Serial.println(area * 100.0f); continue; }
    const float cx = (xmin + xmax) * 0.5f, cy = (ymin + ymax) * 0.5f;
    if (cx < ROI_X_MIN || cx > ROI_X_MAX || cy < ROI_Y_MIN || cy > ROI_Y_MAX) {
      Serial.print("reject outside ROI "); Serial.println(CLASS_NAMES[type]);
      continue;
    }
    if (!found[type] || item.score() > bestScore[type]) {
      found[type] = true;
      bestScore[type] = item.score();
      best[type] = item;
      Serial.print("accepted "); Serial.print(CLASS_NAMES[type]); Serial.print(" score="); Serial.print(item.score()); Serial.print(" area="); Serial.println(area * 100.0f);
    }
  }

  int shown = 0;
  OSD.drawRect(VIDEO_CHANNEL, ROI_X_MIN * imageWidth, ROI_Y_MIN * imageHeight,
               ROI_X_MAX * imageWidth, ROI_Y_MAX * imageHeight, 2, OSD_COLOR_WHITE);
  for (int type = 0; type < CLASS_COUNT; ++type) {
    if (!found[type]) {
      // Keep the track through brief detector dropouts; reset only after timeout.
      if (tracks[type].seen && tracks[type].lastSeen != 0 && now - tracks[type].lastSeen > TRACK_TIMEOUT_MS) {
        tracks[type].seen = false;
        tracks[type].triggered = false;
        Serial.print("track timeout "); Serial.println(CLASS_NAMES[type]);
      }
      continue;
    }
    ObjectDetectionResult item = best[type];
    float xmin = fmaxf(0.0f, fminf(1.0f, item.xMin()));
    float ymin = fmaxf(0.0f, fminf(1.0f, item.yMin()));
    float xmax = fmaxf(0.0f, fminf(1.0f, item.xMax()));
    float ymax = fmaxf(0.0f, fminf(1.0f, item.yMax()));
    float cx = (xmin + xmax) * 0.5f, cy = (ymin + ymax) * 0.5f;
    if (cx < ROI_X_MIN || cx > ROI_X_MAX || cy < ROI_Y_MIN || cy > ROI_Y_MAX) {
      Serial.print("reject outside ROI "); Serial.println(CLASS_NAMES[type]);
      tracks[type].seen = false;
      tracks[type].triggered = false;
      continue;
    }
    ClassTrack &track = tracks[type];
    float overlap = track.seen ? boxIoU(xmin, ymin, xmax, ymax,
                                         track.xmin, track.ymin, track.xmax, track.ymax) : 0.0f;
    if (!track.seen || now - track.lastSeen > TRACK_TIMEOUT_MS ||
        (overlap < MIN_TRACK_IOU && fabsf(cx - track.centerX) > 0.30f)) {
      track.firstSeen = now; track.triggered = false;
      Serial.print("track start "); Serial.println(CLASS_NAMES[type]);
    }
    if (!track.seen || now - track.lastSeen > TRACK_TIMEOUT_MS || overlap < MIN_TRACK_IOU) {
      track.centerX = cx; track.centerY = cy;
    } else {
      track.centerX = TRACK_SMOOTH_ALPHA * cx + (1.0f - TRACK_SMOOTH_ALPHA) * track.centerX;
      track.centerY = TRACK_SMOOTH_ALPHA * cy + (1.0f - TRACK_SMOOTH_ALPHA) * track.centerY;
    }
    track.xmin = xmin; track.ymin = ymin; track.xmax = xmax; track.ymax = ymax;
    track.seen = true; track.lastSeen = now;
    if (!track.triggered && now - track.firstSeen >= STABLE_TIME_MS) { triggerServo(type, now); track.triggered = true; }
    int px = xmin * imageWidth, py = ymin * imageHeight, qx = xmax * imageWidth, qy = ymax * imageHeight;
    OSD.drawRect(VIDEO_CHANNEL, px, py, qx, qy, 4, classColor(type));
    char label[40]; snprintf(label, sizeof(label), "%s %d", CLASS_NAMES[type], item.score());
    OSD.drawText(VIDEO_CHANNEL, px, py - OSD.getTextHeight(VIDEO_CHANNEL), label, OSD_COLOR_CYAN);
    ++shown;
  }
  char count[24]; snprintf(count, sizeof(count), "objects:%d", shown);
  OSD.drawText(VIDEO_CHANNEL, 8, 24, count, OSD_COLOR_RED);
  OSD.update(VIDEO_CHANNEL);
  delay(50);
}
