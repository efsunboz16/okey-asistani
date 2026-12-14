"""Faz 6: regresyon pozisyonları — üretim, makine doğrulaması, denetim, inceleme sayfası.

Pozisyon dosyaları `positions/<kategori>.json`; biçim `positions/README.md`'de. Her pozisyon bir
dağıtımdan (tohum, başlayan koltuk) ve o ana kadarki hamle listesinden yeniden kurulur. Bu yüzden
kural motoru değişirse yeniden kurulan durum kaydedilen özetle karşılaştırılarak fark edilir.

Kategoriler ve doğrulama:
    gosterge       göstergeyi gösterebiliyor: göster (kural)
    bitir          bitirebiliyor: en çok puanlı bitiş (kural; puanlar oyunu bitirerek ölçülür)
    al_bitiriyor   soldaki taş eli bitiriyor: al (kural)
    okey_al        soldaki taş okey: al (kural; botlar okeyi atmadığından nadir)
    okey_atma      okey elde, bitiş yok: okey dışında her atış kabul (kural)
    mc_atis        atış: kabul kümesi adayların en çok yarısı; dışındaki taşlar iki
                   değerlendirmede de açık farkla kötü
    mc_cekme       al/çek: kahin ve bilgi kümesi değerlendirmesi aynı seçeneği açık farkla seçiyor

"Açık farkla kötü": hamlenin o değerlendirmenin en iyisinden farkı ≥ max(4·SE, 0,08 puan).
SE eşli farkın standart hatası (ortak rastgele sayılar). Bir hamle ancak iki değerlendirmede de
açık farkla kötüyse kabul dışı kalır (`acceptable_set`). Atışta en iyi taşlar çoğu zaman
birbirine çok yakın olduğundan tek kazanan aramak çok nadir sonuç verir. Bu yüzden test "motor
açıkça kötü bir taş atmasın" biçimindedir.
- Kahin: gerçek rakip elleri, deste karıştırılır.
- Bilgi kümesi: oyuncunun gözleminden örneklenen dünyalar (rakip modeli).
Değerler hızlı politika rollout'larından gelir; bu, doğrulamanın varsayımıdır.

Her pozisyonun `durum` alanı var:
- "regresyon": motor şu an doğru oynuyor, CI'da %100 geçmeli.
- "bilinen_hata": motorun şu an yanlış oynadığı makine doğrulamalı pozisyon. CI'da beklenen hata
  (xfail) olarak koşar.

Kullanım:
    uv run python -m sim.positions uret --out positions        # üret + doğrula + motorla ayır
    uv run python -m sim.positions denetle                     # motoru pozisyonlarda dener
    uv run python -m sim.positions sayfa --out positions/inceleme.html
"""

from __future__ import annotations

import argparse
import glob
import json
import os
import random
from dataclasses import dataclass, field

import okey_engine as oe

ENGINE = "enginev2"  # nihai motor (Faz 6: ayarlı v2 varsayılanları)
CATEGORIES = ("gosterge", "bitir", "al_bitiriyor", "okey_al", "okey_atma", "mc_atis", "mc_cekme")
RULE_CATEGORIES = CATEGORIES[:5]
MC_CATEGORIES = CATEGORIES[5:]
MC_WHY = "Kahin ve bilgi kümesi değerlendirmesi aynı hamleyi açık farkla seçiyor."
MC_WHY_SET = (
    "Kabul edilen taşlar dışındakiler hem kahin hem bilgi kümesi değerlendirmesinde açık farkla"
    " kötü; kabul edilenler arasında ayrım yapılmaz."
)
KABUL_ORANI_ATIS = 0.5  # atış pozisyonunda kabul kümesi en çok adayların bu oranı
TYPE_NAMES = {
    oe.ActionType.DrawPile: "cek",
    oe.ActionType.TakeDiscard: "al",
    oe.ActionType.Discard: "at",
    oe.ActionType.Finish: "bitir",
    oe.ActionType.ShowGosterge: "goster",
}
TYPES = {v: k for k, v in TYPE_NAMES.items()}
COLORS = ("sarı", "mavi", "siyah", "kırmızı")


# --- Hamle ve taş biçimleri ---


def action_to_json(a: oe.Action) -> list:
    return [TYPE_NAMES[a.type], int(a.tile)]


