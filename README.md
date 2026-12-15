# Okey Asistanı

Tripoddaki telefonla masayı izleyip Okey'de en doğru hamleyi söyleyen asistan.
Tüm plan: [okey-asistani-proje-plani.md](okey-asistani-proje-plani.md) ·
Kurallar: [docs/kurallar.md](docs/kurallar.md) · Kararlar: [docs/kararlar/](docs/kararlar/)

## Yapı

| Klasör | İçerik |
|---|---|
| `engine/` | C++17 karar motoru çekirdeği, GoogleTest testleri, pybind11 ve JSI bağlantıları |
| `rules/` | Kural profilleri (`klasik.yaml`) |
| `sim/` | Python simülatör, botlar, arena |
| `app/` | React Native (Expo) uygulaması |
| `sim/ml/` | Rakip modeli sinir ağı eğitimi (PyTorch, isteğe bağlı `ml` grubu) |
| `vision/` | Algı verisi: etiket şeması, içe aktarıcılar, sentetik üretici, Label Studio köprüsü (Faz 8, isteğe bağlı `vision` grubu) |
| `opponent_net/`, `positions/` | Sonraki fazlar |

## Geliştirme

C++ çekirdek ve testler:

```sh
cmake -S engine -B build/engine
cmake --build build/engine --config Release
ctest --test-dir build/engine -C Release
```

Python (C++ modülü `okey_engine` olarak derlenir):

```sh
uv sync                 # C++ kaynakları değişince modülü yeniden derler
uv run pytest
uv run ruff check sim
```

Arena (bot turnuvası, duplicate deal, %95 güven aralıkları):

```sh
uv run python -m sim.arena --lineup greedy,random,random,random --deals 5000 --workers 8
uv run python -m sim.arena --lineup random,random,random,random --deals 100000 --no-duplicate --check-invariants
```

Bot tanımları: `random`, `greedy`, `greedy:<eşik>`, `humanlike`, `humanlike:<sıcaklık>:<hata>`,
`enginev1`, `enginev1:<w1>:<w2>:<w3>:<alma_payı>`,
`enginev2`, `enginev2:<w_tehlike>:<bitiren_ağırlığı>:<savunma_eşiği>:<canlı_0/1>`,
`enginev3`, `enginev3:<K>:<dünya>:<z>:<rakip_modeli_0/1>`, `fast` (aramanın rollout politikası).
Motorların tüm ağırlıkları isimli tanımla da verilebilir (Faz 6). Eksik anahtar varsayılanını alır.
`enginev2`'nin varsayılanları Faz 6 ayarından gelir (bkz. `docs/raporlar/faz6.md`):
`enginev2(w1=100,w2=1.42783,w3=0.0505991,take=10,wait=0,def=0.673403,live=0,late=0)`.
Faz 4 değerleri: `enginev2(w2=1,w3=1,take=6,wait=30,def=0.5)`.
V3 de aynı tabanı kullanır: `enginev3(<v2 anahtarları>,K=4,worlds=512,z=2,model=1)`.

Arama botuyla arena uzun sürer; küçük parçalar yükü dengeler, `--progress` ilerlemeyi gösterir:

```sh
uv run python -m sim.arena --lineup enginev3,enginev2,enginev2,enginev2 --deals 2000 --chunk-size 25 --progress
```

El çözücü (eksik sayısı, hedef gruplar, ilerleten taşlar, ıstaka dizilimi):

```python
import okey_engine as oe

okey = oe.okey_from_gosterge(oe.make_tile(2, 9))  # gösterge siyah 9 → okey siyah 10
sol = oe.solve_hand(hand, okey)  # hand: 14/15 taş kimliği listesi
sol["deficiency"], sol["rack_layout"], oe.improving_tiles(hand14, okey)
```

Görünmeyen taş takibi ve ilk karar motoru (Engine v1, gerekçe anahtarıyla):

```python
obs = game.observe(seat, True)  # olay akışıyla
tracker = oe.Tracker.from_observation(obs)
tracker.unseen(obs.hand)  # tip başına görünmeyen kopya sayısı
d = oe.decide_v1(obs)  # {"action", "explanation_key", "deficiency", "ukeire", "discards"}
```

Rakip modeli (Faz 4): parçacık filtresi ve sinir ağı; Engine v2 sinir ağını kullanır:

```python
p = oe.predict_opponent(obs, opp)  # {"hold", "deficiency", "wait", "close"}
model = oe.OpponentModel.from_observation(obs, 512)  # parçacık filtresi
model.hold_probabilities()[opp], model.deficiency_at_most(opp, 1)
d = oe.decide_v2(obs)  # Engine v2: sağdakini bitirecek taştan kaçınır, gerekirse savunur
```

