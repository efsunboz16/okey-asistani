"""Faz 6: regresyon pozisyonları (positions/*.json). Kabul kriteri: regresyon pozisyonlarında %100.

Bilinen hatalar (motorun şu an yanlış oynadığı makine doğrulamalı pozisyonlar) beklenen hata olarak
koşar: biri düzelirse XPASS görünür ve `python -m sim.positions ayir` ile regresyona alınır.
"""

import os

import pytest

from sim.positions import ENGINE, acceptable_set, action_str, check, load

DIR = os.path.join(os.path.dirname(__file__), "..", "..", "positions")
POS = load(DIR)
REG = [p for p in POS if p.get("durum") == "regresyon"]
KNOWN = [p for p in POS if p.get("durum") == "bilinen_hata"]


def _vals(*rows):
    """(hamle, ort, se) satırları, ortalamaya göre azalan (evaluate_actions gibi)."""
    return [{"action": a, "mean": m, "se": s} for a, m, s in rows]


def test_acceptable_set_excludes_only_moves_clearly_worse_in_both_evaluations():
    oracle = _vals(("a", 1.0, 0.0), ("b", 0.97, 0.01), ("c", 0.5, 0.02), ("d", 0.2, 0.02))
    model = _vals(("b", 0.9, 0.0), ("c", 0.86, 0.01), ("a", 0.85, 0.01), ("d", 0.1, 0.02))
    # c: kahinde açıkça kötü ama modelde değil -> kabul; d: ikisinde de açıkça kötü -> dışarıda.
    kabul, beklenen = acceptable_set([oracle, model], ["a", "b", "c", "d"], 0.08, 4.0, 3)
    assert kabul == ["a", "b", "c"]
    assert beklenen == ["a", "b"]  # iki değerlendirmenin en iyileri


def test_acceptable_set_rejects_positions_that_do_not_discriminate():
    close = _vals(("a", 1.0, 0.0), ("b", 0.99, 0.01), ("c", 0.98, 0.01))
    assert acceptable_set([close, close], ["a", "b", "c"], 0.08, 4.0, 3) is None  # hepsi kabul
    spread = _vals(("a", 1.0, 0.0), ("b", 0.99, 0.01), ("c", 0.98, 0.01), ("d", 0.0, 0.01))
    big = acceptable_set([spread, spread], ["a", "b", "c", "d"], 0.08, 4.0, 2)
    assert big is None  # küme büyük
    noisy = _vals(("a", 1.0, 0.0), ("b", 0.8, 0.1))  # fark 0,2 < 4·SE
    assert acceptable_set([noisy, noisy], ["a", "b"], 0.08, 4.0, 1) is None


def test_acceptable_set_with_two_options_needs_the_same_clear_winner():
    o = _vals(("al", 0.5, 0.0), ("cek", 0.2, 0.02))
    m = _vals(("cek", 0.4, 0.0), ("al", 0.1, 0.02))
    assert acceptable_set([o, m], ["al", "cek"], 0.08, 4.0, 1) is None
    assert acceptable_set([o, o], ["al", "cek"], 0.08, 4.0, 1) == (["al"], ["al"])


def test_there_are_at_least_200_regression_positions():
    assert len(REG) >= 200


@pytest.mark.parametrize("pos", REG, ids=[p["id"] for p in REG])
def test_regression_position(pos):
    ok, a = check(pos, ENGINE)
    assert ok, (
        f"{pos['id']} ({pos['kategori']}): motor '{action_str(a)}' oynadı; kabul: {pos['kabul']}"
    )


@pytest.mark.xfail(reason="bilinen hata: motor bu pozisyonda yanlış oynuyor", strict=False)
@pytest.mark.parametrize("pos", KNOWN, ids=[p["id"] for p in KNOWN])
def test_known_failure(pos):
    ok, _ = check(pos, ENGINE)
    assert ok
