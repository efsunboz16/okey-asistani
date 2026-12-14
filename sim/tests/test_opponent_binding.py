"""Katman 3 (rakip modeli + Engine v2) Python bağlaması."""

import okey_engine as oe
import pytest

from sim.tests.test_engine_v1_binding import KEYS


def _midgame(seed: int, steps: int = 30) -> oe.Game:
    g = oe.Game(None, seed, 0)
    rng = oe.Rng(seed)
    greedy = oe.make_bot("greedy")
    for _ in range(steps):
        if g.finished:
            break
        seat = g.turn_seat
        g.apply(seat, greedy.act(g.observe(seat), rng))
    return g


def test_decide_v2_returns_legal_action_and_known_key():
    g = oe.Game(None, 5, 0)
    rng = oe.Rng(5)
    greedy = oe.make_bot("greedy")
    checked = 0
    while not g.finished and checked < 40:
        seat = g.turn_seat
        obs = g.observe(seat, True)
        d = oe.decide_v2(obs)
        assert d["explanation_key"] in KEYS | {"at_savunma"}
        assert g.is_legal(seat, d["action"])
        if d["action"].type == oe.ActionType.Discard:
            assert d["action"].tile != g.okey
        g.apply(seat, greedy.act(g.observe(seat), rng))
        checked += 1
    assert checked > 10


def test_enginev2_bot_is_available():
    bot = oe.make_bot("enginev2")
    assert bot.name == "enginev2"
    assert bot.needs_events is True


def test_predict_opponent_shapes_and_certainties():
    g = _midgame(11)
    obs = g.observe(0, True)
    for opp in (1, 2, 3):
        p = oe.predict_opponent(obs, opp)
        assert len(p["hold"]) == len(p["wait"]) == oe.NUM_TILE_TYPES
        assert sum(p["deficiency"]) == pytest.approx(1.0)
        assert p["close"] == pytest.approx(p["deficiency"][0] + p["deficiency"][1])
        assert all(0.0 <= q <= 1.0 for q in p["hold"] + p["wait"])
    with pytest.raises(ValueError):
        oe.predict_opponent(obs, 0)


def test_opponent_dataset_records():
    data = oe.generate_opponent_dataset(["greedy", "random"], 10, 1, 4.0)
    assert len(data) > 0
    assert len(data) % oe.OPPONENT_RECORD_SIZE == 0
    assert data == oe.generate_opponent_dataset(["greedy", "random"], 10, 1, 4.0)


def test_opponent_model_probabilities():
    g = _midgame(13)
    obs = g.observe(0, True)
    model = oe.OpponentModel.from_observation(obs, 64, 1, True)
    assert model.particle_count == 64
    assert 0 < model.effective_sample_size <= 64
    probs = model.hold_probabilities()
    assert len(probs) == 4
    for opp in (1, 2, 3):
        assert all(0.0 <= q <= 1.0 for q in probs[opp])
        assert 0.0 <= model.deficiency_at_most(opp, 1) <= 1.0
