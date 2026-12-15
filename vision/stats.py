"""Kırpıntı istatistikleri ve Faz 8 kabul denetimi.

    python -m vision.stats            # data/crops/crops.jsonl -> data/crops/rapor.md

Kabul (proje planı Faz 8):
- en az 20.000 kırpıntı (gerçek + sentetik),
- her başlığın her sınıfında en az 300 gerçek örnek,
- en az bir taş seti ve bir ışık koşulu bütünüyle teste ayrılmış.
"""

from __future__ import annotations

import argparse
import json
from collections import Counter

from vision import dataset
from vision.dataset import DATA, Holdout
from vision.schema import HEADS, TileLabel

MIN_TOTAL = 20_000
MIN_REAL = 300


def crop_stats(rows: list[dict]) -> dict:
    heads = {h: {c: {"real": 0, "synth": 0} for c in classes} for h, classes in HEADS.items()}
    for r in rows:
        label = TileLabel.from_dict(r["label"])
        kind = "real" if r["real"] else "synth"
        for h, classes in HEADS.items():
            i = label.index(h)
            if i >= 0:
                heads[h][classes[i]][kind] += 1
    return {
        "total": len(rows),
        "real": sum(1 for r in rows if r["real"]),
        "splits": dict(Counter(r["split"] for r in rows)),
        "sources": dict(Counter(r["source"] for r in rows)),
        "heads": heads,
    }


def _fully_test(rows: list[dict], key: str, names) -> tuple[bool, str]:
    details, ok = [], bool(names)
    for name in sorted(names):
        sub = [r for r in rows if r[key] == name]
        good = bool(sub) and all(r["split"] == "test" for r in sub)
        ok &= good
        details.append(f"{name}: {len(sub)} kırpıntı{'' if good else ' (eksik/bölünmüş)'}")
    leaked = [r for r in rows if r["split"] != "test" and r[key] in names]
    ok &= not leaked
    return ok, "; ".join(details) or "ayrılan yok"


def acceptance(
    rows: list[dict], holdout: Holdout, min_total: int = MIN_TOTAL, min_real: int = MIN_REAL
) -> list[dict]:
    s = crop_stats(rows)
    missing = [
        f"{h}:{c} ({n['real']})"
        for h, counts in s["heads"].items()
        for c, n in counts.items()
        if n["real"] < min_real
    ]
    set_ok, set_detail = _fully_test(rows, "set", holdout.sets)
    light_ok, light_detail = _fully_test(rows, "lighting", holdout.lightings)
    return [
        {
            "kriter": "toplam kırpıntı",
            "ok": s["total"] >= min_total,
            "deger": f"{s['total']} / {min_total}",
        },
        {
            "kriter": "sınıf başına gerçek örnek",
            "ok": not missing,
            "deger": f"en az {min_real}",
            "eksik": ", ".join(missing),
        },
        {"kriter": "ayrılmış set", "ok": set_ok, "deger": set_detail},
        {"kriter": "ayrılmış ışık", "ok": light_ok, "deger": light_detail},
    ]


def markdown(rows: list[dict], holdout: Holdout) -> str:
    s = crop_stats(rows)
    out = [
        "# Faz 8 veri raporu (otomatik)",
        "",
        f"Toplam kırpıntı: **{s['total']}** "
        f"(gerçek {s['real']}, sentetik {s['total'] - s['real']})",
        "",
        "Bölmeler: " + ", ".join(f"{k} {v}" for k, v in sorted(s["splits"].items())),
        "",
        "Kaynaklar: " + ", ".join(f"{k} {v}" for k, v in sorted(s["sources"].items())),
        "",
        "## Kabul",
        "",
        "| Kriter | Durum | Değer |",
        "|---|---|---|",
    ]
    for c in acceptance(rows, holdout):
        value = c["deger"] + (f" — eksik: {c['eksik']}" if c.get("eksik") else "")
        out.append(f"| {c['kriter']} | {'✅' if c['ok'] else '❌'} | {value} |")
    for h, counts in s["heads"].items():
        out += ["", f"## Başlık: {h}", "", "| Sınıf | Gerçek | Sentetik |", "|---|---:|---:|"]
        out += [f"| {c} | {n['real']} | {n['synth']} |" for c, n in counts.items()]
    return "\n".join(out) + "\n"


def main(argv: list[str] | None = None) -> None:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawTextHelpFormatter)
    p.parse_args(argv)
    folder = DATA / "crops"
    rows = dataset.read_jsonl(folder / "crops.jsonl", kind=None)
    h = json.loads((folder / "holdout.json").read_text(encoding="utf-8"))
    text = markdown(rows, Holdout(frozenset(h["sets"]), frozenset(h["lightings"])))
    (folder / "rapor.md").write_text(text, encoding="utf-8")
    print(text)


if __name__ == "__main__":
    main()
