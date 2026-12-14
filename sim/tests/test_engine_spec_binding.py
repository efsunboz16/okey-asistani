"""Faz 6: isimli motor tanımları ve genel `decide` bağlaması."""

import okey_engine as oe
import pytest


def _observations(n=30, seed=11):
    g = oe.Game(None, seed, 0)
    rng = oe.Rng(seed)
    bot = oe.make_bot("greedy")
    out = []
    while not g.finished and len(out) < n:
        seat = g.turn_seat
        out.append(g.observe(seat, True))
        g.apply(seat, bot.act(g.observe(seat), rng))
    return out


def test_canonical_spec_fills_defaults_and_round_trips():
    c = oe.canonical_spec("enginev2(w2=1.5)")
    assert c.startswith("enginev2(") and "w2=1.5" in c and "late=0" in c
    assert oe.canonical_spec(c) == c
    assert oe.canonical_spec("enginev2") == oe.canonical_spec("enginev2()")
    # Eski biçim w3:wait:def:live verir; diğer anahtarlar varsayılanını alır.
    named = oe.canonical_spec("enginev2(w3=1,wait=30,def=0.5,live=0)")
    assert oe.canonical_spec("enginev2:1:30:0.5:0") == named


def test_canonical_spec_rejects_bad_specs():
    for bad in ["enginev2(foo=1)", "enginev1(wait=2)", "greedy", "enginev3(K=0)"]:
        with pytest.raises(ValueError):
            oe.canonical_spec(bad)


def test_decide_matches_versioned_functions():
    for obs in _observations():
        assert oe.decide(obs, "enginev1")["action"] == oe.decide_v1(obs)["action"]
        assert oe.decide(obs, "enginev2")["action"] == oe.decide_v2(obs)["action"]
        assert oe.decide(obs)["action"] == oe.decide_v2(obs)["action"]  # varsayılan: v2
        v3 = oe.decide(obs, "enginev3(worlds=4)")
        assert v3["action"] == oe.decide_v3(obs, worlds=4)["action"]


def test_named_spec_bot_exists():
    assert oe.make_bot("enginev2(w2=2,late=1)").name == "enginev2"


def test_decisions_carry_value_and_two_alternatives():
    kinds = set()
    for obs in _observations(60, seed=13):
        for spec in ["enginev1", "enginev2", "enginev3(worlds=6)"]:
            d = oe.decide(obs, spec)
            kinds.add(d["value_kind"])
            assert d["value_kind"] in {"skor", "ev", "kural"}
            if d["value_kind"] == "kural":
                assert d["alternatives"] == []
                continue
            assert 1 <= len(d["alternatives"]) <= 2
            for a in d["alternatives"]:
                assert a["action"] != d["action"]
                assert a["delta"] == pytest.approx(d["value"] - a["value"])
    assert kinds == {"skor", "ev", "kural"}


def test_evaluate_actions_modes_and_errors():
    g = oe.Game(None, 21, 0)
    rng = oe.Rng(21)
    bot = oe.make_bot("greedy")
    while g.turn_index < 6 or g.phase != oe.Phase.Discard:
        g.apply(g.turn_seat, bot.act(g.observe(g.turn_seat), rng))
    acts = [a for a in g.observe(g.turn_seat).legal_actions if a.type == oe.ActionType.Discard][:3]
    for mode in ["oracle", "model", "uniform"]:
        vals = oe.evaluate_actions(g, acts, mode, worlds=16, threads=2)
        assert len(vals) == 3 and all(v["n"] == 16 for v in vals)
        means = [v["mean"] for v in vals]
        assert means == sorted(means, reverse=True)
        assert vals == oe.evaluate_actions(g, acts, mode, worlds=16, threads=1)
    with pytest.raises(ValueError):
        oe.evaluate_actions(g, acts, "hakem")


def test_time_decisions_reports_latency():
    t = oe.time_decisions("enginev1", "greedy", games=3)
    assert t["n"] > 10
    assert 0 <= t["p50_ms"] <= t["p99_ms"] <= t["max_ms"]
