"""C++ çekirdek ↔ Python (pybind11) bağlantısı."""

import okey_engine
import pytest


def test_hello():
    assert okey_engine.hello("Python") == (
        f"Merhaba Python, ben Okey motoru v{okey_engine.engine_version()}"
    )


def test_constants():
    assert okey_engine.FAKE_OKEY == 52
    assert okey_engine.NUM_TILE_TYPES == 53
    assert okey_engine.TOTAL_TILES == 106


def test_okey_from_gosterge():
    kirmizi_5 = okey_engine.make_tile(3, 5)
    assert okey_engine.okey_from_gosterge(kirmizi_5) == okey_engine.make_tile(3, 6)
    sari_13 = okey_engine.make_tile(0, 13)
    assert okey_engine.okey_from_gosterge(sari_13) == okey_engine.make_tile(0, 1)


def test_tile_name():
    assert okey_engine.tile_name(okey_engine.make_tile(3, 13)) == "kırmızı 13"
    assert okey_engine.tile_name(52) == "sahte okey"


def test_invalid_inputs_raise():
    with pytest.raises(ValueError):
        okey_engine.okey_from_gosterge(52)
    with pytest.raises(ValueError):
        okey_engine.make_tile(4, 1)
    with pytest.raises(ValueError):
        okey_engine.tile_name(53)
