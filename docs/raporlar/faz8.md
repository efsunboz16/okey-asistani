# Faz 8 raporu — Veri toplama ve etiketleme

- **Tarih:** 2026-12-15
- **Kararlar:** [ADR 0009](../kararlar/0009-faz8-veri.md)
- **Kaynaklar ve lisanslar:** [vision/SOURCES.md](../../vision/SOURCES.md)
- **Kullanım:** [vision/README.md](../../vision/README.md)

## Kabul kriterleri

| Kriter | Hedef | Sonuç | Durum |
|---|---|---|---|
| Toplam taş kırpıntısı | ≥ 20.000 (gerçek ve sentetik) | **31.521**: 4.050 gerçek, 27.471 sentetik | ✅ |
| Sınıf başına gerçek örnek | her sınıfta ≥ 300 | Sayı başlığında 14 sınıftan 7'si geçiyor, renk başlığında 4 sınıfın hepsi geçiyor, yön başlığında 2 sınıfın hiçbiri geçmiyor. Ayrıntı aşağıda | ❌ |
| Ayrılmış taş seti | en az 1 set, tamamen testte | `svg-okeytasi` (okey-tasi-svg kaynağının tamamı): 2.059 kırpıntı, hepsi test bölmesinde | ✅ |
| Ayrılmış ışık koşulu | en az 1 koşul, tamamen testte | `sari_ampul`: 6.807 kırpıntı, hepsi test bölmesinde | ✅ |

Gerçek örneği 300'ün altında kalan sınıflar:

| Başlık | Sınıf | Gerçek örnek | Neden |
|---|---|---:|---|
| sayı | 1 | 271 | KU Leuven fotoğraflarında bu sayılar daha az geçiyor |
| sayı | 2 | 229 | 〃 |
| sayı | 4 | 263 | 〃 |
| sayı | 5 | 263 | 〃 |
| sayı | 12 | 230 | 〃 |
| sayı | 13 | 211 | 〃 |
| sayı | sahte | **0** | Rummikub'da sahte okey yok. Jokeri sahte okey sayılmaz |
| yön | dik, ters | **0** | KU Leuven etiketlerinde yön alanı yok |

**Okey'e özgü gerçek veri yok.** Gerçek kırpıntıların tamamı Rummikub fotoğraflarından geliyor. Okey
taşlarına özgü gerçek görüntü, şu anda yalnız sentetik sahnelerdeki taş tasarımlarında var (SVG ve
prosedürel).

Kriteri kapatmanın yolları, beklenen etkileriyle:

1. **Roboflow Okey setleri** (kullanıcı indirir, liste `SOURCES.md` içinde). Gerçek sahte okey
   örneklerinin tek kaynağı bunlar. Sayılara da yaklaşık 100–120'şer görüntü eklerler. İçe aktarıcı
   hazır: `python -m vision.importers.yolo`.
2. **Yön etiketi.** KU Leuven taşlarının bir kısmı fotoğrafta ters duruyor (örnekler aşağıda). 4.050
   taşa yön etiketi Label Studio'da elle verilebilir. Ön etiketler hazır gelir; insan yalnız dik/ters
   seçer. Bu, yön başlığındaki sıfırı tek başına kapatır.
3. **Sayı başlığındaki açık** (en fazla 89 örnek, 13 sayısında): Roboflow Rummikub setleri
   (shir-sjmqj ve personal-workspace-ynctw, ikisi de CC BY 4.0) bu açığı kapatmaya yeter.

## Veri özeti

