"""Faz 6: CMA-ES ve parametre uzayı (numpy gerekir: uv sync --group ml)."""

import pytest

np = pytest.importorskip("numpy")

from sim.tune import CMAES, SPACE, decode, encode, spec_of  # noqa: E402


def test_cmaes_minimizes_a_shifted_quadratic():
    target = np.array([0.3, 0.7, 0.5, 0.2])
    es = CMAES(np.full(4, 0.5), sigma=0.2, seed=1)
    for _ in range(60):
        xs = es.ask()
        es.tell(xs, [float(np.sum((x - target) ** 2)) for x in xs])
    assert np.linalg.norm(es.mean - target) < 0.02


def test_cmaes_is_deterministic_for_a_seed():
    a, b = CMAES(np.zeros(3), 0.3, seed=5), CMAES(np.zeros(3), 0.3, seed=5)
    assert np.allclose(a.ask(), b.ask())


def test_space_encoding_round_trips_and_clips():
    defaults = {p.key: p.default for p in SPACE}
    z = encode(defaults)
    assert np.all((z >= 0) & (z <= 1))
    back = decode(z)
    for p in SPACE:
        assert back[p.key] == pytest.approx(defaults[p.key], abs=1e-9 if not p.integer else 0)
    clipped = decode(np.full(len(SPACE), 3.0))
    assert all(clipped[p.key] == p.hi for p in SPACE)


def test_spec_of_is_a_valid_engine_spec():
    import okey_engine as oe

    spec = spec_of(decode(np.full(len(SPACE), 0.5)))
    assert oe.canonical_spec(spec).startswith("enginev2(")
    take = next(p for p in SPACE if p.key == "take")
    assert f"take={round((take.lo + take.hi) / 2)}" in spec
