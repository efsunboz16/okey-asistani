"""Görüntü artırmaları: ışık koşulu, gölge, bulanıklık, gürültü, JPEG, perspektif.

Işık koşulları proje planındaki gerçek video koşullarıyla aynı adları taşır; böylece bir koşul
hem sentetik hem gerçek veride bütünüyle teste ayrılabilir (``dataset.Holdout``).
"""

from __future__ import annotations

import random

import cv2
import numpy as np

# Kanal kazançları (R, G, B) ve parlaklık aralığı
LIGHTINGS = {
    "gun_isigi": ((0.95, 1.0, 1.05), (0.95, 1.15)),
    "sari_ampul": ((1.12, 0.98, 0.68), (0.8, 1.0)),
    "beyaz_led": ((0.95, 1.0, 1.12), (1.0, 1.2)),
    "los": ((1.05, 0.95, 0.85), (0.35, 0.6)),
}


def apply_lighting(img: np.ndarray, condition: str, rng: random.Random) -> np.ndarray:
    gains, (lo, hi) = LIGHTINGS[condition]
    jitter = np.array([g * rng.uniform(0.96, 1.04) for g in gains])
    gamma = rng.uniform(0.85, 1.15)
    x = (img.astype(np.float32) / 255.0) ** gamma
    x = x * jitter * rng.uniform(lo, hi)
    return np.clip(x * 255.0, 0, 255).astype(np.uint8)


def add_shadow(img: np.ndarray, rng: random.Random, strength: tuple = (0.35, 0.65)) -> np.ndarray:
    """Rastgele dörtgen gölge, yumuşak kenarlı."""
    h, w = img.shape[:2]
    pts = np.array(
        [[rng.uniform(-0.2, 1.2) * w, rng.uniform(-0.2, 1.2) * h] for _ in range(4)], np.float32
    )
    hull = cv2.convexHull(pts).astype(np.int32)
    mask = np.zeros((h, w), np.float32)
    cv2.fillConvexPoly(mask, hull, 1.0)
    k = max(3, int(min(h, w) * rng.uniform(0.05, 0.2)) | 1)
    mask = cv2.GaussianBlur(mask, (k, k), 0)
    factor = 1.0 - mask * rng.uniform(*strength)
    return (img.astype(np.float32) * factor[..., None]).astype(np.uint8)


def blur(img: np.ndarray, rng: random.Random) -> np.ndarray:
    if rng.random() < 0.5:
        k = rng.choice([3, 5])
        return cv2.GaussianBlur(img, (k, k), 0)
    n = rng.choice([3, 5, 7])  # hareket bulanıklığı
    kernel = np.zeros((n, n), np.float32)
    kernel[n // 2, :] = 1.0 / n
    rot = cv2.getRotationMatrix2D((n / 2 - 0.5, n / 2 - 0.5), rng.uniform(0, 180), 1.0)
    kernel = cv2.warpAffine(kernel, rot, (n, n))
    kernel /= max(kernel.sum(), 1e-6)
    return cv2.filter2D(img, -1, kernel)


def add_noise(img: np.ndarray, rng: random.Random) -> np.ndarray:
    sigma = rng.uniform(2, 10)
    noise = np.random.default_rng(rng.randrange(2**31)).normal(0, sigma, img.shape)
    return np.clip(img.astype(np.float32) + noise, 0, 255).astype(np.uint8)


def jpeg(img: np.ndarray, quality: int) -> np.ndarray:
    ok, buf = cv2.imencode(".jpg", img, [cv2.IMWRITE_JPEG_QUALITY, int(quality)])
    assert ok
    return cv2.imdecode(buf, cv2.IMREAD_UNCHANGED).reshape(img.shape)


def random_homography(rng: random.Random, w: int, h: int, strength: float = 0.08) -> np.ndarray:
    """Köşeleri en fazla ``strength × genişlik`` kaydıran perspektif dönüşümü."""
    src = np.array([[0, 0], [w - 1, 0], [w - 1, h - 1], [0, h - 1]], np.float32)
    d = strength * w
    dst = src + np.array([[rng.uniform(-d, d), rng.uniform(-d, d)] for _ in range(4)], np.float32)
    dst[:, 0] = src[:, 0] + np.clip(dst[:, 0] - src[:, 0], -d, d)
    dst[:, 1] = src[:, 1] + np.clip(dst[:, 1] - src[:, 1], -d, d)
    return cv2.getPerspectiveTransform(src, dst)


def warp_points(m: np.ndarray, pts: np.ndarray) -> np.ndarray:
    p = np.hstack([pts, np.ones((len(pts), 1))]) @ m.T
    return p[:, :2] / p[:, 2:3]


def quad_bbox(quad: np.ndarray, w: int, h: int) -> tuple[float, float, float, float]:
    x0, y0 = max(0.0, float(quad[:, 0].min())), max(0.0, float(quad[:, 1].min()))
    x1, y1 = min(float(w), float(quad[:, 0].max())), min(float(h), float(quad[:, 1].max()))
    return (x0, y0, max(0.0, x1 - x0), max(0.0, y1 - y0))
