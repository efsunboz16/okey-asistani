"""Mevcut sentetik oyun setlerine ``rack_truth`` ekler (ADR 0012 §5).

Senaryo tohumdan belirlendiği için algı yeniden koşulmaz; yalnız ``truth.json`` güncellenir.

    python -m vision.synth.racktruth vision/data/gamevideo-test --seed 1
"""

from __future__ import annotations

import argparse
import json
from pathlib import Path

from vision.perception.observe import game_specs
from vision.synth import compose, gamevideo


def add_rack_truth(root: Path, seed: int) -> int:
    """``root`` altındaki oyunlara ``rack_truth`` yazar; yazılan oyun sayısını döndürür."""
    from vision.dataset import DATA

    done = 0
    for spec in game_specs(len(list(root.glob("oyun-*"))), seed):
        path = root / spec["name"] / "truth.json"
        if not path.exists():
            continue
        truth = json.loads(path.read_text(encoding="utf-8"))
        faces = compose.load_faces(DATA / "faces" / spec["set"])
        v = gamevideo.GameVideo(
            faces, spec["deal_seed"], spec["starting_seat"], spec["seed"], spec["set"]
        )
        if v.truth["events"] != truth["events"]:
            raise ValueError(f"{spec['name']}: senaryo kayıtla uyuşmuyor")
        truth["rack_truth"] = v.truth["rack_truth"]
        path.write_text(json.dumps(truth, ensure_ascii=False), encoding="utf-8")
        done += 1
    return done


def main(argv: list[str] | None = None) -> None:
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("root", type=Path)
    p.add_argument("--seed", type=int, required=True)
    a = p.parse_args(argv)
    print(f"{add_rack_truth(a.root, a.seed)} oyun güncellendi")


if __name__ == "__main__":
    main()
