import json

import numpy as np
import pytest
from PIL import Image

from vision import crops, dataset, stats
from vision.dataset import Box, Record
from vision.schema import TileLabel
from vision.synth import generate, procfaces


@pytest.fixture(scope="module")
def face_root(tmp_path_factory):
    root = tmp_path_factory.mktemp("faces")
    for seed in (0, 1):
        procfaces.render_set(procfaces.random_style(seed), root / f"proc-{seed:02d}")
    return root


def test_generate_writes_images_and_manifest(face_root, tmp_path):
    recs = generate.generate(face_root, tmp_path, scenes=2, size=(320, 240), seed=1, workers=1)
    assert len(recs) == 4 and {r.set for r in recs} == {"proc-00", "proc-01"}
    assert all((tmp_path / r.image).is_file() and not r.real and r.source == "synth" for r in recs)
    assert dataset.read_jsonl(tmp_path / "manifests" / "synth.jsonl") == recs


def _write_img(root, rel, w=200, h=100):
    p = root / rel
    p.parent.mkdir(parents=True, exist_ok=True)
    Image.fromarray(np.full((h, w, 3), 200, np.uint8)).save(p)


def _records(root):
    _write_img(root, "raw/a.jpg")
    _write_img(root, "raw/b.jpg")
    t = TileLabel("4", "sari", "dik")
    return [
        Record(
            "raw/a.jpg",
            200,
            100,
            "src",
            "setA",
            "gun_isigi",
            True,
            [
                Box("tas", (10, 10, 30, 40), t),
                Box("tas", (50, 10, 30, 40), t, visible=0.5),  # çok örtülü: kırpılmaz
                Box("tas", (90, 10, 30, 40), None),  # etiketsiz: kırpılmaz
                Box("el", (150, 0, 50, 100)),
            ],
        ),
        Record(
            "raw/b.jpg", 200, 100, "src", "setB", "los", False, [Box("tas", (10, 10, 30, 40), t)]
        ),
    ]


def test_export_crops_skips_occluded_and_unlabelled(tmp_path):
    recs = _records(tmp_path)
    rows = crops.export_crops(recs, tmp_path, tmp_path / "out", dataset.Holdout(lightings={"los"}))
    assert len(rows) == 2
    assert [r["split"] for r in rows][1] == "test"
    assert rows[0]["label"] == {"sayi": "4", "renk": "sari", "yon": "dik"}
    img = Image.open(tmp_path / "out" / rows[0]["path"])
    assert img.height == crops.CROP_HEIGHT


def test_export_yolo_writes_labels_per_split(tmp_path):
    recs = _records(tmp_path)
    crops.export_yolo(
        recs, tmp_path, tmp_path / "yolo", dataset.Holdout(sets={"setB"}), max_side=100
    )
    test_labels = list((tmp_path / "yolo" / "test" / "labels").glob("*.txt"))
    assert len(test_labels) == 1
    other = list((tmp_path / "yolo").glob("*/labels/*.txt"))
    lines = [p for p in other if "test" not in p.parts][0].read_text().splitlines()
    assert len(lines) == 4 and lines[-1].startswith("1 ")
    img = Image.open(next((tmp_path / "yolo").glob("*/images/*.jpg")))
    assert max(img.size) == 100
    assert json.loads((tmp_path / "yolo" / "data.json").read_text())["names"] == ["tas", "el"]


def _row(sayi, renk, yon, real, split="train", set_="s", lighting="gun_isigi"):
    return {
        "label": {"sayi": sayi, "renk": renk, "yon": yon},
        "real": real,
        "split": split,
        "set": set_,
        "lighting": lighting,
        "source": "x",
    }


def test_stats_counts_per_head_and_realness():
    rows = [
        _row("5", "mavi", "dik", True),
        _row("5", "mavi", None, False),
        _row("sahte", "siyah", "ters", True),
    ]
    s = stats.crop_stats(rows)
    assert s["total"] == 3 and s["real"] == 2
    assert s["heads"]["sayi"]["5"] == {"real": 1, "synth": 1}
    assert s["heads"]["renk"]["siyah"] == {"real": 0, "synth": 0}  # sahtenin rengi maskeli
    assert s["heads"]["yon"]["ters"] == {"real": 1, "synth": 0}


def test_acceptance_reports_each_criterion():
    rows = [_row("5", "mavi", "dik", True, split="test", set_="H", lighting="los")] * 3
    rows += [_row("5", "mavi", "dik", False, set_="A")]
    checks = stats.acceptance(
        rows, dataset.Holdout(sets={"H"}, lightings={"los"}), min_total=4, min_real=3
    )
    by = {c["kriter"]: c for c in checks}
    assert by["toplam kırpıntı"]["ok"]
    assert not by["sınıf başına gerçek örnek"]["ok"]  # 1–4, 6–13, sahte vb. eksik
    assert "sayi:1" in by["sınıf başına gerçek örnek"]["eksik"]
    assert by["ayrılmış set"]["ok"] and by["ayrılmış ışık"]["ok"]


def test_crops_apply_exif_orientation(tmp_path):
    # ham piksel 100×50, EXIF 6 (90° saat yönü): kayıt döndürülmüş 50×100 geometride
    raw = np.zeros((50, 100, 3), np.uint8)
    raw[:, :10] = 255  # ham görüntünün sol şeridi -> döndürülünce üst şerit
    p = tmp_path / "raw" / "e.jpg"
    p.parent.mkdir(parents=True)
    exif = Image.Exif()
    exif[274] = 6
    Image.fromarray(raw).save(p, exif=exif, quality=100)
    rec = Record(
        "raw/e.jpg",
        50,
        100,
        "s",
        "s",
        "x",
        True,
        [Box("tas", (0, 0, 50, 10), TileLabel("1", "mavi"))],
    )
    rows = crops.export_crops([rec], tmp_path, tmp_path / "out", dataset.Holdout())
    c = np.asarray(Image.open(tmp_path / "out" / rows[0]["path"]).convert("L"))
    assert c.mean() > 150  # kutu döndürülmüş görüntünün beyaz üst şeridine düşer


def test_landscape_boxes_are_rotated_to_portrait(tmp_path):
    _write_img(tmp_path, "raw/w.jpg")
    rec = Record(
        "raw/w.jpg",
        200,
        100,
        "s",
        "s",
        "x",
        True,
        [Box("tas", (10, 10, 80, 40), TileLabel("2", "mavi", "dik"))],
    )
    rows = crops.export_crops([rec], tmp_path, tmp_path / "out", dataset.Holdout())
    img = Image.open(tmp_path / "out" / rows[0]["path"])
    assert img.height == crops.CROP_HEIGHT and img.width < img.height
    assert rows[0]["rotated90"] is True
    assert rows[0]["label"]["yon"] is None  # 90° dönüşte dik/ters bilgisi geçersizleşir


def test_cut_pads_and_rotates_landscape():
    img = Image.fromarray(np.zeros((100, 200, 3), np.uint8))
    c, rotated = crops.cut(img, (10, 10, 50, 20))
    assert rotated and c.size == pytest.approx((20 * 1.16, 50 * 1.16), abs=1)
    c, rotated = crops.cut(img, (10, 10, 20, 30))
    assert not rotated and c.size == pytest.approx((20 * 1.16, 30 * 1.16), abs=1)
