"""Build the four-class dataset without modifying the original five-class copy."""
from importlib.util import module_from_spec, spec_from_file_location
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = spec_from_file_location("prepare_archive_yolov7", ROOT / "training" / "prepare_archive_yolov7.py")
base = module_from_spec(spec)
assert spec.loader is not None
spec.loader.exec_module(base)

base.OUTPUT = ROOT / "datasets" / "dumpster_yolov7_4class_v2"
base.REVIEW = ROOT / "training" / "dumpster_yolov7" / "review_samples_4class"
base.CLASS_MAP = {
    "plastic": 0,
    "paper": 1,
    "cardboard": 1,
    "trash": 2,
    "glass": 3,
    "metal": 2,
}
base.NAMES = ["plastic", "paper", "trash", "glass"]
# Original five-class labels: glass=0, household_waste=1, metal=2,
# paper_cardboard=3, plastic=4.
base.LABEL_REMAP = {4: 0, 3: 1, 1: 2, 0: 3, 2: -1}

if __name__ == "__main__":
    base.main()
