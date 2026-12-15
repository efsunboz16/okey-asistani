# Veri kaynakları ve lisanslar

Ham veri `vision/data/raw/` altındadır ve git dışında tutulur. Her kaynak için şu bilgiler kayıtlıdır:

- lisansı,
- atıf metni,
- nasıl alındığı,
- hangi amaçla kullanıldığı.

Yeni kaynak eklemeden önce lisansını buraya yazın. Lisansı belirsiz kaynak kullanılmaz.

## Kullanılanlar

| Kaynak | Ne | Lisans | Alış | Kullanım |
|---|---|---|---|---|
| [okey-tasi-svg](https://github.com/sercanesiktas/okey-tasi-svg) (commit `fce841b`) | 53 Okey taşı yüzü (SVG) | MIT, © 2026 Sercan Eşiktaş | `git clone --depth 1` → `raw/okey-tasi-svg` | Edge ile PNG (`synth/svgfaces.py`), sentetik sahneler, **ayrılmış test seti** |
| [KU Leuven RDR — Rummikub Images Annotated Dataset](https://doi.org/10.48804/AXW1W4) (sürüm 1) | 382 Rummikub fotoğrafı ve etiketleri (`rummikub.json`) | CC BY 4.0 | `python -m vision.importers.fetch kuleuven` → `raw/kuleuven` | Gerçek taş kırpıntıları (sayı, renk), tespit |
| Prosedürel yüzler (`synth/procfaces.py`) | 12 üretici seti taklidi | Proje kodu | `python -m vision.synth.procfaces` | Sentetik sahneler |
| Sistem yazı tipleri | Prosedürel yüzlerdeki rakamlar | Görüntüye işlenir, yazı tipi dosyası dağıtılmaz | Windows `Fonts`, Linux DejaVu | — |

Atıf metni (CC BY 4.0, raporlarda ve model kartında kullanılır):

> Rummikub Images Annotated Dataset, KU Leuven Research Data Repository,
> doi:10.48804/AXW1W4, CC BY 4.0.

## Elle indirilecekler (kullanıcı)

Roboflow ve Kaggle otomatik istekleri reddediyor (403 / JavaScript). Bu kaynakları kullanıcı kendi
hesabıyla indirir. Her biri için:

1. Sayfadaki lisansı kontrol edin. **CC BY 4.0**, **MIT** ya da **Public Domain** uygundur.
   **NC** (ticari olmayan) lisanslar şimdilik yalnız araştırma amaçlı kullanılır ve burada işaretlenir.
2. "Download Dataset" → biçim **YOLOv8** (ya da YOLO11) → "download zip".
3. Zip'i `vision/data/raw/roboflow/<ad>/` altına açın. `data.yaml` bu klasörde olmalı.
4. İçe aktarın:

   ```
   python -m vision.importers.yolo vision/data/raw/roboflow/<ad> --source rf-<ad> --joker <tas|sahte>
   ```

   Sınıf adı anlaşılamazsa araç listeyi verir. O adlar için `--map eslem.json` yazılır.

| Aday | Tür | Bilinen lisans | Not |
|---|---|---|---|
| universe.roboflow.com/xektest/okey-niaxl | Okey, ~123 görüntü | CC BY 4.0 (arama özeti) | Sahte okey gerçek örneği için öncelikli |
| universe.roboflow.com/okey-object-detection/okey-eyhob | Okey, ~123 görüntü | doğrulanmadı | |
| universe.roboflow.com/device-bbzth/okey-dataset | Okey, ~104 görüntü | doğrulanmadı | |
| universe.roboflow.com/okey/okey | Okey | doğrulanmadı | |
| Roboflow "yuzbir" projesi | 101 Okey, ~112 görüntü, sahte taş sınıfı var | doğrulanmadı | |
| universe.roboflow.com/shir-sjmqj (Rummikub) | ~234 görüntü | CC BY 4.0 (arama özeti) | |
| universe.roboflow.com/personal-workspace-ynctw (Rummikub) | ~230 görüntü, segmentasyon | CC BY 4.0 (arama özeti) | Çokgenler kutuya indirgenir |
| Roboflow "bluebox" (Rummikub) | ~283 görüntü | CC BY-NC-SA 4.0 | Yalnız araştırma |
| baraks-workspace/rummikub-cv | ~1082 görüntü | CC BY-NC-SA 4.0 | Yalnız araştırma |
| kaggle.com/datasets/sverrela/rummikub | 285 görüntü, 4336 taş (arXiv 2411.18172) | doğrulanmadı | KU Leuven setiyle aynı olabilir. Önce karşılaştırın |

## Kullanılmayanlar

| Kaynak | Neden |
|---|---|
| github.com/sercanbayrambey/Okey-Tas-Sayma | Görüntü verisi yok, lisans dosyası yok |

## Okey ile Rummikub farkı

- Rummikub taşları Okey taşlarıyla aynı yapıdadır: 1–13, dört renk. Rummikub'ın turuncusu Okey'in
  sarısına karşılık gelir.
- Rummikub **jokeri sahte okey değildir**. İçe aktarıcı onu varsayılan olarak etiketsiz `tas` sayar;
  bu kutu tespitte kullanılır, sınıflandırmada kullanılmaz.
- Gerçek sahte okey örnekleri yalnız Okey setlerinden gelir.
- Okey'e özgü gerçek veri azdır. Bu durum `docs/raporlar/faz8.md` içinde açıkça yazılıdır.
