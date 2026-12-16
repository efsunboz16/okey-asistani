import json

import numpy as np
from PIL import Image

from vision.perception import appassets


def _rows(tmp_path):
    rows = []
    for i in range(30):
        rel = f"test/x/{i}.jpg"
        (tmp_path / rel).parent.mkdir(parents=True, exist_ok=True)
        Image.fromarray(np.full((128, 90, 3), i, np.uint8)).save(tmp_path / rel)
        group = "kuleuven-a" if i % 2 else "svg-okeytasi"
        label = (
            {"sayi": "sahte", "renk": None, "yon": "dik"}
            if i == 3
            else {"sayi": str(i % 13 + 1), "renk": "mavi", "yon": None}
        )
        rows.append(
            {"path": rel, "split": "test", "set": group, "real": i % 2 == 1, "label": label}
        )
    rows.append(
        {"path": "train/a.jpg", "split": "train", "set": "x", "real": False, "label": label}
    )
    return rows


def test_sample_crops_are_test_only_balanced_and_labelled(tmp_path):
    out = tmp_path / "assets"
    labels = appassets.write_samples(_rows(tmp_path), tmp_path, out, per_set=5)
    assert len(labels) == 10
    data = json.loads((out / "samples" / "labels.json").read_text(encoding="utf-8"))
    assert data == labels
    assert all((out / "samples" / "crops" / name).is_file() for name in labels)
    assert {"sayi", "renk"} <= set(next(iter(labels.values())))
    assert all(v["renk"] == -1 for v in labels.values() if v["sayi"] == 13)  # sahte: renk maskeli


def test_model_meta_carries_classifier_temperatures(tmp_path):
    appassets.write_model_meta(tmp_path, [1.25, 0.9, 1.0])
    data = json.loads((tmp_path / "models" / "classifier.json").read_text(encoding="utf-8"))
    assert data == {"temps": [1.25, 0.9, 1.0], "heads": ["sayi", "renk", "yon"]}
