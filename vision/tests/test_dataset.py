import numpy as np
import pytest

from vision import dataset
from vision.dataset import Box, Record
from vision.schema import TileLabel


def _rec(image="a.jpg", source="s", set_="set1", lighting="gun", boxes=None, real=True):
    return Record(
        image=image,
        width=200,
        height=100,
        source=source,
        set=set_,
        lighting=lighting,
        real=real,
        boxes=boxes
        if boxes is not None
        else [
            Box("tas", (10, 20, 40, 60), TileLabel("5", "mavi", "dik")),
            Box("el", (100, 0, 100, 100)),
        ],
    )


def test_jsonl_round_trip(tmp_path):
    path = tmp_path / "m.jsonl"
    recs = [_rec(), _rec("b.jpg", boxes=[])]
    dataset.write_jsonl(path, recs)
    assert dataset.read_jsonl(path) == recs


def test_yolo_lines_are_normalised_centre_boxes():
    lines = dataset.yolo_lines(_rec())
    assert lines == [
        "0 0.150000 0.500000 0.200000 0.600000",
        "1 0.750000 0.500000 0.500000 1.000000",
    ]


def test_yolo_parse_inverse():
    rec = _rec()
    boxes = dataset.parse_yolo(dataset.yolo_lines(rec), rec.width, rec.height, ["tas", "el"])
    assert [(b.cls, tuple(round(v, 6) for v in b.bbox)) for b in boxes] == [
        ("tas", (10, 20, 40, 60)),
        ("el", (100, 0, 100, 100)),
    ]


def test_crop_pads_and_clips_to_image():
    img = np.arange(100 * 200 * 3, dtype=np.uint32).reshape(100, 200, 3).astype(np.uint8)
    crop = dataset.crop(img, (0, 10, 40, 50), pad=0.1)
    # sol kenar 0'da kırpılır; sağa 4 px, yukarı/aşağı 5 px pay
    assert crop.shape == (60, 44, 3)


def test_split_holds_out_sets_and_lightings():
    holdout = dataset.Holdout(sets={"setX"}, lightings={"sari_ampul"})
    assert dataset.assign_split(_rec(set_="setX"), holdout) == "test"
    assert dataset.assign_split(_rec(lighting="sari_ampul"), holdout) == "test"
    assert dataset.assign_split(_rec(), holdout) in {"train", "val"}


def test_split_is_deterministic_and_roughly_proportional():
    holdout = dataset.Holdout()
    splits = [
        dataset.assign_split(_rec(f"{i}.jpg"), holdout, val_fraction=0.2) for i in range(2000)
    ]
    assert splits == [dataset.assign_split(_rec(f"{i}.jpg"), holdout, 0.2) for i in range(2000)]
    assert splits.count("val") == pytest.approx(400, abs=60)
