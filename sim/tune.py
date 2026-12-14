"""Faz 6: Engine v2 parametre ayarı (CMA-ES, duplicate deal).

Motorun ağırlıkları tek vektörde toplanır (SPACE). Her ağırlık [lo, hi] aralığından [0, 1]'e
ölçeklenir. CMA-ES bu birim küpte arar.

Amaç: adayın 3×`--opponent` rakibe karşı duplicate deal'de oyun başına ortalama puanı (büyük daha
iyi). Bir nesildeki tüm adaylar aynı dağıtımlarda oynar (ortak rastgele sayılar). Nesiller arasında
dağıtımlar değişir, yani ayar tek bir dağıtım kümesine uymaz.

Sonunda adaylar yeni dağıtımlarda doğrulanır. Adaylar, CMA ortalaması ve son üç neslin en iyileri.
Her biri varsayılan v2 ile aynı dağıtımlarda eşli karşılaştırılır. Seçilen aday, seçimin iyimserliği
(kazananın laneti) düşsün diye bir kez daha, başka dağıtımlarda teyit edilir.

Kullanım (numpy gerekir: uv sync --group ml):
    uv run --group ml python -m sim.tune --generations 20 --deals 1000 --out data/tune/v2
"""

from __future__ import annotations

import argparse
import json
import math
import os
import time
from dataclasses import dataclass

import numpy as np

from sim.arena import ArenaConfig, run_arena


@dataclass(frozen=True)
class Param:
    key: str  # engine_spec anahtarı
    lo: float
    hi: float
    default: float
    integer: bool = False


# w1 (eksik ağırlığı) 100'de sabit: atış skoru ölçekten bağımsız, yalnız oranlar önemli.
# live (canlı ilerleten) kapalı: Faz 4 kahin ölçümünde bile kazandırmadı.
SPACE: tuple[Param, ...] = (
    Param("w2", 0.0, 4.0, 1.0),  # ilerleten görünmeyen taş başına
    Param("w3", 0.0, 4.0, 1.0),  # basit tehlike
    Param("take", -6, 14, 6, integer=True),  # aynı eksikte almak için gereken ek ilerleten
    Param("wait", 0.0, 100.0, 30.0),  # sağdakinin bitiren taşı olasılığı
    Param("def", 0.05, 1.0, 0.5),  # savunma eşiği
    Param("late", 0.0, 4.0, 0.0),  # tehlikenin oyun sonuna doğru büyümesi
)


def encode(values: dict) -> np.ndarray:
    return np.array([(values[p.key] - p.lo) / (p.hi - p.lo) for p in SPACE], dtype=float)


def decode(z: np.ndarray) -> dict:
    out = {}
    for p, u in zip(SPACE, np.clip(z, 0.0, 1.0), strict=True):
        x = p.lo + float(u) * (p.hi - p.lo)
        out[p.key] = int(round(x)) if p.integer else x
    return out


def spec_of(values: dict) -> str:
    parts = []
    for p in SPACE:
        v = values[p.key]
        parts.append(f"{p.key}={v}" if p.integer else f"{p.key}={v:.6g}")
    return "enginev2(" + ",".join(parts) + ")"


