from pathlib import Path
import os
import shutil


ROOT = Path(__file__).resolve().parents[1]
DATASET = ROOT / "datasets" / "dumpster_yolo"
OUT = ROOT / "training" / "dumpster_yolov4_tiny"
TEMPLATE = ROOT / "tools" / "darknet" / "cfg" / "yolov4-tiny-custom.cfg"

CLASSES = [
    "glass",
    "household_waste",
    "metal",
    "paper_cardboard",
    "plastic",
]


def image_paths(split: str) -> list[Path]:
    image_dir = DATASET / "images" / split
    return sorted(
        p for p in image_dir.iterdir()
        if p.is_file() and p.suffix.lower() in {".jpg", ".jpeg", ".png"}
    )


def main() -> None:
    OUT.mkdir(parents=True, exist_ok=True)
    (OUT / "backup").mkdir(exist_ok=True)

    for split in ("train", "val"):
        paths = image_paths(split)
        mirror = OUT / f"images_{split}"
        mirror.mkdir(exist_ok=True)
        mirrored_paths = []
        for image in paths:
            mirrored_image = mirror / image.name
            if not mirrored_image.exists():
                os.link(image, mirrored_image)
            label = DATASET / "labels" / split / f"{image.stem}.txt"
            shutil.copy2(label, mirror / label.name)
            mirrored_paths.append(mirrored_image)
        (OUT / f"{split}.txt").write_text(
            "\n".join(str(p.resolve()).replace("\\", "/") for p in mirrored_paths) + "\n",
            encoding="utf-8",
        )

    (OUT / "obj.names").write_text("\n".join(CLASSES) + "\n", encoding="utf-8")
    (OUT / "obj.data").write_text(
        "classes = 5\n"
        f"train = {(OUT / 'train.txt').resolve().as_posix()}\n"
        f"valid = {(OUT / 'val.txt').resolve().as_posix()}\n"
        f"names = {(OUT / 'obj.names').resolve().as_posix()}\n"
        f"backup = {(OUT / 'backup').resolve().as_posix()}\n",
        encoding="utf-8",
    )

    cfg = TEMPLATE.read_text(encoding="utf-8")
    cfg = cfg.replace("batch=64", "batch=4")
    cfg = cfg.replace("subdivisions=1", "subdivisions=16")
    cfg = cfg.replace("width=416", "width=576")
    cfg = cfg.replace("height=416", "height=320")
    cfg = cfg.replace("max_batches = 500200", "max_batches = 10000")
    cfg = cfg.replace("steps=400000,450000", "steps=8000,9000")
    cfg = cfg.replace("filters=255", "filters=30")
    cfg = cfg.replace("classes=80", "classes=5")
    (OUT / "yolov4-tiny-dumpster.cfg").write_text(cfg, encoding="utf-8")

    print(f"train images: {len(image_paths('train'))}")
    print(f"val images:   {len(image_paths('val'))}")
    print(f"output:       {OUT}")


if __name__ == "__main__":
    main()
