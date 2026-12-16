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

## Algı modelleri (Faz 9)

Kararlar: [docs/kararlar/0010-faz9-algi-modelleri.md](../docs/kararlar/0010-faz9-algi-modelleri.md) ·
Rapor: [docs/raporlar/faz9.md](../docs/raporlar/faz9.md)

```sh
uv sync --group ml --group vision --group perception      # ultralytics, torchvision, tensorflow, onnx2tf…

python -m vision.crops --holdout-set svg-okeytasi --holdout-set kuleuven-a --holdout-lighting sari_ampul --yolo
python -m vision.perception.classifier train              # MobileNetV3-small, 3 başlık -> data/models/classifier.pt
python -m vision.perception.classifier eval               # test alt grupları, karışan çiftler, kalibrasyon
python -m vision.perception.detector train                # YOLO11n (tas, el) -> data/models/detector.pt
python -m vision.perception.detector eval
python -m vision.perception.pipeline rack                 # ıstaka okuma: tek kare ve 5 karelik oylama
python -m vision.perception.export classifier             # ONNX -> TFLite (onnx2tf), float16 türevi
python -m vision.perception.export detector               # Ultralytics -> ONNX -> TFLite, dinamik aralık
python -m vision.perception.export eval                   # TFLite doğruluğu, masaüstü gecikmesi
python -m vision.perception.pipeline rack --backend tflite
python -m vision.perception.appassets                     # modelleri uygulamanın ölçüm ekranına koy
```

Ultralytics, `vision/perception/ultra.py` üzerinden yüklenir:

- ayar dosyası projeye özeldir (`vision/data/ultralytics`),
- kullanım istatistiği gönderimi (`sync`) kapalıdır,
- pip ile kendiliğinden kurulum kapalıdır.

Ultralytics AGPL-3.0 lisanslıdır (ADR 0010).

| Modül | Görev |
|---|---|
| `perception/normalize.py` | Taş zemininden beyaz dengesi |
| `perception/classifier.py` | Sınıflandırıcı modeli, eğitim (maskeli kayıp, 180° artırma), sıcaklık ölçekleme, değerlendirme |
| `perception/detector.py` | YOLO11n eğitimi ve test alt gruplarında ölçüm |
| `perception/rackeval.py` | IoU eşleme, ıstaka doğruluğu, zamansal oylama |
| `perception/pipeline.py` | Dedektör, kesim ve sınıflandırıcı hattı; ayrılmış koşullarda ıstaka ölçümü |
| `perception/export.py` | TFLite dışa aktarımı (türevler `CLS_VARIANT`, `DET_VARIANT`), doğruluk, gecikme |
| `perception/appassets.py` | Uygulama ölçüm ekranının modelleri ve örnekleri |
