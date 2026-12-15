"""Taş/el dedektörü: Ultralytics YOLO11n (AGPL-3.0, ADR 0010).

    python -m vision.perception.detector train [--epochs 120]   # -> data/models/detector.pt
    python -m vision.perception.detector eval                   # test bölmesi ve alt grupları

Veri ``vision.crops --yolo`` çıktısıdır (``data/yolo``). Test alt grupları (ayrılan setler ve
ışık koşulları) ayrı görüntü listeleriyle ayrıca ölçülür.
"""

from __future__ import annotations

import argparse
import json
import shutil
from pathlib import Path

from vision import crops, dataset
from vision.dataset import DATA, Holdout, Record
from vision.perception import ultra
from vision.schema import DETECT_CLASSES

YOLO_ROOT = DATA / "yolo"
MODEL_PATH = DATA / "models" / "detector.pt"
IMGSZ = 640


def data_yaml(root: Path, test: str = "test/images") -> str:
    names = "\n".join(f"  {i}: {n}" for i, n in enumerate(DETECT_CLASSES))
    return (
        f"path: {root.as_posix()}\ntrain: train/images\nval: val/images\ntest: {test}\n"
        f"names:\n{names}\n"
    )


def _stem(rec: Record) -> str:
    return Path(rec.image).with_suffix("").as_posix().replace("/", "_")


def subset_lists(records: list[Record], holdout: Holdout, root: Path) -> dict[str, Path]:
    """Test bölmesindeki görüntüleri ayrılan set / ışık koşuluna göre listelere ayırır."""
    groups: dict[str, list[str]] = {}
    for rec in records:
        if dataset.assign_split(rec, holdout) != "test":
            continue
        key = f"set-{rec.set}" if rec.set in holdout.sets else f"isik-{rec.lighting}"
        groups.setdefault(key, []).append(
            (root / "test" / "images" / f"{_stem(rec)}.jpg").as_posix()
        )
    out = {}
    for key, paths in sorted(groups.items()):
        out[key] = root / f"test-{key}.txt"
        out[key].write_text("\n".join(paths) + "\n", encoding="utf-8")
    (root / "subsets.json").write_text(
        json.dumps({k: len(v) for k, v in groups.items()}), encoding="utf-8"
    )
    return out


def train(epochs: int = 120, batch: int = 32, workers: int = 6) -> Path:
    YOLO = ultra.setup()
    cfg = YOLO_ROOT / "data.yaml"
    cfg.write_text(data_yaml(YOLO_ROOT), encoding="utf-8")
    model = YOLO("yolo11n.pt")
    model.train(
        data=str(cfg),
        epochs=epochs,
        imgsz=IMGSZ,
        batch=batch,
        workers=workers,
        project=str(DATA / "runs"),
        name="detector",
        exist_ok=True,
        seed=0,
        patience=30,
        plots=True,
    )
    best = DATA / "runs" / "detector" / "weights" / "best.pt"
    MODEL_PATH.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy(best, MODEL_PATH)
    return MODEL_PATH


def evaluate(model_path: Path = MODEL_PATH, device: str | None = None) -> dict:
    YOLO = ultra.setup()
    h = json.loads((DATA / "crops" / "holdout.json").read_text(encoding="utf-8"))
    holdout = Holdout(frozenset(h["sets"]), frozenset(h["lightings"]))
    lists = subset_lists(crops.load_manifests(), holdout, YOLO_ROOT)
    model = YOLO(str(model_path))
    report = {}
    for key, test in [("test", "test/images"), *[(k, p.as_posix()) for k, p in lists.items()]]:
        cfg = YOLO_ROOT / f"data-{key}.yaml"
        cfg.write_text(data_yaml(YOLO_ROOT, test), encoding="utf-8")
        m = model.val(
            data=str(cfg), split="test", imgsz=IMGSZ, batch=16, plots=False, verbose=False
        )
        per_class = {
            DETECT_CLASSES[c]: {"map50": float(m.box.ap50[i]), "map50_95": float(m.box.ap[i])}
            for i, c in enumerate(m.box.ap_class_index)
        }
        report[key] = {
            "map50": float(m.box.map50),
            "map50_95": float(m.box.map),
            "precision": float(m.box.mp),
            "recall": float(m.box.mr),
            "sinif": per_class,
        }
    return report


def main(argv: list[str] | None = None) -> None:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawTextHelpFormatter)
    sub = p.add_subparsers(dest="cmd", required=True)
    t = sub.add_parser("train")
    t.add_argument("--epochs", type=int, default=120)
    t.add_argument("--batch", type=int, default=32)
    e = sub.add_parser("eval")
    e.add_argument("--device", help="cpu ya da 0 (varsayılan: Ultralytics seçer)")
    args = p.parse_args(argv)
    if args.cmd == "train":
        print(train(args.epochs, args.batch))
    else:
        report = evaluate(device=args.device)
        (DATA / "models" / "detector-test.json").write_text(
            json.dumps(report, indent=1), encoding="utf-8"
        )
        print(json.dumps(report, indent=1))


if __name__ == "__main__":
    main()
