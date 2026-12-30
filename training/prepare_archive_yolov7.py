from __future__ import annotations

import random
import shutil
from pathlib import Path

import cv2
import numpy as np


ROOT = Path(__file__).resolve().parents[1]
ARCHIVE = Path(r"C:\Users\彭暐翔\OneDrive\Desktop\archive\TrashType_Image_Dataset")
SOURCE = ROOT / "datasets" / "dumpster_yolo"
OUTPUT = ROOT / "datasets" / "dumpster_yolov7_merged"
REVIEW = ROOT / "training" / "dumpster_yolov7" / "review_samples"
SEED = 42

CLASS_MAP = {
    "glass": 0,
    "trash": 1,
    "metal": 2,
    "cardboard": 3,
    "paper": 3,
    "plastic": 4,
}
NAMES = ["glass", "household_waste", "metal", "paper_cardboard", "plastic"]
LABEL_REMAP = None


def box_from_image(image: np.ndarray) -> tuple[float, float, float, float]:
    """Estimate one foreground box for a single-object classification image."""
    h, w = image.shape[:2]
    if min(h, w) < 16:
        return 0.5, 0.5, 1.0, 1.0

    # Work on a small copy: the archive contains 2,527 images and full-resolution
    # GrabCut is unnecessarily slow for these single-object photographs.
    scale = min(1.0, 256.0 / max(h, w))
    small = cv2.resize(image, (max(2, int(w * scale)), max(2, int(h * scale))))
    sh, sw = small.shape[:2]

    # Most archive photos have a nearly uniform tabletop/background. Use the
    # border colour first; this is both faster and tighter than GrabCut for
    # small objects such as food scraps.
    lab = cv2.cvtColor(small, cv2.COLOR_BGR2LAB).astype(np.float32)
    border = np.concatenate(
        [lab[0, :, :], lab[-1, :, :], lab[:, 0, :], lab[:, -1, :]], axis=0
    )
    bg = np.median(border, axis=0)
    distance = np.linalg.norm(lab - bg, axis=2)
    border_distance = np.linalg.norm(border - bg, axis=1)
    threshold = max(12.0, float(np.percentile(border_distance, 95) * 2.0))
    fg_fast = (distance > threshold).astype(np.uint8) * 255
    kernel = np.ones((3, 3), np.uint8)
    fg_fast = cv2.morphologyEx(fg_fast, cv2.MORPH_CLOSE, kernel, iterations=2)
    fg_fast = cv2.morphologyEx(fg_fast, cv2.MORPH_OPEN, kernel)
    contours, _ = cv2.findContours(fg_fast, cv2.RETR_EXTERNAL, cv2.CHAIN_APPROX_SIMPLE)
    if contours:
        contour = max(contours, key=cv2.contourArea)
        x, y, bw, bh = cv2.boundingRect(contour)
        fast_area = (bw * bh) / float(sw * sh)
        if 0.01 <= fast_area <= 0.55:
            x, y, bw, bh = [v / scale for v in (x, y, bw, bh)]
            pad = max(2, int(0.02 * max(w, h)))
            x = max(0, x - pad)
            y = max(0, y - pad)
            bw = min(w - x, bw + 2 * pad)
            bh = min(h - y, bh + 2 * pad)
            return (x + bw / 2) / w, (y + bh / 2) / h, bw / w, bh / h

    mask = np.zeros((sh, sw), np.uint8)
    rect = (max(1, int(sw * 0.20)), max(1, int(sh * 0.20)),
            max(2, int(sw * 0.60)), max(2, int(sh * 0.60)))
    bgd = np.zeros((1, 65), np.float64)
    fgd = np.zeros((1, 65), np.float64)
    try:
        cv2.grabCut(small, mask, rect, bgd, fgd, 1, cv2.GC_INIT_WITH_RECT)
        fg = np.where((mask == cv2.GC_FGD) | (mask == cv2.GC_PR_FGD), 255, 0).astype(np.uint8)
        kernel = np.ones((5, 5), np.uint8)
        fg = cv2.morphologyEx(fg, cv2.MORPH_CLOSE, kernel)
        fg = cv2.morphologyEx(fg, cv2.MORPH_OPEN, kernel)
        contours, _ = cv2.findContours(fg, cv2.RETR_EXTERNAL, cv2.CHAIN_APPROX_SIMPLE)
        if contours:
            contour = max(contours, key=cv2.contourArea)
            x, y, bw, bh = cv2.boundingRect(contour)
            area = (bw * bh) / float(w * h)
            if area >= 0.01:
                x, y, bw, bh = [v / scale for v in (x, y, bw, bh)]
                pad = max(2, int(0.02 * max(w, h)))
                x = max(0, x - pad)
                y = max(0, y - pad)
                bw = min(w - x, bw + 2 * pad)
                bh = min(h - y, bh + 2 * pad)
                return (x + bw / 2) / w, (y + bh / 2) / h, bw / w, bh / h
    except cv2.error:
        pass
    return 0.5, 0.5, 1.0, 1.0


