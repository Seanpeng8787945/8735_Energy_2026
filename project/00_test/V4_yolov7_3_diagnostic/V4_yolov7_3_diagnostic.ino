/*
 * V4_yolov7_3_diagnostic - raw detection diagnostic build
 * SD card file: NN_MDL/yolov7_tiny.nb
 * Input: 416x416 RGB888
 * Classes: 0 metal, 1 paper, 2 plastic, 3 trash (general)
 * Threshold 0.20; no area or stability filtering.
 */

#include <WiFi.h>
#include <Wire.h>
#include <U8g2lib.h>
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
static constexpr char MODEL_PATH[] = "sd:/NN_MDL/yolov7_tiny.nb";

char WIFI_SSID[] = "Seanpeng8787";
const char WIFI_PASSWORD[] = "YOUR_WIFI_PASSWORD";
const char *const CLASS_NAMES[CLASS_COUNT] = {"metal", "paper", "plastic", "trash"};

static constexpr unsigned long STABLE_TIME_MS = 1000UL;
// Allow slower NN result intervals without resetting the 3-second stability timer.
static constexpr unsigned long TRACK_TIMEOUT_MS = 1500UL;
static constexpr float MAX_BOX_AREA = 0.45f;
static constexpr float TRACK_MATCH_DISTANCE = 0.18f;
static constexpr int MAX_TRACKS = 8;

struct DetectionTrack {
  bool active;
  float centerX;
  float centerY;
  int type;
  unsigned long firstSeen;
  unsigned long lastSeen;
};

DetectionTrack tracks[MAX_TRACKS] = {};

static uint32_t classColor(int type)
{
  switch (type) {
    case 0: return OSD_COLOR_YELLOW;                    // metal
    case 1: return ARGB(0xff, 0x80, 0xd8, 0xff);       // light blue, paper
    case 2: return ARGB(0xff, 0xff, 0x80, 0xc0);       // pink, plastic
    case 3: return OSD_COLOR_GREEN;                     // trash
    default: return OSD_COLOR_WHITE;
  }
}

static int findTrack(float centerX, float centerY, unsigned long now, bool *used)
{
  int best = -1;
  float bestDistance = TRACK_MATCH_DISTANCE;
  for (int i = 0; i < MAX_TRACKS; ++i) {
    if (!tracks[i].active || used[i] || now - tracks[i].lastSeen > TRACK_TIMEOUT_MS) continue;
    const float dx = centerX - tracks[i].centerX;
    const float dy = centerY - tracks[i].centerY;
    const float distance = sqrtf(dx * dx + dy * dy);
    if (distance < bestDistance) {
      bestDistance = distance;
      best = i;
    }
  }
  return best;
}

static int allocateTrack(unsigned long now)
{
  int oldest = 0;
  for (int i = 0; i < MAX_TRACKS; ++i) {
    if (!tracks[i].active || now - tracks[i].lastSeen > TRACK_TIMEOUT_MS) return i;
    if (tracks[i].lastSeen < tracks[oldest].lastSeen) oldest = i;
  }
  return oldest;
}

VideoSetting videoConfig(VIDEO_HD, CAM_FPS, VIDEO_H264, 0);
// The SD model requires 416x416 RGB input; do not change to VIDEO_HD.
VideoSetting nnConfig(NN_WIDTH, NN_HEIGHT, 10, VIDEO_RGB, 0);
NNObjectDetection objectDetection;
StreamIO videoStreamer(1, 1);
StreamIO videoStreamerNN(1, 1);
RTSP rtsp;
U8G2_SSD1306_128X64_NONAME_F_HW_I2C oled(U8G2_R0, U8X8_PIN_NONE);
int rtspPort = 0;

void oledStatus(const char *a, const char *b = nullptr, const char *c = nullptr)
{
  oled.clearBuffer();
  oled.setFont(u8g2_font_6x10_tf);
  oled.drawStr(0, 10, "YOLOv7 SD TEST");
  if (a) oled.drawStr(0, 28, a);
  if (b) oled.drawStr(0, 44, b);
  if (c) oled.drawStr(0, 60, c);
  oled.sendBuffer();
}

void oledIpScreen(const char *ip)
{
  oled.clearBuffer();
  oled.setFont(u8g2_font_6x10_tf);
  oled.drawStr(0, 12, "WIFI CONNECTED");
  oled.drawStr(0, 32, "IP ADDRESS:");
  oled.drawStr(0, 52, ip);
  oled.sendBuffer();
}

void ipText(char *out, size_t outSize)
{
  IPAddress ip = WiFi.localIP();
  snprintf(out, outSize, "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
}

void connectWiFi()
{
  oledStatus("WiFi connecting...", WIFI_SSID);
  Serial.print("WiFi connecting: ");
  Serial.println(WIFI_SSID);
  while (WiFi.status() != WL_CONNECTED) {
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    unsigned long start = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - start < 15000UL) delay(250);
    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("WiFi retrying...");
      oledStatus("WiFi retrying...", WIFI_SSID);
      delay(1000);
    }
  }
  char ip[20];
  ipText(ip, sizeof(ip));
  Serial.print("WiFi connected, IP: ");
  Serial.println(ip);
  oledIpScreen(ip);
  delay(5000);
}

