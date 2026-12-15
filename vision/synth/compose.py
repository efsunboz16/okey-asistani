"""Sahne birleştirici: taş yüzlerini ıstaka ya da masa arka planına yapıştırır, otomatik etiketler.

İki sahne türü vardır:
- ``istaka``: iki sıra, bitişik dik taşlar, ara ara boşluk. Seyrek de olsa ters konmuş taş.
- ``masa``: dağınık, döndürülmüş taşlar (atıklar, gösterge). Bir kısmı 180° ters.

Sonra sırayla uygulananlar:
- isteğe bağlı el örtmesi (``el`` kutusu),
- tüm sahneye perspektif,
- ışık koşulu, gölge, bulanıklık, gürültü ve JPEG.

Taş kutuları perspektif sonrası dörtgenin sınırlayıcı kutusudur. ``visible`` alanı elle ya da
başka taşla örtülmemiş piksel oranıdır.
"""

from __future__ import annotations

import math
import random
from dataclasses import dataclass, field
from pathlib import Path

import cv2
import numpy as np
from PIL import Image

from vision.dataset import Box
from vision.schema import TileLabel
from vision.synth import augment

MIN_VISIBLE = 0.4  # bundan az görünen taş tespit etiketine girmez
SKIN = [(241, 194, 167), (224, 172, 135), (198, 134, 96), (161, 102, 70), (110, 70, 48)]


def label_for_key(key: str, yon: str = "dik") -> TileLabel:
    if key == "sahte-okey":
        return TileLabel("sahte", None, yon)
    renk, sayi = key.split("-")
    return TileLabel(str(int(sayi)), renk, yon)


def load_faces(face_dir: Path) -> dict[str, np.ndarray]:
    return {
        p.stem: np.asarray(Image.open(p).convert("RGBA")) for p in sorted(face_dir.glob("*.png"))
    }


@dataclass
class Scene:
    image: np.ndarray  # RGB
    boxes: list[Box]
    lighting: str
    set: str
    kind: str
    extra: dict = field(default_factory=dict)


# --- arka planlar ---------------------------------------------------------------------------


def _noise_texture(rng: random.Random, w: int, h: int, scale: float) -> np.ndarray:
    small = np.random.default_rng(rng.randrange(2**31)).random(
        (max(2, int(h / scale)), max(2, int(w / scale)))
    )
    return cv2.resize(small.astype(np.float32), (w, h), interpolation=cv2.INTER_CUBIC)


