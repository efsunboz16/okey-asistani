# Regresyon pozisyonları

Faz 6'nın regresyon kümesi. Her `<kategori>.json` dosyası bir pozisyon listesidir. CI her commit'te
`sim/tests/test_positions.py` ile motoru (`enginev2`, nihai motor) bu pozisyonlarda dener. Durumu
`regresyon` olan pozisyonların hepsi geçmeli.

Üretim ve doğrulama `sim/positions.py`'de:

```sh
uv run python -m sim.positions uret --out positions     # üret, makineyle doğrula, motorla ayır
uv run python -m sim.positions ayir                     # motor değişince durumları yenile
uv run python -m sim.positions denetle                  # uyuşmazlıkları listele
uv run python -m sim.positions sayfa --out positions/inceleme.html   # elle inceleme sayfası
```

## Biçim

```json
{
  "id": "mc_atis-007",
  "kategori": "mc_atis",
  "aciklama": "Neden bu hamle beklendiği.",
  "dagitim": {"tohum": 600123, "baslayan": 2},
  "hamleler": [[2, ["cek", -1]], [2, ["at", 17]], ...],
  "ozet": {"koltuk": 1, "evre": "atis", "el": [...], "gosterge": 9, "okey": 10, "alinabilir": -1,
           "deste": 31, "tur": 14, "atiklar": [[...], [...], [...], [...]], "el_sayilari": [...]},
  "beklenen": [["at", 23]],
  "kabul": [["at", 23]],
  "dogrulama": {"oracle": [{"hamle": ["at", 23], "ort": -0.41, "se": 0.0}, ...], "model": [...]},
  "durum": "regresyon"
}
```

- **Pozisyonu kurma:** Klasik kurallarla `dagitim` dağıtılır, `hamleler` sırayla uygulanır
  (`[koltuk, [tür, taş]]`). Sıra `ozet.koltuk`'tadır.
- **Hamle türleri:** `cek`, `al`, `at`, `bitir`, `goster`. Taş kimliği: renk·13 + (sayı − 1). Renkler
  sırasıyla sarı, mavi, siyah, kırmızı; 52 sahte okey.
- **`ozet`:** Yeniden kurulan durumun okunur özeti. Test bunu yeniden kurulan durumla karşılaştırır.
  Kurallar ya da dağıtım değişirse pozisyon "kurallar değişti" diye düşer.
- **`kabul`:** Motorun hamlesi bu listede olmalı.
- **`beklenen`:** Doğru hamle. `okey_atma` kategorisinde boş; orada okey dışındaki her atış kabul.
- **`durum`:**
  - `regresyon`: motor doğru oynuyor; geçmesi zorunlu.
  - `bilinen_hata`: makine doğrulamalı ama motor şu an yanlış oynuyor; beklenen hata olarak koşar.

## Kategoriler

| Kategori | Beklenen | Doğrulama |
|---|---|---|
| `gosterge` | göstergeyi göster | kural |
| `bitir` | en çok puanlı bitiş | kural; puan, oyun bitirilerek ölçülür |
| `al_bitiriyor` | eli bitiren taşı soldan al | kural |
| `okey_al` | soldaki okeyi al | kural (doğal oyunda nadir) |
| `okey_atma` | okey dışında bir taş at | kural |
| `mc_atis` | kabul kümesinden bir atış | dışarıda kalan taşlar iki değerlendirmede de açık farkla kötü |
| `mc_cekme` | al ya da çek | kahin ve bilgi kümesi değerlendirmesi aynı seçeneği açık farkla seçiyor |

`mc_` kategorilerinde iki ayrı değerlendirme yapılır. İkisi de rollout'ları hızlı politikayla oynar
ve ortak rastgele sayılar kullanır:
- **Kahin:** gerçek rakip elleri, deste karıştırılır.
- **Bilgi kümesi:** oyuncunun gözleminden, rakip modeli ağırlıklı örneklenen dünyalar.

**Açıkça kötü hamle:** bir değerlendirmede o değerlendirmenin en iyisinden farkı ≥ max(4·SE, 0,08
puan) olan hamle. SE, en iyiyle eşli farkın standart hatasıdır.

**Kabul kümesi:** en az bir değerlendirmede açıkça kötü olmayan hamleler (`acceptable_set`). Pozisyon
yalnız şu üç koşulda kullanılır:
- En az bir hamle dışarıda kalır.
- Kümede `mc_cekme`'de tek hamle olur. Bu, iki değerlendirmenin de aynı seçeneği açık farkla seçmesi
  demektir.
- `mc_atis`'te küme en çok adayların yarısı olur.

Atışta en iyi birkaç taş çoğu zaman birbirine çok yakındır. Tek kazanan arayan ilk üretimde 3692
denemenin yalnız 9'u sonuç verdi. Bu yüzden atış testi "motor açıkça kötü bir taş atmasın"
biçimindedir. `beklenen`, iki değerlendirmenin en iyileridir.

**Elle doğrulama:** `inceleme.html` sayfasında her pozisyon görsel olarak incelenip "katılıyorum /
katılmıyorum" ve not ile işaretlenebilir. Sonuçlar `inceleme-sonuclari.json` olarak dışa aktarılır.
Katılınmayan pozisyonlar gözden geçirilip düzeltilir ya da kümeden çıkarılır.
