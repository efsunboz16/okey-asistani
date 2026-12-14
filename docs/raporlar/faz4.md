# Faz 4 raporu — Katman 3: Rakip modeli

- **Tarih:** 2026-12-14
- **Motor sürümü:** 0.0.1
- **Makine:** Windows 11, 20 mantıksal çekirdek, MSVC Release, RTX 5050 (eğitim)
- **Kararlar:** [ADR 0005](../kararlar/0005-faz4-rakip-modeli.md)

## Kabul kriterleri

| Kriter | Hedef | Sonuç | Durum |
|---|---|---|---|
| Rakip modeli – uniform | log-loss'ta anlamlı iyileşme | Sinir ağı test kümesinde **0,914** oran (193k kayıt, 8,5 M tahmin). 200 oyunda: greedy 0,824, humanlike 0,862, enginev1 0,960 | ✅ |
| `EngineBotV2` – `EngineBotV1` | duplicate deal, anlamlı fark | 3×enginev1'e karşı **%24,74** (%95 GA 24,28 – 25,20). Eşit güçte beklenen %25; fark yok | ❌ |
| Güncelleme süresi | olay başına p99 < 20 ms (telefonda) | Masaüstünde sinir ağı (3 rakip) p99 **0,37 – 0,70 ms**; parçacık filtresi (512) p99 **1,9 – 2,4 ms**. Telefonda ölçülmedi | ⚠️ masaüstünde ✅ |

İkinci kriter karşılanmadı, faz kullanıcı onayıyla bu haliyle kapatıldı. Gerekçe aşağıda (*Neden V2
> V1 olmadı*) ve ADR 0005 §4–6'da.

Üçüncü kriter için iki not:
- Masaüstü değeri hedefin ~10–50'de biri. Telefonun birkaç kat yavaş olması bile hedefi aşmaz.
- Gerçek telefon ölçümü Faz 9'daki cihaz testlerinde yapılacak.

## Rakip modeli

### Log-loss (uniform'a oran, küçük daha iyi)

Sinir ağı, test kümesi (`sim/ml/train_opponent.py`, `data/opponent/report.json`):

| Ölçüt | Model | Uniform |
|---|---|---|
| Tutma log-loss (kesin olmayan tipler) | 0,4819 | 0,5273 |
| Oran | **0,914** | 1 |
| Kalibrasyon hatası (ECE, 10 kutu) | 0,0042 | – |
| İlk 5 tahminin isabeti | **%49,1** | %31,1 |
| Eksik sınıfı doğruluğu (7 sınıf) | %40,7 | – |
| "Bitirmeye yakın" (eksik ≤ 1) log-loss, taban oran %13,2 | 0,319 | – |
| Bitiren taş AUC (14'lük eller, gözlemcinin elindeki tipler) | **0,844** | 0,5 |
| Bitiren taş log-loss, taban oran %1,26 | 0,0551 | 0,0674 |

Parçacık filtresi ile sinir ağı, `okey_bench 200 opponent opp=<bot>` ile (gözlemci greedy, 200
oyun):

| Rakipler | Parçacık filtresi (512) | Sinir ağı |
|---|---|---|
| greedy | 0,931 | **0,824** |
| humanlike | 0,945 | **0,862** |
| enginev1 | 1,002 | **0,960** |
| random | 1,020 | 1,074 |

Rastgele oynayan rakipte iki model de uniform'dan kötü. Rastgele botun hamleleri bilgi taşımıyor;
gerçek bir oyuncu böyle oynamaz.

### Gecikme

Dört kıyaslama paralel koştu; tek başına koşunca değerler biraz daha düşük.

| İşlem | ort | p99 | p99,9 |
|---|---|---|---|
| Sinir ağı, 3 rakip, özellik çıkarımı dahil | 0,23 – 0,26 ms | 0,37 – 0,70 ms | 0,9 – 2,8 ms |
| Parçacık filtresi, olay başına (512 parçacık) | 0,72 – 0,78 ms | 1,9 – 2,4 ms | 2,7 – 6,7 ms |

Parçacık filtresi en kötü durumda 24 ms'ye çıktı (rastgele rakip, alma olayı). Bu tek ölçüm
aykırı değer; p99,9 bile 7 ms'nin altında.

## Engine v2 arenası

```
uv run python -m sim.arena --lineup enginev2,enginev1,enginev1,enginev1 --deals 5000 --workers 20 \
    --json docs/raporlar/faz4-arena-v1.json --md docs/raporlar/faz4-arena-v1.md
uv run python -m sim.arena --lineup enginev2,greedy,greedy,greedy --deals 5000 --workers 20 \
    --json docs/raporlar/faz4-arena-greedy.json --md docs/raporlar/faz4-arena-greedy.md
```

**3×enginev1'e karşı** (20.000 oyun, 100 sn):

| Oyuncu | Kazanma (%95 GA) | Ort. puan (%95 GA) |
|---|---|---|
| enginev2 | %24,74 (24,28 – 25,20) | −1,919 (−1,933 – −1,904) |
| enginev1#1 (v2'nin sağı) | **%24,28** (23,81 – 24,75) | −1,926 |
| enginev1#2 | %25,04 (24,57 – 25,51) | −1,912 |
| enginev1#3 (v2'nin solu) | %25,52 (25,06 – 25,98) | −1,902 |

**3×greedy'ye karşı:** enginev2 %50,87 (50,22 – 51,52). Faz 3'te enginev1 aynı dizilimde %51,68
(51,03 – 52,32) almıştı; aralıklar örtüşüyor.

V2, sağındaki oyuncuyu beslemeyi gerçekten azaltıyor: en az kazanan rakip v2'nin sağındaki. Ama bu
kazanç, v2'nin kendi kazanmasına geçmiyor. Kısa ölçüm (2.000 oyun, sağdakinin v2'nin atığıyla
bitirmesi):

