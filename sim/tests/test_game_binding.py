"""C++ oyun motorunun Python bağlantısı (Faz 1)."""

import okey_engine as oe
import pytest

from sim.game import play_python
from sim.rules import load_profile

MASK = (1 << 64) - 1


# --- RNG: bağımsız saf Python referansıyla çapraz denetim (platform bağımsızlığı) ---


def _splitmix64(state):
    state = (state + 0x9E3779B97F4A7C15) & MASK
    z = state
    z = ((z ^ (z >> 30)) * 0xBF58476D1CE4E5B9) & MASK
    z = ((z ^ (z >> 27)) * 0x94D049BB133111EB) & MASK
    return state, z ^ (z >> 31)


def _rotl(x, k):
    return ((x << k) | (x >> (64 - k))) & MASK


def _xoshiro_reference(seed, n):
    state = seed
    s = []
    for _ in range(4):
        state, v = _splitmix64(state)
        s.append(v)
    out = []
    for _ in range(n):
        result = (_rotl((s[1] * 5) & MASK, 7) * 9) & MASK
        t = (s[1] << 17) & MASK
        s[2] ^= s[0]
        s[3] ^= s[1]
        s[1] ^= s[2]
        s[0] ^= s[3]
        s[2] ^= t
        s[3] = _rotl(s[3], 45)
        out.append(result)
    return out


@pytest.mark.parametrize("seed", [0, 1, 42, 2**63 + 5])
def test_rng_matches_reference_implementation(seed):
    rng = oe.Rng(seed)
    assert [rng.next() for _ in range(20)] == _xoshiro_reference(seed, 20)


# --- Kural profili ---


def test_rules_roundtrip_through_cpp():
    yaml_profile = load_profile("klasik")
    rules = oe.rules_from_dict(yaml_profile)
    assert oe.rules_to_dict(rules) == yaml_profile


def test_rules_from_dict_changes_behavior():
    data = load_profile("klasik")
    data["puanlama"]["normal_bitis"] = 3
    rules = oe.rules_from_dict(data)
    assert oe.rules_to_dict(rules)["puanlama"]["normal_bitis"] == 3


# --- Oyun ---


def test_game_deal_and_observation():
    g = oe.Game(None, 7, 2)
    assert g.turn_seat == 2
    assert g.phase == oe.Phase.Discard
    assert g.draw_pile_count == 48
    assert [len(g.hand(s)) for s in range(4)] == [14, 14, 15, 14]
    obs = g.observe(2)
    assert len(obs.hand) == 15
    assert obs.legal_actions
    assert g.observe(0).legal_actions == []


def test_illegal_action_raises():
    g = oe.Game(None, 7, 0)
    with pytest.raises(oe.IllegalAction):
        g.apply(0, oe.Action.draw_pile())
    with pytest.raises(oe.IllegalAction):
        g.apply(1, oe.Action.discard(g.hand(1)[0]))


def test_others_draw_is_hidden_in_events():
    g = oe.Game(None, 11, 0)
    g.apply(0, oe.Action.discard(g.hand(0)[0]))
    g.apply(1, oe.Action.draw_pile())
    draws_seen_by_2 = [e for e in g.observe(2, True).events if e.type == oe.EventType.DrawPile]
    draws_seen_by_1 = [e for e in g.observe(1, True).events if e.type == oe.EventType.DrawPile]
    assert draws_seen_by_2[0].tile == -1
    assert draws_seen_by_1[0].tile >= 0
    # Tam günlük gizli bilgiyi içerir (Faz 4 eğitim verisi için).
    assert [e for e in g.log() if e.type == oe.EventType.DrawPile][0].tile >= 0


def test_play_game_is_deterministic():
    lineup = ["greedy", "humanlike", "random", "greedy"]
    a = oe.play_game(lineup, 5, 1, 9)
    b = oe.play_game(lineup, 5, 1, 9)
    assert (a.outcome, a.winner, a.turns, a.score_delta) == (
        b.outcome,
        b.winner,
        b.turns,
        b.score_delta,
    )


def test_play_games_batch_matches_single_calls():
    lineup = ["greedy", "greedy", "random", "humanlike"]
    deals = [(seed, seed % 4, seed * 3) for seed in range(30)]
    batch = oe.play_games(lineup, deals)
    single = [oe.play_game(lineup, d, s, b) for d, s, b in deals]
    assert [(r.winner, r.turns, r.score_delta) for r in batch] == [
        (r.winner, r.turns, r.score_delta) for r in single
    ]


def test_python_loop_matches_cpp_play_game():
    """Python'dan sürülen oyun döngüsü, aynı tohumlarla C++ döngüsüyle aynı sonucu verir."""
    lineup = ["greedy", "humanlike", "random", "greedy"]
    bots = [oe.make_bot(spec) for spec in lineup]
    for seed in range(10):
        py = play_python(bots, deal_seed=seed, starting_seat=seed % 4, bot_seed=seed + 100)
        cpp = oe.play_game(lineup, seed, seed % 4, seed + 100)
        assert (py.winner, py.turns, py.score_delta) == (cpp.winner, cpp.turns, cpp.score_delta)


def test_python_bot_can_play():
    class AlwaysFirst:
        def act(self, obs, rng):
            for a in obs.legal_actions:
                if a.type == oe.ActionType.Finish:
                    return a
            return obs.legal_actions[0]

    result = play_python([AlwaysFirst()] * 4, deal_seed=3, starting_seat=0, bot_seed=1)
    assert result.outcome in (oe.Outcome.Win, oe.Outcome.Berabere)


def test_unknown_bot_spec_raises():
    with pytest.raises(ValueError):
        oe.make_bot("yok")
