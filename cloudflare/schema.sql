CREATE TABLE IF NOT EXISTS sensor_readings (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  device_id TEXT NOT NULL,
  recorded_at TEXT NOT NULL,
  temp REAL NOT NULL,
  humi REAL NOT NULL,
  light REAL NOT NULL,
  pm25 REAL NOT NULL
);

CREATE INDEX IF NOT EXISTS idx_sensor_readings_device_time
  ON sensor_readings(device_id, recorded_at);