| Bot | Kazanma | Sağdakinin aldığı atık oranı | Sağdakini bitiren atık / oyun |
|---|---|---|---|
| enginev1 | %25,25 | %34,7 | 0,113 |
| enginev2 (bitiren ağırlığı 30) | %25,20 | %33,6 | 0,098 |

### Taranan V2 değişkenleri

Hepsi 2.500 dağıtım × 4 rotasyon, 3×enginev1'e karşı, aynı tohumla. Tanım
`enginev2:w_tehlike:bitiren_ağırlığı:savunma_eşiği:canlı`.

| Değişken | Kazanma (%95 GA) |
|---|---|
| `1:0:2:0` (tam olarak v1) | %24,93 |
| `1:15:2:0` | %24,78 (24,13 – 25,43) |
| `1:30:2:0` | %24,77 (24,12 – 25,42) |
| `1:60:2:0` | %24,56 (23,90 – 25,22) |
| `1:100:0.5:0` | %24,39 (23,73 – 25,05) |
| `1:30:0.5:0` (varsayılan) | %24,77 (24,12 – 25,42) |
| `1:30:0.3:0` | %24,77 (24,12 – 25,42) |
| `1:0:0.1:0` (yalnız savunma) | %24,87 |
| `1:0:0.15:0` | %24,92 |
| `1:0:0.2:0` | %24,93 |

İlk V2 tasarımı da tarandı:
- Tanımı: `Σ bağ(x,u)·P[sağ][u]` tehlike, `P(eksik ≤ 1)` ile büyütme, yakınlık eşikli savunma,
  canlı ilerleten sayımı.
- 3×enginev1'e karşı en iyi değişken %25,06, varsayılan %23,42.
- 3×greedy'ye karşı varsayılan %48,60. Tehlike/savunma kapalıyken %51,93.

## Neden V2 > V1 olmadı

Rakip bilgisinin bu motor için ne kadar değerli olabileceği tam bilgili kahinlerle ölçüldü
(`okey_bench 8000 oracle MOD`, 3×enginev1):

| Kahin | Kazanma | Fark |
|---|---|---|
| düz v1 | %24,27 | – |
| sağdakini bitirecek taşı atmaz | %25,46 | **+1,19** |
| sağdakini bitirecek taşı hiç atmaz (eksik artsa da) | %25,47 | +1,20 |
| sağdakini ilerletecek taşı atmaz | %20,95 | −3,32 |
| ilerletenleri gerçek deste içeriğiyle sayar | %23,86 | −0,41 |

Rakiplerin ellerini tam bilen bir v1 bile en fazla ~1,2 puan kazanıyor. Kazancın tamamı sağdakini
bitirecek taşı atmamaktan geliyor.

Açık bilgiyle bitiren taşı tahmin etmek zor. Sağdaki rakip için, gözlemcinin elindeki tiplerde
bitiren çıktısı şöyle:

| Eşik | İşaretlenen adaylar | İsabet | Yakalama |
|---|---|---|---|
| 0,05 | %4,2 | %10,8 | %36 |
| 0,10 | %1,4 | %18,5 | %21 |
| 0,20 | %0,4 | %30,9 | %10 |
| 0,30 | %0,15 | %38,3 | %5 |