def action_from_json(x: list) -> oe.Action:
    kind, tile = x
    if kind == "cek":
        return oe.Action.draw_pile()
    if kind == "goster":
        return oe.Action.show_gosterge()
    return {"al": oe.Action.take_discard, "at": oe.Action.discard, "bitir": oe.Action.finish}[kind](
        tile
    )


def tile_str(t: int) -> str:
    return oe.tile_name(t)


def action_str(a: oe.Action) -> str:
    kind = TYPE_NAMES[a.type]
    return kind if a.tile < 0 else f"{kind} {tile_str(a.tile)}"


# --- Yeniden kurma ---


def replay(pos: dict) -> oe.Game:
    d = pos["dagitim"]
    g = oe.Game(None, d["tohum"], d["baslayan"])
    for seat, a in pos["hamleler"]:
        g.apply(seat, action_from_json(a))
    return g


def snapshot(g: oe.Game) -> dict:
    """Pozisyonun okunur özeti (inceleme sayfası ve kural değişikliği denetimi için)."""
    seat = g.turn_seat
    obs = g.observe(seat)
    return {
        "koltuk": seat,
        "evre": "cekme" if obs.phase == oe.Phase.Draw else "atis",
        "el": sorted(obs.hand),  # taş kimlikleri (tekrarlı)
        "gosterge": obs.gosterge,
        "okey": obs.okey,
        "alinabilir": obs.takeable_discard,
        "deste": obs.draw_pile_count,
        "tur": obs.turn_index,
        "atiklar": obs.discards,
        "el_sayilari": list(obs.hand_sizes),
    }


# --- Doğrulama ---


@dataclass
class Found:
    kategori: str
    tohum: int
    baslayan: int
    hamleler: list
    beklenen: list
    kabul: list
    aciklama: str
    dogrulama: dict = field(default_factory=dict)


def _apply_copy(base: dict, extra: list[oe.Action]) -> oe.Game:
    g = replay(base)
    for a in extra:
        g.apply(g.turn_seat, a)
    return g


def finish_points(base: dict, a: oe.Action) -> tuple[int, str]:
    g = _apply_copy(base, [a])
    r = g.result
    return max(r.score_delta) - min(r.score_delta), r.win_type.name


def rule_category(base: dict, g: oe.Game) -> Found | None:
    """Kuralla doğrulanabilen kategoriler (öncelik sırasıyla)."""
    seat = g.turn_seat
    obs = g.observe(seat)
    acts = obs.legal_actions
    common = (base["dagitim"]["tohum"], base["dagitim"]["baslayan"], list(base["hamleler"]))
    if any(a.type == oe.ActionType.ShowGosterge for a in acts):
        a = oe.Action.show_gosterge()
        return Found("gosterge", *common, [a], [a], "Gösterge elde ve gösterilebilir: göster.")
    finishes = [a for a in acts if a.type == oe.ActionType.Finish]
    if finishes:
        # Puan oyunu bitirerek ölçülür (kural motoru); gösterge puanı tüm seçeneklerde aynıdır.
        pts = [(finish_points(base, a), a) for a in finishes]
        top = max(p[0][0] for p in pts)
        best = [a for p, a in pts if p[0] == top]
        kinds = sorted({p[1] for p, a in pts if p[0] == top})
        others = sorted({p[1] for p, a in pts if p[0] < top})
        why = f"El bitiyor: en çok puanlı bitiş ({', '.join(kinds)})"
        why += f"; daha az puanlı: {', '.join(others)}." if others else "."
        return Found("bitir", *common, best, best, why)
    t = obs.takeable_discard
    if obs.phase == oe.Phase.Draw and t >= 0:
        take = oe.Action.take_discard(t)
        if take in acts and oe.Action.draw_pile() in acts:
            if t == obs.okey:
                return Found("okey_al", *common, [take], [take], "Soldaki taş okey: al.")
            after = _apply_copy(base, [take])
            if any(a.type == oe.ActionType.Finish for a in after.observe(seat).legal_actions):
                return Found(
                    "al_bitiriyor", *common, [take], [take], "Soldaki taş eli bitiriyor: al."
                )
    if obs.phase == oe.Phase.Discard and obs.okey in obs.hand:
        ok = [a for a in acts if a.type == oe.ActionType.Discard and a.tile != obs.okey]
        if ok:
            return Found(
                "okey_atma",
                *common,
                [],
                ok,
                "Okey elde, bitiş yok: okey dışında herhangi bir taş atılabilir; okey atılmaz.",
            )
    return None


