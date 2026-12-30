# 本機 YOLO 車輛統計服務

在專案根目錄執行：

```powershell
python -m venv .venv-yolo
.\.venv-yolo\Scripts\python.exe -m pip install -r yolo-local\requirements.txt
.\.venv-yolo\Scripts\python.exe -m uvicorn yolo-local.server:app --host 127.0.0.1 --port 8788
```

第一次啟動會下載 `yolo11n.pt` 模型。儀表板每 10 秒從三個影像播放器各取一張畫面，送到 `http://127.0.0.1:8788/detect`，只顯示 `car`、`truck`、`bus` 數量。服務只在記憶體處理影像，不寫入檔案。
