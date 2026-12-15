# ADR 0009 — Faz 8 veri toplama ve etiketleme

- **Tarih:** 2026-12-15
- **Durum:** Kabul edildi.

## Bağlam

Faz 8, Faz 9'daki algı modelleri için veri ister.

Planın görevleri:
- hazır Okey setlerini indirmek,
- 4–5 farklı üretici setini fotoğraflamak,
- sentetik veri üreticisi (`vision/synth`),
- gerçek video,
- otomatik etiketleme döngüsü,
- etiket şeması,
- set bazında bölme.

Kabul kriterleri:
- en az 20.000 taş kırpıntısı (gerçek ve sentetik),
- her sınıfta en az 300 gerçek örnek,
- en az bir taş seti ve bir ışık koşulu bütünüyle teste ayrılmış.

Kullanıcı kararları (2026-12-15):
- **Taş seti yok.** Her şey internetten toplanacak. Fotoğraf ve video çekimi yapılmayacak.
- **Bağımlılık:** `opencv-python-headless` ve `pillow`, yeni bir `vision` uv grubunda.
- **Roboflow:** adayları ben listelerim, kullanıcı kendi hesabıyla lisansı kontrol edip indirir,
  içe aktarıcıyı ben yazarım.
- **Elle etiketleme:** Label Studio. Projeden ayrı bir araç olarak kurulur
  (`uv tool install label-studio`); proje yalnız dosya biçimlerini çevirir.
- **KU Leuven Rummikub setini ben indiririm.**
- **SVG taş yüzleri** Edge headless ile çevrilir. Yeni bağımlılık eklenmez.
- **Rummikub gerçek veri sayılır.** Sınıflar başlık başına sayılır:
  - sayı başlığında 14 sınıf (1–13 ve sahte),
  - renk başlığında 4 sınıf,
  - yön başlığında 2 sınıf.

  Gerçek sahte okey örnekleri Roboflow Okey setlerinden gelir. Ayrılan "set", bir veri kaynağının
  tamamıdır. Okey'e özgü gerçek verinin az olduğu raporda açıkça yazılır.

## Kararlar

### 1. Etiket şeması (`vision/schema.py`)

- Tespit sınıfları: `tas`, `el`.
- Her taş kutusu bir `TileLabel(sayi, renk, yon)` taşıyabilir. Bilinmeyen alan `None` olur ve
  eğitimde o başlığın kaybına katılmaz (indeks -1).
- Sahte okeyin rengi oyunda anlamsızdır; renk başlığı onda da maskelenir.
- Dış setlerin sınıf adları `parse_class_name` ile çevrilir:
  - Türkçe ve İngilizce renk sözcükleri tanınır.
  - Rummikub turuncusu Okey sarısına karşılık gelir.
  - `r5` gibi tek harfli kısaltmalar belirsizdir (r/b/s); veri setine özel eşleme ister.

### 2. Ortak kayıt biçimi (`vision/dataset.py`)

Her kaynak, görüntü başına bir `Record` içeren bir JSONL manifest üretir. Kayıt alanları:
- görüntü yolu,
- boyut,
- kaynak,
- taş seti,
- ışık koşulu,
- gerçek ya da sentetik bilgisi,
- piksel kutular.

Manifest tek doğruluk kaynağıdır. Kırpıntılar ve YOLO seti ondan yeniden üretilir.

Bölme (`assign_split`) şöyle yapılır:
- Ayrılan set ya da ışık koşulundaki görüntü `test` olur.
- Kalan görüntüler, görüntü kimliğinin SHA-1 özetine göre `val` (%15) ya da `train` olur.
- Aynı görüntünün tüm kırpıntıları aynı bölmeye düşer.

### 3. Kaynaklar (`vision/SOURCES.md`)

| Kaynak | Lisans | Rol |
|---|---|---|
| okey-tasi-svg | MIT | Gerçek bir Okey tasarımı (53 yüz). Sentetik sahnelerde kullanılır. **Ayrılmış test seti** |
| KU Leuven Rummikub | CC BY 4.0 | Tek otomatik indirilebilen gerçek fotoğraf seti. 382 görüntü, 4434 kutu |
| Prosedürel yüzler | proje | 12 "üretici seti" taklidi |
| Roboflow / Kaggle | sete göre | Kullanıcı indirir. YOLO içe aktarıcısı hazır |

Roboflow ve Kaggle otomatik istekleri reddediyor (403 / JavaScript sayfası). Bu yüzden indirme
kullanıcıda kalır. Adaylar ve lisans durumları `SOURCES.md` içinde listelidir.

Bilinen sınırlar:
- KU Leuven etiketleri EXIF yönü uygulanmış görüntüye göredir. İçe aktarıcı ve kırpıcı bu yönü
  uygular.
- Fotoğraflarda iki ayrı Rummikub takımı vardır. `kuleuven-a` ve `kuleuven-b` ayrı set sayılır.

