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

Uygulama (Android): bkz. [app/README.md](app/README.md).

Windows'ta Python eklentisi MSVC ile derlenir (python.org Python'u MSVC ile derlenmiştir).
