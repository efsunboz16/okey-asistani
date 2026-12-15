"""Ortak kayıt biçimi: her kaynak, görüntü başına bir ``Record`` içeren JSONL manifest üretir.

Kutular piksel cinsinden ``(x, y, w, h)`` tutulur. ``tas`` kutusunun ``label`` alanı
sınıflandırma başlıklarını taşır (bilinmeyen alanlar ``None``). Görüntü yolu ``vision/data``
köküne görelidir.
"""

from __future__ import annotations

import hashlib
import json
from collections.abc import Iterable
from dataclasses import dataclass, field
from pathlib import Path

import numpy as np

from vision.schema import DETECT_CLASSES, TileLabel

DATA = Path(__file__).resolve().parent / "data"


@dataclass(frozen=True)
class Box:
    cls: str
    bbox: tuple[float, float, float, float]
    label: TileLabel | None = None
    visible: float = 1.0  # görünen oran (sentetikte el/taş örtmesi); kırpıntı eşiği buna bakar

    def to_dict(self) -> dict:
        d = {"cls": self.cls, "bbox": [round(float(v), 2) for v in self.bbox]}
        if self.label is not None:
            d["label"] = self.label.to_dict()
        if self.visible < 1.0:
            d["visible"] = round(self.visible, 3)
        return d

    @classmethod
    def from_dict(cls, d: dict) -> Box:
        label = TileLabel.from_dict(d["label"]) if d.get("label") else None
        return cls(d["cls"], tuple(d["bbox"]), label, d.get("visible", 1.0))


@dataclass
class Record:
    image: str
    width: int
    height: int
    source: str
    set: str
    lighting: str
    real: bool
    boxes: list[Box] = field(default_factory=list)

    def to_dict(self) -> dict:
        d = {k: getattr(self, k) for k in ("image", "width", "height", "source", "set")}
        d |= {"lighting": self.lighting, "real": self.real}
        d["boxes"] = [b.to_dict() for b in self.boxes]
        return d

    @classmethod
    def from_dict(cls, d: dict) -> Record:
        boxes = [Box.from_dict(b) for b in d.get("boxes", [])]
        return cls(**{k: v for k, v in d.items() if k != "boxes"}, boxes=boxes)


def write_jsonl(path: Path, items: Iterable) -> int:
    path.parent.mkdir(parents=True, exist_ok=True)
    n = 0
    with open(path, "w", encoding="utf-8", newline="\n") as fh:
        for item in items:
            fh.write(json.dumps(item.to_dict() if hasattr(item, "to_dict") else item))
            fh.write("\n")
            n += 1
    return n


def read_jsonl(path: Path, kind=Record) -> list:
    with open(path, encoding="utf-8") as fh:
        rows = [json.loads(line) for line in fh if line.strip()]
    return [kind.from_dict(r) for r in rows] if kind is not None else rows


def yolo_lines(rec: Record, classes: tuple[str, ...] = DETECT_CLASSES) -> list[str]:
    out = []
    for b in rec.boxes:
        x, y, w, h = b.bbox
        cx, cy = (x + w / 2) / rec.width, (y + h / 2) / rec.height
        out.append(
            f"{classes.index(b.cls)} {cx:.6f} {cy:.6f} {w / rec.width:.6f} {h / rec.height:.6f}"
        )
    return out


def parse_yolo(lines: Iterable[str], width: int, height: int, names: list[str]) -> list[Box]:
    """YOLO satırlarını (sınıf cx cy w h, normalize) piksel kutulara çevirir; sınıf adıyla."""
    boxes = []
    for line in lines:
        parts = line.split()
        if len(parts) < 5:
            continue
        if len(parts) > 5:  # segmentasyon çokgeni: sınırlayıcı kutuya indir
            xs, ys = [float(v) for v in parts[1::2]], [float(v) for v in parts[2::2]]
            x0, x1, y0, y1 = min(xs), max(xs), min(ys), max(ys)
            cx, cy, w, h = (x0 + x1) / 2, (y0 + y1) / 2, x1 - x0, y1 - y0
        else:
            cx, cy, w, h = (float(v) for v in parts[1:5])
        bbox = ((cx - w / 2) * width, (cy - h / 2) * height, w * width, h * height)
        boxes.append(Box(names[int(parts[0])], bbox))
    return boxes


def crop(img: np.ndarray, bbox: tuple[float, float, float, float], pad: float = 0.08) -> np.ndarray:
    """Kutuyu her yandan ``pad`` oranında genişletip görüntü sınırında kırpar."""
    x, y, w, h = bbox
    px, py = w * pad, h * pad
    x0, y0 = max(0, int(round(x - px))), max(0, int(round(y - py)))
    x1 = min(img.shape[1], int(round(x + w + px)))
    y1 = min(img.shape[0], int(round(y + h + py)))
    return img[y0:y1, x0:x1]


@dataclass(frozen=True)
class Holdout:
    """Tamamen teste ayrılan taş setleri ve aydınlatma koşulları."""

    sets: frozenset[str] | set[str] = frozenset()
    lightings: frozenset[str] | set[str] = frozenset()


def assign_split(rec: Record, holdout: Holdout, val_fraction: float = 0.15) -> str:
    """``test`` (ayrılmış set/ışık), yoksa görüntü kimliğinin özetine göre ``val``/``train``."""
    if rec.set in holdout.sets or rec.lighting in holdout.lightings:
        return "test"
    digest = hashlib.sha1(f"{rec.source}/{rec.image}".encode()).digest()
    return "val" if int.from_bytes(digest[:4], "big") / 2**32 < val_fraction else "train"