def mc_candidates(g: oe.Game) -> tuple[str, list[oe.Action]] | None:
    obs = g.observe(g.turn_seat)
    acts = obs.legal_actions
    if obs.phase == oe.Phase.Draw:
        if len(acts) == 2 and all(
            a.type in (oe.ActionType.DrawPile, oe.ActionType.TakeDiscard) for a in acts
        ):
            return "mc_cekme", list(acts)
        return None
    if any(a.type in (oe.ActionType.Finish, oe.ActionType.ShowGosterge) for a in acts):
        return None
    cands = [a for a in acts if a.type == oe.ActionType.Discard and a.tile != obs.okey]
    return ("mc_atis", cands) if len(cands) >= 2 else None


def acceptable_set(
    evals: list[list[dict]], cands: list, min_gap: float, k_se: float, max_kabul: int
):
    """Kabul kümesi: en az bir değerlendirmede açıkça kötü olmayan hamleler.

    Bir hamle bir değerlendirmede "açıkça kötü": o değerlendirmenin en iyisinden farkı
    ≥ max(k_se·SE, min_gap) (SE, en iyiyle eşli farkın standart hatası). Yalnız iki değerlendirmede
    de açıkça kötü olan hamleler dışarıda kalır. Pozisyon ancak bir şey ayırt ediyorsa kullanılır:
    en az bir hamle dışarıda ve küme en çok `max_kabul` hamle. Dönüş (kabul, beklenen) ya da None;
    beklenen, değerlendirmelerin en iyileridir.
    """
    kabul, beklenen = [], []
    for c in cands:
        fine = False
        for vals in evals:
            best = vals[0]["mean"]
            v = next(x for x in vals if x["action"] == c)
            if best - v["mean"] < max(k_se * v["se"], min_gap):
                fine = True
        if fine:
            kabul.append(c)
    for vals in evals:
        if vals[0]["action"] not in beklenen:
            beklenen.append(vals[0]["action"])
    if not kabul or len(kabul) == len(cands) or len(kabul) > max_kabul:
        return None
    return kabul, [c for c in kabul if c in beklenen]


def mc_verify(
    g: oe.Game, cands, worlds: int, threads: int, seed: int, min_gap=0.08, k_se=4.0, max_kabul=3
):
    out = {}
    evals = []
    for mode in ("oracle", "model"):
        vals = oe.evaluate_actions(g, cands, mode, worlds=worlds, threads=threads, seed=seed)
        out[mode] = [
            {
                "hamle": action_to_json(v["action"]),
                "ort": round(v["mean"], 4),
                "se": round(v["se"], 4),
            }
            for v in vals
        ]
        evals.append(vals)
    found = acceptable_set(evals, list(cands), min_gap, k_se, max_kabul)
    return found, out


# --- Üretim ---

POOL = ("enginev2", "enginev1", "greedy", "humanlike")


