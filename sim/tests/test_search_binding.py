"""Katman 4 (arama + Engine v3) Python bağlaması."""

import okey_engine as oe
import pytest

from sim.tests.test_engine_v1_binding import KEYS

V3_KEYS = KEYS | {"at_savunma", "arama_atis", "arama_al", "arama_cek", "arama_bekle"}


def test_decide_v3_returns_legal_action_and_search_values():
    g = oe.Game(None, 7, 0)
    rng = oe.Rng(7)
    greedy = oe.make_bot("greedy")
    searched = 0
    for _ in range(40):
        if g.finished:
            break
        seat = g.turn_seat
        obs = g.observe(seat, True)
        d = oe.decide_v3(obs, candidates=3, worlds=6, z=0.0)
        assert d["explanation_key"] in V3_KEYS
        assert g.is_legal(seat, d["action"])
        if d["search"]:
            searched += 1
            means = [c["mean"] for c in d["search"]]
            assert means == sorted(means, reverse=True)
            assert all(c["n"] == 6 for c in d["search"])
            assert any(c["action"] == d["action"] for c in d["search"])
        g.apply(seat, greedy.act(g.observe(seat), rng))
    assert searched > 5


def test_decide_v3_is_deterministic_and_thread_independent():
    g = oe.Game(None, 9, 0)
    rng = oe.Rng(9)
    greedy = oe.make_bot("greedy")
    while g.turn_index < 10 or g.phase != oe.Phase.Discard:
        g.apply(g.turn_seat, greedy.act(g.observe(g.turn_seat), rng))
    obs = g.observe(g.turn_seat, True)
    a = oe.decide_v3(obs, worlds=12, threads=1)
    b = oe.decide_v3(obs, worlds=12, threads=3)
    assert a["action"] == b["action"]
    assert [c["mean"] for c in a["search"]] == [c["mean"] for c in b["search"]]


def test_decide_v3_rejects_bad_parameters():
    obs = oe.Game(None, 1, 0).observe(0, True)
    with pytest.raises(ValueError):
        oe.decide_v3(obs, worlds=0)


def test_search_bots_are_available():
    assert oe.make_bot("enginev3").name == "enginev3"
    assert oe.make_bot("enginev3:4:16:2:0").needs_events is True
    assert oe.make_bot("fast").name == "fast"