class CMAES:
    """(μ/μ_w, λ)-CMA-ES; Hansen'in 'The CMA Evolution Strategy: A Tutorial' varsayılanları.
    tell(): küçük değer daha iyi."""

    def __init__(self, mean: np.ndarray, sigma: float, popsize: int | None = None, seed: int = 0):
        n = len(mean)
        self.n = n
        self.mean = np.array(mean, dtype=float)
        self.sigma = float(sigma)
        self.lam = popsize or 4 + int(3 * math.log(n))
        self.mu = self.lam // 2
        w = math.log(self.mu + 0.5) - np.log(np.arange(1, self.mu + 1))
        self.w = w / w.sum()
        self.mueff = 1.0 / np.sum(self.w**2)
        self.cc = (4 + self.mueff / n) / (n + 4 + 2 * self.mueff / n)
        self.cs = (self.mueff + 2) / (n + self.mueff + 5)
        self.c1 = 2 / ((n + 1.3) ** 2 + self.mueff)
        self.cmu = min(
            1 - self.c1, 2 * (self.mueff - 2 + 1 / self.mueff) / ((n + 2) ** 2 + self.mueff)
        )
        self.damps = 1 + 2 * max(0.0, math.sqrt((self.mueff - 1) / (n + 1)) - 1) + self.cs
        self.chin = math.sqrt(n) * (1 - 1 / (4 * n) + 1 / (21 * n * n))
        self.pc = np.zeros(n)
        self.ps = np.zeros(n)
        self.C = np.eye(n)
        self.B = np.eye(n)
        self.D = np.ones(n)
        self.gen = 0
        self.rng = np.random.default_rng(seed)

    def ask(self) -> list[np.ndarray]:
        z = self.rng.standard_normal((self.lam, self.n))
        return [self.mean + self.sigma * (self.B @ (self.D * zi)) for zi in z]

    def tell(self, xs: list[np.ndarray], fitness: list[float]) -> None:
        order = np.argsort(fitness, kind="stable")
        x = np.array([xs[i] for i in order[: self.mu]])
        old = self.mean
        self.mean = self.w @ x
        y = (self.mean - old) / self.sigma
        c_inv_sqrt = self.B @ np.diag(1 / self.D) @ self.B.T
        self.ps = (1 - self.cs) * self.ps + math.sqrt(self.cs * (2 - self.cs) * self.mueff) * (
            c_inv_sqrt @ y
        )
        self.gen += 1
        hsig = np.linalg.norm(self.ps) / math.sqrt(
            1 - (1 - self.cs) ** (2 * self.gen)
        ) / self.chin < 1.4 + 2 / (self.n + 1)
        self.pc = (1 - self.cc) * self.pc + hsig * math.sqrt(
            self.cc * (2 - self.cc) * self.mueff
        ) * y
        artmp = (x - old) / self.sigma
        self.C = (
            (1 - self.c1 - self.cmu) * self.C
            + self.c1 * (np.outer(self.pc, self.pc) + (1 - hsig) * self.cc * (2 - self.cc) * self.C)
            + self.cmu * artmp.T @ np.diag(self.w) @ artmp
        )
        self.sigma *= math.exp((self.cs / self.damps) * (np.linalg.norm(self.ps) / self.chin - 1))
        self.C = np.triu(self.C) + np.triu(self.C, 1).T
        d2, self.B = np.linalg.eigh(self.C)
        self.D = np.sqrt(np.maximum(d2, 1e-20))


def evaluate(spec: str, opponent: str, deals: int, seed: int, workers: int) -> dict:
    """Adayın 3×rakibe karşı duplicate deal sonucu: oyun başına puan, kazanma, dağıtım puanları."""
    cfg = ArenaConfig(
        lineup=[spec, opponent, opponent, opponent],
        deals=deals,
        seed=seed,
        workers=workers,
        chunk_size=max(1, math.ceil(4 * deals / (3 * max(1, workers)))),  # ~3 iş/çekirdek
    )
    rep = run_arena(cfg)
    p = rep.players[0]
    return {
        "score": p.total_score / p.games,
        "win_rate": p.win_rate,
        "per_deal_score": p.per_deal_score,
    }


def paired(a: list[float], b: list[float]) -> tuple[float, float]:
    """Eşli farkın ortalaması ve standart hatası (dağıtım başına)."""
    d = np.asarray(a) - np.asarray(b)
    return float(d.mean()), float(d.std(ddof=1) / math.sqrt(len(d)))


