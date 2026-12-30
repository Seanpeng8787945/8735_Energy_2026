# 8735 Ultra YOLOv7 專案交接報告

日期：2026-11-28  
專案：8735_Energy_2026  
GitHub：<https://github.com/Seanpeng8787945/8735_Energy_2026>

## 一、目前完成狀態

- 已取得四類 YOLOv7-tiny 模型並轉換為 8735 使用的 `.nb`。
- 已建立並部署 `project/00_test/V3_yolov7_2/`。
- V3 已成功編譯並燒錄至 HUB-8735 Ultra，序列埠為 COM5。
- 新版 `.nb` 已放入 SD 卡的 `NN_MDL/yolov7_tiny.nb`。
- GitHub 最新 V3 commit：`67e443c`。

## 二、目前 V3 程式設定

程式檔案：`project/00_test/V3_yolov7_2/V3_yolov7_2.ino`

- Wi‑Fi SSID：`Seanpeng8787`
- Wi‑Fi 密碼：`0968709788`
- NN 輸入：`416×416 RGB888`
- RTSP 影像：`VIDEO_HD`（1280×720）
- 旋轉：`0`，使用攝影機原生方向
- OLED：顯示 Wi‑Fi 連線狀態與取得的 IP
- RTSP：啟動後會在序列埠印出 `RTSP URL`
- 信心閾值：`0.50`
- 框面積限制：超過畫面 `70%` 的框忽略
- 高度限制：`100%`，實際上等同不限制高度
- 未限制寬度，也未限制是否貼近畫面邊緣

## 三、模型資訊

模型檔案：`project/00_test/V3_yolov7_2/yolov7_tiny.nb`

- 大小：5,043,536 bytes
- SHA-256：`D3AC66A26FAAB5B8FF95ED307002643A9F0C8139C235D8F5BF58BBCB23F422DA`
- 類別數：4
- 類別順序：`0 metal, 1 paper, 2 plastic, 3 trash`
- 桌面新版 `.nb` 與專案內 `.nb` 雜湊一致。
- `best.pt` 已確認為四類模型，類別名稱與上述順序一致。

## 四、硬體與腳位

依腳位表及目前接線紀錄：

- OLED I2C：IO0（SDA）、IO1（SCL）
- SG90：IO21、IO12
- DHT11 歷史測試使用：IO20
- IO16/IO17：LOG_RX/LOG_TX，不建議拿來接一般感測器
- IO14：Flash Mode，不使用
- HC-SR04 尚未接入。原先規劃 IO22（TRIG）、IO23（ECHO），但 Echo 通常為 5V，必須經分壓或電平轉換；目前沒有電阻，因此暫停此硬體方案。
- SG90 與主板需共地；伺服馬達建議使用穩定的獨立 5V 供電。

## 五、網路與 VLC

曾測得同一 Wi‑Fi 下的裝置 IP 為 `10.255.81.118`，RTSP TCP port `554`，且 OPTIONS 回應 `RTSP/1.0 200 OK`。DHCP 可能改變 IP，應以 OLED 或序列埠最新輸出為準。

VLC URL 格式：

```text
rtsp://<OLED顯示的IP>:554/
```

電腦與 8735 Ultra 必須連到同一個 Wi‑Fi。若 VLC 無畫面，可啟用 VLC 的 RTP over RTSP（TCP）並將 Network caching 設為約 1000 ms。

## 六、目前已知問題

1. 模型曾將大範圍背景誤判為 `paper`。
2. 信心閾值與框大小過濾會影響漏檢；目前 V3 已暫時放寬為 0.50 / 70% 供測試。
3. 若仍有錯誤分類，較可能是模型本身泛化能力不足，而非類別順序或 SD 檔案錯誤。
4. 攝影機影像方向曾嘗試 90° 旋轉，造成畫面異常；目前已恢復 `rotation=0` 原生方向。

## 七、建議後續測試順序

1. 先確認 OLED 顯示 IP，並用 VLC 確認 RTSP 畫面方向與連線。
2. 逐一使用紙張、塑膠、金屬、垃圾物件，在固定距離與單色背景測試。
3. 由序列埠記錄 `detected: <class> score=<score>`，區分漏檢與誤分類。
4. 若有框但類別錯誤，應重新檢查/訓練模型；若完全沒有框，再調整程式閾值與框過濾。
5. 未取得分壓電阻或電平轉換器前，不要將 HC-SR04 Echo 直接接到 8735 GPIO。

## 八、重要檔案

- V3 程式：`project/00_test/V3_yolov7_2/V3_yolov7_2.ino`
- V3 模型：`project/00_test/V3_yolov7_2/yolov7_tiny.nb`
- 腳位表：`腳位表.png`
- 硬體測試紀錄：`HARDWARE_TEST_LOG.md`
