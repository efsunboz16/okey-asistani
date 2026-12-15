"""Manifestlerden eğitim verisi: sınıflandırıcı kırpıntıları ve YOLO tespit seti.

    python -m vision.crops --holdout-set proc-11 --holdout-lighting sari_ampul [--yolo]

Bölme ``dataset.assign_split`` ile yapılır: ayrılan set ve ışık koşulu bütünüyle ``test``,
kalan görüntüler özet tabanlı ``train``/``val``. Aynı görüntünün tüm kırpıntıları aynı bölmeye
düşer. Kırpıntılar ``CROP_HEIGHT`` boyuna ölçeklenir. Örtülü (``visible`` < eşik) ya da etiketsiz
taşlar kırpılmaz. Yatay kutular (yan yatmış taş) 90° çevrilip dikey kırpıntı yapılır; dönüş yönü
bilinmediğinden bu kırpıntılarda ``yon`` bilinmiyor sayılır.
"""

from __future__ import annotations

import argparse
import json
import shutil
from dataclasses import replace
from pathlib import Path

from PIL import Image, ImageOps

from vision import dataset
from vision.dataset import DATA, Holdout, Record
from vision.schema import DETECT_CLASSES

CROP_HEIGHT = 128
PAD = 0.08
MIN_CROP_VISIBLE = 0.85


def _open(root: Path, rec: Record) -> Image.Image:
    """Kayıt geometrisinde görüntü: EXIF yönü uygulanır (etiketler döndürülmüş görüntüdedir)."""
    img = ImageOps.exif_transpose(Image.open(root / rec.image)).convert("RGB")
    if img.size != (rec.width, rec.height):
        raise ValueError(f"{rec.image}: görüntü {img.size}, kayıt {(rec.width, rec.height)}")
    return img


def cut(img: Image.Image, bbox) -> tuple[Image.Image, bool]:
    """Kutuyu %8 payla keser; yatay (yan yatmış) taşı 90° çevirip dikey yapar.

    Eğitim kırpıntıları ve çalışma anındaki algı hattı aynı kesimi kullanır.
    """
    x, y, w, h = bbox
    px, py = w * PAD, h * PAD
    c = img.crop(
        (
            max(0, round(x - px)),
            max(0, round(y - py)),
            min(img.width, round(x + w + px)),
            min(img.height, round(y + h + py)),
        )
    )
    rotated = c.width > 1.15 * c.height
    if rotated:
        c = c.transpose(Image.Transpose.ROTATE_90)
    return c, rotated


def export_crops(records: list[Record], root: Path, out: Path, holdout: Holdout) -> list[dict]:
    rows = []
    for rec in records:
        boxes = [
            b for b in rec.boxes if b.cls == "tas" and b.label and b.visible >= MIN_CROP_VISIBLE
        ]
        if not boxes:
            continue
        split = dataset.assign_split(rec, holdout)
        img = _open(root, rec)
        stem = Path(rec.image).with_suffix("").as_posix().replace("/", "_")
        for k, b in enumerate(boxes):
            c, rotated = cut(img, b.bbox)
            if c.width < 4 or c.height < 4:
                continue
            c = c.resize((max(1, round(c.width * CROP_HEIGHT / c.height)), CROP_HEIGHT))
            rel = f"{split}/{rec.source}/{stem}-{k:03d}.jpg"
            (out / rel).parent.mkdir(parents=True, exist_ok=True)
            c.save(out / rel, quality=92)
            rows.append(
                {
                    "path": rel,
                    "source": rec.source,
                    "set": rec.set,
                    "lighting": rec.lighting,
                    "real": rec.real,
                    "split": split,
                    "label": (replace(b.label, yon=None) if rotated else b.label).to_dict(),
                    "rotated90": rotated,
                }
            )
    dataset.write_jsonl(out / "crops.jsonl", rows)
    return rows


def export_yolo(
    records: list[Record], root: Path, out: Path, holdout: Holdout, max_side: int = 1280
) -> None:
    for rec in records:
        split = dataset.assign_split(rec, holdout)
        stem = Path(rec.image).with_suffix("").as_posix().replace("/", "_")
        img = _open(root, rec)
        scale = min(1.0, max_side / max(img.size))
        if scale < 1.0:
            img = img.resize((round(img.width * scale), round(img.height * scale)))
        (out / split / "images").mkdir(parents=True, exist_ok=True)
        (out / split / "labels").mkdir(parents=True, exist_ok=True)
        img.save(out / split / "images" / f"{stem}.jpg", quality=92)
        lines = dataset.yolo_lines(rec)  # normalize: ölçekten bağımsız
        (out / split / "labels" / f"{stem}.txt").write_text(
            "\n".join(lines) + "\n", encoding="utf-8"
        )
    meta = {
        "names": list(DETECT_CLASSES),
        "train": "train/images",
        "val": "val/images",
        "test": "test/images",
    }
    (out / "data.json").write_text(json.dumps(meta, indent=1), encoding="utf-8")


def load_manifests(folder: Path = DATA / "manifests") -> list[Record]:
    recs = []
    for p in sorted(folder.glob("*.jsonl")):
        if p.name != "crops.jsonl":
            recs += dataset.read_jsonl(p)
    return recs


def main(argv: list[str] | None = None) -> None:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawTextHelpFormatter)
    p.add_argument("--holdout-set", action="append", default=[])
    p.add_argument("--holdout-lighting", action="append", default=[])
    p.add_argument("--yolo", action="store_true", help="tespit setini de yaz (data/yolo)")
    args = p.parse_args(argv)
    holdout = Holdout(frozenset(args.holdout_set), frozenset(args.holdout_lighting))
    recs = load_manifests()
    out = DATA / "crops"
    shutil.rmtree(out, ignore_errors=True)
    rows = export_crops(recs, DATA, out, holdout)
    print(f"{len(recs)} görüntü -> {len(rows)} kırpıntı ({out})")
    if args.yolo:
        shutil.rmtree(DATA / "yolo", ignore_errors=True)
        export_yolo(recs, DATA, DATA / "yolo", holdout)
        print(f"YOLO seti: {DATA / 'yolo'}")
    (out / "holdout.json").write_text(
        json.dumps({"sets": sorted(holdout.sets), "lightings": sorted(holdout.lightings)}),
        encoding="utf-8",
    )


if __name__ == "__main__":
    main()
