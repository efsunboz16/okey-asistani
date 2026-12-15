# vision — algı verisi (Faz 8)

Kararlar: [docs/kararlar/0009-faz8-veri.md](../docs/kararlar/0009-faz8-veri.md) ·
Kaynaklar ve lisanslar: [SOURCES.md](SOURCES.md) · Rapor: [docs/raporlar/faz8.md](../docs/raporlar/faz8.md)

Tüm veri `vision/data/` altındadır ve git dışında tutulur. Kod bu veriyi baştan yeniden üretir.

## Kurulum

```sh
uv sync --group vision        # opencv-python-headless, pillow
```

## Akış

```sh
# 1. Gerçek veri
python -m vision.importers.fetch kuleuven           # KU Leuven Rummikub (2.5 GB, yeniden başlatılabilir)
python -m vision.importers.kuleuven                 # -> data/manifests/kuleuven.jsonl
python -m vision.importers.yolo vision/data/raw/roboflow/<ad> --source rf-<ad> [--joker sahte] [--map m.json]

# 2. Taş yüzleri
git clone --depth 1 https://github.com/sercanesiktas/okey-tasi-svg vision/data/raw/okey-tasi-svg
python -m vision.synth.svgfaces                     # Edge headless -> data/faces/svg-okeytasi
python -m vision.synth.procfaces --sets 12          # -> data/faces/proc-00 … proc-11

# 3. Sentetik sahneler
python -m vision.synth.generate --scenes 120        # -> data/synth, data/manifests/synth.jsonl

# 4. Eğitim verisi ve kabul raporu
python -m vision.crops --holdout-set svg-okeytasi --holdout-lighting sari_ampul --yolo
python -m vision.stats                              # -> data/crops/rapor.md
```

Komutlar `uv run --group vision` ile çalıştırılır. Testleri çalıştırmak için:
`uv run --group vision pytest vision/tests`.

## Modüller

| Modül | Görev |
|---|---|
| `schema.py` | Etiket şeması: tespit `tas`/`el`; başlıklar `sayi` (1–13, sahte), `renk` (4), `yon` (dik/ters); dış sınıf adı ayrıştırıcı |
| `dataset.py` | `Record`/`Box` manifest biçimi (JSONL), YOLO dönüşümü, kırpma, set/ışık bazlı bölme |
| `importers/fetch.py` | Dataverse indirici (429'da `Retry-After`'a uyar, yeniden başlatılabilir) |
| `importers/kuleuven.py` | VIA etiketleri → manifest (EXIF yönü, iki taş takımı, joker = etiketsiz taş) |
| `importers/yolo.py` | Roboflow YOLO dışa aktarımı → manifest (sınıf eşleme, segmentasyon → kutu) |
| `synth/svgfaces.py` | okey-tasi-svg → PNG (tek Edge açılışı, ızgara ekran görüntüsü) |
| `synth/procfaces.py` | Prosedürel taş yüzleri, set başına farklı yazı tipi, ton, işaret, sahte sembolü |
| `synth/augment.py` | Işık koşulları, gölge, bulanıklık, gürültü, JPEG, perspektif |
| `synth/compose.py` | Istaka ve masa sahneleri, el örtmesi, otomatik kutu ve görünürlük |
| `synth/generate.py` | Paralel sahne üretimi |
| `crops.py` | Manifest → sınıflandırıcı kırpıntıları (128 px boy) ve YOLO seti |
| `stats.py` | Sınıf sayımları ve Faz 8 kabul denetimi |
| `labelstudio.py` | Label Studio arayüz XML'i, ön etiketli görevler, düzeltmelerin geri alınması |

## Label Studio ile düzeltme

Label Studio projeye bağımlılık olarak eklenmez, ayrı kurulur:

```sh
uv tool install label-studio
set LABEL_STUDIO_LOCAL_FILES_SERVING_ENABLED=true
set LABEL_STUDIO_LOCAL_FILES_DOCUMENT_ROOT=C:\…\Okey-destek\vision\data
label-studio start
```

1. Yeni proje → Labeling Setup → Code: `python -m vision.labelstudio config` çıktısını yapıştırın.
2. Settings → Cloud Storage → Local files: yol `…\vision\data`. Bağlanın, "sync" yapmayın.
3. `python -m vision.labelstudio export <manifest> [--scores güven.json]` →
   `data/labelstudio/<manifest>-tasks.json` dosyasını içe aktarın. Kutular ön etiketli gelir.
   Görevler en düşük güvenden başlayarak sıralanır.
4. Düzeltin. Export → JSON. Sonra `python -m vision.labelstudio import <manifest> export.json`
   düzeltmeleri manifeste yazar.
