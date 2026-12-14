"""Faz 6: sürüm ligi ve sürüm raporu.

Her motor sürümü her rakip tipinin üç kopyasına karşı duplicate deal ile oynar (aynı dağıtımlar,
4 rotasyon). Her hücrede sürümün kazanma oranı ve oyun başına puanı %95 güven aralığıyla raporlanır.
Güven aralıkları dağıtım bazında kümelenir (arena ile aynı). Her sürümün karar süresi ayrıca
ölçülür: koltuk 0'da sürüm, rakipler enginev1, tek iş parçacığı, her act() çağrısı.

Kullanım:
    uv run python -m sim.league --deals 2000 --json docs/raporlar/surum-ligi.json \\
        --md docs/raporlar/surum-ligi.md
"""

from __future__ import annotations

import argparse
import json
import math
import os
import time

import okey_engine as oe

from sim.arena import ArenaConfig, run_arena

# (etiket, tanım, açıklama). Faz 4 v2'si Faz 6 ayarından önceki varsayılanlardır.
VERSIONS: list[tuple[str, str, str]] = [
    ("random", "random", "Rastgele (Faz 1)"),
    ("greedy", "greedy", "Açgözlü (Faz 1)"),
    ("humanlike", "humanlike", "İnsansı (Faz 1)"),
    ("fast", "fast", "Hızlı rollout politikası (Faz 5)"),
    ("v1", "enginev1", "Engine v1 (Faz 3)"),
    ("v2-faz4", "enginev2(w2=1,w3=1,take=6,wait=30,def=0.5,live=0,late=0)", "Engine v2, Faz 4"),
    ("v2", "enginev2", "Engine v2, Faz 6 ayarlı (nihai)"),
]
OPPONENTS: list[tuple[str, str]] = [
    ("random", "random"),
    ("greedy", "greedy"),
    ("humanlike", "humanlike"),
    ("v1", "enginev1"),
]


def cell(spec: str, opp: str, deals: int, seed: int, workers: int) -> dict:
    cfg = ArenaConfig(
        lineup=[spec, opp, opp, opp],
        deals=deals,
        seed=seed,
        workers=workers,
        chunk_size=max(1, math.ceil(4 * deals / (3 * max(1, workers)))),
    )
    rep = run_arena(cfg)
    p = rep.players[0]
    return {
        "win_rate": p.win_rate,
        "win_ci": list(p.win_rate_ci),
        "score": p.avg_score,
        "score_ci": list(p.avg_score_ci),
        "games": p.games,
    }


def to_markdown(res: dict) -> str:
    lines = [
        "# Sürüm ligi",
        "",
        f"- Motor sürümü: {res['engine_version']}",
        f"- Her hücre: {res['deals']} dağıtım × 4 rotasyon, sürüm 1 koltukta, rakibin 3 kopyası; "
        f"tohum {res['seed']}",
        "- Karar süresi: koltuk 0'da sürüm, rakipler enginev1, "
        f"{res['timing_games']} oyun, tek iş parçacığı",
        "",
        "## Kazanma oranı (%95 GA; eşit güçte beklenen %25)",
        "",
        "| Sürüm | " + " | ".join(f"3×{o}" for o, _ in OPPONENTS) + " |",
        "|---|" + "---|" * len(OPPONENTS),
    ]
    for label, _spec, _desc in VERSIONS:
        row = res["cells"][label]
        cells = []
        for o, _ in OPPONENTS:
            c = row[o]
            lo, hi = c["win_ci"]
            cells.append(f"%{100 * c['win_rate']:.2f} ({100 * lo:.2f} – {100 * hi:.2f})")
        lines.append(f"| {label} | " + " | ".join(cells) + " |")
    lines += [
        "",
        "## Oyun başına puan (%95 GA)",
        "",
        "| Sürüm | " + " | ".join(f"3×{o}" for o, _ in OPPONENTS) + " |",
        "|---|" + "---|" * len(OPPONENTS),
    ]
    for label, _spec, _desc in VERSIONS:
        row = res["cells"][label]
        cells = []
        for o, _ in OPPONENTS:
            c = row[o]
            lo, hi = c["score_ci"]
            cells.append(f"{c['score']:+.3f} ({lo:+.3f} – {hi:+.3f})")
        lines.append(f"| {label} | " + " | ".join(cells) + " |")
    lines += [
        "",
        "## Karar süresi ve tanımlar",
        "",
        "| Sürüm | Açıklama | Tanım | ort | p99 |",
        "|---|---|---|---|---|",
    ]
    for label, _spec, desc in VERSIONS:
        t = res["timing"][label]
        lines.append(
            f"| {label} | {desc} | `{res['specs'][label]}` | "
            f"{t['mean_ms']:.3f} ms | {t['p99_ms']:.3f} ms |"
        )
    lines += ["", f"Süre: {res['elapsed_s']:.0f} sn."]
    return "\n".join(lines)


def main(argv: list[str] | None = None) -> dict:
    ap = argparse.ArgumentParser(description="Sürüm ligi")
    ap.add_argument("--deals", type=int, default=2000)
    ap.add_argument("--seed", type=int, default=60)
    ap.add_argument("--workers", type=int, default=os.cpu_count() or 1)
    ap.add_argument("--timing-games", type=int, default=50)
    ap.add_argument("--json")
    ap.add_argument("--md")
    args = ap.parse_args(argv)

    t0 = time.perf_counter()
    res = {
        "engine_version": oe.engine_version(),
        "deals": args.deals,
        "seed": args.seed,
        "timing_games": args.timing_games,
        "specs": {},
        "cells": {},
        "timing": {},
    }
    for label, spec, _ in VERSIONS:
        res["specs"][label] = oe.canonical_spec(spec) if spec.startswith("engine") else spec
        res["cells"][label] = {}
        for olabel, ospec in OPPONENTS:
            c = cell(spec, ospec, args.deals, args.seed, args.workers)
            res["cells"][label][olabel] = c
            print(
                f"[lig] {label} – 3×{olabel}: %{100 * c['win_rate']:.2f}, {c['score']:+.3f} puan",
                flush=True,
            )
        res["timing"][label] = oe.time_decisions(spec, "enginev1", games=args.timing_games)
    res["elapsed_s"] = time.perf_counter() - t0
    md = to_markdown(res)
    print(md)
    if args.json:
        with open(args.json, "w", encoding="utf-8", newline="\n") as f:
            json.dump(res, f, ensure_ascii=False, indent=2)
    if args.md:
        with open(args.md, "w", encoding="utf-8", newline="\n") as f:
            f.write(md + "\n")
    return res


if __name__ == "__main__":
    main()
