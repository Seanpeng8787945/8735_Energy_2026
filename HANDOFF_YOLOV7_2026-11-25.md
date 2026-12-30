# YOLOv7-tiny 五類垃圾辨識專案交接報告

**報告日期：** 2026-11-25  
**專案目標：** 將五類垃圾辨識模型部署至 HUB-8735 Ultra，後續整合攝影機、OLED、Wi-Fi 與回收箱控制流程。  
**目前階段：** 模型已完成初步訓練與格式轉換；尚未燒錄韌體，尚未完成 HUB-8735 Ultra 實機推論驗證。

## 1. 專案目前結論

目前已完成一個可供 AmebaPro2／HUB-8735 Ultra 後續測試的 YOLOv7-tiny 五類模型流程。模型已完成訓練，並已輸出一般 PyTorch、TorchScript、ONNX，以及 8735 使用方向的 ONNX 與 NBG `.nb` 模型。

目前最重要的未完成事項是：

1. 使用 HUB-8735 Ultra 的測試程式確認 SD 卡能正常掛載。
2. 確認裝置能讀取 `sd:/NN_MDL/yolov7_tiny.nb`。
3. 在 8735 Ultra 實機執行模型初始化與攝影機推論。
4. 量測實機速度、記憶體使用量與辨識效果。
5. 依使用者之後提供的需求，再撰寫 OLED、Wi-Fi、IP 顯示與垃圾回收箱控制程式。

## 2. 資料集整理結果

本次使用兩部分資料：

- 原始 Dumpster 偵測資料：941 張。
- 使用者提供的 `archive` 分類資料：2,527 張。
- 合併後總數：3,468 張。

資料切分結果：

| 分割 | 數量 |
|---|---:|
| train | 2,772 |
| val | 696 |
| 合計 | 3,468 |

目前模型使用五個類別，類別編號必須維持以下對應，不可任意調換：

```text
0 glass
1 household_waste
2 metal
3 paper_cardboard
4 plastic
```

後續建立資料設定檔、模型設定檔或程式顯示分類名稱時，都要沿用這個順序。

## 3. YOLOv7-tiny 訓練設定

模型採用 YOLOv7-tiny，訓練輸入尺寸為 416×416，主要訓練設定如下：

```text
模型：YOLOv7-tiny
輸入尺寸：416×416
batch：8
epochs：50
GPU：RTX 3050 Laptop GPU
類別數：5
```

訓練輸出目錄：

```text
D:\智慧節能專案資料夾\115智慧節能\training\runs\dumpster_yolov7_tiny_merged_416
```

這次訓練屬於第一版基準模型，目的是先完成完整流程並取得可部署模型，不代表已達到最終產品辨識效果。

## 4. 驗證結果與品質評估

目前 validation 結果：

```text
mAP@0.5：       0.361
mAP@0.5:0.95：  0.253
```

類別表現方面：

- `paper_cardboard` 表現最好，mAP@0.5 約 0.543。
- `household_waste` 表現較弱，mAP@0.5 約 0.0713。
- 其餘類別仍需透過每類 precision、recall、混淆情況與實拍照片進一步判斷。

目前結果可以用來進行部署流程與實機相容性測試，但若要作為正式回收分類系統，建議後續補充更多實際場景資料，尤其是 `household_waste`，並重新訓練或微調。

## 5. 已產生的模型檔案

主要輸出目錄：

```text
D:\智慧節能專案資料夾\115智慧節能\training\exports\yolov7_tiny_merged_416
```

目前已產生：

```text
best.pt
best_reparam_5class.pt
best.onnx
best_reparam_5class_8735.onnx
best.torchscript.pt
```

用途概略如下：

| 檔案 | 用途 |
|---|---|
| `best.pt` | YOLOv7／PyTorch 原始最佳權重，保留一般訓練與研究用途 |
| `best_reparam_5class.pt` | YOLOv7-tiny re-parameterized 權重，供後續匯出與部署流程使用 |
| `best.onnx` | 一般 ONNX 推論或跨平台測試 |
| `best_reparam_5class_8735.onnx` | 針對 8735 輸出頭調整後的 ONNX 模型 |
| `best.torchscript.pt` | TorchScript 推論測試用途 |

目前不可直接把 `.pt` 檔案當成 HUB-8735 Ultra 的模型使用。8735 需要符合 AmebaPro2／NBG 路線的模型格式與初始化方式。

