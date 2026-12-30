from pathlib import Path
import shutil

ROOT = Path(__file__).resolve().parents[1]
src = ROOT / "datasets" / "dumpster_yolov7_merged_teacher"
dst = ROOT / "datasets" / "dumpster_yolov7_merged_teacher_hw1p1"
MAX_DUPLICATES = 55
for split in ("train", "val"):
    (dst / "images" / split).mkdir(parents=True, exist_ok=True)
    (dst / "labels" / split).mkdir(parents=True, exist_ok=True)
    for p in (src / "images" / split).glob("*"):
        try:
            shutil.copy2(p, dst / "images" / split / p.name)
        except PermissionError:
            pass
    for p in (src / "labels" / split).glob("*"):
        if p.suffix == ".txt":
            try:
                shutil.copy2(p, dst / "labels" / split / p.name)
            except PermissionError:
                pass

duplicated = 0
for label in (src / "labels" / "train").glob("archive_*.txt"):
    if duplicated >= MAX_DUPLICATES:
        break
    text = label.read_text(encoding="utf-8")
    if not (text.startswith("1 ") or "\n1 " in text):
        continue
    image = src / "images" / "train" / f"{label.stem}.jpg"
    if not image.exists():
        continue
    stem = f"{label.stem}_hwdup"
    shutil.copy2(image, dst / "images" / "train" / f"{stem}.jpg")
    shutil.copy2(label, dst / "labels" / "train" / f"{stem}.txt")
    duplicated += 1

yaml = (
    f"train: {(dst / 'images' / 'train').as_posix()}\n"
    f"val: {(dst / 'images' / 'val').as_posix()}\n"
    "nc: 5\n"
    "names: [glass, household_waste, metal, paper_cardboard, plastic]\n"
)
(dst / "data.yaml").write_text(yaml, encoding="utf-8")
print(f"duplicated={duplicated}")
