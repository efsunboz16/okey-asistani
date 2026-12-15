"""Prosedürel taş yüzleri (Pillow): her ``FaceStyle`` farklı bir üretici setini taklit eder.

    python -m vision.synth.procfaces --sets 12     # vision/data/faces/proc-00 … proc-11

Değişenler: yazı tipi, yüz (krem/fildişi/beyaz) tonu, dört mürekkep rengi, rakam boyu ve kontur,
rakam altındaki işaret (halka, nokta, yok) ve sahte okey sembolü (yonca, yıldız, kalp).
Taş görüntüsü saydam köşeli RGBA, alt kenarda taşın kalınlığını gösteren koyu bant vardır.
"""

from __future__ import annotations

import argparse
import colorsys
import json
import math
import os
import random
from pathlib import Path
from typing import NamedTuple

from PIL import Image, ImageDraw, ImageFont

from vision.dataset import DATA
from vision.schema import TileLabel
from vision.synth.svgfaces import tile_keys

SIZE = (160, 220)  # okey-tasi-svg ile aynı oran (80×110)
SAHTE_SYMBOLS = ("yonca", "yildiz", "kalp")
MARKS = ("halka", "nokta", "yok")

_FONT_DIRS = [
    Path(os.environ.get("WINDIR", r"C:\Windows")) / "Fonts",
    Path("/usr/share/fonts"),
    Path("/Library/Fonts"),
]
_FONT_NAMES = [
    "arialbd.ttf",
    "arial.ttf",
    "impact.ttf",
    "georgiab.ttf",
    "verdanab.ttf",
    "tahomabd.ttf",
    "trebucbd.ttf",
    "segoeuib.ttf",
    "calibrib.ttf",
    "cambriab.ttf",
    "consolab.ttf",
    "courbd.ttf",
    "timesbd.ttf",
    "bahnschrift.ttf",
    "DejaVuSans-Bold.ttf",
    "DejaVuSerif-Bold.ttf",
    "LiberationSans-Bold.ttf",
]


def available_fonts() -> list[str]:
    found = []
    for d in _FONT_DIRS:
        if not d.is_dir():
            continue
        for name in _FONT_NAMES:
            hits = [d / name] if (d / name).is_file() else list(d.rglob(name))[:1]
            found += [str(h) for h in hits]
    return sorted(set(found)) or [""]  # "" = Pillow'un gömülü yazı tipi


class FaceStyle(NamedTuple):
    name: str
    font: str
    face: tuple[int, int, int]
    edge: tuple[int, int, int]
    inks: dict[str, tuple[int, int, int]]
    number_height: float
    stroke: int
    mark: str
    sahte_symbol: str
    sahte_ink: tuple[int, int, int]


def _hsv(h: float, s: float, v: float) -> tuple[int, int, int]:
    r, g, b = colorsys.hsv_to_rgb(h % 1.0, s, v)
    return round(r * 255), round(g * 255), round(b * 255)


def random_style(seed: int) -> FaceStyle:
    rng = random.Random(seed)
    fonts = available_fonts()
    face = _hsv(rng.uniform(0.09, 0.14), rng.uniform(0.02, 0.16), rng.uniform(0.9, 1.0))
    edge = tuple(round(c * rng.uniform(0.72, 0.85)) for c in face)
    inks = {
        "kirmizi": _hsv(rng.uniform(-0.02, 0.02), rng.uniform(0.75, 0.95), rng.uniform(0.7, 0.9)),
        "mavi": _hsv(rng.uniform(0.58, 0.66), rng.uniform(0.7, 0.95), rng.uniform(0.55, 0.85)),
        "sari": _hsv(rng.uniform(0.09, 0.14), rng.uniform(0.85, 1.0), rng.uniform(0.8, 0.95)),
        "siyah": _hsv(rng.uniform(0, 1), rng.uniform(0, 0.2), rng.uniform(0.05, 0.2)),
    }
    sahte_ink = rng.choice(
        [_hsv(rng.uniform(0.3, 0.42), 0.8, 0.5), inks["siyah"], inks["kirmizi"], inks["mavi"]]
    )
    return FaceStyle(
        name=f"proc-{seed:02d}",
        font=rng.choice(fonts),
        face=face,
        edge=edge,
        inks=inks,
        number_height=rng.uniform(0.36, 0.5),
        stroke=rng.choice([0, 0, 1, 2]),
        mark=rng.choice(MARKS),
        sahte_symbol=rng.choice(SAHTE_SYMBOLS),
        sahte_ink=sahte_ink,
    )


def _font(path: str, px: int) -> ImageFont.FreeTypeFont:
    return ImageFont.truetype(path, px) if path else ImageFont.load_default(px)


