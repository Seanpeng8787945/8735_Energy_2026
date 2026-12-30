"""Convert the Dumpster Diving COCO annotations to YOLO detection format.

The source dataset has category id 0 (biowaste) but no annotations use it.
Only the five used categories are exported and remapped to contiguous YOLO ids.
"""

from __future__ import annotations

import argparse
import json
import random
import shutil
from pathlib import Path


CATEGORY_MAP = {
    1: (0, "glass"),
    2: (1, "household_waste"),
    3: (2, "metal"),
    4: (3, "paper_cardboard"),
    5: (4, "plastic"),
}


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser()
    parser.add_argument("--source", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--val-ratio", type=float, default=0.2)
    parser.add_argument("--seed", type=int, default=8735)
    return parser.parse_args()


def yolo_bbox(bbox: list[float], width: int, height: int) -> tuple[float, ...]:
    x, y, box_width, box_height = bbox
    center_x = x + box_width / 2
    center_y = y + box_height / 2
    return (
        center_x / width,
        center_y / height,
        box_width / width,
        box_height / height,
    )


def main() -> None:
    args = parse_args()
    source = args.source.resolve()
    output = args.output.resolve()
    annotation_path = source / "train_json.json"
    image_dir = source / "train"

    if not annotation_path.is_file():
        raise FileNotFoundError(annotation_path)
    if not image_dir.is_dir():
        raise FileNotFoundError(image_dir)
    if not 0 < args.val_ratio < 1:
        raise ValueError("--val-ratio must be between 0 and 1")

    dataset = json.loads(annotation_path.read_text(encoding="utf-8"))
    images = {int(item["id"]): item for item in dataset["images"]}
    annotations_by_image: dict[int, list[dict]] = {image_id: [] for image_id in images}

    skipped_categories = 0
    for annotation in dataset["annotations"]:
        category_id = int(annotation["category_id"])
        if category_id not in CATEGORY_MAP:
            skipped_categories += 1
            continue
        annotations_by_image[int(annotation["image_id"])].append(annotation)

    image_ids = sorted(images)
    random.Random(args.seed).shuffle(image_ids)
    val_count = max(1, round(len(image_ids) * args.val_ratio))
    split_ids = {
        "val": set(image_ids[:val_count]),
        "train": set(image_ids[val_count:]),
    }

    for split in ("train", "val"):
        (output / "images" / split).mkdir(parents=True, exist_ok=True)
        (output / "labels" / split).mkdir(parents=True, exist_ok=True)

    copied = 0
    written_labels = 0
    for image_id, image in images.items():
        split = "val" if image_id in split_ids["val"] else "train"
        source_image = image_dir / image["file_name"]
        if not source_image.is_file():
            raise FileNotFoundError(source_image)

        destination_image = output / "images" / split / source_image.name
        shutil.copy2(source_image, destination_image)
        copied += 1

        label_path = output / "labels" / split / f"{source_image.stem}.txt"
        rows: list[str] = []
        for annotation in annotations_by_image[image_id]:
            class_id, _ = CATEGORY_MAP[int(annotation["category_id"])]
            cx, cy, width, height = yolo_bbox(
                [float(value) for value in annotation["bbox"]],
                int(image["width"]),
                int(image["height"]),
            )
            values = " ".join(f"{value:.8f}" for value in (cx, cy, width, height))
            rows.append(f"{class_id} {values}")

        label_path.write_text("\n".join(rows) + ("\n" if rows else ""), encoding="utf-8")
        written_labels += 1

    yaml_text = f"""path: '{output.as_posix()}'
train: images/train
val: images/val

names:
  0: glass
  1: household_waste
  2: metal
  3: paper_cardboard
  4: plastic
"""
    (output / "data.yaml").write_text(yaml_text, encoding="utf-8")

    summary = {
        "images": copied,
        "train_images": len(split_ids["train"]),
        "val_images": len(split_ids["val"]),
        "label_files": written_labels,
        "skipped_annotations": skipped_categories,
        "output": str(output),
    }
    print(json.dumps(summary, ensure_ascii=False, indent=2))


if __name__ == "__main__":
    main()
