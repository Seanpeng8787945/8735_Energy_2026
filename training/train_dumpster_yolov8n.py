from pathlib import Path

from ultralytics import YOLO


ROOT = Path(__file__).resolve().parents[1]
DATA = ROOT / "datasets" / "dumpster_yolo" / "data.yaml"
RUNS = ROOT / "training" / "runs"
WEIGHTS = ROOT / "training" / "yolov8n.pt"

model = YOLO(str(WEIGHTS))
model.train(
    data=str(DATA),
    epochs=80,
    imgsz=640,
    batch=4,
    device=0,
    workers=0,
    patience=20,
    project=str(RUNS),
    name="dumpster_yolov8n_baseline",
    exist_ok=False,
)
