# Faz 3 raporu — Katman 2: Görünmeyen taş takibi ve ilk karar motoru

- **Tarih:** 2026-12-14
- **Motor sürümü:** 0.0.1
- **Makine:** Windows 11, 20 mantıksal çekirdek, MSVC Release
- **Kararlar:** [ADR 0004](../kararlar/0004-faz3-karar-motoru.md)

## Kabul kriterleri

| Kriter | Hedef | Sonuç | Durum |
|---|---|---|---|
| Engine v1 – 3×GreedyBot | 20.000 oyunda anlamlı biçimde > %25 | **%51,68** (%95 GA 51,03 – 52,32), duplicate deal, 5.000 dağıtım × 4 rotasyon | ✅ |
| Karar süresi | p99 < 5 ms | Gerçek oyunlarda 9.800 karar: p99 **2,7 – 3,2 ms** (iki koşu), p50 0,34 ms. Tracker kurulumu dahil | ✅ |

GA'nın alt ucu bile %25'in iki katı. Normal yaklaşımla z ≈ 75.

## Arena

```
uv run python -m sim.arena --lineup enginev1,greedy,greedy,greedy --deals 5000 --workers 20 \
    --json docs/raporlar/faz3-arena.json --md docs/raporlar/faz3-arena.md
```

- **Oyun:** 20.000 (bitiş 19.301, berabere 699, iptal 0)
- **Süre:** 39 sn (20 iş parçacığı)

| Oyuncu | Kazanma (%95 GA) | Ort. puan (%95 GA) | Ort. bitiş turu |
|---|---|---|---|
| enginev1 | **%51,68** (51,03 – 52,32) | −1,330 (−1,347 – −1,313) | 36,9 |
| greedy#1 (motorun sağı) | %13,46 (13,04 – 13,89) | −2,106 | 36,9 |
| greedy#2 | %15,62 (15,18 – 16,07) | −2,058 | 37,2 |
| greedy#3 | %15,74 (15,29 – 16,19) | −2,056 | 38,1 |

Motorun sağındaki oyuncu (motorun atıklarını alabilen) en az kazanan rakip. Tehlike terimi işini
yapıyor.

Ayrıntılı çıktı: [faz3-arena.md](faz3-arena.md), [faz3-arena.json](faz3-arena.json).

### Ağırlık taraması

Bot tanımı `enginev1:w1:w2:w3:pay`. Hepsi aynı tohumla, duplicate deal, 3×greedy'ye karşı.

**2.500 dağıtım (10.000 oyun):**

| w1 : w2 : w3 : pay | Kazanma (%95 GA) | Ort. puan |
|---|---|---|
| 100 : 1 : 3 : 3 (ilk varsayılan) | %49,39 (48,48 – 50,30) | −1,368 |
| 100 : **0** : 3 : 3 (ilerleten yok) | %29,30 (28,47 – 30,13) | −1,691 |
| 100 : 1 : **0** : 3 (tehlike yok) | %51,49 (50,57 – 52,41) | −1,354 |
| 100 : 1 : **10** : 3 | %46,67 (45,77 – 47,57) | −1,407 |
| 100 : 1 : 3 : **1** | %47,68 (46,76 – 48,60) | −1,417 |
| 100 : 1 : 3 : **6** | %49,93 (49,02 – 50,84) | −1,353 |
| 100 : 1 : 3 : **99** (eksik düşmedikçe alma) | %47,98 (47,06 – 48,90) | −1,367 |

**5.000 dağıtım (20.000 oyun), öne çıkanlar:**

| w1 : w2 : w3 : pay | Kazanma (%95 GA) | Ort. puan | Sağdaki greedy'nin kazancı |
|---|---|---|---|
| 100 : 1 : 3 : 3 | %49,58 (48,93 – 50,22) | −1,367 | %13,99 |
| 100 : 1 : 0 : 3 | %51,44 (50,80 – 52,09) | −1,356 | %14,99 |
| 100 : 1 : 1 : 3 | %51,22 (50,57 – 51,87) | −1,344 | %13,71 |
| 100 : 1 : 0 : 6 | %51,77 (51,12 – 52,42) | −1,340 | %14,66 |
| **100 : 1 : 1 : 6** (yeni varsayılan) | **%51,68** (51,03 – 52,32) | **−1,330** | **%13,46** |

