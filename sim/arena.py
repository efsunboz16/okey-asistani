"""Arena: botlar arası turnuva, duplicate deal ve metrikler.

Oyunlar tamamen C++'ta oynanır (`okey_engine.play_games`, GIL'i bırakır); paralellik
iş parçacıklarıyla sağlanır.

Duplicate deal: her dağıtım 4 rotasyonla oynanır. Rotasyon r'de oyuncu p, (p + r) % 4
koltuğuna oturur; böylece her oyuncu aynı eli her koltuktan oynar ve şans varyansı azalır.

Güven aralıkları dağıtım bazında kümelenir: bir dağıtımın rotasyonları birbirinden bağımsız
olmadığından her dağıtım tek bir gözlem (rotasyon ortalaması) sayılır.

Kullanım:
    python -m sim.arena --lineup greedy,random,random,random --deals 5000 --workers 8
"""

from __future__ import annotations

import argparse
import json
import math
import os
import sys
import threading
import time
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from dataclasses import asdict, dataclass, field

import okey_engine as oe

from sim.rules import load_profile, validate_profile

MASK64 = (1 << 64) - 1
Z95 = 1.959963984540054


@dataclass
class ArenaConfig:
    lineup: list[str] = field(default_factory=list)
    deals: int = 100
    duplicate: bool = True
    seed: int = 0
    workers: int = 1
    check_invariants: bool = False
    rules: str | dict | None = None  # profil adı, profil sözlüğü ya da None (klasik)
    max_turns: int = 1000
    chunk_size: int = 250
    progress: bool = False  # her iş birimi bitince stderr'e ilerleme satırı


def _mean_ci(values: list[float]) -> tuple[float, tuple[float, float]]:
    n = len(values)
    if n == 0:
        return 0.0, (0.0, 0.0)
    mean = sum(values) / n
    if n < 2:
        return mean, (mean, mean)
    var = sum((v - mean) ** 2 for v in values) / (n - 1)
    half = Z95 * math.sqrt(var / n)
    return mean, (mean - half, mean + half)


@dataclass
class _Stats:
    """Bir oyuncu ya da aynı bot türünden oyuncular grubu için metrikler."""

    games: int = 0
    wins: int = 0
    total_score: int = 0
    finish_turn_sum: int = 0
    per_deal_win: list[float] = field(default_factory=list)
    per_deal_score: list[float] = field(default_factory=list)

    @property
    def win_rate(self) -> float:
        return self.wins / self.games if self.games else 0.0

    @property
    def win_rate_ci(self) -> tuple[float, float]:
        return _mean_ci(self.per_deal_win)[1]

    @property
    def avg_score(self) -> float:
        return self.total_score / self.games if self.games else 0.0

    @property
    def avg_score_ci(self) -> tuple[float, float]:
        return _mean_ci(self.per_deal_score)[1]

    @property
    def avg_finish_turn(self) -> float:
        return self.finish_turn_sum / self.wins if self.wins else 0.0


@dataclass
class PlayerStats(_Stats):
    index: int = 0
    spec: str = ""
    label: str = ""
    seat_counts: list[int] = field(default_factory=lambda: [0, 0, 0, 0])


@dataclass
class SpecStats(_Stats):
    spec: str = ""
    players: int = 0


