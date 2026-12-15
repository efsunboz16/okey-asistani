"""Uçtan uca algı hattı ve ıstaka okuma ölçümü.

    python -m vision.perception.pipeline rack [--racks 200] [--frames 5] [--backend torch|tflite]

Hat: dedektör (``tas`` kutuları) → kesim (``crops.cut``) → sınıflandırıcı (sayı, renk, yön).

Ölçüm sahneleri ayrılmış koşullarda yeniden üretilir:
- ``set:svg-okeytasi``: eğitimde görülmemiş taş tasarımı, dört ışığın herhangi biri,
- ``isik:sari_ampul``: prosedürel setler, eğitimde görülmemiş ışık.

İkisinde de el yoktur. Tohumlar eğitim sahnelerinden ayrıdır.
"""

from __future__ import annotations

import argparse
import json
import random
import time
from collections.abc import Callable
from dataclasses import replace

import numpy as np
from PIL import Image

from vision import crops
from vision.dataset import DATA
from vision.perception import rackeval
from vision.schema import TileLabel
from vision.synth import compose

Detect = Callable[[list[np.ndarray]], list[list[tuple[float, float, float, float]]]]
Classify = Callable[[list[np.ndarray]], list[TileLabel]]

DET_CONF = 0.4


def torch_backend(device: str | None = None) -> tuple[Detect, Classify]:
    import torch

    from vision.perception import classifier, detector, ultra

    device = device or ("cuda" if torch.cuda.is_available() else "cpu")
    YOLO = ultra.setup()
    det = YOLO(str(detector.MODEL_PATH))
    cls, temps = classifier.load_model(device=device)

    def detect(images):
        res = det.predict(images, imgsz=detector.IMGSZ, conf=DET_CONF, verbose=False, device=device)
        out = []
        for r in res:
            xyxy = r.boxes.xyxy.cpu().numpy()
            c = r.boxes.cls.cpu().numpy().astype(int)
            out.append(
                [
                    (x0, y0, x1 - x0, y1 - y0)
                    for (x0, y0, x1, y1), k in zip(xyxy, c, strict=True)
                    if k == 0
                ]
            )
        return out

    @torch.no_grad()
    def classify(crops_):
        if not crops_:
            return []
        x = torch.from_numpy(np.stack([classifier.preprocess(c) for c in crops_])).to(device)
        return [lab for lab, _ in classifier.decode(cls(x), tuple(temps))]

    return detect, classify


def read_frame(img: np.ndarray, boxes, classify: Classify) -> list[rackeval.Pred]:
    pil = Image.fromarray(img)
    cuts = [np.asarray(crops.cut(pil, b)[0]) for b in boxes]
    labels = classify(cuts)
    return list(zip(boxes, labels, strict=True))