def main(argv: list[str] | None = None) -> dict:
    ap = argparse.ArgumentParser(description="Engine v2 CMA-ES ayarı")
    ap.add_argument("--generations", type=int, default=20)
    ap.add_argument("--deals", type=int, default=1000, help="aday başına dağıtım (×4 rotasyon)")
    ap.add_argument("--popsize", type=int, default=None)
    ap.add_argument("--sigma", type=float, default=0.2, help="birim küpte başlangıç adımı")
    ap.add_argument("--opponent", default="enginev1")
    ap.add_argument("--validate-deals", type=int, default=5000)
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--workers", type=int, default=os.cpu_count() or 1)
    ap.add_argument("--out", default="data/tune/v2")
    args = ap.parse_args(argv)

    os.makedirs(args.out, exist_ok=True)
    log_path = os.path.join(args.out, "log.jsonl")
    defaults = {p.key: p.default for p in SPACE}
    es = CMAES(encode(defaults), args.sigma, args.popsize, seed=args.seed)
    t0 = time.perf_counter()
    finalists: list[dict] = []
    with open(log_path, "w", encoding="utf-8", newline="\n") as log:
        for gen in range(args.generations):
            seed = 1_000_000 * args.seed + gen  # nesil başına yeni dağıtımlar, nesil içinde ortak
            xs = es.ask()
            results = []
            for x in xs:
                vals = decode(x)
                r = evaluate(spec_of(vals), args.opponent, args.deals, seed, args.workers)
                results.append((vals, r))
            # Aynı dağıtımlarda CMA ortalaması da ölçülür (ilerlemeyi izlemek için).
            mean_vals = decode(es.mean)
            mean_r = evaluate(spec_of(mean_vals), args.opponent, args.deals, seed, args.workers)
            es.tell(xs, [-r["score"] for _, r in results])
            best_vals, best_r = max(results, key=lambda t: t[1]["score"])
            rec = {
                "gen": gen,
                "elapsed_s": round(time.perf_counter() - t0, 1),
                "sigma": es.sigma,
                "mean": {
                    "spec": spec_of(mean_vals),
                    "score": mean_r["score"],
                    "win_rate": mean_r["win_rate"],
                },
                "best": {
                    "spec": spec_of(best_vals),
                    "score": best_r["score"],
                    "win_rate": best_r["win_rate"],
                },
                "candidates": [
                    {"spec": spec_of(v), "score": r["score"], "win_rate": r["win_rate"]}
                    for v, r in results
                ],
            }
            log.write(json.dumps(rec, ensure_ascii=False) + "\n")
            log.flush()
            print(
                f"[tune] nesil {gen + 1}/{args.generations} · ort {mean_r['score']:+.4f} "
                f"({mean_r['win_rate']:.2%}) · en iyi {best_r['score']:+.4f} · σ {es.sigma:.3f} · "
                f"{rec['elapsed_s']:.0f} s",
                flush=True,
            )
            if gen >= args.generations - 3:
                finalists.append(best_vals)
    finalists.append(decode(es.mean))

    # Doğrulama: yeni dağıtımlarda, varsayılan v2 ile eşli.
    vseed = 9_000_000 + args.seed
    base = evaluate(spec_of(defaults), args.opponent, args.validate_deals, vseed, args.workers)
    checked = []
    for vals in finalists:
        r = evaluate(spec_of(vals), args.opponent, args.validate_deals, vseed, args.workers)
        diff, se = paired(r["per_deal_score"], base["per_deal_score"])
        checked.append(
            {
                "spec": spec_of(vals),
                "values": vals,
                "score": r["score"],
                "win_rate": r["win_rate"],
                "diff_vs_default": diff,
                "se": se,
            }
        )
        print(
            f"[tune] doğrulama {spec_of(vals)}: {r['score']:+.4f} ({r['win_rate']:.2%}), "
            f"varsayılana fark {diff:+.4f} ± {se:.4f}",
            flush=True,
        )
    best = max(checked, key=lambda c: c["score"])
    # Seçim aynı dağıtımlarda yapıldı (kazananın laneti): sonuç yeni dağıtımlarda yeniden ölçülür.
    cseed = 9_500_000 + args.seed
    base2 = evaluate(spec_of(defaults), args.opponent, args.validate_deals, cseed, args.workers)
    r2 = evaluate(best["spec"], args.opponent, args.validate_deals, cseed, args.workers)
    diff2, se2 = paired(r2["per_deal_score"], base2["per_deal_score"])
    confirm = {
        "score": r2["score"],
        "win_rate": r2["win_rate"],
        "default_score": base2["score"],
        "default_win_rate": base2["win_rate"],
        "diff_vs_default": diff2,
        "se": se2,
    }
    print(
        f"[tune] teyit: {r2['score']:+.4f} ({r2['win_rate']:.2%}) — varsayılan "
        f"{base2['score']:+.4f} ({base2['win_rate']:.2%}), fark {diff2:+.4f} ± {se2:.4f}",
        flush=True,
    )
    summary = {
        "space": [p.__dict__ for p in SPACE],
        "args": vars(args),
        "default": {
            "spec": spec_of(defaults),
            "score": base["score"],
            "win_rate": base["win_rate"],
        },
        "validated": checked,
        "best": best,
        "confirm": confirm,
        "elapsed_s": round(time.perf_counter() - t0, 1),
    }
    with open(os.path.join(args.out, "summary.json"), "w", encoding="utf-8", newline="\n") as f:
        json.dump(summary, f, ensure_ascii=False, indent=2)
    print(f"[tune] en iyi: {best['spec']}", flush=True)
    return summary


if __name__ == "__main__":
    main()
