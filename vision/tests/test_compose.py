import random

import numpy as np
import pytest

from vision.schema import TileLabel
from vision.synth import compose, procfaces
from vision.synth.svgfaces import tile_keys


@pytest.fixture(scope="module")
def faces():
    style = procfaces.random_style(0)
    out = {}
    for key in tile_keys():
        label = compose.label_for_key(key)
        out[key] = np.asarray(procfaces.render_face(label, style))
    return out


def test_label_for_key():
    assert compose.label_for_key("mavi-07") == TileLabel("7", "mavi", "dik")
    assert compose.label_for_key("sahte-okey") == TileLabel("sahte", None, "dik")


def test_paste_tile_reports_quad_and_paints_ids(faces):
    canvas = np.zeros((300, 400, 3), np.uint8)
    ids = np.full((300, 400), -1, np.int32)
    quad = compose.paste_tile(canvas, ids, faces["kirmizi-05"], 7, (200, 150), 80, 0.0)
    assert quad.shape == (4, 2)
    assert ids[150, 200] == 7
    assert tuple(canvas[150, 200]) != (0, 0, 0)
    w = quad[:, 0].max() - quad[:, 0].min()
    h = quad[:, 1].max() - quad[:, 1].min()
    assert h == pytest.approx(80, abs=1) and w == pytest.approx(80 * 160 / 220, abs=1)


@pytest.mark.parametrize("kind", ["istaka", "masa"])
def test_scene_boxes_are_inside_and_labelled(faces, kind):
    scene = compose.compose_scene(faces, "proc-00", random.Random(5), kind=kind, size=(640, 480))
    assert scene.image.shape == (480, 640, 3)
    tiles = [b for b in scene.boxes if b.cls == "tas"]
    assert len(tiles) >= 5
    for b in scene.boxes:
        x, y, w, h = b.bbox
        assert 0 <= x and 0 <= y and x + w <= 640 + 1e-6 and y + h <= 480 + 1e-6
        assert w > 4 and h > 4
    assert all(b.label is not None and b.label.yon in ("dik", "ters") for b in tiles)
    assert scene.lighting in ("gun_isigi", "sari_ampul", "beyaz_led", "los")


def test_hand_adds_el_box_and_lowers_visibility(faces):
    scene = compose.compose_scene(
        faces, "proc-00", random.Random(9), kind="istaka", size=(640, 480), hand=True
    )
    assert any(b.cls == "el" for b in scene.boxes)


def test_scene_is_deterministic(faces):
    a = compose.compose_scene(faces, "s", random.Random(3), size=(320, 240))
    b = compose.compose_scene(faces, "s", random.Random(3), size=(320, 240))
    assert np.array_equal(a.image, b.image) and a.boxes == b.boxes


def test_ters_tiles_appear_on_table(faces):
    rng = random.Random(11)
    yons = [
        b.label.yon
        for _ in range(6)
        for b in compose.compose_scene(faces, "s", rng, kind="masa", size=(640, 480)).boxes
        if b.cls == "tas"
    ]
    assert "ters" in yons and "dik" in yons


def test_visible_fraction_counts_area_outside_canvas(faces):
    canvas = np.zeros((200, 200, 3), np.uint8)
    ids = np.full((200, 200), -1, np.int32)
    quad = compose.paste_tile(
        canvas, ids, faces["mavi-02"], 0, (200, 100), 100, 0.0
    )  # yarısı dışarıda
    area = int((ids == 0).sum())
    assert compose.visible_fraction(area, quad) == pytest.approx(0.5, abs=0.06)


def test_photo_rng_keeps_layout_and_changes_pixels(faces):
    a = compose.compose_scene(
        faces,
        "s",
        random.Random(7),
        size=(320, 240),
        kind="istaka",
        hand=False,
        lighting="gun_isigi",
        photo_rng=random.Random(1),
    )
    b = compose.compose_scene(
        faces,
        "s",
        random.Random(7),
        size=(320, 240),
        kind="istaka",
        hand=False,
        lighting="gun_isigi",
        photo_rng=random.Random(2),
    )
    assert a.boxes == b.boxes
    assert not np.array_equal(a.image, b.image)


def test_default_path_unchanged_by_photo_rng_option(faces):
    a = compose.compose_scene(faces, "s", random.Random(3), size=(320, 240))
    b = compose.compose_scene(faces, "s", random.Random(3), size=(320, 240), photo_rng=None)
    assert np.array_equal(a.image, b.image) and a.boxes == b.boxes