@dataclass
class ArenaReport:
    config: ArenaConfig
    games: int
    berabere: int
    aborted: int
    win_types: dict[str, int]
    avg_turns: float
    players: list[PlayerStats]
    elapsed_s: float

    def by_spec(self) -> list[SpecStats]:
        out: dict[str, SpecStats] = {}
        members: dict[str, list[PlayerStats]] = {}
        for p in self.players:
            members.setdefault(p.spec, []).append(p)
        for spec, group in members.items():
            s = SpecStats(spec=spec, players=len(group))
            for p in group:
                s.games += p.games
                s.wins += p.wins
                s.total_score += p.total_score
                s.finish_turn_sum += p.finish_turn_sum
            n_deals = len(group[0].per_deal_win)
            s.per_deal_win = [
                sum(p.per_deal_win[i] for p in group) / len(group) for i in range(n_deals)
            ]
            s.per_deal_score = [
                sum(p.per_deal_score[i] for p in group) / len(group) for i in range(n_deals)
            ]
            out[spec] = s
        return list(out.values())

    @property
    def games_per_minute(self) -> float:
        return self.games / self.elapsed_s * 60 if self.elapsed_s > 0 else float("inf")

    def to_markdown(self) -> str:
        c = self.config
        lines = [
            f"Dizilim: `{', '.join(c.lineup)}` · dağıtım: {c.deals} · "
            f"duplicate: {'evet' if c.duplicate else 'hayır'} · seed: {c.seed}",
            "",
            f"Oyun: {self.games} · bitiş: {self.games - self.berabere - self.aborted} · "
            f"berabere: {self.berabere} ({self.berabere / max(self.games, 1):.1%}) · "
            f"iptal: {self.aborted} · ort. tur: {self.avg_turns:.1f}",
            f"Bitiş türleri: {', '.join(f'{k}={v}' for k, v in sorted(self.win_types.items()))}",
            f"Süre: {self.elapsed_s:.2f} sn · {self.games_per_minute:,.0f} oyun/dk",
            "",
            "| Oyuncu | Oyun | Kazanma (%95 GA) | Ort. puan (%95 GA) | Ort. bitiş turu |",
            "|---|---:|---|---|---:|",
        ]
        for p in self.players:
            lo, hi = p.win_rate_ci
            slo, shi = p.avg_score_ci
            lines.append(
                f"| {p.label} | {p.games} | {p.win_rate:.2%} ({lo:.2%} – {hi:.2%}) | "
                f"{p.avg_score:+.3f} ({slo:+.3f} – {shi:+.3f}) | {p.avg_finish_turn:.1f} |"
            )
        specs = self.by_spec()
        if len(specs) < len(self.players):
            lines += [
                "",
                "| Bot türü | Oyun | Kazanma (%95 GA) | Ort. puan (%95 GA) |",
                "|---|---:|---|---|",
            ]
            for s in specs:
                lo, hi = s.win_rate_ci
                slo, shi = s.avg_score_ci
                lines.append(
                    f"| {s.spec} | {s.games} | {s.win_rate:.2%} ({lo:.2%} – {hi:.2%}) | "
                    f"{s.avg_score:+.3f} ({slo:+.3f} – {shi:+.3f}) |"
                )
        return "\n".join(lines)

    def to_dict(self) -> dict:
        def stats(s: _Stats) -> dict:
            return {
                "games": s.games,
                "wins": s.wins,
                "win_rate": s.win_rate,
                "win_rate_ci": list(s.win_rate_ci),
                "avg_score": s.avg_score,
                "avg_score_ci": list(s.avg_score_ci),
                "avg_finish_turn": s.avg_finish_turn,
            }

        return {
            "config": asdict(self.config),
            "games": self.games,
            "berabere": self.berabere,
            "aborted": self.aborted,
            "win_types": self.win_types,
            "avg_turns": self.avg_turns,
            "elapsed_s": self.elapsed_s,
            "games_per_minute": self.games_per_minute,
            "players": [
                {"label": p.label, "spec": p.spec, "seat_counts": p.seat_counts, **stats(p)}
                for p in self.players
            ],
            "by_spec": [{"spec": s.spec, "players": s.players, **stats(s)} for s in self.by_spec()],
        }


def deal_params(seed: int, i: int) -> tuple[int, int, int]:
    """Dağıtım i için (deal_seed, starting_seat, bot_seed). Başlayan koltuk dengeli dağılır."""
    deal_seed = (seed * 0x9E3779B97F4A7C15 + i) & MASK64
    return deal_seed, i % 4, (deal_seed ^ 0xD1B54A32D192ED03) & MASK64


def _labels(lineup: list[str]) -> list[str]:
    counts = Counter(lineup)
    seen: Counter = Counter()
    labels = []
    for spec in lineup:
        seen[spec] += 1
        labels.append(f"{spec}#{seen[spec]}" if counts[spec] > 1 else spec)
    return labels


def resolve_rules(rules: str | dict | None) -> oe.RulesProfile | None:
    """Profil adını ya da sözlüğünü doğrulayıp C++ profiline çevirir; None klasik demektir."""
    if rules is None:
        return None
    data = load_profile(rules) if isinstance(rules, str) else validate_profile(rules)
    return oe.rules_from_dict(data)