def table_background(rng: random.Random, w: int, h: int) -> np.ndarray:
    kind = rng.choice(["keçe", "ahşap", "örtü", "düz"])
    if kind == "keçe":
        base = np.array(rng.choice([(30, 100, 60), (20, 70, 110), (110, 30, 35), (50, 50, 55)]))
    elif kind == "ahşap":
        base = np.array([rng.randint(110, 170), rng.randint(70, 110), rng.randint(35, 60)])
    else:
        base = np.array([rng.randint(40, 230) for _ in range(3)])
    tex = _noise_texture(rng, w, h, rng.uniform(4, 40)) - 0.5
    img = base[None, None, :] * (1 + tex[..., None] * rng.uniform(0.1, 0.35))
    if kind == "ahşap":  # damar
        y = np.arange(h, dtype=np.float32)[:, None]
        grain = np.sin(y / rng.uniform(3, 9) + _noise_texture(rng, w, h, 60) * 12)
        img *= (1 + 0.08 * grain)[..., None]
    elif kind == "örtü":  # ekose / çizgi
        period = rng.randint(20, 80)
        yy, xx = np.mgrid[0:h, 0:w]
        stripes = ((xx // period + yy // period) % 2) if rng.random() < 0.5 else (yy // period) % 2
        other = np.array([rng.randint(40, 230) for _ in range(3)])
        img = np.where(stripes[..., None] == 1, img, other * (1 + tex[..., None] * 0.2))
    return np.clip(img, 0, 255).astype(np.uint8)


def _draw_rack(img: np.ndarray, rng: random.Random, x0, y0, x1, y1, row_h: float) -> None:
    wood = np.array([rng.randint(120, 200), rng.randint(70, 130), rng.randint(30, 70)], float)
    if rng.random() < 0.3:  # plastik ıstaka (bordo, lacivert, yeşil)
        wood = np.array(
            rng.choice([(110, 30, 40), (30, 40, 90), (30, 80, 50), (60, 60, 60)]), float
        )
    h, w = int(y1 - y0), int(x1 - x0)
    tex = _noise_texture(rng, w, h, rng.uniform(3, 15)) - 0.5
    rack = wood * (1 + tex[..., None] * 0.25)
    for r in range(2):  # her sıranın altında koyu raf kenarı
        ly = int((r + 1) * row_h * 1.12 - row_h * 0.08)
        rack[max(0, ly) : min(h, ly + int(row_h * 0.12))] *= 0.6
    img[int(y0) : int(y0) + h, int(x0) : int(x0) + w] = np.clip(rack, 0, 255).astype(np.uint8)


# --- taş yapıştırma ---------------------------------------------------------------------------


def paste_tile(
    canvas: np.ndarray,
    ids: np.ndarray,
    face: np.ndarray,
    tile_id: int,
    center: tuple[float, float],
    height: float,
    angle_deg: float,
) -> np.ndarray:
    """Yüzü ``center`` merkezli, ``height`` boyunda, ``angle_deg`` döndürülmüş yapıştırır.

    ``ids`` haritasına taşın kimliğini yazar (örtme hesabı için). Dönüş: köşe dörtgeni (4×2),
    sırası sol-üst, sağ-üst, sağ-alt, sol-alt (taşın kendi çerçevesinde).
    """
    fh, fw = face.shape[:2]
    s = height / fh
    a = math.radians(angle_deg)
    ca, sa = math.cos(a) * s, math.sin(a) * s
    cx, cy = center
    m = np.array(
        [[ca, -sa, cx - ca * fw / 2 + sa * fh / 2], [sa, ca, cy - sa * fw / 2 - ca * fh / 2]]
    )
    corners = np.array([[0, 0], [fw, 0], [fw, fh], [0, fh]], float)
    quad = corners @ m[:, :2].T + m[:, 2]
    H, W = canvas.shape[:2]
    x0, y0 = max(0, int(quad[:, 0].min()) - 1), max(0, int(quad[:, 1].min()) - 1)
    x1, y1 = min(W, int(quad[:, 0].max()) + 2), min(H, int(quad[:, 1].max()) + 2)
    if x1 <= x0 or y1 <= y0:
        return quad
    m_roi = m.copy()
    m_roi[:, 2] -= (x0, y0)
    warped = cv2.warpAffine(
        face,
        m_roi,
        (x1 - x0, y1 - y0),
        flags=cv2.INTER_AREA if s < 1 else cv2.INTER_LINEAR,
        borderMode=cv2.BORDER_CONSTANT,
        borderValue=(0, 0, 0, 0),
    )
    alpha = warped[..., 3:4].astype(np.float32) / 255.0
    roi = canvas[y0:y1, x0:x1]
    roi[:] = (warped[..., :3] * alpha + roi * (1 - alpha)).astype(np.uint8)
    ids[y0:y1, x0:x1][alpha[..., 0] > 0.5] = tile_id
    return quad


def visible_fraction(pixels: int, quad: np.ndarray) -> float:
    """Görünen taş pikselinin taşın tam alanına oranı (tuval dışı da görünmez sayılır).

    Yuvarlak köşeler alanın ~%3'ü kadar eksik boyandığından tam alan 0.97 ile ölçeklenir.
    """
    area = abs(cv2.contourArea(quad.astype(np.float32))) * 0.97
    return min(1.0, pixels / area) if area > 0 else 0.0


def _pick_key(rng: random.Random, keys: list[str]) -> str:
    # oyunda sahte okey 2/106; sınıflandırıcı için ~%6'ya çıkarılır
    return (
        "sahte-okey" if rng.random() < 0.06 else rng.choice([k for k in keys if k != "sahte-okey"])
    )


def _layout_istaka(rng, canvas, ids, faces, keys) -> list[tuple]:
    H, W = canvas.shape[:2]
    per_row = rng.randint(9, 16)
    rack_w = W * rng.uniform(0.75, 0.97)
    tile_w = rack_w / (per_row + 0.6)
    tile_h = tile_w * 220 / 160
    rack_h = tile_h * 2.24 + tile_h * 0.1
    x0 = (W - rack_w) / 2 + rng.uniform(-0.03, 0.03) * W
    y0 = max(0.0, (H - rack_h) / 2 + rng.uniform(-0.15, 0.15) * H)
    _draw_rack(canvas, rng, max(0, x0), y0, min(W, x0 + rack_w), min(H, y0 + rack_h), tile_h)
    placed = []
    for r in range(2):
        cy = y0 + tile_h * 0.05 + r * tile_h * 1.12 + tile_h / 2
        x = x0 + tile_w * 0.3
        for _ in range(per_row):
            if rng.random() < 0.2:  # boşluk
                x += tile_w
                continue
            key = _pick_key(rng, keys)
            ters = rng.random() < 0.08
            angle = (180 if ters else 0) + rng.uniform(-1.5, 1.5)
            quad = paste_tile(
                canvas, ids, faces[key], len(placed), (x + tile_w / 2, cy), tile_h, angle
            )
            placed.append((key, "ters" if ters else "dik", quad))
            x += tile_w * rng.uniform(1.0, 1.04)
    return placed


def _layout_masa(rng, canvas, ids, faces, keys) -> list[tuple]:
    H, W = canvas.shape[:2]
    tile_h = H * rng.uniform(0.1, 0.24)
    placed, boxes = [], []
    for _ in range(rng.randint(6, 24) * 3):
        if len(placed) >= 24:
            break
        cx, cy = rng.uniform(0.06, 0.94) * W, rng.uniform(0.08, 0.92) * H
        r = tile_h * 0.75
        if any(abs(cx - bx) < r * 1.1 and abs(cy - by) < r * 1.3 for bx, by in boxes):
            continue
        ters = rng.random() < 0.3
        angle = (180 if ters else 0) + rng.uniform(-25, 25)
        key = _pick_key(rng, keys)
        quad = paste_tile(
            canvas, ids, faces[key], len(placed), (cx, cy), tile_h * rng.uniform(0.9, 1.1), angle
        )
        placed.append((key, "ters" if ters else "dik", quad))
        boxes.append((cx, cy))
    return placed


def _hand(rng: random.Random, canvas: np.ndarray, ids: np.ndarray) -> np.ndarray:
    """Kenardan giren basit el: avuç elipsi + dört parmak. Maskeyi döndürür."""
    H, W = canvas.shape[:2]
    mask = np.zeros((H, W), np.uint8)
    side = rng.choice(["alt", "sag", "sol"])
    scale = min(H, W) * rng.uniform(0.18, 0.32)
    if side == "alt":
        base, direction = (rng.uniform(0.2, 0.8) * W, H + scale * 0.3), -90 + rng.uniform(-35, 35)
    elif side == "sag":
        base, direction = (W + scale * 0.3, rng.uniform(0.3, 0.9) * H), 180 + rng.uniform(-35, 35)
    else:
        base, direction = (-scale * 0.3, rng.uniform(0.3, 0.9) * H), rng.uniform(-35, 35)
    d = math.radians(direction)
    ux, uy = math.cos(d), math.sin(d)
    reach = rng.uniform(0.9, 1.6)
    palm = (int(base[0] + ux * scale * reach), int(base[1] + uy * scale * reach))
    cv2.line(mask, (int(base[0]), int(base[1])), palm, 255, int(scale * 0.9))  # bilek/kol
    cv2.ellipse(mask, palm, (int(scale * 0.55), int(scale * 0.45)), direction, 0, 360, 255, -1)
    for i, off in enumerate((-0.36, -0.12, 0.12, 0.36)):
        px = palm[0] + ux * scale * 0.35 - uy * scale * off
        py = palm[1] + uy * scale * 0.35 + ux * scale * off
        length = scale * rng.uniform(0.45, 0.75) * (0.8 if i in (0, 3) else 1.0)
        tip = (int(px + ux * length), int(py + uy * length))
        cv2.line(mask, (int(px), int(py)), tip, 255, max(3, int(scale * 0.16)))
    skin = np.array(rng.choice(SKIN), float) * rng.uniform(0.85, 1.1)
    shade = 1 + (_noise_texture(rng, W, H, scale / 2) - 0.5) * 0.25
    hand = np.clip(skin[None, None, :] * shade[..., None], 0, 255)
    soft = cv2.GaussianBlur(mask, (5, 5), 0).astype(np.float32)[..., None] / 255.0
    canvas[:] = (hand * soft + canvas * (1 - soft)).astype(np.uint8)
    ids[mask > 127] = -2
    return mask


def compose_scene(
    faces: dict[str, np.ndarray],
    set_name: str,
    rng: random.Random,
    size: tuple[int, int] = (1280, 960),
    kind: str | None = None,
    lighting: str | None = None,
    hand: bool | None = None,
    photo_rng: random.Random | None = None,
) -> Scene:
    """Bir sahne üretir. ``photo_rng`` verilirse ışık seçimi ve fotometrik bozulmalar ondan gelir.

    Yerleşim ve perspektif ``rng``'den gelir. Böylece aynı ıstakanın tripoddan çekilmiş ardışık
    kareleri üretilebilir (zamansal oylama ölçümü). Verilmezse her şey ``rng``'den gelir.
    """
    prng = photo_rng or rng
    W, H = size
    kind = kind or rng.choice(["istaka", "istaka", "masa"])
    lighting = lighting or prng.choice(list(augment.LIGHTINGS))
    hand = rng.random() < 0.3 if hand is None else hand
    canvas = table_background(rng, W, H)
    ids = np.full((H, W), -1, np.int32)
    keys = sorted(faces)
    layout = _layout_istaka if kind == "istaka" else _layout_masa
    placed = layout(rng, canvas, ids, faces, keys)
    hand_mask = _hand(rng, canvas, ids) if hand else None
    areas_after = np.bincount(ids[ids >= 0].ravel(), minlength=len(placed))

    m = augment.random_homography(rng, W, H, strength=rng.uniform(0.0, 0.1))
    img = cv2.warpPerspective(canvas, m, (W, H), borderMode=cv2.BORDER_REFLECT)
    boxes = []
    for i, (key, yon, quad) in enumerate(placed):
        visible = visible_fraction(int(areas_after[i]), quad)
        if visible < MIN_VISIBLE:
            continue
        bbox = tuple(round(v, 2) for v in augment.quad_bbox(augment.warp_points(m, quad), W, H))
        if bbox[2] < 6 or bbox[3] < 6:
            continue
        boxes.append(Box("tas", bbox, label_for_key(key, yon), round(visible, 3)))
    if hand_mask is not None:
        warped = cv2.warpPerspective(hand_mask, m, (W, H), flags=cv2.INTER_NEAREST)
        ys, xs = np.nonzero(warped)
        if len(xs) > 50:
            x0, y0 = float(xs.min()), float(ys.min())
            boxes.append(Box("el", (x0, y0, float(xs.max() + 1) - x0, float(ys.max() + 1) - y0)))

    img = augment.apply_lighting(img, lighting, prng)
    if prng.random() < 0.5:
        img = augment.add_shadow(img, prng)
    if prng.random() < 0.4:
        img = augment.blur(img, prng)
    if prng.random() < 0.5:
        img = augment.add_noise(img, prng)
    img = augment.jpeg(img, prng.randint(45, 95))
    return Scene(img, boxes, lighting, set_name, kind)
