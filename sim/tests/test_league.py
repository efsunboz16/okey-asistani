"""Faz 6: sürüm ligi."""

import sim.league as league


def test_league_runs_every_cell_and_writes_report(tmp_path, monkeypatch):
    monkeypatch.setattr(league, "VERSIONS", [("g", "greedy", "Açgözlü"), ("v1", "enginev1", "V1")])
    monkeypatch.setattr(league, "OPPONENTS", [("random", "random"), ("greedy", "greedy")])
    md = tmp_path / "lig.md"
    res = league.main(["--deals", "3", "--timing-games", "1", "--workers", "2", "--md", str(md)])
    assert set(res["cells"]) == {"g", "v1"}
    for row in res["cells"].values():
        assert set(row) == {"random", "greedy"}
        for c in row.values():
            assert c["games"] == 12
            assert c["win_ci"][0] <= c["win_rate"] <= c["win_ci"][1]
    assert res["specs"]["v1"].startswith("enginev1(")
    assert res["timing"]["g"]["n"] > 0
    text = md.read_text(encoding="utf-8")
    assert "| v1 |" in text and "3×greedy" in text
