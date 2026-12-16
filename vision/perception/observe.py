"""Sentetik oyun videolarından kare gözlemleri üretir: telefondaki kamera hattının masaüstü eşi.

    python -m vision.perception.observe --games 20 [--workers 4] [--video 1]

ADR 0011 madde 6–7. Her oyun için ``vision/data/gamevideo/<ad>/`` altına şunlar yazılır:
- ``truth.json``: bölgeler, kurulum, gerçek olaylar,
- ``obs.jsonl``: kare gözlemleri (uygulamadaki ``Observation`` biçimi),
- isteğe bağlı ``video.mp4``.

Modeller telefondakilerle aynıdır (TFLite). Dedektör yalnız kare değişince çalışır; değişmeyen
karede önceki gözlem yeni zamanla tekrar yazılır (``gamevideo.changed``). Olayları uygulamanın
TypeScript kodu çıkarır: ``node app/scripts/eval-events.ts``.
"""

from __future__ import annotations

import argparse
import json
import time
from collections.abc import Callable, Iterator
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np
from PIL import Image

from vision import crops
from vision.dataset import DATA
from vision.synth import compose, gamevideo

OUT = DATA / "gamevideo"
DET_CONF = 0.4
Backend = Callable[[np.ndarray], tuple[list[list[float]], list[dict]]]  # (el kutuları, taşlar)


def heads(logits, temps) -> tuple[int, int, float]:
    """Sayı ve renk logitlerinden (sayı indeksi, renk indeksi, kalibre sayı güveni)."""
    sayi = np.asarray(logits[0], np.float64) / temps[0]
    p = np.exp(sayi - sayi.max())
    p /= p.sum()
    s = int(p.argmax())
    return s, int(np.asarray(logits[1]).argmax()), float(p[s])


def tflite_backend(threads: int = 4) -> Backend:
    import torch

    from vision.perception import classifier, export

    det = export.TfliteDetector(threads=threads)
    cls = export.TfliteClassifier(threads=1)
    temps = tuple(float(t) for t in torch.load(classifier.MODEL_PATH, map_location="cpu")["temps"])

    def run(img: np.ndarray) -> tuple[list[list[float]], list[dict]]:
        found = det.detect(img, DET_CONF)
        hands = [[round(v, 1) for v in box] for box, _, c in found if c == 1]
        pil = Image.fromarray(img)
        tiles = []
        for box, _, c in found:
            if c != 0:
                continue
            s, r, conf = heads(cls.logits(np.asarray(crops.cut(pil, box)[0])), temps)
            tiles.append({"b": [round(v, 1) for v in box], "s": s, "r": r, "c": round(conf, 5)})
        return hands, tiles

    return run


def observe_video(video, backend: Backend, skip: bool = True) -> Iterator[dict]:
    last_thumb = None
    last: dict | None = None
    for f in video.frames():
        th = gamevideo.thumb(f.image)
        if skip and last is not None and not gamevideo.changed(last_thumb, th):
            yield {**last, "t": f.t, "run": False, "ms": 0.0}
            continue
        t0 = time.perf_counter()
        hands, tiles = backend(f.image)
        ms = (time.perf_counter() - t0) * 1000
        h, w = f.image.shape[:2]
        last = {"t": f.t, "w": w, "h": h, "el": bool(hands), "hands": hands, "tiles": tiles}
        last_thumb = th
        yield {**last, "run": True, "ms": round(ms, 1)}


def game_specs(games: int, seed: int = 0) -> list[dict]:
    """Yarısı eğitimde görülmemiş taş tasarımı (svg-okeytasi), yarısı prosedürel setler."""
    procs = sorted(p.name for p in (DATA / "faces").iterdir() if p.name.startswith("proc-"))
    specs = []
    for i in range(games):
        face_set = "svg-okeytasi" if i % 2 == 0 else procs[(i // 2) % len(procs)]
        specs.append(
            {
                "name": f"oyun-{seed:02d}-{i:03d}",
                "set": face_set,
                "deal_seed": 10_000 * seed + 1000 + i,
                "starting_seat": i % 4,
                "seed": 10_000 * seed + i,
            }
        )
    return specs


def run_game(spec: dict, out: Path = OUT, video: bool = False, threads: int = 4) -> dict:
    import cv2

    faces = compose.load_faces(DATA / "faces" / spec["set"])
    v = gamevideo.GameVideo(
        faces, spec["deal_seed"], spec["starting_seat"], spec["seed"], spec["set"]
    )
    d = out / spec["name"]
    d.mkdir(parents=True, exist_ok=True)
    (d / "truth.json").write_text(json.dumps(v.truth, ensure_ascii=False), encoding="utf-8")
    backend = tflite_backend(threads)
    writer = None
    if video:
        fourcc = cv2.VideoWriter_fourcc(*"mp4v")
        writer = cv2.VideoWriter(
            str(d / "video.mp4"), fourcc, 1000 / gamevideo.FRAME_MS, (gamevideo.W, gamevideo.H)
        )

        class Recording:
            def frames(self_inner):
                for f in v.frames():
                    writer.write(cv2.cvtColor(f.image, cv2.COLOR_RGB2BGR))
                    yield f

        source = Recording()
    else:
        source = v
    runs, ms, n = 0, 0.0, 0
    with (d / "obs.jsonl").open("w", encoding="utf-8") as fh:
        for rec in observe_video(source, backend):
            fh.write(json.dumps(rec) + "\n")
            n += 1
            runs += rec["run"]
            ms += rec["ms"]
    if writer is not None:
        writer.release()
    return {
        "name": spec["name"],
        "frames": n,
        "detector_runs": runs,
        "ms_per_run": round(ms / max(runs, 1), 1),
    }


def _job(args):
    return run_game(*args)


def main(argv: list[str] | None = None) -> None:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawTextHelpFormatter)
    p.add_argument("--games", type=int, default=20)
    p.add_argument("--seed", type=int, default=0)
    p.add_argument("--workers", type=int, default=4)
    p.add_argument("--threads", type=int, default=4)
    p.add_argument("--video", type=int, default=0, help="ilk N oyunun videosunu da yaz")
    p.add_argument("--out", type=Path, default=OUT)
    args = p.parse_args(argv)
    specs = game_specs(args.games, args.seed)
    jobs = [(s, args.out, i < args.video, args.threads) for i, s in enumerate(specs)]
    with ProcessPoolExecutor(max_workers=args.workers) as ex:
        for r in ex.map(_job, jobs):
            print(json.dumps(r, ensure_ascii=False), flush=True)


if __name__ == "__main__":
    main()