def generate(quota: dict, seed: int, worlds: int, threads: int, max_games: int, log=print) -> list:
    rnd = random.Random(seed)
    found: dict[str, list[Found]] = {c: [] for c in CATEGORIES}
    tried = {"mc_atis": 0, "mc_cekme": 0}
    for gi in range(max_games):
        if all(len(found[c]) >= quota[c] for c in CATEGORIES if c != "okey_al"):
            break  # okey_al nadir: kotası dolmasa da durulur
        tohum, baslayan = seed * 100_000 + gi, gi % 4
        lineup = [rnd.choice(POOL) for _ in range(4)]
        bots = [oe.make_bot(s) for s in lineup]
        rng = oe.Rng(tohum)
        g = oe.Game(None, tohum, baslayan)
        hamleler: list = []
        # Bu oyundan her kategoriden en çok bir pozisyon; MC için rastgele bir an seçilir.
        taken = set()
        mc_turn = rnd.randrange(2, 28)
        # MC için hedef evre: kotası en çok eksik olan kategori ağırlıklı seçilir.
        need = {c: max(0, quota[c] - len(found[c])) for c in MC_CATEGORIES}
        mc_target = (
            rnd.choices(MC_CATEGORIES, weights=[need[c] for c in MC_CATEGORIES])[0]
            if sum(need.values())
            else None
        )
        while not g.finished:
            seat = g.turn_seat
            base = {"dagitim": {"tohum": tohum, "baslayan": baslayan}, "hamleler": list(hamleler)}
            f = rule_category(base, g)
            if f and f.kategori not in taken and len(found[f.kategori]) < quota[f.kategori]:
                found[f.kategori].append(f)
                taken.add(f.kategori)
            elif f is None and g.turn_index >= mc_turn and "mc" not in taken:
                mc = mc_candidates(g)
                if mc and mc[0] == mc_target:
                    taken.add("mc")
                    tried[mc[0]] += 1
                    max_kabul = int(KABUL_ORANI_ATIS * len(mc[1])) if mc[0] == "mc_atis" else 1
                    res, info = mc_verify(
                        g, mc[1], worlds, threads, seed=tohum, max_kabul=max_kabul
                    )
                    if res is not None:
                        kabul, beklenen = res
                        why = MC_WHY if len(kabul) == 1 else MC_WHY_SET
                        found[mc[0]].append(
                            Found(
                                mc[0], tohum, baslayan, list(hamleler), beklenen, kabul, why, info
                            )
                        )
            obs = g.observe(seat, bots[seat].needs_events)
            a = bots[seat].act(obs, rng)
            hamleler.append([seat, action_to_json(a)])
            g.apply(seat, a)
        if gi % 50 == 49:
            counts = " ".join(f"{c}={len(found[c])}" for c in CATEGORIES)
            log(f"[pozisyon] {gi + 1} oyun · {counts} · MC denenen {tried}")
    return [f for c in CATEGORIES for f in found[c]], tried


def to_position(f: Found, idx: int) -> dict:
    g = replay({"dagitim": {"tohum": f.tohum, "baslayan": f.baslayan}, "hamleler": f.hamleler})
    return {
        "id": f"{f.kategori}-{idx:03d}",
        "kategori": f.kategori,
        "aciklama": f.aciklama,
        "dagitim": {"tohum": f.tohum, "baslayan": f.baslayan},
        "hamleler": f.hamleler,
        "ozet": snapshot(g),
        "beklenen": [action_to_json(a) for a in f.beklenen],
        "kabul": [action_to_json(a) for a in f.kabul],
        "dogrulama": f.dogrulama or {"yontem": "kural"},
    }


# --- Denetim ---


def load(directory: str = "positions") -> list[dict]:
    out = []
    for path in sorted(glob.glob(os.path.join(directory, "*.json"))):
        with open(path, encoding="utf-8") as f:
            data = json.load(f)
        if isinstance(data, list) and data and "kategori" in data[0]:  # inceleme sonuçlarını atla
            out += data
    return out


def check(pos: dict, spec: str = ENGINE) -> tuple[bool, oe.Action]:
    """Motorun hamlesi kabul edilenler arasında mı? Özet de yeniden kurulan durumla aynı olmalı."""
    g = replay(pos)
    if snapshot(g) != pos["ozet"]:
        raise AssertionError(
            f"{pos['id']}: yeniden kurulan durum özetle uyuşmuyor (kurallar değişti?)"
        )
    obs = g.observe(g.turn_seat, True)
    a = oe.decide(obs, spec)["action"]
    return action_to_json(a) in pos["kabul"], a