def rack_benchmark(
    detect: Detect, classify: Classify, racks: int = 200, frames: int = 5, size=(1280, 960)
) -> dict:
    faces_root = DATA / "faces"
    proc = sorted(p.name for p in faces_root.iterdir() if p.name.startswith("proc-"))
    cache: dict[str, dict] = {}
    groups = {"set:svg-okeytasi": [], "isik:sari_ampul": []}
    timing = []
    for group in groups:
        for i in range(racks):
            rng = random.Random(f"rackeval/{group}/{i}")
            set_name = "svg-okeytasi" if group.startswith("set:") else rng.choice(proc)
            lighting = (
                rng.choice(["gun_isigi", "sari_ampul", "beyaz_led", "los"])
                if group.startswith("set:")
                else "sari_ampul"
            )
            faces = cache.setdefault(set_name, compose.load_faces(faces_root / set_name))
            scenes = []
            for f in range(frames):
                layout_rng = random.Random(f"rackeval/{group}/{i}/layout")
                scenes.append(
                    compose.compose_scene(
                        faces,
                        set_name,
                        layout_rng,
                        size=size,
                        kind="istaka",
                        lighting=lighting,
                        hand=False,
                        photo_rng=random.Random(f"rackeval/{group}/{i}/photo/{f}"),
                    )
                )
            t0 = time.perf_counter()
            dets = detect([s.image for s in scenes])
            preds = [read_frame(s.image, d, classify) for s, d in zip(scenes, dets, strict=True)]
            timing.append((time.perf_counter() - t0) / frames)
            gt = scenes[0].boxes
            tiles = [b for b in gt if b.cls == "tas"]
            hw = scenes[0].image.shape[:2]
            per_frame = [rackeval.frame_labels(gt, p, size=(hw[1], hw[0])) for p in preds]
            game = [(rackeval.game_view(lab), x) for lab, x in per_frame]
            groups[group].append(
                {
                    "oyun_tek": rackeval.rack_ok(gt, *game[0], yon=False),
                    "oyun_oy": rackeval.rack_ok(gt, *rackeval.vote(game), yon=False),
                    "kati_tek": rackeval.rack_ok(gt, *per_frame[0]),
                    "kati_oy": rackeval.rack_ok(gt, *rackeval.vote(per_frame)),
                    # ölçüm düzeltmesinden önceki tanım (kenardaki kutular da fazla): rapor için
                    "eski_tek": rackeval.rack_ok(gt, *rackeval.frame_labels(gt, preds[0])),
                    "tiles": len(tiles),
                    "kacirilan": sum(1 for p in per_frame[0][0] if p is None),
                    "yanlis_oyun": sum(
                        1
                        for p, g in zip(
                            game[0][0], rackeval.game_view([t.label for t in tiles]), strict=True
                        )
                        if p is not None and p != g
                    ),
                    "yanlis_yalniz_yon": sum(
                        1
                        for p, g in zip(per_frame[0][0], tiles, strict=True)
                        if p is not None
                        and p != g.label
                        and replace(p, yon=None) == replace(g.label, yon=None)
                    ),
                    "extra": per_frame[0][1],
                }
            )
    report = {}

    def summary(rows: list[dict]) -> dict:
        n = len(rows)
        return {
            "istaka": n,
            "oyun_tek_kare": sum(r["oyun_tek"] for r in rows) / n,
            "oyun_oylamali": sum(r["oyun_oy"] for r in rows) / n,
            "yon_dahil_tek_kare": sum(r["kati_tek"] for r in rows) / n,
            "yon_dahil_oylamali": sum(r["kati_oy"] for r in rows) / n,
            "eski_tanim_tek_kare": sum(r["eski_tek"] for r in rows) / n,
            "tas": sum(r["tiles"] for r in rows),
            "kacirilan_tas": sum(r["kacirilan"] for r in rows),
            "yanlis_tas_oyun": sum(r["yanlis_oyun"] for r in rows),
            "yanlis_tas_yalniz_yon": sum(r["yanlis_yalniz_yon"] for r in rows),
            "fazla_kutu": sum(r["extra"] for r in rows),
        }

    for group, rows in groups.items():
        report[group] = summary(rows)
    allrows = [r for rows in groups.values() for r in rows]
    report["tumu"] = summary(allrows) | {"kare_ms_masaustu": 1000 * float(np.median(timing))}
    return report


def main(argv: list[str] | None = None) -> None:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawTextHelpFormatter)
    sub = p.add_subparsers(dest="cmd", required=True)
    r = sub.add_parser("rack")
    r.add_argument("--racks", type=int, default=200)
    r.add_argument("--frames", type=int, default=5)
    r.add_argument("--backend", choices=["torch", "tflite"], default="torch")
    args = p.parse_args(argv)
    if args.backend == "torch":
        detect, classify = torch_backend()
    else:
        from vision.perception import export

        detect, classify = export.tflite_backend()
    report = rack_benchmark(detect, classify, args.racks, args.frames)
    out = DATA / "models" / f"rack-{args.backend}.json"
    out.write_text(json.dumps(report, indent=1, ensure_ascii=False), encoding="utf-8")
    print(json.dumps(report, indent=1, ensure_ascii=False))


if __name__ == "__main__":
    main()
