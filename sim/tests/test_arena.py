"""Arena: turnuva, duplicate deal ve metrikler."""

import pytest

from sim.arena import ArenaConfig, run_arena


def test_duplicate_deal_rotates_every_player_through_every_seat():
    cfg = ArenaConfig(
        lineup=["greedy", "random", "random", "random"], deals=20, duplicate=True, seed=1
    )
    report = run_arena(cfg)
    assert report.games == 80
    for p in report.players:
        assert p.games == 80
        assert sorted(p.seat_counts) == [20, 20, 20, 20]


def test_without_duplicate_each_deal_is_one_game():
    cfg = ArenaConfig(lineup=["greedy"] * 4, deals=25, duplicate=False, seed=2)
    report = run_arena(cfg)
    assert report.games == 25


def test_same_seed_same_report():
    cfg = ArenaConfig(
        lineup=["greedy", "humanlike", "random", "greedy"], deals=30, seed=3, workers=3
    )
    a = run_arena(cfg)
    b = run_arena(ArenaConfig(**{**cfg.__dict__, "workers": 1}))
    assert [(p.wins, p.total_score) for p in a.players] == [
        (p.wins, p.total_score) for p in b.players
    ]


def test_metrics_are_consistent():
    cfg = ArenaConfig(lineup=["greedy"] * 4, deals=50, duplicate=True, seed=4)
    report = run_arena(cfg)
    total_wins = sum(p.wins for p in report.players)
    assert total_wins + report.berabere + report.aborted == report.games
    for p in report.players:
        assert 0.0 <= p.win_rate <= 1.0
        lo, hi = p.win_rate_ci
        assert lo <= p.win_rate <= hi
        if p.wins:
            assert p.avg_finish_turn > 0


def test_spec_summary_aggregates_identical_bots():
    cfg = ArenaConfig(lineup=["greedy", "random", "random", "random"], deals=10, seed=5)
    report = run_arena(cfg)
    by_spec = {s.spec: s for s in report.by_spec()}
    assert by_spec["random"].games == 3 * by_spec["greedy"].games


def test_invariant_checking_runs():
    cfg = ArenaConfig(lineup=["random"] * 4, deals=10, seed=6, check_invariants=True)
    assert run_arena(cfg).games == 40


def test_lineup_must_have_four_bots():
    with pytest.raises(ValueError):
        run_arena(ArenaConfig(lineup=["greedy"] * 3, deals=1))


def test_progress_reports_every_task_and_does_not_change_result(capsys):
    base = ArenaConfig(lineup=["greedy", "random", "random", "random"], deals=12, seed=7)
    quiet = run_arena(base)
    capsys.readouterr()
    loud = run_arena(ArenaConfig(**{**base.__dict__, "chunk_size": 5, "progress": True}))
    lines = [ln for ln in capsys.readouterr().err.splitlines() if ln.strip()]
    # 4 rotasyon × 3 parça (5+5+2) = 12 iş birimi; sonuncusu tamamını bildirir
    assert len(lines) == 12
    assert "48/48" in lines[-1]
    assert [(p.wins, p.total_score) for p in loud.players] == [
        (p.wins, p.total_score) for p in quiet.players
    ]


def test_cli_chunk_size_and_progress(capsys):
    from sim.arena import main

    report = main(
        [
            "--lineup",
            "greedy,random,random,random",
            "--deals",
            "6",
            "--chunk-size",
            "2",
            "--progress",
            "--workers",
            "2",
            "--seed",
            "8",
        ]
    )
    assert report.config.chunk_size == 2
    assert report.games == 24
    assert "24/24" in capsys.readouterr().err
