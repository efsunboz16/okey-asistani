import json

import numpy as np
from PIL import Image

from vision.importers import kuleuven
from vision.schema import TileLabel


def _region(x, y, w, h, number, color):
    return {
        "shape_attributes": {"name": "rect", "x": x, "y": y, "width": w, "height": h},
        "region_attributes": {"number": number, "color": color},
    }


def _setup(tmp_path):
    root = tmp_path / "data"
    src = root / "raw" / "kuleuven"
    (src / "images").mkdir(parents=True)
    exif = Image.Exif()
    exif[274] = 6
    Image.fromarray(np.zeros((30, 60, 3), np.uint8)).save(
        src / "images" / "20220716_1.jpg", exif=exif
    )
    Image.fromarray(np.zeros((40, 50, 3), np.uint8)).save(src / "images" / "BL3_1.JPG")
    size_a = (src / "images" / "20220716_1.jpg").stat().st_size
    via = {
        "k1": {
            "filename": "20220716_1.jpg",
            "size": size_a,
            "regions": [
                _region(1, 2, 10, 8, "8", "Orange"),
                _region(5, 5, 10, 8, "J", "Black"),
            ],
            "file_attributes": {},
        },
        "k2": {"filename": "20220716_1.jpg", "size": 1, "regions": [], "file_attributes": {}},
        "k3": {"filename": "BL3_1.JPG", "size": 2, "regions": [_region(0, 0, 9, 9, "13", "Blue")]},
        "k4": {"filename": "missing.jpg", "size": 3, "regions": [_region(0, 0, 9, 9, "1", "Red")]},
    }
    (src / "rummikub.json").write_text(json.dumps(via), encoding="utf-8")
    return root, src


def test_import_maps_labels_sets_and_exif_size(tmp_path):
    root, src = _setup(tmp_path)
    recs, missing = kuleuven.import_dataset(src, root)
    assert missing == ["missing.jpg"]
    by = {r.image: r for r in recs}
    a = by["raw/kuleuven/images/20220716_1.jpg"]
    assert (a.width, a.height) == (30, 60)  # EXIF 6: döndürülmüş geometri
    assert a.set == "kuleuven-a" and a.real and a.source == "kuleuven"
    assert [(b.cls, b.label, b.bbox) for b in a.boxes] == [
        ("tas", TileLabel("8", "sari"), (1, 2, 10, 8)),
        ("tas", None, (5, 5, 10, 8)),  # Rummikub jokeri: etiketsiz taş
    ]
    b = by["raw/kuleuven/images/BL3_1.JPG"]
    assert b.set == "kuleuven-b" and b.boxes[0].label == TileLabel("13", "mavi")
