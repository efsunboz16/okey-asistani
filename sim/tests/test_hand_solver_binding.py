"""El çözücünün (Katman 1) Python bağlaması."""

import okey_engine as oe
import pytest

S, M, SI, K = 0, 1, 2, 3


def t(color: int, number: int) -> int:
    return oe.make_tile(color, number)


OKEY = t(SI, 10)  # gösterge siyah 9

WINNING15 = [
    t(S, 1), t(S, 2), t(S, 3),
    t(M, 5), t(SI, 5), t(K, 5), t(S, 5),
    t(K, 7), t(K, 8), t(K, 9), t(K, 10),
    t(M, 11), t(M, 12), t(M, 13),
    t(K, 2),
]  # fmt: skip


def test_finishing_hand_has_zero_and_leaves_discard():
    sol = oe.solve_hand(WINNING15, OKEY)
    assert sol["deficiency"] == 0
    assert sol["deficiency_normal"] == 0
    assert sol["pairs_path"] is False
    assert sol["leftovers"] == [t(K, 2)]
    assert sol["rack_layout"][-1] == [t(K, 2)]
    assert sum(len(g["slots"]) for g in sol["groups"]) == 14
    assert all(g["missing"] == 0 for g in sol["groups"])
    assert {g["kind"] for g in sol["groups"]} <= {"per", "seri"}


def test_one_away_hand_and_improving_tiles():
    hand = WINNING15[:-1]
    hand[hand.index(t(M, 13))] = t(K, 2)  # M11 M12 eksik seri, K2 yalnız
    assert oe.deficiency(hand, OKEY) == 1
    assert oe.improving_tiles(hand, OKEY) == [t(M, 10), t(M, 13), OKEY]
    sol = oe.solve_hand(hand, OKEY)
    partial = [g for g in sol["groups"] if g["missing"] > 0]
    assert len(partial) == 1
    assert [s["tile"] for s in partial[0]["slots"] if s["tile"] is not None] == [t(M, 11), t(M, 12)]


def test_pairs_path_and_profile():
    pairs = [t(S, 1), t(M, 3), t(SI, 7), t(K, 9), t(S, 12), t(M, 8), t(K, 2)] * 2
    sol = oe.solve_hand(pairs, OKEY)
    assert sol["deficiency"] == 0
    assert sol["pairs_path"] is True
    assert {g["kind"] for g in sol["groups"]} == {"cift"}

    rules = oe.klasik_profile()
    rules["cift"]["cift_bitis_gecerli"] = False
    sol2 = oe.solve_hand(pairs, OKEY, oe.rules_from_dict(rules))
    assert sol2["deficiency_pairs"] is None
    assert sol2["deficiency"] == sol2["deficiency_normal"] > 0


def test_batch_matches_single():
    hands, okeys = [], []
    for seed in range(200):
        g = oe.Game(None, seed, 0)
        hands.append(g.hand(0))
        okeys.append(g.okey)
    batch = oe.deficiencies(hands, okeys)
    assert batch == [oe.deficiency(h, o) for h, o in zip(hands, okeys, strict=True)]


@pytest.mark.parametrize(
    "hand, okey",
    [
        (WINNING15[:13], OKEY),  # 13 taş
        ([t(S, 1)] * 3 + WINNING15[3:14], OKEY),  # üç kopya
        (WINNING15, oe.FAKE_OKEY),  # okey normal taş olmalı
        ([99] + WINNING15[1:], OKEY),  # geçersiz taş
    ],
)
def test_invalid_input_raises(hand, okey):
    with pytest.raises(ValueError):
        oe.solve_hand(hand, okey)