Yakalanan bitiren taşlar kahin kazancının ancak küçük bir kesrini getiriyor. Bu kesir de yanlış
alarmların hücumdan götürdüğüyle dengeleniyor. Duplicate deal ile 20.000 oyunda %95 GA genişliği
±0,46 puan. Beklenen gerçek fark bunun altında kaldığı sürece "anlamlı fark" ölçülemez.

## Doğrulama

| Test | Ne denetliyor |
|---|---|
| `OpponentModel.ParticlesStayConsistentInRealGames` | Gerçek oyunlarda her olaydan sonra her parçacık: taş korunumu, el sayıları, kesin bilinen taşlar |
| `OpponentModel.KnownTilesAreCertain` | Alınan ve elde bilinen taşlar olasılık 1 |
| `OpponentModel.WithoutBehaviorIsAsGoodAsUniform` | Davranışsız filtre log-loss'ta uniform ile aynı (± %3): onarım sapması zararsız |
| `OpponentModel.FromObservationEqualsIncrementalUpdates` | Günlükten kurulum = olay olay güncelleme |
| `OpponentModel.BeatsUniformAgainstGreedyOpponents` | 30 oyunda log-loss < 0,96 × uniform |
| `OpponentModel.DeficiencyProbabilityIsAProbability` | `deficiency_at_most` [0, 1] ve k'da artan |
| `OpponentFeatures.DatasetRecordsAreConsistent` | Kayıtlarda maske = kesin olmama, hedefler kesinlerle tutarlı, okey tek-sıcak. Bitiren taşlar: 15'likte tanımsız, 14'lükte "bitiren var ⇔ eksik ≤ 1", eksik 0 ise hepsi bitiren |
| `OpponentFeatures.DatasetIsDeterministic` | Aynı tohum → aynı bayt dizisi; farklı tohum → farklı |
| `OpponentFeatures.HistoryBlocksMatchTheLog` | Atık, alma ve "alabilecekken almadı" blokları olay akışından elle sayımla aynı |
| `OpponentNet.MatchesTrainingFramework` | C++ çıkarımı PyTorch altın çıktılarıyla 1e-4 içinde aynı (113 çıktı) |
| `OpponentNet.PredictionRespectsCertainties` | Kesin bilinenler 1, görünmeyeni olmayanlar 0, olasılıklar [0, 1], eksik dağılımı toplamı 1 |
| `EngineBotV2.PlaysLegalGamesAndNeverDiscardsOkey` | 30 oyun: her hamle yasal, okey atılmıyor, `decide_v2` = bot, anahtar biliniyor |
| `EngineBotV2.WithoutModelTermsEqualsV1` | Model terimleri kapalıyken her karar ve gerekçe v1 ile aynı |
| `EngineBotV2.DefenseNeverDiscardsLikelyFinishingTile` | Eşiği aşan taş, eşiğin altında aday varken atılmıyor |
| `EngineBotV2.SpecParsing` | `enginev2` tanımları |
| `Bots.AffinityMatchesDefinitionOnRandomHands` | Hızlı `tile_affinity` = tanım (20.000 el, iki kural profili) |

## Test kapsamı

- **C++ (GoogleTest):** 148 test (Faz 3'te 132).
- **Python (pytest):** 49 test (Faz 3'te 44). Yeni 5 test:
  - `decide_v2`
  - `enginev2` botu
  - `predict_opponent`
  - veri üretimi
  - `OpponentModel` bağlaması

## Sonraki faza notlar

- Rakip modeli asıl değerini Faz 5'te gösterebilir. ISMCTS gizli elleri belirlenimleştirirken
  uniform yerine bu modelden örneklemeli:
  - Sinir ağı marjinalleri hızlı ama ortak dağılım değil.
  - Parçacık filtresinin parçacıkları doğrudan tutarlı ellerdir.
  - İkisini birleştirmek bir seçenek: sinir ağıyla önsel, parçacıklarla kısıtlar.
- Kahin ölçüsü Faz 5 için de yol gösterici. Tek adımlık sezgiyle rakip bilgisinin tavanı düşük;
  aramanın kazancı başka yerden gelmeli: kendi elinin ileriye dönük değerlendirmesi, deste sonu.
- `okey_bench N oracle` Faz 5'te V3 için de üst sınır ölçmekte kullanılabilir.