def copy_pair(image: Path, label: Path, split: str, prefix: str, out_index: int) -> None:
    out_img = OUTPUT / "images" / split / f"{prefix}_{out_index:06d}{image.suffix.lower()}"
    out_lbl = OUTPUT / "labels" / split / f"{prefix}_{out_index:06d}.txt"
    shutil.copy2(image, out_img)
    if LABEL_REMAP is None:
        shutil.copy2(label, out_lbl)
    else:
        converted = []
        for line in label.read_text(encoding="utf-8").splitlines():
            fields = line.split()
            if not fields:
                continue
            old_id = int(fields[0])
            new_id = LABEL_REMAP.get(old_id, -1)
            if new_id >= 0:
                converted.append(" ".join([str(new_id), *fields[1:]]))
        out_lbl.write_text("\n".join(converted) + ("\n" if converted else ""), encoding="ascii")


def main() -> None:
    if not ARCHIVE.exists():
        raise FileNotFoundError(ARCHIVE)
    if OUTPUT.exists():
        shutil.rmtree(OUTPUT)
    for split in ("train", "val"):
        (OUTPUT / "images" / split).mkdir(parents=True)
        (OUTPUT / "labels" / split).mkdir(parents=True)
    REVIEW.mkdir(parents=True, exist_ok=True)

    rng = random.Random(SEED)
    original_count = 0
    archive_count = 0
    boxes = []

    # Preserve the original, manually boxed detection data.
    for split in ("train", "val"):
        image_dir = SOURCE / "images" / split
        label_dir = SOURCE / "labels" / split
        for image in sorted(image_dir.glob("*.jpg")):
            label = label_dir / f"{image.stem}.txt"
            if label.exists():
                copy_pair(image, label, split, f"original_{split}", original_count)
                original_count += 1

    # Convert archive classification images into weak one-object boxes.
    for category in CLASS_MAP:
        files = sorted((ARCHIVE / category).glob("*.jpg"))
        rng.shuffle(files)
        cut = max(1, int(len(files) * 0.8))
        for idx, image in enumerate(files):
            split = "train" if idx < cut else "val"
            out_id = archive_count
            img = cv2.imread(str(image))
            if img is None:
                continue
            cx, cy, bw, bh = box_from_image(img)
            class_id = CLASS_MAP[category]
            out_img = OUTPUT / "images" / split / f"archive_{out_id:06d}.jpg"
            out_lbl = OUTPUT / "labels" / split / f"archive_{out_id:06d}.txt"
            shutil.copy2(image, out_img)
            out_lbl.write_text(f"{class_id} {cx:.6f} {cy:.6f} {bw:.6f} {bh:.6f}\n", encoding="ascii")
            boxes.append((category, cx, cy, bw, bh, str(image)))
            if len(boxes) <= 3 or idx in (0, cut - 1):
                review = img.copy()
                x1 = int((cx - bw / 2) * img.shape[1])
                y1 = int((cy - bh / 2) * img.shape[0])
                x2 = int((cx + bw / 2) * img.shape[1])
                y2 = int((cy + bh / 2) * img.shape[0])
                cv2.rectangle(review, (x1, y1), (x2, y2), (0, 0, 255), 3)
                cv2.imwrite(str(REVIEW / f"{category}_{idx:04d}.jpg"), review)
            archive_count += 1

    (OUTPUT / "data.yaml").write_text(
        "train: " + str((OUTPUT / "images" / "train").as_posix()) + "\n"
        "val: " + str((OUTPUT / "images" / "val").as_posix()) + "\n"
        f"nc: {len(NAMES)}\n"
        f"names: [{', '.join(NAMES)}]\n",
        encoding="utf-8",
    )
    stats = OUTPUT / "conversion_stats.txt"
    stats.write_text(
        f"original_images={original_count}\narchive_images={archive_count}\n"
        f"train_images={len(list((OUTPUT / 'images' / 'train').glob('*.jpg')))}\n"
        f"val_images={len(list((OUTPUT / 'images' / 'val').glob('*.jpg')))}\n"
        "archive_boxes=weak_grabcut_single_object\n",
        encoding="utf-8",
    )
    print(stats.read_text(encoding="utf-8"))


if __name__ == "__main__":
    main()
