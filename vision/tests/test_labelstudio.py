import copy

import pytest

from vision import labelstudio
from vision.dataset import Box, Record
from vision.schema import TileLabel


def _rec(image="raw/x/a.jpg"):
    return Record(
        image,
        400,
        200,
        "rf",
        "set",
        "bilinmiyor",
        True,
        [
            Box("tas", (40, 20, 80, 100), TileLabel("12", "siyah", "ters")),
            Box("tas", (200, 50, 40, 60), TileLabel("sahte", None, None)),
            Box("el", (300, 0, 100, 200)),
        ],
    )


def test_label_config_has_regions_and_per_region_heads():
    xml = labelstudio.label_config()
    assert '<RectangleLabels name="kutu" toName="image">' in xml
    assert '<Label value="tas"' in xml and '<Label value="el"' in xml
    for head, n in (("sayi", 14), ("renk", 4), ("yon", 2)):
        block = xml.split(f'<Choices name="{head}"')[1].split("</Choices>")[0]
        assert 'perRegion="true"' in block and block.count("<Choice ") == n


def test_task_contains_percent_boxes_and_choices():
    task = labelstudio.to_task(_rec(), url_prefix="/data/local-files/?d=")
    assert task["data"]["image"] == "/data/local-files/?d=raw/x/a.jpg"
    result = task["predictions"][0]["result"]
    rect = [r for r in result if r["type"] == "rectanglelabels"]
    assert len(rect) == 3
    assert rect[0]["value"] | {} == {
        "x": 10.0,
        "y": 10.0,
        "width": 20.0,
        "height": 50.0,
        "rotation": 0,
        "rectanglelabels": ["tas"],
    }
    choices = {
        (r["id"], r["from_name"]): r["value"]["choices"] for r in result if r["type"] == "choices"
    }
    rid = rect[0]["id"]
    assert choices[(rid, "sayi")] == ["12"] and choices[(rid, "renk")] == ["siyah"]
    assert choices[(rid, "yon")] == ["ters"]
    assert (rect[1]["id"], "renk") not in choices  # bilinmeyen alan gönderilmez


def _as_export(tasks):
    out = []
    for i, t in enumerate(tasks):
        t = copy.deepcopy(t)
        t["id"] = i
        t["annotations"] = [{"result": t.pop("predictions")[0]["result"], "was_cancelled": False}]
        out.append(t)
    return out


def test_export_round_trip_restores_records():
    recs = [_rec(), _rec("raw/x/b.jpg")]
    back = labelstudio.from_export(_as_export(labelstudio.to_tasks(recs)), recs)
    assert [r.image for r in back] == [r.image for r in recs]
    for a, b in zip(back, recs, strict=True):
        assert [(x.cls, x.label) for x in a.boxes] == [(x.cls, x.label) for x in b.boxes]
        for x, y in zip(a.boxes, b.boxes, strict=True):
            assert x.bbox == pytest.approx(y.bbox, abs=0.01)


def test_human_correction_is_applied():
    recs = [_rec()]
    exp = _as_export(labelstudio.to_tasks(recs))
    res = exp[0]["annotations"][0]["result"]
    rid = res[0]["id"]
    for r in res:
        if r["id"] == rid and r["from_name"] == "sayi":
            r["value"]["choices"] = ["13"]
    exp[0]["annotations"][0]["result"] = [
        r for r in res if not (r["id"] == rid and r["from_name"] == "yon")
    ]
    back = labelstudio.from_export(exp, recs)
    assert back[0].boxes[0].label == TileLabel("13", "siyah", None)


def test_cancelled_or_unannotated_tasks_are_skipped():
    recs = [_rec()]
    exp = _as_export(labelstudio.to_tasks(recs))
    exp[0]["annotations"][0]["was_cancelled"] = True
    assert labelstudio.from_export(exp, recs) == []


def test_tasks_ordered_by_lowest_confidence_first():
    recs = [_rec("a.jpg"), _rec("b.jpg"), _rec("c.jpg")]
    tasks = labelstudio.to_tasks(recs, scores={"a.jpg": 0.9, "b.jpg": 0.2})
    assert [t["data"]["record"] for t in tasks] == ["c.jpg", "b.jpg", "a.jpg"]  # puansız önce
    assert tasks[1]["predictions"][0]["score"] == 0.2