| Kaynak | Görüntü | Kutu | Kırpıntı | Tür |
|---|---:|---:|---:|---|
| KU Leuven Rummikub (`kuleuven-a`, `kuleuven-b`) | 382 | 4.426 (376'sı joker) | 4.050 | Gerçek |
| Sentetik: 12 prosedürel set ve okey-tasi-svg | 1.560 | 28.457 | 27.471 | Sentetik |
| **Toplam** | **1.942** | | **31.521** | |

| Bölme | Kırpıntı | YOLO görüntüsü |
|---|---:|---:|
| train | 19.845 | 1.253 |
| val | 3.385 | 213 |
| test | 8.291 | 476 |

Kırpıntı ve YOLO çıktısıyla ilgili notlar:
- Kırpıntılar 128 px boyundadır. Toplam görüntü sayısı 1.942'dir; YOLO setindeki görüntülerin uzun
  kenarı 1.280 px'e indirilmiştir. Sınıflar `tas` ve `el`'dir.
- Gerçek kırpıntıların hiçbiri test bölmesinde değil. Ayrılan set ve ışık koşulu sentetik veride.
  Gerçek veride ışık kaydı yok, ayrılabilecek gerçek Okey seti de yok. Bölmeler: train 3.420, val
  630.
- Sentetik kırpıntıların ışık koşullarına dağılımı: gün ışığı 7.192, beyaz LED 6.987, sarı ampul
  6.807, loş 6.485.

Sınıf başına sayılar:

| Sayı | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11 | 12 | 13 | sahte |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| Gerçek | 271 | 229 | 333 | 263 | 263 | 308 | 323 | 440 | 393 | 440 | 346 | 230 | 211 | 0 |
| Sentetik | 2.049 | 1.974 | 1.997 | 1.983 | 1.933 | 2.030 | 2.044 | 1.998 | 1.994 | 1.973 | 1.985 | 2.034 | 1.943 | 1.534 |

| Renk | kırmızı | mavi | sarı | siyah |
|---|---:|---:|---:|---:|
| Gerçek | 1.041 | 1.117 | 841 | 1.051 |
| Sentetik | 6.362 | 6.437 | 6.490 | 6.648 |

| Yön | dik | ters |
|---|---:|---:|
| Gerçek | 0 | 0 |
| Sentetik | 23.508 | 3.866 |

Bu tabloları `python -m vision.stats` yeniden üretir.

## Yapılanlar

### Etiket şeması ve manifest

- `vision/schema.py`: tespit sınıfları `tas` ve `el`. Sınıflandırma başlıkları:
  - `sayi`: 1–13 ve sahte,
  - `renk`: 4 renk,
  - `yon`: dik ya da ters.

  Bilinmeyen alan eğitimde maskelenir. Dış setlerin sınıf adları Türkçe ve İngilizce olarak
  ayrıştırılır. Rummikub turuncusu Okey sarısı sayılır.
- `vision/dataset.py`: her kaynak görüntü başına bir kayıt içeren JSONL manifest üretir.
  Kırpıntılar ve YOLO seti bu manifestten yeniden üretilir.
- Bölme kuralı: ayrılan set ve ışık koşulu `test` olur. Kalan görüntüler, görüntü kimliğinin
  özetine göre `train` ya da `val` olur. Aynı görüntünün taşları hep aynı bölmede kalır.

### Gerçek veri: KU Leuven Rummikub

- **İndirme:** `importers/fetch.py` ile yapıldı. İlk denemede sunucu 429 (çok istek) döndü. İndirici
  artık `Retry-After` başlığına uyuyor ve dosya listesini önbellekten okuyor. İkinci denemede 384
  dosya (2,46 GB) eksiksiz indi.
- **Etiket biçimi:** VGG Image Annotator (VIA).
- **Koordinat sorunu:** etiketler EXIF yönü uygulanmış görüntüye göre çizilmiş. Telefon
  fotoğraflarında ham piksel düzeniyle kutular örtüşmüyor. İçe aktarıcı ve kırpıcı EXIF yönünü
  uyguluyor. Bunu bir test denetliyor.
- **Eski hata:** kırpıcı, boyut uyuşmazlığında görüntüyü sessizce yeniden ölçekliyordu. Bu kaldırıldı;
  uyuşmazlık artık hata veriyor.
- **İki takım:** fotoğraflarda iki ayrı Rummikub takımı var. Ayrı set olarak kaydedildiler:
  - `kuleuven-a`: beyaz taşlar, gri masa, 1.089 kırpıntı,
  - `kuleuven-b`: krem taşlar, ahşap masa, 2.961 kırpıntı.
- **Yan yatan taşlar:** taşların çoğu fotoğrafta yan yatık ya da çapraz duruyor. Yatay kutular 90°
  çevrilip dikey kırpıntı yapıldı (943 kırpıntı). Dönüşün yönü bilinmediği için bu kırpıntılarda
  yön etiketi boş bırakıldı.
- **Joker:** 376 joker etiketsiz `tas` olarak tutuldu; yalnız tespitte kullanılır.
- **Eksik görüntüler:** etiket dosyasında görüntüsü yayınlanmamış 3 kayıt var. İkisi boş, birinde
  8 kutu var. Bunlar yayıncının veri setinde de yok.

### Sentetik üretici

`vision/synth` altında:

- **`svgfaces`:** okey-tasi-svg (MIT) yüzlerini çevirir. 53 SVG tek bir HTML ızgarasına dizilir,
  Edge headless saydam arka planla tek bir ekran görüntüsü alır.

  ![okey-tasi-svg yüzleri](faz8-ornek/svgfaces.jpg)

- **`procfaces`:** her set şu bakımlardan farklıdır:
  - yazı tipi,
  - yüz tonu,
  - dört mürekkep tonu,
  - rakam boyu ve kontur,
  - rakam altı işareti,
  - sahte okey sembolü (yonca, yıldız, kalp).

  Aşağıda 12 setten örnekler var.

  ![prosedürel setler](faz8-ornek/procfaces.jpg)

- **`compose` ve `augment`:** iki sahne türü üretir:
  - ıstaka: iki sıra taş, aralarda boşluk; taşların %8'i ters,
  - masa: dağınık, döndürülmüş taşlar; %30'u ters.

  Sahneye sırayla şunlar uygulanır: el örtmesi, perspektif, dört ışık koşulu, gölge, bulanıklık,
  gürültü ve JPEG. Kutular ve görünürlük otomatik çıkar. Aşağıdaki görselde yeşil dik taşları,
  kırmızı ters taşları, sarı da eli gösteriyor.

  ![sentetik sahneler](faz8-ornek/sentetik-sahneler.jpg)

Örnek kırpıntılar. Üstteki görsel sentetik, alttaki gerçek (KU Leuven, CC BY 4.0):

![sentetik kırpıntılar](faz8-ornek/sentetik-kirpintilar.jpg)

![gerçek kırpıntılar](faz8-ornek/gercek-kirpintilar.jpg)

Gerçek kırpıntılarla ilgili gözlemler:
- Komşu taşlar kırpıntıya giriyor. Bu, masada üst üste duran atıklar için gerçekçi.
- Ters duran taşlar var. Yön etiketi bunlarla verilebilir.
- `kuleuven-a` takımının mavisi camgöbeği tonunda. Okey mavisinden açık.

### Roboflow / YOLO içe aktarıcısı

`importers/yolo.py` şunları yapar:
- `data.yaml` dosyasındaki sınıf adlarını okur. Liste, blok ve sözlük biçimlerinin üçü de
  desteklenir; PyYAML gerekmez.
- Sınıf adlarını şemaya eşler. Anlaşılmayan adlar için `--map` eşleme dosyası verilir.
- Rummikub jokeri varsayılan olarak etiketsiz kalır. Okey setlerinde joker sahte okeyi gösteriyorsa
  `--joker sahte` verilir.
- Segmentasyon çokgenlerini kutuya indirir.

Roboflow ve Kaggle otomatik indirmeye izin vermediği için bu kaynaklar henüz içe aktarılmadı.

### Label Studio köprüsü

`vision/labelstudio.py` üç komut sunar:
- `config`: etiket arayüzü. Bölge başına sayı, renk ve yön seçimi var.
- `export`: manifest kutularını ön etiketli görevlere çevirir. `--scores` verilirse görevler en
  düşük güvenden başlayarak sıralanır.
- `import`: düzeltilmiş kayıtları manifeste geri yazar.

Label Studio projeye bağımlılık olarak eklenmedi; `uv tool install label-studio` ile ayrı kurulur.
Aktif öğrenme döngüsü Faz 9'un ilk modeliyle döner; güven puanlarını o model üretecek.

## Doğrulama

- `vision/tests`: 82 test, şunları kapsıyor:
  - şema ve sınıf adı ayrıştırma,
  - manifest gidiş-dönüşü,
  - YOLO dönüşümü,
  - kırpma, EXIF yönü ve yatay kutuların çevrilmesi,
  - bölme,
  - indiricinin bekleme süreleri,
  - Edge ile çevirme (Edge yoksa atlanır),
  - prosedürel yüz renkleri,
  - sahne kutularının sınırları, belirlenimcilik ve görünürlük,
  - içe aktarıcılar,
  - Label Studio gidiş-dönüşü ve elle düzeltme,
  - kabul denetimi.
- Tüm Python testleri: **397 geçti**, 7 beklenen xfail. ruff temiz.
- CI'nin Python işi artık `vision` grubunu kuruyor (opencv-headless ve pillow; torch yok).
- Görsel denetim: sahnelerdeki kutular ve hem gerçek hem sentetik kırpıntılar gözle kontrol edildi
  (yukarıdaki görseller).

## Planla farklar

| Plan maddesi | Durum |
|---|---|
| Roboflow Okey setleri | İçe aktarıcı hazır. İndirme kullanıcıda (otomatik istekler 403 alıyor) |
| 4–5 üretici setini fotoğraflamak | Taş seti yok. Yerine 12 prosedürel set ve okey-tasi-svg kullanıldı |
| Sentetik üretici | ✅ |
| Gerçek video (oda ve ışık çeşitliliği) | Yapılmadı (taş seti yok). Işık koşulları yalnız sentetikte var |
| Otomatik etiketleme döngüsü | Araçlar hazır. Döngü Faz 9 modeliyle başlayacak |
| Etiket şeması | ✅ |
| Set bazında bölme | ✅ (ayrılan set: okey-tasi-svg) |

## Faz 9'a notlar

- **Test bölmesi:** yalnız sentetik veri içeriyor. Faz 9'da modelin gerçek veride ölçülmesi için
  gerçek bir set de ayrılmalı. Seçenekler:
  - `kuleuven-a`,
  - gelecekteki bir Roboflow Okey seti.

  `--holdout-set` bayrağı birden çok kez verilebilir.
- **Renk normalizasyonu:** sarı ampul koşulu testte ayrı tutuluyor. Faz 9'daki beyaz dengesi
  normalizasyonu bu koşulda sınanacak.
- **Kayıp maskesi:** sahte okeyin rengi ve bilinmeyen yön değerleri eğitimde maskelenmeli
  (`TileLabel.index` -1 döner).
