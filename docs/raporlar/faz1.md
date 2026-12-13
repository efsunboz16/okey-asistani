# Faz 1 raporu — Oyun simülatörü ve temel botlar

- **Tarih:** 2026-12-13
- **Motor sürümü:** 0.0.1
- **Makine:** Windows 11, 20 mantıksal çekirdek, MSVC Release
- **Kararlar:** [ADR 0002](../kararlar/0002-faz1-simulator.md)

## Kabul kriterleri

| Kriter | Hedef | Sonuç | Durum |
|---|---|---|---|
| Hız (tek çekirdek, basit botlar) | ≥ 10.000 oyun/dk | 4×greedy: **19.407** oyun/dk (Python arena, `--workers 1`). Saf C++: 4×greedy 18.640, 4×random 173.366 | ✅ |
| Taş korunumu | 1M oyunda 0 ihlal | **1.000.000** oyun, her hamleden sonra denetim: **0 ihlal**, 0 iptal | ✅ |
| Adillik (4 RandomBot) | Kazanma oranları %25 ± GA | Bitişlerin payı 0,248 / 0,249 / 0,254 / 0,248. %25 dördünün de %95 GA'sı içinde. Ki-kare = 0,95 (sd = 3), p = 0,81 | ✅ |

**Adillik ölçüsü hakkında not:** Rastgele botlar oyunların yalnızca %0,93'ünü bitirebiliyor, kalanı
berabere bitiyor. Bu yüzden %25'lik oran, bitişle sonuçlanan oyunlardaki kazanç payı olarak
ölçüldü (9.306 bitiş). Oyun başına kazanma oranları da birbirine eşit çıktı:
%0,23 / 0,23 / 0,24 / 0,23.

## Ölçümler

### 1M RandomBot koşusu (korunum + adillik)

```
uv run python -m sim.arena --lineup random,random,random,random --deals 1000000 \
    --no-duplicate --workers 20 --seed 2026 --check-invariants
```

- **Oyun:** 1.000.000
- **Bitiş:** 9.306 (normal 8.720, çift 584, okeyle 2)
- **Berabere:** 990.694
- **İptal:** 0
- **Süre:** 92,9 sn (20 iş parçacığı, korunum denetimi açık) → 646.106 oyun/dk

### Bot gücü kıyası (duplicate deal, 5.000 dağıtım × 4 rotasyon)

| Dizilim | greedy kazanma (%95 GA) | Rakip başına kazanma | Berabere |
|---|---|---|---|
| greedy + 3×random | **%63,87** (63,19 – 64,54) | random: %0,19 | %35,6 |
| greedy + 3×humanlike | **%30,58** (30,02 – 31,14) | humanlike: %19,47 | %11,0 |

Botların güç sırası beklendiği gibi: greedy > humanlike > random. HumanLike botlar kendi aralarında
dengeli (%19,27 / 19,68 / 19,45). Bu, Faz 3'teki "EngineBotV1 > 3×GreedyBot" ölçümü için
kullanılabilir bir taban çizgisi.

### Motor mikro kıyaslaması (`okey_bench`)

| Ölçüm | Değer |
|---|---|
| `win_type`, rastgele dağıtılmış eller | 0,21 µs/çağrı |
| `win_type`, açgözlü oyun ortası elleri | 1,69 µs/çağrı |
| `legal_actions`, 15 taş | 3,16 µs/çağrı |
| 4×random | 173.366 oyun/dk, 3,6 µs/tur |
| 4×greedy | 18.640 oyun/dk, 70,4 µs/tur |
| 4×humanlike | 16.076 oyun/dk, 68,0 µs/tur |

Açgözlü botun kalan maliyeti büyük ölçüde bitişe yakın, düzenli ellerde yapılan bitiş aramasıdır.
Faz 2'deki el çözücü ("eksik sayısı" hesabı) bu aramanın yerini alacak.

## Bulunan ve düzeltilen hata

İlk arena ölçümünde 10.000 açgözlü oyunun 8'i 1.000 tur sınırında iptal oldu. Sebep, botun alma ve
atma kararlarının tutarsız olmasıydı:
- Alma kararında taşın skoru mutlak bir eşikle karşılaştırılıyordu.
- Atma kararında elin en düşük skorlu taşı atılıyordu.

Eşiği geçen ama elin en yalnız taşı olacak bir taş alınıp hemen geri atılıyor, sağdaki oyuncu da
aynısını yapıyordu. Böylece taş masada sonsuza dek dönüyordu.

Düzeltme: bot, alındıktan sonra hemen atacağı taşı almıyor. Bunu iki test kilitliyor:
- `Bots.GreedyDoesNotTakeATileItWouldDiscardRightAway`,
- `PlayGame.GreedyDoesNotCycleTilesAroundTheTable`.

Düzeltmeden sonra iptal sayısı 0.

## Test kapsamı

- **C++ (GoogleTest, 86 test):**
  - RNG,
  - el gösterimi,
  - bitiş denetimi (elle hazırlanmış zor vakalar, 5.000 rastgele kazanan el, `finish_options` ile
    `win_type` eşdeğerliği),
  - oyun akışı,
  - kural ihlalleri,
  - puanlama, gösterge, deste bitişi,
  - bilgi sızıntısı,
  - botlar ve `play_game`.
- **Python (pytest, 31 test):**
  - RNG'nin bağımsız referansla çapraz doğrulanması,
  - kural profilinin C++'a gidiş-dönüşü,
  - bağlantılar,
  - Python döngüsü ile C++ döngüsünün eşdeğerliği,
  - arena rotasyonu, tekrarlanabilirlik ve metrik tutarlılığı.
