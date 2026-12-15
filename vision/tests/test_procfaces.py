import numpy as np

from vision.schema import TileLabel
from vision.synth import procfaces


def _ink_mean(img):
    a = np.asarray(img.convert("RGB")).astype(int)
    face = a[8, a.shape[1] // 2]  # üst kenar yakını yüz rengi
    diff = np.abs(a - face).sum(axis=2)
    h = a.shape[0]
    ink = a[int(h * 0.1) : int(h * 0.75)][diff[int(h * 0.1) : int(h * 0.75)] > 120]
    return ink.mean(axis=0), len(ink)


def test_styles_are_deterministic_per_seed():
    assert procfaces.random_style(3) == procfaces.random_style(3)
    assert procfaces.random_style(3) != procfaces.random_style(4)


def test_face_is_rgba_tile_with_transparent_corners():
    img = procfaces.render_face(TileLabel("8", "mavi"), procfaces.random_style(0))
    assert img.mode == "RGBA" and img.size == procfaces.SIZE
    a = np.asarray(img)
    assert a[0, 0, 3] == 0 and a[a.shape[0] // 2, a.shape[1] // 2, 3] == 255


def test_number_ink_has_requested_colour():
    for seed in range(5):
        style = procfaces.random_style(seed)
        red, n = _ink_mean(procfaces.render_face(TileLabel("8", "kirmizi"), style))
        blue, _ = _ink_mean(procfaces.render_face(TileLabel("8", "mavi"), style))
        assert n > 300
        assert red[0] > red[2] + 60, (seed, red)
        assert blue[2] > blue[0] + 60, (seed, blue)


def test_numbers_render_differently():
    style = procfaces.random_style(1)
    a = procfaces.render_face(TileLabel("1", "siyah"), style)
    b = procfaces.render_face(TileLabel("11", "siyah"), style)
    assert np.abs(np.asarray(a, int) - np.asarray(b, int)).sum() > 0
    assert _ink_mean(b)[1] > _ink_mean(a)[1]


def test_sahte_symbols_all_render():
    for symbol in procfaces.SAHTE_SYMBOLS:
        style = procfaces.random_style(2)._replace(sahte_symbol=symbol)
        _, n = _ink_mean(procfaces.render_face(TileLabel("sahte"), style))
        assert n > 300, symbol


def test_render_set_writes_53_faces(tmp_path):
    out = procfaces.render_set(procfaces.random_style(5), tmp_path / "proc-05")
    assert len(list(out.glob("*.png"))) == 53
    assert (out / "style.json").exists()