## 6. 已建立的部署相關檔案

在下列目錄已建立部署輔助檔案：

```text
D:\智慧節能專案資料夾\115智慧節能\training\exports\yolov7_tiny_merged_416
```

包含：

```text
yolov7-tiny-deploy-5class.yaml
reparam_yolov7_tiny_5class.py
export_8735_yolov7_onnx.py
```

用途：

- `yolov7-tiny-deploy-5class.yaml`：五類模型部署設定。
- `reparam_yolov7_tiny_5class.py`：將 YOLOv7-tiny 結構整理成部署用 re-parameterized 形式。
- `export_8735_yolov7_onnx.py`：輸出 8735 使用方向的 ONNX 模型。

## 7. 8735 專用 ONNX 檢查結果

`best_reparam_5class_8735.onnx` 已通過 ONNX Runtime 基本檢查，三個輸出頭為：

```text
head_52：1×30×52×52
head_26：1×30×26×26
head_13：1×30×13×13
```

五類 YOLOv7-tiny 每個 anchor 的輸出通道數為：

```text
5 個框與物件信心值 + 5 個類別分數 = 10
3 個 anchors × 10 = 30 channels
```

因此目前輸出通道數與五類模型設定一致。這只代表 ONNX 結構與輸出形狀合理，還不等於已完成 8735 Ultra 實機推論驗證。

## 8. `.nb` 模型狀態

目前使用者取得的 NBG 模型檔案：

```text
C:\Users\彭暐翔\OneDrive\Desktop\network_binary_5class.nb
```

檔案資訊：

```text
大小：4,461,504 bytes（約 4.25 MB）
SHA256：7C3357E0C0C09B072AA71601E23D7AFEB90A1760E390F50BB9FFFB3AF8C4479B
```

檔案內容檢查到：

```text
VPMN
yolov7-tiny_uint8_NCHW
uid_5_out_0
uid_4_out_0
uid_3_out_0
```

並觀察到 30 通道相關資訊，符合五類 YOLOv7-tiny 模型的輸出配置。因此目前判斷它很可能是五類、UINT8、NCHW 格式的 YOLOv7-tiny NBG 模型。

但目前仍缺少以下實機確認：

- AmebaPro2 SDK 是否能成功初始化此 `.nb`。
- SD 卡檔案系統是否能被 8735 讀取。
- NBG 模型是否能正常配置輸入與輸出 tensor。
- 攝影機影像送入模型後是否能得到有效框與類別。

## 9. SD 卡目前狀態

使用者找到一張 1 GB、尚未使用過的 SD 卡，Windows 已辨識為：

```text
磁碟代號：F:
檔案系統：FAT32
```

模型已複製到以下位置：

```text
F:\NN_MDL\yolov7_tiny.nb
```

檔案大小與原始 `.nb` 相同：

```text
4,461,504 bytes
```

使用者目前已將 SD 卡插入 HUB-8735 Ultra，但尚未透過測試程式確認：

1. SD 卡是否成功掛載。
2. `NN_MDL` 目錄是否可讀取。
3. `yolov7_tiny.nb` 是否可開啟。
4. 自訂模型是否可完成初始化。

## 10. 為什麼目前需要 SD 卡

先前曾討論過不使用 SD 卡的方式，需明確區分：

- AmebaPro2 SDK 的官方內建模型可以不使用 SD 卡。
- 客製化 `CUSTOMIZED_YOLOV7TINY` 模式目前穩定的 SDK 路線會讀取：

```text
sd:/NN_MDL/yolov7_tiny.nb
```

因此，本專案目前採用 SD 卡提供客製化五類模型。無 SD 卡的韌體內嵌方式目前尚未完成，不能把「官方模型免 SD 卡」直接推論成「客製模型也免 SD 卡」。

## 11. HUB-8735 Ultra 與開發環境狀態

Windows 已辨識到裝置：

```text
USB-SERIAL CH340
COM5
```

Arduino 核心：

```text
ideasHatch:AmebaPro2 4.0.15-Release
```

使用的 FQBN：

```text
ideasHatch:AmebaPro2:Ameba_HUB-8735_ultra
```

目前原則：

- 尚未燒錄新的模型測試韌體。
- 尚未覆蓋官方 `yolov7_tiny.nb`。
- 尚未上傳或燒錄自訂模型。
- 後續應先只編譯，確認無誤後再由使用者明確決定是否燒錄。