def run_arena(cfg: ArenaConfig) -> ArenaReport:
    if len(cfg.lineup) != 4:
        raise ValueError("lineup tam 4 bot içermeli")
    rules = resolve_rules(cfg.rules)

    rotations = range(4) if cfg.duplicate else range(1)
    deals = [deal_params(cfg.seed, i) for i in range(cfg.deals)]

    # İş birimleri: (rotasyon, parça başlangıcı)
    tasks = []
    for r in rotations:
        specs = [cfg.lineup[(s - r) % 4] for s in range(4)]  # koltuk s'deki oyuncu (s - r) % 4
        for start in range(0, len(deals), cfg.chunk_size):
            tasks.append((r, start, specs, deals[start : start + cfg.chunk_size]))

    total_games = sum(len(t[3]) for t in tasks)
    done = [0, 0]  # [biten iş birimi, biten oyun]
    lock = threading.Lock()

    def run(task):
        r, start, specs, chunk = task
        results = oe.play_games(specs, chunk, rules, cfg.check_invariants, cfg.max_turns)
        if cfg.progress:
            with lock:
                done[0] += 1
                done[1] += len(chunk)
                print(
                    f"[arena] {done[1]}/{total_games} oyun · {done[0]}/{len(tasks)} parça · "
                    f"{time.perf_counter() - t0:.0f} s",
                    file=sys.stderr,
                    flush=True,
                )
        return r, start, results

    t0 = time.perf_counter()
    if cfg.workers > 1:
        with ThreadPoolExecutor(max_workers=cfg.workers) as pool:
            outputs = list(pool.map(run, tasks))
    else:
        outputs = [run(t) for t in tasks]
    elapsed = time.perf_counter() - t0

    n_rot = len(rotations)
    labels = _labels(cfg.lineup)
    players = [
        PlayerStats(
            index=p,
            spec=cfg.lineup[p],
            label=labels[p],
            per_deal_win=[0.0] * cfg.deals,
            per_deal_score=[0.0] * cfg.deals,
        )
        for p in range(4)
    ]
    games = berabere = aborted = turns_sum = 0
    win_types: Counter = Counter()

    for r, start, results in sorted(outputs, key=lambda o: (o[0], o[1])):
        for k, res in enumerate(results):
            i = start + k
            games += 1
            turns_sum += res.turns
            if res.outcome == oe.Outcome.Berabere:
                berabere += 1
            elif res.outcome == oe.Outcome.Aborted:
                aborted += 1
            else:
                win_types[res.win_type.name] += 1
            for seat in range(4):
                p = players[(seat - r) % 4]
                p.games += 1
                p.seat_counts[seat] += 1
                score = res.score_delta[seat]
                p.total_score += score
                p.per_deal_score[i] += score / n_rot
                if res.outcome == oe.Outcome.Win and res.winner == seat:
                    p.wins += 1
                    p.finish_turn_sum += res.turns
                    p.per_deal_win[i] += 1 / n_rot

    return ArenaReport(
        config=cfg,
        games=games,
        berabere=berabere,
        aborted=aborted,
        win_types=dict(win_types),
        avg_turns=turns_sum / games if games else 0.0,
        players=players,
        elapsed_s=elapsed,
    )


def main(argv: list[str] | None = None) -> ArenaReport:
    ap = argparse.ArgumentParser(description="Okey bot arenası")
    ap.add_argument("--lineup", required=True, help="4 bot, virgülle: greedy,random,random,random")
    ap.add_argument("--deals", type=int, default=1000)
    ap.add_argument("--no-duplicate", action="store_true", help="rotasyonsuz (her dağıtım 1 oyun)")
    ap.add_argument("--seed", type=int, default=0)
    ap.add_argument("--workers", type=int, default=os.cpu_count() or 1)
    ap.add_argument("--rules", default=None, help="kural profili adı (rules/<ad>.yaml)")
    ap.add_argument("--check-invariants", action="store_true", help="her hamlede taş korunumu")
    ap.add_argument("--json", help="raporu JSON olarak yaz")
    ap.add_argument("--md", help="raporu markdown olarak yaz")
    ap.add_argument(
        "--chunk-size", type=int, default=250, help="iş birimi başına dağıtım (yük dengesi)"
    )
    ap.add_argument("--progress", action="store_true", help="ilerlemeyi stderr'e yaz")
    args = ap.parse_args(argv)

    cfg = ArenaConfig(
        lineup=[s.strip() for s in args.lineup.split(",")],
        deals=args.deals,
        duplicate=not args.no_duplicate,
        seed=args.seed,
        workers=args.workers,
        check_invariants=args.check_invariants,
        rules=args.rules,
        chunk_size=args.chunk_size,
        progress=args.progress,
    )
    if cfg.chunk_size < 1:
        ap.error("--chunk-size en az 1 olmalı")
    report = run_arena(cfg)
    md = report.to_markdown()
    print(md)
    if args.json:
        with open(args.json, "w", encoding="utf-8") as f:
            json.dump(report.to_dict(), f, ensure_ascii=False, indent=2)
    if args.md:
        with open(args.md, "w", encoding="utf-8") as f:
            f.write(md + "\n")
    return report


if __name__ == "__main__":
    main()
