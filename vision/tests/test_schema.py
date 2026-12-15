import pytest

from vision import schema
from vision.schema import TileLabel


def test_heads_have_planned_sizes():
    assert len(schema.NUMBER_CLASSES) == 14  # 1–13 + sahte
    assert len(schema.COLORS) == 4
    assert schema.ORIENTATIONS == ("dik", "ters")
    assert schema.DETECT_CLASSES == ("tas", "el")


def test_head_indices():
    t = TileLabel("7", "mavi", "ters")
    assert t.index("sayi") == 6
    assert t.index("renk") == schema.COLORS.index("mavi")
    assert t.index("yon") == 1


def test_unknown_fields_are_masked():
    t = TileLabel("12", None, None)
    assert t.index("renk") == -1
    assert t.index("yon") == -1


def test_sahte_has_no_colour_head():
    t = TileLabel("sahte", "siyah", "dik")
    assert t.index("sayi") == 13
    assert t.index("renk") == -1  # sahte okeyin rengi oyunda anlamsız: kayıpta maskelenir


def test_key_matches_svg_names():
    assert TileLabel("3", "kirmizi", "dik").key == "kirmizi-03"
    assert TileLabel("sahte", None, "dik").key == "sahte-okey"


@pytest.mark.parametrize(
    "bad", [("0", "mavi", None), ("14", "mavi", None), ("3", "yesil", None), ("3", "mavi", "yan")]
)
def test_invalid_labels_rejected(bad):
    with pytest.raises(ValueError):
        TileLabel(*bad)


def test_round_trip_dict():
    t = TileLabel("13", "sari", "dik")
    assert TileLabel.from_dict(t.to_dict()) == t


@pytest.mark.parametrize(
    ("name", "expected"),
    [
        ("red_5", TileLabel("5", "kirmizi", None)),
        ("Blue-12", TileLabel("12", "mavi", None)),
        ("13 black", TileLabel("13", "siyah", None)),
        ("orange 1", TileLabel("1", "sari", None)),  # Rummikub turuncusu = Okey sarısı
        ("Kırmızı 7", TileLabel("7", "kirmizi", None)),
        ("sari-09", TileLabel("9", "sari", None)),
        ("sahte okey", TileLabel("sahte", None, None)),
        ("fake", TileLabel("sahte", None, None)),
        ("hand", "el"),
        ("el", "el"),
        ("joker", "joker"),
        ("tile", "tas"),
        ("5", TileLabel("5", None, None)),
        ("green 5", None),
        ("r5", None),  # tek harf belirsiz (r/b/s): veri setine özel eşleme gerekir
    ],
)
def test_parse_class_name(name, expected):
    assert schema.parse_class_name(name) == expected
