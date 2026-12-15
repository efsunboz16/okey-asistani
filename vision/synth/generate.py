"""Sentetik sahne üretimi: her yüz seti için N sahne.

python -m vision.synth.generate --scenes 60      # vision/data/synth/…, manifests/synth.jsonl
"""

from __future__ import annotations

import argparse
import random
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

from PIL import Image

from vision import dataset
from vision.dataset import DATA, Record
from vision.synth import compose


def _one(args: tuple) -> Record:
    face_dir, out_root, set_name, index, size, seed = args
    faces = compose.load_faces(Path(face_dir))
    rng = random.Random(f"{seed}/{set_name}/{index}")
    scene = compose.compose_scene(faces, set_name, rng, size=size)
    rel = f"synth/images/{set_name}/{set_name}-{index:05d}.jpg"
    path = Path(out_root) / rel
    path.parent.mkdir(parents=True, exist_ok=True)
    Image.fromarray(scene.image).save(path, quality=92)
    return Record(rel, size[0], size[1], "synth", set_name, scene.lighting, False, scene.boxes)


def generate(
    face_root: Path = DATA / "faces",
    out_root: Path = DATA,
    scenes: int = 60,
    size: tuple[int, int] = (1280, 960),
    seed: int = 0,
    workers: int = 0,
) -> list[Record]:
    sets = sorted(p for p in face_root.iterdir() if p.is_dir() and any(p.glob("*.png")))
    jobs = [(str(p), str(out_root), p.name, i, size, seed) for p in sets for i in range(scenes)]
    if workers == 1:
        recs = [_one(j) for j in jobs]
    else:
        with ProcessPoolExecutor(max_workers=workers or None) as ex:
            recs = list(ex.map(_one, jobs, chunksize=8))
    dataset.write_jsonl(out_root / "manifests" / "synth.jsonl", recs)
    return recs


def main(argv: list[str] | None = None) -> None:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawTextHelpFormatter)
    p.add_argument("--scenes", type=int, default=60, help="yüz seti başına sahne")
    p.add_argument("--size", default="1280x960")
    p.add_argument("--seed", type=int, default=0)
    p.add_argument("--workers", type=int, default=0)
    args = p.parse_args(argv)
    w, h = (int(v) for v in args.size.split("x"))
    recs = generate(scenes=args.scenes, size=(w, h), seed=args.seed, workers=args.workers)
    print(f"{len(recs)} sahne, {sum(len(r.boxes) for r in recs)} kutu")


if __name__ == "__main__":
    main()