def _symbol(d: ImageDraw.ImageDraw, kind: str, cx: float, cy: float, r: float, ink) -> None:
    if kind == "yildiz":
        pts = [
            (
                cx + (r if i % 2 == 0 else r * 0.42) * math.sin(i * math.pi / 5),
                cy - (r if i % 2 == 0 else r * 0.42) * math.cos(i * math.pi / 5),
            )
            for i in range(10)
        ]
        d.polygon(pts, fill=ink)
    elif kind == "kalp":
        q = r * 0.52
        d.ellipse((cx - 2 * q, cy - 1.6 * q, cx, cy + 0.4 * q), fill=ink)
        d.ellipse((cx, cy - 1.6 * q, cx + 2 * q, cy + 0.4 * q), fill=ink)
        d.polygon(
            [(cx - 1.95 * q, cy - 0.3 * q), (cx + 1.95 * q, cy - 0.3 * q), (cx, cy + r)], fill=ink
        )
    else:  # yonca: üç yaprak ve sap
        q = r * 0.42
        for ax, ay in ((0, -1.05), (-0.95, 0.35), (0.95, 0.35)):
            x, y = cx + ax * q, cy - 0.25 * r + ay * q
            d.ellipse((x - q, y - q, x + q, y + q), fill=ink)
        d.polygon(
            [(cx - q * 0.25, cy), (cx + q * 0.25, cy), (cx + q * 0.5, cy + r), (cx, cy + r)],
            fill=ink,
        )


def render_face(label: TileLabel, style: FaceStyle, size: tuple[int, int] = SIZE) -> Image.Image:
    """Dik duran taş yüzü; ``label.yon`` yok sayılır (döndürme birleştiricinin işidir)."""
    w, h = size
    img = Image.new("RGBA", size, (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    rad, thick = round(w * 0.11), round(h * 0.035)
    d.rounded_rectangle((1, 1 + thick, w - 2, h - 2), rad, fill=(*style.edge, 255))
    d.rounded_rectangle((1, 1, w - 2, h - 2 - thick), rad, fill=(*style.face, 255))
    body_h = h - thick
    if label.sahte:
        _symbol(d, style.sahte_symbol, w / 2, body_h * 0.46, w * 0.3, (*style.sahte_ink, 255))
        return img
    ink = (*style.inks[label.renk], 255)
    text = label.sayi
    px = round(body_h * style.number_height / 0.72)
    font = _font(style.font, px)
    box = d.textbbox((0, 0), text, font=font, stroke_width=style.stroke)
    tw, th = box[2] - box[0], box[3] - box[1]
    if tw > w * 0.82:  # iki haneli dar taşa sığsın
        font = _font(style.font, max(8, round(px * w * 0.82 / tw)))
        box = d.textbbox((0, 0), text, font=font, stroke_width=style.stroke)
        tw, th = box[2] - box[0], box[3] - box[1]
    cy = body_h * 0.4
    d.text(
        (w / 2 - tw / 2 - box[0], cy - th / 2 - box[1]),
        text,
        font=font,
        fill=ink,
        stroke_width=style.stroke,
        stroke_fill=ink,
    )
    mr, my = w * 0.07, body_h * 0.82
    if style.mark == "halka":
        d.ellipse(
            (w / 2 - mr, my - mr, w / 2 + mr, my + mr), outline=ink, width=max(2, round(mr * 0.45))
        )
    elif style.mark == "nokta":
        d.ellipse((w / 2 - mr * 0.6, my - mr * 0.6, w / 2 + mr * 0.6, my + mr * 0.6), fill=ink)
    return img


def _label_for_key(key: str) -> TileLabel:
    if key == "sahte-okey":
        return TileLabel("sahte", None, "dik")
    renk, sayi = key.split("-")
    return TileLabel(str(int(sayi)), renk, "dik")


def render_set(style: FaceStyle, out_dir: Path) -> Path:
    out_dir.mkdir(parents=True, exist_ok=True)
    for key in tile_keys():
        render_face(_label_for_key(key), style).save(out_dir / f"{key}.png")
    meta = style._asdict() | {"font": Path(style.font).name or "pillow-default"}
    (out_dir / "style.json").write_text(json.dumps(meta, indent=1), encoding="utf-8")
    return out_dir


def main(argv: list[str] | None = None) -> None:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawTextHelpFormatter)
    p.add_argument("--sets", type=int, default=12)
    args = p.parse_args(argv)
    for seed in range(args.sets):
        print(render_set(random_style(seed), DATA / "faces" / f"proc-{seed:02d}"))


if __name__ == "__main__":
    main()
