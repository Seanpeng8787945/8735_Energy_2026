/* Diagnostic firmware - not for GitHub synchronization.
 * Model order: metal, paper, plastic, trash.
 * Shows every raw detection; no area filter and no stability delay.
 */
#include <WiFi.h>
#include <Wire.h>
#include <U8g2lib.h>
#include "StreamIO.h"
#include "VideoStream.h"
#include "RTSP.h"
#include "NNObjectDetection.h"
#include "VideoStreamOverlay.h"

static constexpr int VIDEO_CHANNEL = 0, NN_CHANNEL = 3;
static constexpr int NN_WIDTH = 416, NN_HEIGHT = 416, CLASS_COUNT = 4;
static constexpr char MODEL_PATH[] = "sd:/NN_MDL/yolov7_tiny.nb";
char WIFI_SSID[] = "Seanpeng8787";
const char WIFI_PASSWORD[] = "YOUR_WIFI_PASSWORD";
const char *const CLASS_NAMES[CLASS_COUNT] = {"metal", "paper", "plastic", "trash"};

// 16:9 custom output: the camera driver center-crops the portrait sensor view
// to a landscape frame instead of adding pillarbox bars.
VideoSetting videoConfig(720, 405, CAM_FPS, VIDEO_H264, 0);
VideoSetting nnConfig(NN_WIDTH, NN_HEIGHT, 10, VIDEO_RGB, 0);
NNObjectDetection objectDetection;
StreamIO videoStreamer(1, 1), videoStreamerNN(1, 1);
RTSP rtsp;
U8G2_SSD1306_128X64_NONAME_F_HW_I2C oled(U8G2_R0, U8X8_PIN_NONE);
int rtspPort = 0;

uint32_t classColor(int type) {
  if (type == 0) return OSD_COLOR_YELLOW;
  if (type == 1) return ARGB(0xff, 0x80, 0xd8, 0xff);
  if (type == 2) return ARGB(0xff, 0xff, 0x80, 0xc0);
  if (type == 3) return OSD_COLOR_GREEN;
  return OSD_COLOR_WHITE;
}
void oledStatus(const char *a, const char *b = nullptr) {
  oled.clearBuffer(); oled.setFont(u8g2_font_6x10_tf); oled.drawStr(0, 10, "YOLO DIAGNOSTIC");
  if (a) oled.drawStr(0, 30, a); if (b) oled.drawStr(0, 48, b); oled.sendBuffer();
}
void ipText(char *out, size_t n) { IPAddress ip = WiFi.localIP(); snprintf(out, n, "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]); }
void connectWiFi() {
  oledStatus("WiFi connecting...", WIFI_SSID);
  while (WiFi.status() != WL_CONNECTED) { WiFi.begin(WIFI_SSID, WIFI_PASSWORD); unsigned long t = millis(); while (WiFi.status() != WL_CONNECTED && millis() - t < 15000UL) delay(250); }
  char ip[20]; ipText(ip, sizeof(ip)); Serial.print("WiFi IP: "); Serial.println(ip); oledStatus("WiFi connected", ip); delay(3000);
}
void setup() {
  Serial.begin(115200); delay(500); oled.setI2CAddress(0x3C << 1); oled.begin(); oledStatus("Starting...");
  Serial.println("\r\n=== V6_yolov7_trash3_5x DIAGNOSTIC ===");
  Serial.println("RAW MODE: no area filter, no stability filter"); Serial.println("Labels: metal, paper, plastic, trash"); Serial.print("SD model: "); Serial.println(MODEL_PATH);
  connectWiFi();
  // Keep the required camera orientation; the custom 16:9 output crops vertically.
  videoConfig.setRotation(1);
  videoConfig.setBitrate(2 * 1024 * 1024);
  Camera.configVideoChannel(VIDEO_CHANNEL, videoConfig); Camera.configVideoChannel(NN_CHANNEL, nnConfig); Camera.videoInit();
  rtsp.configVideo(videoConfig); rtsp.begin(); rtspPort = rtsp.getPort(); objectDetection.configVideo(nnConfig);
  objectDetection.configThreshold(0.20, 0.30); objectDetection.modelSelect(OBJECT_DETECTION, CUSTOMIZED_YOLOV7TINY, NA_MODEL, NA_MODEL); objectDetection.begin();
  videoStreamer.registerInput(Camera.getStream(VIDEO_CHANNEL)); videoStreamer.registerOutput(rtsp); if (videoStreamer.begin() != 0) { oledStatus("RTSP FAILED"); return; }
  videoStreamerNN.registerInput(Camera.getStream(NN_CHANNEL)); videoStreamerNN.setStackSize(); videoStreamerNN.setTaskPriority(); videoStreamerNN.registerOutput(objectDetection); if (videoStreamerNN.begin() != 0) { oledStatus("NN LINK FAILED"); return; }
  Camera.channelBegin(VIDEO_CHANNEL); Camera.channelBegin(NN_CHANNEL); OSD.configVideo(VIDEO_CHANNEL, videoConfig); OSD.begin();
  char ip[20]; ipText(ip, sizeof(ip)); Serial.print("RTSP URL: rtsp://"); Serial.print(ip); Serial.print(":"); Serial.println(rtspPort); Serial.println("DIAGNOSTIC READY");
}
void loop() {
  std::vector<ObjectDetectionResult> results = objectDetection.getResult(); int n = objectDetection.getResultCount();
  int w = videoConfig.width(), h = videoConfig.height(), shown = 0; OSD.createBitmap(VIDEO_CHANNEL);
  Serial.print("FRAME raw="); Serial.println(n);
  for (int i = 0; i < n; ++i) {
    ObjectDetectionResult item = results[i]; int type = item.type(); if (type < 0 || type >= CLASS_COUNT) { Serial.println("  invalid class"); continue; }
    float bw = item.xMax() - item.xMin(), bh = item.yMax() - item.yMin(), area = bw * bh * 100.0f;
    Serial.print("  #"); Serial.print(i); Serial.print(" class="); Serial.print(CLASS_NAMES[type]); Serial.print(" score="); Serial.print(item.score()); Serial.print(" area%="); Serial.println(area);
    // NN channel is unrotated; rotate its normalized box 90 degrees right for RTSP/OSD.
    float rxmin = 1.0f - item.yMax(), rymin = item.xMin();
    float rxmax = 1.0f - item.yMin(), rymax = item.xMax();
    int xmin = (int)(rxmin * w), xmax = (int)(rxmax * w), ymin = (int)(rymin * h), ymax = (int)(rymax * h);
    OSD.drawRect(VIDEO_CHANNEL, xmin, ymin, xmax, ymax, 3, classColor(type)); char label[48]; snprintf(label, sizeof(label), "%s %d A%.0f", CLASS_NAMES[type], item.score(), area);
    OSD.drawText(VIDEO_CHANNEL, xmin, ymin - OSD.getTextHeight(VIDEO_CHANNEL), label, OSD_COLOR_CYAN); ++shown;
  }
  char count[32]; snprintf(count, sizeof(count), "raw:%d shown:%d", n, shown); OSD.drawText(VIDEO_CHANNEL, 8, 24, count, OSD_COLOR_RED); OSD.update(VIDEO_CHANNEL); delay(100);
}