Sonuçlar:
- **İlerleten sayısı motorun asıl kazancı.** w2 = 0 ile kazanma %29'a iniyor.
- **Tehlike terimi küçük tutulmalı.** w3 = 3'te kendi kazancımız düşüyor. w3 = 1 kazancı korurken
  sağdaki oyuncuyu en çok frenliyor ve en iyi ortalama puanı veriyor.
- **Alma payı 6, 3'ten biraz daha iyi.** Fark GA içinde; tutarlı yönde olduğu için seçildi.

Bu bir "hafif" tarama. Faz 6 sistematik ayarı (CMA-ES / Bayes) yapacak.

## Karar gecikmesi (`okey_bench 500 decision`)

Motor koltuk 0'da, 3 açgözlü bota karşı 500 gerçek oyun. Süreye tracker'ın olaylardan kurulması
dahil.

| Ölçüm | n | Ortalama | p50 | p99 | p99,9 |
|---|---|---|---|---|---|
| Çekme evresi | 4.859 | 0,41 – 0,45 ms | 0,30 | 2,1 – 2,6 | 4,5 – 5,0 |
| Atış evresi | 4.941 | 0,57 – 0,62 ms | 0,38 | 3,0 – 3,6 | 6,7 – 6,9 |
| Tümü | 9.800 | 0,49 – 0,53 ms | 0,34 | **2,7 – 3,2** | 5,8 – 6,1 |

Aralıklar iki koşunun değerleri. Tek tük 10–25 ms'lik en kötü değerler işletim sistemi
gürültüsü: aynı koşuda `solve_hand`'in en kötüsü de 3,8 ms çıkıyor.

### Gelişim

İlk sürümün maliyeti, eksik sayısı 4–5 olan ellerdeydi. Burada her aday için ~50 "eksik düşer mi"
araması gerekiyor. Ölçüm (4.000 oyun ortası eli):

| Eksik | El | `improving_weight` ortalama | p99 |
|---|---|---|---|
| 1 | 788 | 139 µs | 454 µs |
| 2 | 1.639 | 241 µs | 816 µs |
| 3 | 1.146 | 344 µs | 1.175 µs |
| 4 | 303 | 458 µs | 1.426 µs |
| 5 | 23 | 516 µs | 2.337 µs |

Üç değişiklikle hızlandı (ADR 0004, madde 3–5):
1. Eşikli arama: soru "tam çözüm" yerine "bilinen eksikten iyisi var mı".
2. Ortak ilerleten süzgeci (`improving_superset`): ikinci en az eksikli adaydan itibaren yalnızca
   16 taşlık elde eksik düşüren tipler denenir.
3. Çekme kararı, tam atış değerlendirmesi yerine yalnızca "al" koşulunu sınar ve `need` ile erken
   durur.

| Sürüm (300 oyun, eski varsayılanlar) | Ortalama | p50 | p99 |
|---|---|---|---|
| Eşikli arama, süzgeçsiz | 1,53 ms | 0,94 | 8,33 |
| + süzgeç + yeni çekme kararı | 0,43 ms | 0,31 | 2,18 |

Alma payı 6 ile çekme evresinde daha çok aday sınanıyor; son ölçüm (yukarıdaki tablo) bu yüzden
biraz daha yüksek.

### El çözücü (`okey_bench 0 solver`)

| Ölçüm | n | Ortalama | p50 | p99 |
|---|---|---|---|---|
| `solve_hand`, dağıtım, 15 taş | 20.000 | 14,3 µs | 12,4 | 39,6 |
| `solve_hand`, oyun ortası, 15 taş | 20.000 | 15,6 µs | 12,9 | 50,9 |
| `improving_tiles`, oyun ortası, 14 taş | 2.000 | 250 µs | 179 | 998 |