İleriye dönük arama (Faz 5, Engine v3): belirlenimleştirilmiş Monte Carlo, v2'nin kararını yalnız
anlamlı farkla değiştirir:

```python
d = oe.decide_v3(obs)  # 512 dünya, K=4, z=2; tek iş parçacığı, bütçesiz (deterministik)
d = oe.decide_v3(obs, worlds=512, time_budget_ms=300, threads=4)  # uygulama ayarı: anytime
d["search"]  # aday değerleri: [{"action", "mean", "se", "n"}, ...], en iyisi önce
```

Her karar açıklama alanları taşır (Faz 6): değer türü, seçilen hamlenin değeri ve en iyi 2 alternatif.

```python
d = oe.decide(obs, "enginev2")  # ya da "enginev1(...)", "enginev3(worlds=128)"
d["value_kind"]  # "skor" (sezgisel), "ev" (aramanın beklenen puanı) ya da "kural"
d["value"], d["alternatives"]  # [{"action", "value", "delta", "se", "deficiency", "ukeire"}, ...]
# Değerlendirme kipleri: "oracle" (kahin), "model", "uniform".
oe.evaluate_actions(game, actions, "oracle", worlds=1000)
oe.time_decisions("enginev2", "enginev1", games=50)  # karar süresi
```

Ayar, sürüm ligi ve regresyon pozisyonları (Faz 6):

```sh
uv run --group ml python -m sim.tune --generations 20 --deals 1000 --out data/tune/v2   # CMA-ES
uv run python -m sim.league --deals 2000 --md docs/raporlar/surum-ligi.md                # sürüm ligi
uv run python -m sim.positions uret --out positions     # pozisyon üret + makineyle doğrula
uv run python -m sim.positions uret --ekle --seed 7 --quota mc_atis=30   # mevcutların sonuna ekle
uv run python -m sim.positions ayir                     # motor değişince regresyon/bilinen hata
uv run python -m sim.positions denetle                  # motoru pozisyonlarda dene
uv run python -m sim.positions sayfa --out positions/inceleme.html   # elle inceleme sayfası
```

Sinir ağının verisi ve eğitimi (ağırlıklar `engine/src/opponent_net_weights.cpp` içine gömülür):

```sh
uv sync --group ml   # PyTorch (CUDA 12.8 tekerleği, Windows/Linux); düz `uv sync` torch'u kaldırır
uv run python -m sim.datagen --games 200000 --seed 1 --out data/opponent/train
uv run python -m sim.datagen --games 20000 --seed 2 --out data/opponent/val
uv run python -m sim.datagen --games 20000 --seed 3 --out data/opponent/test
uv run --group ml python -m sim.ml.train_opponent --data data/opponent --epochs 20
```

Motor mikro kıyaslaması (C++ derlemesinden sonra):

```sh
build/engine/Release/okey_bench 5000          # Linux/macOS: build/engine/okey_bench
build/engine/Release/okey_bench 0 solver      # yalnızca el çözücü gecikmeleri
build/engine/Release/okey_bench 500 decision  # Engine v1 karar gecikmesi (500 oyun)
build/engine/Release/okey_bench 200 opponent opp=greedy   # rakip modeli log-loss ve güncelleme süresi
build/engine/Release/okey_bench 8000 oracle 1             # tam bilgili kahin üst sınırı (ADR 0005)
build/engine/Release/okey_bench 8000 fast                 # rollout politikasının gücü ve hızı
build/engine/Release/okey_bench 2000 mc 3 4 64 2          # arama: MOD(0 v1,1 kahin,2 düzgün,3 model) K DÜNYA Z
build/engine/Release/okey_bench 600 mcq 3 4 512 2 enginev2  # aramanın kahin MC ile ölçülen kazancı (ADR 0006)
```

El çözücünün uzun doğrulaması (bağımsız referansla ~100.000 el):

```sh
OKEY_SOLVER_SCALE=280 build/engine/Release/okey_tests --gtest_filter='*NoLargerSubset*'
```

Uygulama (Android, Faz 7 manuel girişli MVP): bkz. [app/README.md](app/README.md) ve
[docs/raporlar/faz7.md](docs/raporlar/faz7.md).

Algı verisi (Faz 8): bkz. [vision/README.md](vision/README.md) ve
[docs/raporlar/faz8.md](docs/raporlar/faz8.md).

Windows'ta Python eklentisi MSVC ile derlenir (python.org Python'u MSVC ile derlenmiştir).
