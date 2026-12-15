import numpy as np

from vision.perception import normalize


def _tile(face, ink=(200, 30, 30), shape=(96, 64)):
    img = np.zeros((*shape, 3), np.uint8)
    img[:] = (60, 60, 60)  # arka plan
    img[8:-8, 6:-6] = face  # taş zemini
    img[30:60, 25:40] = ink  # rakam
    return img


def test_face_colour_is_brightest_central_region():
    face = normalize.face_colour(_tile((240, 220, 160)))
    assert np.allclose(face, (240, 220, 160), atol=2)


def test_white_balance_neutralises_tinted_face():
    out = normalize.white_balance(_tile((240, 200, 120)))
    face = out[20, 10].astype(int)
    assert abs(face[0] - face[2]) < 6 and abs(face[0] - face[1]) < 6
    assert normalize.TARGET - 6 <= face.mean() <= normalize.TARGET + 6


def test_white_balance_keeps_ink_hue_order():
    out = normalize.white_balance(_tile((240, 200, 120), ink=(200, 60, 40)))
    ink = out[45, 30].astype(int)
    assert ink[0] > ink[1] and ink[0] > ink[2]


def test_dark_or_flat_images_do_not_explode():
    out = normalize.white_balance(np.zeros((96, 64, 3), np.uint8))
    assert out.dtype == np.uint8 and out.max() == 0
