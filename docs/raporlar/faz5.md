# Faz 5 raporu — Katman 4: İleriye dönük arama

- **Tarih:** 2026-12-14
- **Motor sürümü:** 0.0.1
- **Makine:** Windows 11, 20 mantıksal çekirdek, MSVC Release
- **Kararlar:** [ADR 0006](../kararlar/0006-faz5-arama.md)

## Kabul kriterleri

| Kriter | Hedef | Sonuç | Durum |
|---|---|---|---|
| `EngineBotV3` – `EngineBotV2` | duplicate deal, anlamlı fark | Arena ölçülmedi (aşağıda). Kahin MC ölçüsünde 512 dünyalı arama V2'ye oyun başına **+0,083** puan ekliyor (≈ +2,5 puan kazanma oranı) | ⏳ arena ertelendi |
| Karar süresi | telefonda ≤ 500 ms, p99 ≤ 800 ms | Masaüstünde 512 dünya: 1 iş parçacığı ort **754** / p99 **1314 ms**; 4 iş parçacığı ort **205** / p99 **358 ms**. Telefon 2 kat yavaşsa 4 iş parçacığıyla sınırda (~410 / ~720 ms); 3 kat yavaşsa aşar ve `time_budget_ms` ile sınırlanmalı. Telefonda ölçülmedi | ⚠️ masaüstünde 4 iş parçacığıyla ✅ |
| 100 ms bütçe kaybı | ölçülüp raporlanmalı | 128 dünya (100 ms'ye sığan ayar) 512 dünyanın kazancının **%29**'unu koruyor: oyun başına +0,024 yerine +0,083 puan. Kayıp ≈ 1,8 puan kazanma oranı | ✅ |

### Kabul arenası neden yok

`EngineBotV3` arenada pahalı:
- Her karar 512 dünyayı sonuna kadar oynuyor; tek iş parçacığında karar başına ortalama ~0,75 sn.
- 2000 dağıtım × 4 rotasyon, V3 için oyun başına ~15 karar demek. Bu, 20 çekirdekte 3,5–4 saat
  sürüyor.

İki deneme yarıda kesildi:
- ilki yaklaşık 2,3 saatte,
- ikincisi aynı anda koşan ölçümler yüzünden tahmini 7 saate uzayınca.

Kullanıcı kararıyla (2026-12-14) arena sonraya bırakıldı. Koşmak için:

```
uv run python -m sim.arena --lineup enginev3,enginev2,enginev2,enginev2 --deals 2000 \
    --chunk-size 25 --progress --json docs/raporlar/faz5-arena-v2.json --md docs/raporlar/faz5-arena-v2.md
```

Makinede başka yük yokken koşulmalı.

Aramanın V2'ye katkısı arena yerine düşük varyanslı `mcq` ölçüsüyle ölçüldü (aşağıda). Kalibrasyon:
+0,01 puan/oyun ≈ +0,3 puan kazanma oranı. 512 dünyalı aramanın beklenen etkisi buna göre V2'ye
karşı **~+2,5** puan kazanma oranı. Faz 4'teki 20.000 oyunluk arenada %95 GA genişliği ±0,46
puandı. 2000 dağıtımlık arenanın bu farkı ayırt etmesi beklenir; bu bir tahmin, ölçüm değil.

## Hızlı rollout politikası

`okey_bench 8000 fast`. Rakipler aynı tohumlarla oynuyor.

| Dizilim | `fast` kazanma | Karşılaştırma |
|---|---|---|
| 3×enginev1'e karşı | %20,15 | V1 aynı dizilimde %24,27 |
| 3×greedy'ye karşı | %42,18 | – |

Hız: tur başına ~20–45 µs, dağıtımdan bitişe oyun ~0,6–1,5 ms.

Geri alınan kısayol, "çekilen taş işe yaramıyorsa doğrudan at":

| | Tur başına | Rollout oyun uzunluğu | Bitirme oranı |
|---|---|---|---|
| Kısayolsuz (kalan) | 45,8 µs | 31,8 tur | %96,5 |
| Kısayollu | 28,6 µs | 35,3 tur | %88 |

## Arama: kahin ve gerçekçi belirlenimleştirme

`okey_bench 2000 mc MOD 4 64 [Z]`: koltuk 0 v1 tabanıyla oynar, 3×enginev1'e karşı, aynı
dağıtımlar, K = 4, 64 dünya.

| Mod | Kazanma | Değişen karar / oyun |
|---|---|---|
| 0: düz v1 | %24,50 | – |
| 1: kahin dünyalar, kapısız (z = 0) | %22,35 | 6,66 |
| 1: kahin dünyalar, z = 2 | **%27,00** | 0,67 |
| 2: düzgün örnekleme, z = 2 | %24,80 | 0,44 |
| 3: rakip modeli (sinir ağı), z = 2 | %24,90 | 0,43 |

Sonuçlar:
- Kapı şart. Kapısız arama, gerçek ellerle bile gürültüyü kovalayıp kaybettiriyor.
- Gerçek eller bilinince arama +2,5 puan kazandırıyor. Faz 4'teki tek adımlık kahinin tavanı +1,2
  puandı.
- 64 dünyayla gerçekçi belirlenimleştirmenin kazancı gürültü düzeyinde. Dünya sayısı artınca
  belirginleşiyor (aşağıda).

## Ayar taraması (`mcq`)

`okey_bench N mcq MOD K DÜNYA Z TABAN` nasıl çalışır:
- Taban motor oynar; oyunun gidişatını arama değiştirmez.
- Gerçekçi arama bir kararı değiştirmek istediğinde, iki hamle de kahin MC ile puanlanır.
- Kahin MC: gerçek rakip elleri, karıştırılmış deste, 1000 dünya, CRN.
- **Oyun başına** sütunu, aramanın gerçek beklenen puan kazancıdır.

Rakipler 3×enginev1, mod 3 (rakip modeli) aksi belirtilmedikçe.

| Taban | Ayar | Oyun | Değişiklik / oyun | Kahin farkı / değişiklik | İyileşen | Oyun başına |
|---|---|---|---|---|---|---|
| v1 | K4, 64 dünya, z2 | 1000 | 0,427 | +0,029 ± 0,013 | %56 | +0,012 |
| v1 | aynı, düzgün örnekleme | 1000 | 0,481 | – | %57 | +0,017 |
| v1 | z = 1 | 1000 | 2,36 | – | %47 | −0,022 |
| v1 | K = 8 | 1000 | 0,594 | – | %53 | +0,010 |
| v1 | 256 dünya | 1000 | 0,571 | +0,084 ± 0,011 | %65 | +0,048 |
| v1 | 256 dünya, z = 3 | 600 | 0,118 | – | %75 | +0,019 |
| v1 | 256 dünya, düzgün | 600 | 0,623 | – | %66 | +0,054 |
| v1 | **512 dünya** | 600 | 0,763 | +0,110 ± 0,014 | **%74** | **+0,084** |
| v2 | 64 dünya | 1000 | 0,419 | – | %50 | +0,001 |
| v2 | 128 dünya | 600 | 0,442 | +0,055 ± 0,018 | %56 | +0,024 |
| v2 | 256 dünya | 600 | 0,532 | – | %62 | +0,043 |
| v2 | **512 dünya (varsayılan)** | 600 | 0,730 | +0,113 ± 0,015 | %69 | **+0,083** |

Bulgular:
- Dünya sayısı asıl kaldıraç. 64 dünyada arama neredeyse yazı-tura. 512 dünyada değiştirdiği
  kararların dörtte üçü gerçekten daha iyi.
- Çekme kararları en kazançlı. 512 dünyada (v1 tabanı) değişen alma/çekme kararlarının %82'si
  iyileşme.
- K = 8 ve z = 1 kazandırmıyor; z = 3 isabetli ama seyrek.
- Rakip modeli düzgün örneklemeyle aynı. Faz 4'ün sonucuyla tutarlı: açık bilgiden çıkarılan rakip
  bilgisinin değeri küçük.
- V2 tabanında 512 dünyada kazanç v1 tabanındakiyle aynı (+0,083 – +0,084). Daha az dünyada V2 tabanı biraz geride; V2 bazı kolay kararları zaten düzeltmiş.
- V2 tabanı, 512 dünya: değişen çekme kararlarının %79'u, atışların %65'i iyileşme.

## 100 ms bütçe

Telefonda ölçüm yok (Faz 9). Masaüstünde dünya sayısı ve süre birlikte ölçüldü. Bütçe dünya
sayısından şöyle türetiliyor:
- Telefonun masaüstünden 2–3 kat yavaş olduğu,
- ve 4 iş parçacığı kullanılacağı varsayılıyor.
Bu varsayımla telefondaki 100 ms, masaüstünde 4 iş parçacığıyla ~35–50 ms'ye denk gelir. Bu da ~100–128 dünya eder (128 dünya ort 53 ms).

| Dünya | 1 iş parçacığı ort / p99 | 4 iş parçacığı ort / p99 | Oyun başına kazanç (v2 tabanı) | 512'ye oran |
|---|---|---|---|---|
| 64 | – | – | +0,001 | %1 |
| 128 | 191 / 342 ms | 53 / 96 ms | +0,024 | %29 |
| 256 | 382 / 658 ms | 108 / 191 ms | +0,043 | %52 |
| 512 | 754 / 1314 ms | 205 / 358 ms | +0,083 | %100 |

Süreler `decide_v3` Python çağrısından, 30 oyun, koltuk 0, yalnız arama yapılan kararlar; makinede
başka yük yok.

Uygulamada zaman bütçesi `time_budget_ms` ile verilir. Arama, bütçe dolunca (en az 16 dünyadan
sonra) yeni dünya başlatmaz. Yani 100 ms modunda dünya sayısı cihazın hızına göre kendiliğinden
ayarlanır.

## Stratejik kararlar

| Plan maddesi | Nasıl çözüldü |
|---|---|
| 7 çift | El çözücü çift yolunu içeriyor; adaylar ve rollout'lar onu kendiliğinden değerlendiriyor |
| Okey bekle / bitir | Okey eldeyken bitirebiliyor ve bitiş okey atarak değilse "bitir" ve "en iyi atışla bekle" iki aday olarak aranıyor (`arama_bekle`) |
| Gösterge | Her zaman gösteriliyor: puan getiriyor, bedeli yok; aramaya sokulmadı |
| Savunmaya geçiş | Ayrı aday yok; rakiplerin olası bitişleri rollout değerine giriyor. V2'nin savunma kuralı tabanda duruyor |

## Doğrulama

| Test | Ne denetliyor |
|---|---|
| `World.MirrorsGameUnderFastPolicy` | 200 oyunda `World::apply` = `Game::apply` (aynı hamleler, aynı sonuç) |
| `World.FromGameMidGame` | 50 oyunun her hamlesinde `world_from_game` oyunun tam durumuyla aynı (eller, deste sırası, atık, sıra) |
| `Rollout.EndsWithValidResult` | Rollout biter; kazananın eli 14 taş, değer kazanana +puan, diğerine −puan; berabere yalnız deste bitince ve 0 |
| `FastBot.MatchesFastPolicyAndPlaysLegally` | `fast` botu = `fast_policy`; her hamle yasal |
| `SampleWorld.ConsistentWithObservation` | Örneklenen dünyada taş korunumu: görülen + eller − bilinen + deste = 2 kopya |
| `SampleWorld.HoldProbabilitiesBiasSampling` | Tutma olasılıkları örneklemeyi yönlendiriyor |
| `MonteCarlo.DeterministicAndFinishIsBest` | Aynı tohum aynı sonuç; bitirebilen elde bitiş en iyi aday |
| `MonteCarlo.ThreadCountDoesNotChangeResult` | 1 ve 4 iş parçacığı aynı değerleri veriyor |
| `MonteCarlo.TimeBudgetStopsEarlyAfterMinWorlds` | Bütçe dolunca durur, ama en az `min_worlds` dünyadan sonra |
| `EngineBotV3.PlaysLegalGamesAndNeverDiscardsOkey` | Her hamle yasal, okey atılmıyor, seçilen aday en yüksek değerli |
| `EngineBotV3.WithClosedGateEqualsV2` | Kapı kapalıyken (z = 1e9) her karar V2 ile aynı |
| `EngineBotV3.SpecParsing` | `enginev3` ve `fast` tanımları; eksik ya da geçersiz değerler reddediliyor |

Python: `decide_v3` yasal hamle ve sıralı aday değerleri veriyor. Sonuç deterministik ve iş
parçacığından bağımsız; geçersiz parametreler `ValueError` veriyor.

## Test kapsamı

- **C++ (GoogleTest):** 160 test (Faz 4'te 148).
- **Python (pytest):** 55 test (Faz 4'te 49). Yeni 6 test:
  - `decide_v3` bağlaması için 4 test,
  - arena için 2 test: `--chunk-size` ve `--progress`.

## Sonraki faza notlar

- **Kabul arenası:** V3 – 3×V2 arenası makine boşken koşulup bu rapora eklenmeli.
- **Rollout politikası aramanın tavanını belirliyor.** `fast` V1'den ~4 puan zayıf. Daha güçlü ama
  hızlı bir politika, örneğin V1'in ucuz bir kısmı, en olası iyileştirme yolu. Ölçüsü `mcq`.
- **Seçici arama süreyi düşürür.** Aramanın kazancının çoğu çekme kararlarından ve az sayıda
  belirsiz atıştan geliyor. Yalnız adayların taban skorları yakın olduğunda aramak, ortalama süreyi
  düşürebilir.
- **Telefon ölçümü (Faz 9):** 512 dünya, 4 iş parçacığı ve 100 ms bütçe orta segment cihazda
  ölçülmeli.
