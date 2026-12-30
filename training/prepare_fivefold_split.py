from __future__ import annotations

import random
import shutil
from collections import Counter
from pathlib import Path


SOURCE = Path(r"C:\Users\彭暐翔\OneDrive\Desktop\五倍資料")
ROOT = Path(__file__).resolve().parents[1]
OUTPUT = ROOT / "training" / "datasets" / "trash_v3_5x_split"
SEED = 42


def main() -> None:
    image_dir = SOURCE / "train" / "images"
    label_dir = SOURCE / "train" / "labels"
    images = sorted(p for p in image_dir.iterdir() if p.is_file())
    groups: dict[str, list[Path]] = {}
    for image in images:
        key = image.name.split(".rf.", 1)[0]
        groups.setdefault(key, []).append(image)

    keys = sorted(groups)
    random.Random(SEED).shuffle(keys)
    n = len(keys)
    n_train = int(n * 0.8)
    n_val = int(n * 0.1)
    split_keys = {
        "train": keys[:n_train],
        "val": keys[n_train:n_train + n_val],
        "test": keys[n_train + n_val:],
    }

    if OUTPUT.exists():
        shutil.rmtree(OUTPUT)
    for split in split_keys:
        (OUTPUT / "images" / split).mkdir(parents=True)
        (OUTPUT / "labels" / split).mkdir(parents=True)

    counts = Counter()
    for split, split_group_keys in split_keys.items():
        for key in split_group_keys:
            for image in groups[key]:
                label = label_dir / f"{image.stem}.txt"
                if not label.exists():
                    raise FileNotFoundError(label)
                shutil.copy2(image, OUTPUT / "images" / split / image.name)
                shutil.copy2(label, OUTPUT / "labels" / split / label.name)
                counts[split] += 1

    data_yaml = (
        f"train: {(OUTPUT / 'images' / 'train').as_posix()}\n"
        f"val: {(OUTPUT / 'images' / 'val').as_posix()}\n"
        f"test: {(OUTPUT / 'images' / 'test').as_posix()}\n"
        "nc: 4\n"
        "names: [metal, paper, plastic, trash]\n"
    )
    (OUTPUT / "data.yaml").write_text(data_yaml, encoding="utf-8")
    (OUTPUT / "split_stats.txt").write_text(
        f"source_images={len(images)}\n"
        f"source_groups={len(groups)}\n"
        f"train_images={counts['train']}\n"
        f"val_images={counts['val']}\n"
        f"test_images={counts['test']}\n"
        "group_split=all five Roboflow variants kept in one split\n",
        encoding="utf-8",
    )
    print((OUTPUT / "split_stats.txt").read_text(encoding="utf-8"))


if __name__ == "__main__":
    main()
