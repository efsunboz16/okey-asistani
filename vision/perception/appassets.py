"""Uygulamanın ölçüm ekranı için modelleri ve örnekleri yerel modülün assets klasörüne koyar.

    python -m vision.perception.appassets

Yazdıkları:
- ``models/``: TFLite dedektör ve sınıflandırıcı (türev: ``export.DET_VARIANT``/``CLS_VARIANT``),
  ``classifier.json``: başlık sıcaklıkları (kamera hattı kalibre güveni hesaplar, Faz 10).
- ``samples/crops`` ve ``labels.json``: test bölmesinden, ayrılan setlerden eşit sayıda kırpıntı ve
  beklenen başlık indeksleri. Cihazdaki ön işlemenin Python'la eşliğini denetler.
- ``samples/scene.jpg`` ve ``scene.json``: ayrılmış koşulda (okey-tasi-svg, sarı ampul) bir ıstaka
  sahnesi ve beklenen taş sayısı.
"""

from __future__ import annotations

import json
import random
import shutil
from pathlib import Path

from PIL import Image

from vision.dataset import DATA
from vision.schema import TileLabel

ASSETS = (
    Path(__file__).resolve().parents[2]
    / "app"
    / "modules"
    / "okey-vision"
    / "android"
    / "src"
    / "main"
    / "assets"
)


def write_samples(rows: list[dict], root: Path, out: Path, per_set: int = 20) -> dict[str, dict]:
    by_set: dict[str, list[dict]] = {}
    for r in rows:
        if r["split"] == "test":
            by_set.setdefault(r["set"], []).append(r)
    crops_dir = out / "samples" / "crops"
    shutil.rmtree(crops_dir, ignore_errors=True)
    crops_dir.mkdir(parents=True)
    labels = {}
    for set_name in sorted(by_set):
        pick = sorted(by_set[set_name], key=lambda r: r["path"])
        random.Random(set_name).shuffle(pick)
        for k, r in enumerate(pick[:per_set]):
            name = f"{set_name}-{k:02d}.jpg"
            Image.open(root / r["path"]).convert("RGB").save(crops_dir / name, quality=95)
            t = TileLabel.from_dict(r["label"])
            labels[name] = {"sayi": t.index("sayi"), "renk": t.index("renk")}
    (out / "samples" / "labels.json").write_text(json.dumps(labels, indent=1), encoding="utf-8")
    return labels


def write_model_meta(out: Path, temps) -> None:
    (out / "models").mkdir(parents=True, exist_ok=True)
    meta = {"temps": [float(t) for t in temps], "heads": ["sayi", "renk", "yon"]}
    (out / "models" / "classifier.json").write_text(json.dumps(meta), encoding="utf-8")


def write_scene(out: Path) -> int:
    from vision.synth import compose

    faces = compose.load_faces(DATA / "faces" / "svg-okeytasi")
    scene = compose.compose_scene(
        faces,
        "svg-okeytasi",
        random.Random("appassets/scene"),
        kind="istaka",
        lighting="sari_ampul",
        hand=False,
    )
    Image.fromarray(scene.image).save(out / "samples" / "scene.jpg", quality=90)
    n = sum(1 for b in scene.boxes if b.cls == "tas")
    (out / "samples" / "scene.json").write_text(json.dumps({"tiles": n}), encoding="utf-8")
    return n


def main() -> None:
    from vision.perception import classifier, export

    (ASSETS / "models").mkdir(parents=True, exist_ok=True)
    for src in (export.DET_TFLITE, export.CLS_TFLITE):
        shutil.copy(src, ASSETS / "models" / src.name)
    import torch

    write_model_meta(ASSETS, torch.load(classifier.MODEL_PATH, map_location="cpu")["temps"])
    labels = write_samples(classifier.load_rows(), DATA / "crops", ASSETS)
    n = write_scene(ASSETS)
    print(f"{len(labels)} örnek kırpıntı, sahnede {n} taş -> {ASSETS}")


if __name__ == "__main__":
    main()