`improving_tiles`, Faz 2'ye göre yaklaşık 2 kat hızlandı (464 → 250 µs). Nedenleri:
- çift yolu artık kapalı formülle sayılıyor (`pairs_kept`), hedef el kurulmuyor;
- arama yığını yığın belleği yerine sabit boyutlu dizide tutuluyor.

## Doğrulama

| Test | Ne denetliyor |
|---|---|
| `Tracker.IncrementalUpdatesMatchFullReplayInRealGames` | Gerçek oyunlarda her olaydan sonra: artımlı = baştan kurulum, ve `unseen[t]` = diğer ellerde gizli + destede kalan kopyalar (oyunun tam bilgisiyle) |
| `Tracker.*` (diğer 5) | Deste sayısı, dağıtımda yalnız gösterge, alınan taşın bilinmesi ve geri atılması, gösterge gösterme, sahte okeyin kendi tipiyle sayılması |
| `ImprovingWeight.EqualsWeightedImprovingTiles` | Eşikli, erken duran `improving_weight` = `improving_tiles` üzerinden ağırlıklı toplam |
| `ImprovingSuperset.KeepsWeightOfEveryBestDiscard` | Süzgeçli ve süzgeçsiz sonuç, en az eksikli her atış için eşit (rastgele + oyun ortası eller, iki profil). Mutasyon: süzgeç eşiği bir kaydırılınca kırılıyor |
| `Decision.EvaluationMatchesFormula` | Hesaplanan her adayın skoru formüle eşit; budanan adayın üst sınırı en iyinin altında |
| `EngineBotV1.DrawDecisionMatchesDefinition` | Gerçek oyunlarda her alma/çekme kararı süzgeçsiz kaba kuvvet tanımıyla aynı. Mutasyon: `≥` yerine `>` konunca kırılıyor |
| `EngineBotV1.PlaysLegalGamesAndNeverDiscardsOkey` | 60 oyun: her hamle yasal, okey atılmıyor, gerekçe anahtarı bilinen bir anahtar |
| `Decision.*` (elle kurulmuş 8 durum) | Bitirme, okeyle bitirmeyi seçme, gösterge, okeyi alma, bitiren taşı alma, işe yaramayan taşı almama, yalnız taşı atma, sağdakini beslememe |

Yeni özellik testleri 20 kat ölçekte de (`OKEY_SOLVER_SCALE=20`) geçiyor.

## Test kapsamı

- **C++ (GoogleTest):** 132 test (Faz 2'de 112). Yeni testler:
  - 6 tracker,
  - 12 karar (9 `Decision`, 3 `EngineBotV1`),
  - 2 ilerleten ağırlığı / süzgeç.
- **Python (pytest):** 44 test (Faz 2'de 39). 5'i yeni Engine v1 bağlama testi:
  - olay isteyen bot,
  - Python ve C++ oyun döngüsünün eşitliği,
  - `decide_v1` sözlüğü ve gerekçe anahtarları,
  - tracker ve elle verilen olaylar,
  - arenada `enginev1`.

## Sonraki faza notlar

- Tracker yalnızca kesin bilgiyi tutuyor. Faz 4'ün parçacık filtresi rakip ellerini bu sayımlara
  uyarak örnekleyecek (`unseen`, `known_in_hand`, `draw_pile_count`).
- Engine v1'in `discards` listesi tüm adayların skorunu veriyor. Faz 4'teki davranış olabilirliği
  için softmax politikası buradan kurulabilir. Atış başına birkaç ms'lik maliyet parçacık başına
  çok fazla; orada süzgeçli ve `need`'li yollar kullanılmalı, gerekirse yaklaşık sürüm yazılmalı.
- Tehlike terimi kaba: yalnızca sağdakinin kesin bilinen taşlarına bakıyor. Faz 4'ün
  `P[rakip][taş]` tahmini bunun yerini alacak.
- Ağırlıklar hafif taramayla seçildi; sistematik ayar Faz 6'da.
