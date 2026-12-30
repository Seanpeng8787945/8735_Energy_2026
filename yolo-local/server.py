"""Local-only YOLO vehicle counter.

Receives one in-memory JPEG per camera sample and returns counts only.
The image is never written to disk.
"""

from io import BytesIO
import os
from pathlib import Path

from fastapi import FastAPI, File, UploadFile
from fastapi.middleware.cors import CORSMiddleware
from PIL import Image

# Keep Ultralytics configuration in this project folder rather than a protected
# user profile path. This directory contains settings only, never camera frames.
os.environ.setdefault("YOLO_CONFIG_DIR", str(Path(__file__).resolve().parent / ".config"))

from ultralytics import YOLO

app = FastAPI(title="Local YOLO vehicle counter")
app.add_middleware(
    CORSMiddleware,
    allow_origins=["https://8735-energy-dashboard.seanpeng0109.workers.dev", "http://127.0.0.1:8787"],
    allow_methods=["POST"],
    allow_headers=["*"],
)

MODEL = YOLO(os.getenv("YOLO_MODEL", "yolo11n.pt"))
VEHICLE_CLASSES = {"car", "truck", "bus"}
CONFIDENCE = float(os.getenv("YOLO_CONFIDENCE", "0.35"))


@app.get("/health")
def health():
    return {"ok": True, "service": "local-yolo-vehicle-counter"}


@app.post("/detect")
async def detect(image: UploadFile = File(...)):
    # Read only into memory; do not save the upload or inference result.
    image_bytes = await image.read()
    frame = Image.open(BytesIO(image_bytes)).convert("RGB")
    results = MODEL.predict(frame, conf=CONFIDENCE, verbose=False)
    counts = {name: 0 for name in sorted(VEHICLE_CLASSES)}
    for result in results:
        for cls_id in result.boxes.cls.tolist():
            name = result.names[int(cls_id)]
            if name in counts:
                counts[name] += 1
    return {"counts": counts}