### 4. Sentetik üretici (`vision/synth`)

Taş yüzlerinin iki kaynağı var:
- `svgfaces`: okey-tasi-svg yüzleri. 53 SVG tek HTML ızgarasına dizilir; Edge headless saydam
  arka planla tek bir ekran görüntüsü alır, görüntü hücrelere bölünür.
- `procfaces`: Pillow ile prosedürel yüzler. Sette değişenler:
  - yazı tipi (sistem yazı tipleri, yoksa Pillow'un gömülü yazı tipi),
  - yüz tonu,
  - dört mürekkep tonu,
  - rakam boyu ve kontur,
  - rakam altı işareti (halka, nokta, yok),
  - sahte okey sembolü (yonca, yıldız, kalp).

`compose` iki sahne türü kurar:
- `istaka`: iki sıra bitişik taş ve boşluklar. Taşların %8'i ters konur.
- `masa`: dağınık taşlar, ±25° döndürülmüş. Taşların %30'u ters.

Taşlar yapıştırıldıktan sonra sahneye sırayla şunlar uygulanır (`augment`):
- %30 olasılıkla el örtmesi (`el` kutusu; kenardan giren avuç ve parmaklar, beş ten rengi),
- tüm sahneye perspektif,
- ışık koşulu,
- gölge, bulanıklık, gürültü ve JPEG sıkıştırması.

Işık koşulları planın gerçek video koşullarıyla aynı adları taşır: `gun_isigi`, `sari_ampul`,
`beyaz_led`, `los`.

Etiketler otomatik çıkar:
- Taş kutusu, perspektif uygulanmış dörtgenin sınırlayıcı kutusudur.
- `visible` alanı, elle, başka taşla ya da görüntü kenarıyla örtülmemiş piksel oranıdır.
- %40'tan az görünen taş tespit etiketine girmez.
- %85'ten az görünen taş kırpılmaz.

Sahte okey oyunda 2/106 oranındadır. Sınıflandırıcı için sentetikte bu oran ~%6'ya çıkarılır.

### 5. Ayrılan test verisi

| Ne | Ayrılan | Neden |
|---|---|---|
| Taş seti | `svg-okeytasi`, yani okey-tasi-svg kaynağının tamamı | Gerçek bir Okey tasarımı ve prosedürel setlerden farklı yazım. Eğitimde hiç görülmemiş bir setin ölçüsünü verir |
| Işık | `sari_ampul` | Planın en çok korktuğu karışıklık sarı ışıkta sarı–kırmızıdır. Faz 9'daki beyaz dengesi normalizasyonu tam bu koşulda sınanır |

İkisi de `python -m vision.crops --holdout-set … --holdout-lighting …` bayrağıdır ve
değiştirilebilir. Kullanıcı bir Roboflow Okey seti indirirse gerçek bir Okey seti de ayrılabilir.

### 6. Label Studio köprüsü (`vision/labelstudio.py`)

- `config`: etiket arayüzü XML'i. Kutular `tas` ve `el`. Sayı, renk ve yön seçimleri bölge
  başınadır.
- `export`: manifest kutuları Label Studio görevlerine "tahmin" olarak (ön etiket) aktarılır.
  İnsan yalnız yanlışları düzeltir.
- `import`: düzeltilmiş dışa aktarım manifeste geri yazılır.
- Aktif öğrenme: `--scores` (görüntü → model güveni) verilirse görevler en düşük güvenden
  başlayarak sıralanır. Güveni Faz 9 modeli üretecek. Şimdilik puansız görüntüler en başa gelir.

### 7. Ayrılan ve ertelenen işler

- **Gerçek video ve kendi fotoğraflarımız:** taş seti olmadığı için yapılmadı. Gerçek "ışık
  koşulu" bilgisi yalnız sentetikte var; KU Leuven kayıtlarında `bilinmiyor`.
- **4–5 üretici setini fotoğraflamak:** yerine 12 prosedürel set ve SVG tasarımı kullanıldı. Gerçek
  üretici çeşitliliği Roboflow setleri gelince ölçülecek.
- **Aktif öğrenme döngüsünün kendisi:** araçlar hazır. Döngü Faz 9'un ilk modeliyle döner.

## Sonuçlar

- Okey'e özgü gerçek veri yoktur. Gerçek kırpıntıların tamamı Rummikub'dandır; sahte okey ve yön
  başlıkları için gerçek örnek sıfırdır. "Her sınıfta 300 gerçek örnek" kriteri Roboflow Okey
  setleri gelene kadar karşılanamaz. Rapor bunu açıkça yazar.
- Gerçek ışık koşulu ayrımı yalnız sentetikte yapılabilir.
- CI'nin Python işi `vision` grubunu kurar (opencv-headless, pillow; torch yok). Edge testi
  Edge olmayan makinede atlanır.