## 12. 尚未開始的配套程式

使用者已要求模型完成後，先不要直接撰寫最終配套程式，等使用者提出明確需求後再做。因此以下功能目前尚未完成：

- OLED 顯示 Wi-Fi 連線中狀態。
- OLED 顯示取得的 Wi-Fi IP。
- 攝影機畫面與物件框顯示。
- 顯示偵測到的垃圾類別與信心值。
- 寶特瓶／塑膠類的特別處理邏輯。
- 回收箱馬達、閘門或分類機構控制。
- 網頁或網路端監控。
- 完整錯誤處理、模型載入失敗提示與恢復流程。

這些功能應在模型能於 8735 Ultra 實機成功初始化與推論後，再依實際硬體接線與需求拆分實作。

## 13. 建議的下一步順序

### 第一步：建立只檢查 SD 卡與模型的測試程式

測試程式只做以下工作，不加入 OLED、Wi-Fi 或回收箱控制：

1. 初始化 SD 卡。
2. 檢查 `sd:/NN_MDL/yolov7_tiny.nb` 是否存在。
3. 印出檔案大小。
4. 使用 `CUSTOMIZED_YOLOV7TINY` 嘗試初始化模型。
5. 將成功或失敗原因輸出到 Serial Monitor。

### 第二步：只編譯，不燒錄

先用 Arduino CLI 或 Arduino IDE 編譯，確認：

- AmebaPro2 核心可找到。
- FQBN 設定正確。
- SD 與模型 API 名稱正確。
- 沒有因 SDK 版本造成 API 不相容。

### 第三步：確認後再燒錄

只有在使用者明確同意後才燒錄。燒錄後先以 Serial Monitor 確認 SD 掛載與模型初始化，不直接進入複雜的完整系統。

### 第四步：進行實機推論驗證

使用透明寶特瓶、不同背景、不同距離、不同光線的實物進行測試，記錄：

- 是否成功辨識。
- 預測類別是否正確。
- confidence 是否穩定。
- 每張影像／每幀推論耗時。
- 是否會當機、重啟或記憶體不足。

### 第五步：再整合使用者指定功能

待使用者提供完整需求後，再加入 OLED、Wi-Fi、IP、畫面顯示與回收控制，並保留模型初始化失敗與 SD 卡讀取失敗的錯誤提示。

## 14. 目前風險與注意事項

- `household_waste` 驗證表現偏弱，不能只用目前 mAP 判斷已可正式分類。
- ONNX 通過檢查不代表 NBG 一定能在 8735 實機執行。
- `.nb` 的檔名、路徑、大小寫與資料夾位置必須符合 SDK 預期。
- 目前客製模型依賴 SD 卡，不能先假設可以直接放在內部儲存或程式中。
- 1 GB SD 卡容量足夠放置約 4.25 MB 的 `.nb` 模型，但仍需確認卡片格式與裝置相容性。
- 不應先刪除或覆蓋任何官方模型，應保留可恢復的原始檔案。
- 模型可以載入不代表辨識效果達到專題最終要求，仍要做實物測試與資料品質改善。

## 15. 交接時的目前狀態摘要

```text
[已完成] 3,468 張資料集合併與五類標籤整理
[已完成] YOLOv7-tiny 416×416、batch 8、50 epochs 初步訓練
[已完成] 初步 validation 與 mAP 評估
[已完成] PyTorch、TorchScript、ONNX 模型輸出
[已完成] 8735 方向 ONNX 輸出與輸出頭檢查
[已完成] 五類 UINT8/NCHW NBG 模型檔案初步檢查
[已完成] SD 卡 FAT32 與 NN_MDL/yolov7_tiny.nb 檔案準備
[未完成] 8735 Ultra SD 掛載與客製模型初始化驗證
[未完成] 8735 Ultra 實機攝影機推論
[未完成] 實機速度與準確率測試
[未開始] OLED、Wi-Fi、IP 與回收箱配套程式
[未執行] 新模型燒錄與正式部署
```

**交接結論：** 模型訓練與部署檔準備已完成第一階段，現在應從「只檢查 SD 卡與客製 `.nb` 模型能否在 HUB-8735 Ultra 初始化」開始。確認成功後，再依使用者需求撰寫完整系統程式；在此之前不應直接宣稱模型已完成 8735 Ultra 部署，也不應直接燒錄正式版本。
