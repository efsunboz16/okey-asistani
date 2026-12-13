import copy

import okey_engine
import pytest

from sim.rules import RulesProfileError, load_profile


def test_klasik_profile_loads():
    profile = load_profile("klasik")
    assert profile["profil"] == "klasik"


def test_yaml_matches_cpp_defaults():
    """rules/klasik.yaml ile C++ RulesProfile varsayılanları aynı olmalı."""
    assert load_profile("klasik") == okey_engine.klasik_profile()


def test_every_profile_field_is_documented():
    """Her profil alanı docs/kurallar.md içinde geçmeli (madde 12)."""
    from sim.rules import RULES_DIR

    doc = (RULES_DIR.parent / "docs" / "kurallar.md").read_text(encoding="utf-8")

    def leaves(d, prefix=""):
        for k, v in d.items():
            name = f"{prefix}{k}"
            if isinstance(v, dict):
                yield from leaves(v, name + ".")
            else:
                yield name

    profile = load_profile("klasik")
    del profile["profil"], profile["surum"]
    undocumented = [f for f in leaves(profile) if f"`{f}`" not in doc]
    assert undocumented == []


def test_missing_field_rejected(tmp_path):
    data = load_profile("klasik")
    broken = copy.deepcopy(data)
    del broken["puanlama"]["cift_bitis"]
    p = tmp_path / "bozuk.yaml"
    import yaml

    p.write_text(yaml.safe_dump(broken), encoding="utf-8")
    with pytest.raises(RulesProfileError, match="cift_bitis"):
        load_profile(p)


def test_wrong_type_rejected(tmp_path):
    import yaml

    data = load_profile("klasik")
    data["gruplar"]["seri_12_13_1_gecerli"] = 1
    p = tmp_path / "bozuk.yaml"
    p.write_text(yaml.safe_dump(data), encoding="utf-8")
    with pytest.raises(RulesProfileError, match="seri_12_13_1_gecerli"):
        load_profile(p)
