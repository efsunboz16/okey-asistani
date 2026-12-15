import numpy as np
import pytest
from PIL import Image

from vision.importers import yolo
from vision.schema import TileLabel


@pytest.mark.parametrize(
    "text",
    [
        "nc: 3\nnames: ['red 5', \"blue-7\", hand]\n",
        "names:\n  - red 5\n  - 'blue-7'\n  - hand\ntrain: x\n",
        "names:\n  0: red 5\n  1: blue-7\n  2: hand\n",
    ],
)
def test_read_names_variants(text):
    assert yolo.read_names(text) == ["red 5", "blue-7", "hand"]


def test_class_map_uses_overrides_and_joker_policy():
    m = yolo.class_map(
        ["red 5", "joker", "r5", "weird"], {"r5": "kirmizi-05", "weird": "skip"}, joker="sahte"
    )
    assert m["red 5"] == ("tas", TileLabel("5", "kirmizi"))
    assert m["joker"] == ("tas", TileLabel("sahte"))
    assert m["r5"] == ("tas", TileLabel("5", "kirmizi"))
    assert m["weird"] is None


def test_class_map_rejects_unknown_names():
    with pytest.raises(SystemExit, match="eşlenemeyen"):
        yolo.class_map(["red 5", "r5"], {}, joker="tas")


def test_rummikub_joker_kept_as_unlabelled_tile():
    assert yolo.class_map(["joker"], {}, joker="tas")["joker"] == ("tas", None)


def test_import_folder(tmp_path):
    root = tmp_path / "data"
    ds = root / "raw" / "roboflow" / "set1"
    (ds / "train" / "images").mkdir(parents=True)
    (ds / "train" / "labels").mkdir(parents=True)
    (ds / "data.yaml").write_text("names: ['red 5', 'hand', 'junk']\n", encoding="utf-8")
    Image.fromarray(np.zeros((50, 100, 3), np.uint8)).save(ds / "train" / "images" / "a.jpg")
    (ds / "train" / "labels" / "a.txt").write_text(
        "0 0.5 0.5 0.2 0.4\n1 0.1 0.1 0.1 0.1\n2 0.3 0.3 0.1 0.1\n", encoding="utf-8"
    )
    recs = yolo.import_folder(
        ds, root, source="rf-test", set_name="set1", overrides={"junk": "skip"}
    )
    assert len(recs) == 1
    r = recs[0]
    assert (
        r.image == "raw/roboflow/set1/train/images/a.jpg" and r.real and r.lighting == "bilinmiyor"
    )
    assert [(b.cls, b.label) for b in r.boxes] == [("tas", TileLabel("5", "kirmizi")), ("el", None)]
    assert r.boxes[0].bbox == pytest.approx((40, 15, 20, 20))
