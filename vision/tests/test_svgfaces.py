import numpy as np
import pytest

from vision.synth import svgfaces

SVG = (
    '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 80 110" width="80" height="110">'
    '<rect x="3" y="3" width="74" height="101" rx="9" fill="#f6f0e1"/></svg>'
)


def test_tile_keys_cover_all_53_faces():
    keys = svgfaces.tile_keys()
    assert len(keys) == 53
    assert "kirmizi-01" in keys and "siyah-13" in keys and "sahte-okey" in keys


def test_sheet_html_places_each_svg_on_a_grid():
    html = svgfaces.sheet_html([SVG, SVG, SVG], scale=2, cols=2)
    assert html.count("<svg") == 3
    assert 'style="left:160px;top:0px' in html  # 2. hücre: 80*2 sağda
    assert 'style="left:0px;top:220px' in html  # 3. hücre: alt satır
    assert 'width="160" height="220"' in html  # her svg ölçeklenir


def test_slice_sheet_cuts_cells_in_order():
    sheet = np.zeros((2 * 22, 2 * 16, 4), np.uint8)
    for i in range(3):
        r, c = divmod(i, 2)
        sheet[r * 22 : (r + 1) * 22, c * 16 : (c + 1) * 16] = i + 1
    cells = svgfaces.slice_sheet(sheet, n=3, scale=0.2, cols=2)
    assert [c.shape for c in cells] == [(22, 16, 4)] * 3
    assert [int(c[0, 0, 0]) for c in cells] == [1, 2, 3]


@pytest.mark.skipif(svgfaces.find_edge() is None, reason="Edge yok")
def test_edge_renders_transparent_corners_and_opaque_face(tmp_path):
    (tmp_path / "svg").mkdir()
    for key in ("kirmizi-01", "sahte-okey"):
        (tmp_path / "svg" / f"{key}.svg").write_text(SVG, encoding="utf-8")
    out = svgfaces.rasterize(
        tmp_path / "svg", tmp_path / "out", keys=["kirmizi-01", "sahte-okey"], scale=2
    )
    assert sorted(p.name for p in out.iterdir()) == ["kirmizi-01.png", "sahte-okey.png"]
    from PIL import Image

    img = np.asarray(Image.open(out / "kirmizi-01.png"))
    assert img.shape == (220, 160, 4)
    assert img[0, 0, 3] == 0  # yuvarlak köşe dışı saydam
    assert img[110, 80, 3] == 255 and tuple(img[110, 80, :3]) == (0xF6, 0xF0, 0xE1)
