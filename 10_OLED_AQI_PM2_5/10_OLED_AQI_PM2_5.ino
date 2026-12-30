/*
  專案名稱：10_OLED_AQI_PM2.5
  功能：
  1. 透過 Wi-Fi 連線至環境部空氣品質 API。
  2. 使用 ArduinoJson 解析 JSON。
  3. 篩選桃園市中壢測站的 AQI 與 PM2.5。
  4. 每 60 秒更新一次並顯示於 SSD1306 OLED。

  OLED 接線：
  - SDA -> IO3
  - SCL/SCK -> IO4
  - I2C 位址：0x3C

  注意：本檔案包含 Wi-Fi 密碼與 API 金鑰。若要推送至公開 GitHub，
  請先移除或改用獨立設定檔保存這些憑證。
*/

#include <WiFi.h>
#include <WiFiSSLClient.h>
#include <ArduinoJson.h>
#include <Wire.h>
#include <U8g2lib.h>

// Wi-Fi 設定
char WIFI_SSID[] = "Seanpeng8787";
char WIFI_PASSWORD[] = "YOUR_WIFI_PASSWORD";

// 環境部 AQX_P_432 API
const char API_HOST[] = "data.moenv.gov.tw";
const char API_PATH[] =
  "/api/v2/AQX_P_432?api_key=6b143ef9-f251-43e4-add6-a5557c7ffa1c";
const uint16_t API_PORT = 443;

const unsigned long UPDATE_INTERVAL = 60000UL;

U8G2_SSD1306_128X64_NONAME_F_HW_I2C u8g2(
  U8G2_R0,
  U8X8_PIN_NONE
);

WiFiSSLClient sslClient;

String currentAQI = "--";
String currentPM25 = "--";
bool hasAirData = false;
unsigned long lastUpdate = 0;

void showMessage(const char* line1, const char* line2 = "") {
  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_6x10_tf);
  u8g2.drawStr(2, 25, line1);
  if (line2[0] != '\0') {
    u8g2.drawStr(2, 45, line2);
  }
  u8g2.sendBuffer();
}

void showAirData() {
  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_6x10_tf);
  u8g2.drawStr(28, 10, "AIR QUALITY");
  u8g2.drawStr(43, 21, "ZHONGLI");

  u8g2.setFont(u8g2_font_9x15_tf);
  u8g2.drawStr(2, 40, "AQI:");
  u8g2.setCursor(48, 40);
  u8g2.print(currentAQI);

  u8g2.drawStr(2, 60, "PM2.5:");
  u8g2.setCursor(62, 60);
  u8g2.print(currentPM25);
  u8g2.setFont(u8g2_font_6x10_tf);
  u8g2.drawStr(105, 60, "ug/m3");
  u8g2.sendBuffer();
}

bool connectWiFi() {
  if (WiFi.status() == WL_CONNECTED) {
    return true;
  }

  showMessage("wifi connecting...");
  int status = WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  unsigned long start = millis();

  while (status != WL_CONNECTED && millis() - start < 30000UL) {
    delay(500);
    status = WiFi.status();
  }

  if (status == WL_CONNECTED) {
    showMessage("wifi connected");
    delay(1000);
    return true;
  }

  showMessage("wifi connect error");
  return false;
}

String jsonValueToString(JsonVariant value) {
  if (value.isNull()) {
    return "--";
  }

  if (value.is<const char*>()) {
    const char* text = value.as<const char*>();
    return text == nullptr ? "--" : String(text);
  }

  if (value.is<int>() || value.is<long>() || value.is<unsigned int>()) {
    return String(value.as<long>());
  }

  if (value.is<float>() || value.is<double>()) {
    return String(value.as<float>(), 1);
  }

  return "--";
}

bool findZhongliData(JsonDocument& document) {
  JsonArray records = document["records"].as<JsonArray>();

  for (JsonObject record : records) {
    const char* county = record["county"] | "";
    const char* siteName = record["sitename"] | "";

    bool isTaoyuan = strcmp(county, "桃園市") == 0;
    bool isZhongli = strcmp(siteName, "中壢") == 0 ||
                     strcmp(siteName, "中壢區") == 0;

    if (isTaoyuan && isZhongli) {
      currentAQI = jsonValueToString(record["aqi"]);
      currentPM25 = jsonValueToString(record["pm2.5"]);
      hasAirData = true;
      return true;
    }
  }

  return false;
}

bool updateAirQuality() {
  showMessage("data updating...");

  if (!connectWiFi()) {
    return false;
  }

  sslClient.stop();
  if (!sslClient.connect(API_HOST, API_PORT)) {
    showMessage("api connect error");
    return false;
  }

  sslClient.print("GET ");
  sslClient.print(API_PATH);
  sslClient.println(" HTTP/1.1");
  sslClient.print("Host: ");
  sslClient.println(API_HOST);
  sslClient.println("Connection: close");
  sslClient.println();

  unsigned long responseStart = millis();
  while (sslClient.connected() && millis() - responseStart < 30000UL) {
    String headerLine = sslClient.readStringUntil('\n');
    if (headerLine == "\r" || headerLine.length() == 0) {
      break;
    }
  }

  // API 回傳資料量較大，使用動態 JSON 文件保存 records 後再篩選中壢資料。
  DynamicJsonDocument document(192 * 1024);
  DeserializationError error = deserializeJson(document, sslClient);
  sslClient.stop();

  if (error) {
    showMessage("json parse error");
    Serial.print("JSON parse error: ");
    Serial.println(error.c_str());
    return false;
  }

  if (!findZhongliData(document)) {
    showMessage("zhongli data not found");
    return false;
  }

  showAirData();
  return true;
}

void setup() {
  Serial.begin(115200);

  u8g2.setI2CAddress(0x3C << 1);
  u8g2.begin();
  showMessage("starting...");

  connectWiFi();
  updateAirQuality();
  lastUpdate = millis();
}

void loop() {
  if (millis() - lastUpdate >= UPDATE_INTERVAL) {
    lastUpdate = millis();
    updateAirQuality();
  }

  // 若更新失敗，保留上一次成功資料；若從未成功則持續顯示錯誤畫面。
  if (hasAirData && WiFi.status() == WL_CONNECTED) {
    delay(10);
  } else {
    delay(100);
  }
}