void setup()
{
  Serial.begin(115200);
  delay(500);
  oled.setI2CAddress(0x3C << 1);
  oled.begin();
  oledStatus("Starting...", "NN input: 416x416");
  Serial.println("\r\n=== V4_yolov7_3_diagnostic ===");
  Serial.println("NN input: 416x416 RGB888");
  Serial.print("SD model: ");
  Serial.println(MODEL_PATH);

  connectWiFi();
  // RTSP/VLC stream is explicitly landscape: 1280x720, rotation 0 degrees.
  // Use the camera's native landscape orientation; do not rotate frames.
  videoConfig.setRotation(0);
  videoConfig.setBitrate(2 * 1024 * 1024);
  Camera.configVideoChannel(VIDEO_CHANNEL, videoConfig);
  Camera.configVideoChannel(NN_CHANNEL, nnConfig);
  Camera.videoInit();
  rtsp.configVideo(videoConfig);
  rtsp.begin();
  rtspPort = rtsp.getPort();
  Serial.print("RTSP port: ");
  Serial.println(rtspPort);
  objectDetection.configVideo(nnConfig);
  // Diagnostic mode: expose low-confidence raw detections.
  objectDetection.configThreshold(0.20, 0.30);
  objectDetection.modelSelect(OBJECT_DETECTION, CUSTOMIZED_YOLOV7TINY, NA_MODEL, NA_MODEL);
  objectDetection.begin();

  videoStreamer.registerInput(Camera.getStream(VIDEO_CHANNEL));
  videoStreamer.registerOutput(rtsp);
  if (videoStreamer.begin() != 0) {
    Serial.println("[ERROR] RTSP stream link failed");
    oledStatus("RTSP link FAILED");
    return;
  }
  videoStreamerNN.registerInput(Camera.getStream(NN_CHANNEL));
  videoStreamerNN.setStackSize();
  videoStreamerNN.setTaskPriority();
  videoStreamerNN.registerOutput(objectDetection);
  if (videoStreamerNN.begin() != 0) {
    Serial.println("[ERROR] NN stream link failed");
    oledStatus("NN link FAILED");
    return;
  }
  Camera.channelBegin(VIDEO_CHANNEL);
  Camera.channelBegin(NN_CHANNEL);
  OSD.configVideo(VIDEO_CHANNEL, videoConfig);
  OSD.begin();
  char ip[20];
  ipText(ip, sizeof(ip));
  oledIpScreen(ip);
  Serial.print("RTSP URL: rtsp://");
  Serial.print(ip);
  Serial.print(":");
  Serial.println(rtspPort);
  Serial.println("YOLOv7 SD model ready");
}

void loop()
{
  std::vector<ObjectDetectionResult> results = objectDetection.getResult();
  const int resultCount = objectDetection.getResultCount();
  const int imageWidth = videoConfig.width();
  const int imageHeight = videoConfig.height();
  int shown = 0;
  static unsigned long lastSummary = 0;
  if (millis() - lastSummary >= 1000UL) {
    Serial.print("raw resultCount=");
    Serial.println(resultCount);
    lastSummary = millis();
  }
  OSD.createBitmap(VIDEO_CHANNEL);
  for (int i = 0; i < resultCount; ++i) {
    ObjectDetectionResult item = results[i];
    const int type = item.type();
    if (type < 0 || type >= CLASS_COUNT) continue;
    ++shown;
    const int xmin = (int)(item.xMin() * imageWidth);
    const int xmax = (int)(item.xMax() * imageWidth);
    const int ymin = (int)(item.yMin() * imageHeight);
    const int ymax = (int)(item.yMax() * imageHeight);
    OSD.drawRect(VIDEO_CHANNEL, xmin, ymin, xmax, ymax, 4, classColor(type));
    char label[48];
    snprintf(label, sizeof(label), "%s %d", CLASS_NAMES[type], item.score());
    OSD.drawText(VIDEO_CHANNEL, xmin, ymin - OSD.getTextHeight(VIDEO_CHANNEL), label, OSD_COLOR_CYAN);
    Serial.print("raw detected: ");
    Serial.print(CLASS_NAMES[type]);
    Serial.print(" score=");
    Serial.print(item.score());
    Serial.print(" box=");
    Serial.print(item.xMin(), 3);
    Serial.print(",");
    Serial.print(item.yMin(), 3);
    Serial.print(",");
    Serial.print(item.xMax(), 3);
    Serial.print(",");
    Serial.println(item.yMax(), 3);
  }
  char count[24];
  // ':' is supported by the small OSD font; '=' is not.
  snprintf(count, sizeof(count), "objects:%d", shown);
  OSD.drawText(VIDEO_CHANNEL, 8, 24, count, OSD_COLOR_RED);
  OSD.update(VIDEO_CHANNEL);
  delay(50);
}
