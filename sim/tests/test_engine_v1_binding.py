"""Katman 2 (tracker + Engine v1) Python bağlaması."""

import okey_engine as oe

from sim.arena import ArenaConfig, run_arena
from sim.game import play_python

KEYS = {
    "gosterge_goster",
    "bitir_normal",
    "bitir_okey_atarak",
    "bitir_cift",
    "bitir_okey_atarak_cift",
    "al_okey",
    "al_bitiriyor",
    "al_eksik_azaliyor",
    "al_ilerleten_artiyor",
    "al_zorunlu",
    "cek_desteden",
    "at_en_az_eksik",
    "at_ilerleten_en_cok",
    "at_tehlikeden_kacin",
    "at_zorunlu",
}


def test_engine_bot_needs_events():
    assert oe.make_bot("enginev1").needs_events is True
    assert oe.make_bot("greedy").needs_events is False


def test_python_loop_matches_cpp_loop():
    specs = ["enginev1", "greedy", "greedy", "greedy"]
    for seed in range(5):
        bots = [oe.make_bot(s) for s in specs]
        py = play_python(bots, deal_seed=seed, starting_seat=seed % 4, bot_seed=seed * 7)
        cpp = oe.play_game(specs, seed, seed % 4, seed * 7)
        assert (py.outcome, py.winner, py.turns, py.score_delta) == (
            cpp.outcome,
            cpp.winner,
            cpp.turns,
            cpp.score_delta,
        )


def test_decide_v1_returns_legal_action_and_known_key():
    g = oe.Game(None, 3, 0)
    rng = oe.Rng(3)
    greedy = oe.make_bot("greedy")
    checked = 0
    while not g.finished and checked < 40:
        seat = g.turn_seat
        obs = g.observe(seat, True)
        d = oe.decide_v1(obs)
        assert d["explanation_key"] in KEYS
        assert g.is_legal(seat, d["action"])
        if d["action"].type == oe.ActionType.Discard:
            assert d["action"].tile != g.okey
            assert d["discards"][0]["tile"] == d["action"].tile
        checked += 1
        g.apply(seat, greedy.act(g.observe(seat), rng))
    assert checked > 10


def test_tracker_counts_and_manual_events():
    g = oe.Game(None, 5, 0)
    obs = g.observe(1, True)
    tr = oe.Tracker.from_observation(obs)
    assert tr.gosterge == g.gosterge
    assert tr.draw_pile_count == oe.initial_pile_count() == 48
    unseen = tr.unseen(obs.hand)
    assert len(unseen) == oe.NUM_TILE_TYPES
    # 106 taş - elim (14) - gösterge (1) = 91 görünmeyen
    assert sum(unseen) == oe.TOTAL_TILES - len(obs.hand) - 1

    manual = oe.Tracker(0, 48)
    manual.apply(oe.Event(oe.EventType.Deal, -1, 7))
    manual.apply(oe.Event(oe.EventType.Discard, 0, 20, 0))
    manual.apply(oe.Event(oe.EventType.TakeDiscard, 1, 20, 1))
    assert manual.known_in_hand(1)[20] == 1
    assert manual.taken_by(1) == [20]
    assert manual.table_discards(0) == []


def test_arena_accepts_engine_lineup():
    report = run_arena(
        ArenaConfig(lineup=["enginev1", "greedy", "greedy", "greedy"], deals=4, seed=1, workers=1)
    )
    assert report.games == 16
    assert report.aborted == 0
