import random

import numpy as np
import pytest

from vision.synth import augment


def _grey(v=180, shape=(120, 160)):
    return np.full((*shape, 3), v, np.uint8)


def test_lightings_named_as_in_plan():
    assert set(augment.LIGHTINGS) == {"gun_isigi", "sari_ampul", "beyaz_led", "los"}


def test_yellow_bulb_warms_and_dim_darkens():
    rng = random.Random(0)
    warm = augment.apply_lighting(_grey(), "sari_ampul", rng).reshape(-1, 3).mean(0)
    assert warm[0] > warm[2] + 25  # kırmızı > mavi
    dim = augment.apply_lighting(_grey(), "los", rng).mean()
    assert dim < 130


def test_shadow_darkens_part_of_image_only():
    out = augment.add_shadow(_grey(), random.Random(1)).astype(int)
    assert out.min() < 160 and out.max() == 180


def test_blur_and_noise_keep_shape_and_dtype():
    img = np.random.default_rng(0).integers(0, 255, (50, 60, 3), dtype=np.uint8)
    for out in (augment.blur(img, random.Random(2)), augment.add_noise(img, random.Random(3))):
        assert out.shape == img.shape and out.dtype == np.uint8


def test_jpeg_round_trip_is_lossy_but_close():
    img = _grey(120)
    out = augment.jpeg(img, 40)
    assert out.shape == img.shape and np.abs(out.astype(int) - 120).mean() < 3


def test_homography_maps_points_consistently():
    rng = random.Random(4)
    m = augment.random_homography(rng, 200, 100, strength=0.1)
    pts = np.array([[0, 0], [199, 0], [199, 99], [0, 99]], float)
    warped = augment.warp_points(m, pts)
    assert warped.shape == (4, 2)
    assert np.all(np.abs(warped - pts) <= 0.1 * 200 + 1e-6)
    assert augment.warp_points(np.eye(3), pts) == pytest.approx(pts)


def test_quad_bbox_clips_to_image():
    quad = np.array([[-10, 5], [50, 0], [60, 40], [0, 50]], float)
    assert augment.quad_bbox(quad, 55, 45) == (0, 0, 55, 45)
