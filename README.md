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
| `vision/`, `opponent_net/`, `positions/` | Sonraki fazlar |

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
`enginev1`, `enginev1:<w1>:<w2>:<w3>:<alma_payı>`.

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

Motor mikro kıyaslaması (C++ derlemesinden sonra):

```sh
build/engine/Release/okey_bench 5000          # Linux/macOS: build/engine/okey_bench
build/engine/Release/okey_bench 0 solver      # yalnızca el çözücü gecikmeleri
build/engine/Release/okey_bench 500 decision  # Engine v1 karar gecikmesi (500 oyun)
```

El çözücünün uzun doğrulaması (bağımsız referansla ~100.000 el):

```sh
OKEY_SOLVER_SCALE=280 build/engine/Release/okey_tests --gtest_filter='*NoLargerSubset*'
```

Uygulama (Android): bkz. [app/README.md](app/README.md).

Windows'ta Python eklentisi MSVC ile derlenir (python.org Python'u MSVC ile derlenmiştir).