def main(argv: list[str] | None = None) -> None:
    ap = argparse.ArgumentParser(description="Regresyon pozisyonları")
    sub = ap.add_subparsers(dest="cmd", required=True)
    u = sub.add_parser("uret")
    u.add_argument("--out", default="positions")
    u.add_argument("--seed", type=int, default=6)
    u.add_argument("--worlds", type=int, default=600)
    u.add_argument("--threads", type=int, default=os.cpu_count() or 1)
    u.add_argument("--max-games", type=int, default=5000)
    u.add_argument("--spec", default=ENGINE)
    u.add_argument(
        "--quota",
        default="gosterge=25,bitir=40,al_bitiriyor=30,okey_al=5,okey_atma=25,mc_atis=70,mc_cekme=50",
    )
    u.add_argument("--ekle", action="store_true", help="mevcut kategori dosyalarının sonuna ekle")
    d = sub.add_parser("denetle")
    d.add_argument("--dir", default="positions")
    d.add_argument("--spec", default=ENGINE)
    a = sub.add_parser("ayir", help="durum alanını motorla yeniden belirle")
    a.add_argument("--dir", default="positions")
    a.add_argument("--spec", default=ENGINE)
    s = sub.add_parser("sayfa")
    s.add_argument("--dir", default="positions")
    s.add_argument("--out", default="positions/inceleme.html")
    args = ap.parse_args(argv)

    if args.cmd == "uret":
        quota = {c: 0 for c in CATEGORIES}  # verilmeyen kategori üretilmez
        quota |= {k: int(v) for k, v in (x.split("=") for x in args.quota.split(","))}
        found, tried = generate(quota, args.seed, args.worlds, args.threads, args.max_games)
        os.makedirs(args.out, exist_ok=True)
        by_cat: dict[str, list] = {}
        for f in found:
            by_cat.setdefault(f.kategori, []).append(f)
        summary = {}
        for cat, fs in by_cat.items():
            path = os.path.join(args.out, f"{cat}.json")
            old = []
            if args.ekle and os.path.exists(path):
                with open(path, encoding="utf-8") as f:
                    old = json.load(f)
            positions = [to_position(f, len(old) + i + 1) for i, f in enumerate(fs)]
            ok = 0
            for p in positions:
                passed, _ = check(p, args.spec)
                p["durum"] = "regresyon" if passed else "bilinen_hata"
                ok += passed
            summary[cat] = {"yeni": len(positions), "motor_dogru": ok, "onceki": len(old)}
            with open(path, "w", encoding="utf-8", newline="\n") as f:
                json.dump(old + positions, f, ensure_ascii=False, indent=1)
        print(json.dumps({"ozet": summary, "mc_denenen": tried}, ensure_ascii=False, indent=1))
    elif args.cmd == "denetle":
        fails = []
        positions = load(args.dir)
        for p in positions:
            passed, a = check(p, args.spec)
            if not passed:
                fails.append((p["id"], p.get("durum"), action_str(a)))
        reg = [p for p in positions if p.get("durum") == "regresyon"]
        print(f"{len(positions)} pozisyon ({len(reg)} regresyon): {len(fails)} uyuşmazlık")
        for f in fails:
            print("  ", *f)
    elif args.cmd == "ayir":
        for path in sorted(glob.glob(os.path.join(args.dir, "*.json"))):
            with open(path, encoding="utf-8") as f:
                positions = json.load(f)
            if not positions or "kategori" not in positions[0]:
                continue
            for p in positions:
                p["durum"] = "regresyon" if check(p, args.spec)[0] else "bilinen_hata"
            with open(path, "w", encoding="utf-8", newline="\n") as f:
                json.dump(positions, f, ensure_ascii=False, indent=1)
            bad = sum(p["durum"] == "bilinen_hata" for p in positions)
            print(f"{os.path.basename(path)}: {len(positions)} pozisyon, {bad} bilinen hata")
    elif args.cmd == "sayfa":
        write_review_page(load(args.dir), args.out)
        print(f"yazıldı: {args.out}")


# --- İnceleme sayfası ---


def write_review_page(positions: list[dict], out: str) -> None:
    data = json.dumps(
        [
            {
                **p,
                "ozet": {
                    **p["ozet"],
                    "el_ad": [tile_str(t) for t in p["ozet"]["el"]],
                },
                "beklenen_ad": [action_str(action_from_json(a)) for a in p["beklenen"]],
                "kabul_ad": [action_str(action_from_json(a)) for a in p["kabul"]],
            }
            for p in positions
        ],
        ensure_ascii=False,
    )
    # <script type="application/json"> içinde varlıklar çözülmez: yalnız "</" kaçırılır.
    page = REVIEW_HTML.replace("__DATA__", data.replace("</", "<\\/"))
    with open(out, "w", encoding="utf-8", newline="\n") as f:
        f.write(page)


REVIEW_HTML = ""  # sim/positions_page.html'den yüklenir (aşağıda)

_page_path = os.path.join(os.path.dirname(__file__), "positions_page.html")
if os.path.exists(_page_path):
    with open(_page_path, encoding="utf-8") as _f:
        REVIEW_HTML = _f.read()


if __name__ == "__main__":
    main()
