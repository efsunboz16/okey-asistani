"""Rakip modeli eğitim verisi üretimi (Faz 4B).

Oyunlar C++'ta oynanır (`okey_engine.generate_opponent_dataset`, GIL'i bırakır); her oyunda
rastgele anlarda rastgele bir gözlemci seçilir ve üç rakibin her biri için bir kayıt yazılır.
Kayıt düzeni ve özellikler: engine/include/okey/opponent_features.hpp.

Çıktı: <out>.bin (ham kayıtlar, OPPONENT_RECORD_SIZE bayt) ve <out>.json (meta).

Kullanım:
    python -m sim.datagen --games 200000 --out data/opponent/train --seed 1
"""

from __future__ import annotations

import argparse
import json
import os
import time
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import okey_engine as oe

# Tekrar sayısı ağırlık verir: açgözlü, gürültülü açgözlü ve Engine v1 ağırlıkta, biraz da rastgele.
DEFAULT_POOL = [
    "greedy",
    "greedy",
    "greedy:3",
    "humanlike",
    "humanlike",
    "humanlike:1.0:0.05",
    "humanlike:2.5:0.2",
    "enginev1",
    "enginev1",
    "enginev1:100:1:3:3",
    "random",
]


def generate(
    games: int,
    out: Path,
    seed: int = 1,
    workers: int = os.cpu_count() or 1,
    pool: list[str] | None = None,
    points_per_game: float = 3.0,
    chunk_games: int = 500,
) -> dict:
    pool = pool or DEFAULT_POOL
    out.parent.mkdir(parents=True, exist_ok=True)
    chunks = []
    left = games
    i = 0
    while left > 0:
        n = min(chunk_games, left)
        chunks.append((n, seed * 1_000_003 + i))
        left -= n
        i += 1

    def run(chunk: tuple[int, int]) -> bytes:
        n, chunk_seed = chunk
        return oe.generate_opponent_dataset(pool, n, chunk_seed, points_per_game)

    t0 = time.perf_counter()
    records = 0
    with out.with_suffix(".bin").open("wb") as f, ThreadPoolExecutor(max_workers=workers) as ex:
        for data in ex.map(run, chunks):  # sıra korunur: çıktı belirlenimci
            f.write(data)
            records += len(data) // oe.OPPONENT_RECORD_SIZE
    meta = {
        "games": games,
        "seed": seed,
        "pool": pool,
        "points_per_game": points_per_game,
        "chunk_games": chunk_games,
        "records": records,
        "record_size": oe.OPPONENT_RECORD_SIZE,
        "feature_count": oe.OPPONENT_FEATURE_COUNT,
        "num_tile_types": oe.NUM_TILE_TYPES,
        "elapsed_s": round(time.perf_counter() - t0, 1),
    }
    out.with_suffix(".json").write_text(
        json.dumps(meta, indent=2, ensure_ascii=False), encoding="utf-8"
    )
    return meta


def main(argv: list[str] | None = None) -> None:
    ap = argparse.ArgumentParser(description="Rakip modeli eğitim verisi")
    ap.add_argument("--games", type=int, required=True)
    ap.add_argument(
        "--out", type=Path, required=True, help="uzantısız yol: <out>.bin ve <out>.json"
    )
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--workers", type=int, default=os.cpu_count() or 1)
    ap.add_argument("--points-per-game", type=float, default=3.0)
    ap.add_argument("--pool", type=str, default=None, help="virgülle bot tanımları")
    args = ap.parse_args(argv)
    pool = args.pool.split(",") if args.pool else None
    meta = generate(args.games, args.out, args.seed, args.workers, pool, args.points_per_game)
    print(json.dumps(meta, indent=2, ensure_ascii=False))


if __name__ == "__main__":
    main()
