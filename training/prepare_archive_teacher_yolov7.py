from __future__ import annotations

import random
import shutil
from pathlib import Path

import cv2
from ultralytics import YOLO


ROOT = Path(__file__).resolve().parents[1]
ARCHIVE = Path(r"C:\Users\彭暐翔\OneDrive\Desktop\archive\TrashType_Image_Dataset")
SOURCE = ROOT / "datasets" / "dumpster_yolo"
OUTPUT = ROOT / "datasets" / "dumpster_yolov7_merged_teacher"
REVIEW = ROOT / "training" / "dumpster_yolov7" / "teacher_review"
WEIGHTS = ROOT / "training" / "runs" / "dumpster_yolov8n_baseline5" / "weights" / "best.pt"
SEED = 42
CLASS_MAP = {"glass": 0, "trash": 1, "metal": 2, "cardboard": 3, "paper": 3, "plastic": 4}


def main() -> None:
    if OUTPUT.exists():
        shutil.rmtree(OUTPUT)
    for split in ("train", "val"):
        (OUTPUT / "images" / split).mkdir(parents=True)
        (OUTPUT / "labels" / split).mkdir(parents=True)
    if REVIEW.exists():
        shutil.rmtree(REVIEW)
    REVIEW.mkdir(parents=True)

    original_count = 0
    for split in ("train", "val"):
        for image in sorted((SOURCE / "images" / split).glob("*.jpg")):
            label = SOURCE / "labels" / split / f"{image.stem}.txt"
            if label.exists():
                shutil.copy2(image, OUTPUT / "images" / split / image.name)
                shutil.copy2(label, OUTPUT / "labels" / split / label.name)
                original_count += 1

    items = []
    rng = random.Random(SEED)
    for category, class_id in CLASS_MAP.items():
        files = sorted((ARCHIVE / category).glob("*.jpg"))
        rng.shuffle(files)
        cut = max(1, int(len(files) * 0.8))
        for i, image in enumerate(files):
            items.append((image, category, class_id, "train" if i < cut else "val"))

    model = YOLO(str(WEIGHTS))
    matched = 0
    top_box = 0
    fallback = 0
    for idx, item in enumerate(items):
        image, category, class_id, split = item
        result = model.predict(source=str(image), imgsz=320, conf=0.15, iou=0.5,
                               device=0, verbose=False)[0]
        boxes = result.boxes
        candidates = []
        all_candidates = []
        for box in boxes:
            predicted = int(box.cls[0])
            confidence = float(box.conf[0])
            all_candidates.append((confidence, box.xyxy[0].tolist()))
            if predicted == class_id:
                candidates.append((confidence, box.xyxy[0].tolist()))
        if not candidates:
            if all_candidates:
                top_box += 1
                _, xyxy = max(all_candidates, key=lambda x: x[0])
                x1, y1, x2, y2 = xyxy
                img = cv2.imread(str(image))
                h, w = img.shape[:2]
                cx, cy = ((x1 + x2) / 2 / w, (y1 + y2) / 2 / h)
                bw, bh = ((x2 - x1) / w, (y2 - y1) / h)
            else:
                fallback += 1
                # Keep the image usable as a weak label when the teacher misses it.
                h, w = cv2.imread(str(image)).shape[:2]
                cx, cy, bw, bh = 0.5, 0.5, 1.0, 1.0
        else:
            matched += 1
            _, xyxy = max(candidates, key=lambda x: x[0])
            x1, y1, x2, y2 = xyxy
            img = cv2.imread(str(image))
            h, w = img.shape[:2]
            cx, cy = ((x1 + x2) / 2 / w, (y1 + y2) / 2 / h)
            bw, bh = ((x2 - x1) / w, (y2 - y1) / h)
            if idx < 3 or idx % 500 == 0:
                review = img.copy()
                cv2.rectangle(review, (int(x1), int(y1)), (int(x2), int(y2)), (0, 0, 255), 3)
                cv2.imwrite(str(REVIEW / f"{category}_{idx:04d}.jpg"), review)
        out_name = f"archive_{idx:06d}.jpg"
        shutil.copy2(image, OUTPUT / "images" / split / out_name)
        (OUTPUT / "labels" / split / f"archive_{idx:06d}.txt").write_text(
            f"{class_id} {cx:.6f} {cy:.6f} {bw:.6f} {bh:.6f}\n", encoding="ascii"
        )

    (OUTPUT / "data.yaml").write_text(
        f"train: '{(OUTPUT / 'images' / 'train').as_posix()}'\n"
        f"val: '{(OUTPUT / 'images' / 'val').as_posix()}'\n"
        "nc: 5\n"
        "names: [glass, household_waste, metal, paper_cardboard, plastic]\n",
        encoding="utf-8",
    )
    (OUTPUT / "conversion_stats.txt").write_text(
        f"original_images={original_count}\narchive_images={len(items)}\n"
        f"teacher_matched={matched}\nteacher_top_box_class_corrected={top_box}\n"
        f"teacher_fallback_full_image={fallback}\n",
        encoding="utf-8",
    )
    print((OUTPUT / "conversion_stats.txt").read_text(encoding="utf-8"))


if __name__ == "__main__":
    main()
