"""Kural profili yükleyici (docs/kurallar.md, rules/<profil>.yaml)."""

from __future__ import annotations

from pathlib import Path
from typing import Any

import yaml

RULES_DIR = Path(__file__).resolve().parent.parent / "rules"

# Profilde bulunması gereken alanlar ve türleri. engine/include/okey/rules.hpp ile aynı.
SCHEMA: dict[str, Any] = {
    "profil": str,
    "surum": int,
    "dagitim": {"baslayan_tas_sayisi": int, "diger_tas_sayisi": int},
    "gruplar": {
        "per_en_az": int,
        "per_en_cok": int,
        "seri_en_az": int,
        "seri_12_13_1_gecerli": bool,
    },
    "hamle": {
        "soldaki_tas_alinabilir": bool,
        "alinan_tas_ayni_tur_atilabilir": bool,
        "elden_bitis_gecerli": bool,
    },
    "cift": {"cift_bitis_gecerli": bool, "cift_sayisi": int, "okey_cift_tamamlayabilir": bool},
    "gosterge": {"gosterme_gecerli": bool, "gosterme_zamani": ("ilk_tur",)},
    "puanlama": {
        "baslangic_puani": int,
        "normal_bitis": int,
        "okey_atarak_bitis": int,
        "cift_bitis": int,
        "okey_atarak_cift_bitis": int,
        "gosterge_gosterme": int,
        "oyun_sonu_esigi": int,
    },
    "deste_bitince": ("berabere",),
}


class RulesProfileError(ValueError):
    """Kural profili şemaya uymuyor."""


def _validate(data: Any, schema: Any, path: str) -> None:
    if isinstance(schema, dict):
        if not isinstance(data, dict):
            raise RulesProfileError(f"{path or 'kök'}: sözlük bekleniyordu")
        missing = schema.keys() - data.keys()
        extra = data.keys() - schema.keys()
        if missing:
            raise RulesProfileError(f"{path or 'kök'}: eksik alan(lar): {sorted(missing)}")
        if extra:
            raise RulesProfileError(f"{path or 'kök'}: bilinmeyen alan(lar): {sorted(extra)}")
        for key, sub in schema.items():
            _validate(data[key], sub, f"{path}.{key}" if path else key)
    elif isinstance(schema, tuple):
        if data not in schema:
            raise RulesProfileError(f"{path}: {data!r} geçersiz; izin verilenler: {schema}")
    elif schema is int:
        if not isinstance(data, int) or isinstance(data, bool):
            raise RulesProfileError(f"{path}: tam sayı bekleniyordu, {data!r} geldi")
    elif not isinstance(data, schema):
        raise RulesProfileError(f"{path}: {schema.__name__} bekleniyordu, {data!r} geldi")


def validate_profile(data: Any) -> dict[str, Any]:
    """Sözlüğü şemaya göre doğrular; geçersizse RulesProfileError."""
    _validate(data, SCHEMA, "")
    return data


def load_profile(name_or_path: str | Path = "klasik") -> dict[str, Any]:
    """Profili yükler ve şemaya göre doğrular."""
    path = Path(name_or_path)
    if path.suffix not in (".yaml", ".yml"):
        path = RULES_DIR / f"{name_or_path}.yaml"
    with path.open(encoding="utf-8") as f:
        data = yaml.safe_load(f)
    return validate_profile(data)
