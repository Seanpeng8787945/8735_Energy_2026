# Cloudflare 雲端資料層

這個資料夾提供 Cloudflare Worker API 與 D1 schema。部署前需安裝 Wrangler 並登入 Cloudflare。

## 建立 D1

```powershell
npx wrangler d1 create 8735-energy
```

把指令輸出的 `database_id` 填入 `wrangler.jsonc`，再執行：

```powershell
npx wrangler d1 execute 8735-energy --remote --file=./schema.sql
npx wrangler secret put INGEST_TOKEN
npx wrangler deploy
```

## API

- `POST /api/telemetry`：Collector 寫入資料，需要 `Authorization: Bearer <INGEST_TOKEN>`
- `GET /api/latest?device_id=hub8735-01`：目前資料
- `GET /api/history?device_id=hub8735-01&hours=24`：歷史資料
- `GET /api/health`：健康檢查

## 安全

`INGEST_TOKEN` 只能放在 Collector 的環境變數，不可放進前端網站。正式環境請把 `ALLOWED_ORIGIN` 改成實際網站網址。
