# Faz 9 raporu — Algı modelleri

- **Tarih:** 2026-12-16
- **Kararlar:** [ADR 0010](../kararlar/0010-faz9-algi-modelleri.md)
- **Kullanım:** [vision/README.md](../../vision/README.md) ("Algı modelleri (Faz 9)")

## Kabul kriterleri

| Kriter | Hedef | Sonuç | Durum |
|---|---|---|---|
| Taş sınıflandırma doğruluğu | ≥ %99,5, görülmemiş set dahil | Görülmemiş sentetik set %99,56, görülmemiş ışık %99,57; **görülmemiş gerçek takım %96,97**; tümü %99,26 | ❌ |
| Istaka okuma, tek kare | ≥ %97 | **%98,25** (oyun bilgisi: sayı, renk, sahte) | ✅ |
| Istaka okuma, 5 kare oylama | ≥ %99,5 | **%98,25** | ❌ |
| Algı hattı, orta seviye telefon | ≤ 60 ms/kare | Poco X6 Pro (Dimensity 8300), release: **~148 ms**; dedektör tek başına ~102 ms | ❌ |

Özet:
- Sentetik verideki ayrılmış set ve ışıkta sınıflandırıcı hedefin üstünde.
- Gerçek fotoğraflarda (Rummikub, KU Leuven, eğitimde hiç görülmemiş takım) %97'de kalıyor.
- Hataların hepsi düşük güvenli tahminlerde. "Emin değilse sor" kuralı bu açığı kapatabilir (aşağıda).
- Telefonda kare başına ~148 ms; hedefin 2,5 katı. Darboğaz dedektör (~102 ms).

## Modeller

| Model | Mimari | Giriş | Uygulamadaki dosya | Boyut |
|---|---|---|---|---|
| Dedektör | YOLO11n (Ultralytics), sınıflar `tas`, `el` | 640×640 letterbox | dinamik aralık TFLite (INT8 ağırlık) | 2,8 MB |
| Sınıflandırıcı | MobileNetV3-small + 3 başlık (sayı 14, renk 4, yön 2) | 64×96, beyaz dengeli | float16 TFLite | 2,1 MB |

Eğitim:
- **Dedektör:** 120 epoch, 29 dk (RTX 5050). Val mAP50-95 0,968.
- **Sınıflandırıcı:** 25 epoch. Val taş doğruluğu %99,75. Sıcaklıklar: sayı 1,36, renk 1,00, yön 1,00.

## Sonuçlar

### Dedektör (test bölmesi, torch)

| Alt grup | mAP50 | mAP50-95 | Kesinlik | Duyarlılık |
|---|---:|---:|---:|---:|
| Tümü | 0,995 | 0,939 | 0,999 | 0,997 |
| Görülmemiş ışık `sari_ampul` | 1,000 | 0,972 | 0,999 | 0,999 |
| Görülmemiş set `svg-okeytasi` | 1,000 | 0,902 | – | – |
| Görülmemiş gerçek takım `kuleuven-a` | 0,989 | 0,840 | 0,984 | 0,976 |

### Sınıflandırıcı (test bölmesi, 9.380 kırpıntı)

| Alt grup | Kırpıntı | Taş doğruluğu | Yön doğruluğu |
|---|---:|---:|---:|
| Tümü | 9.380 | %99,26 | %99,32 |
| Görülmemiş set `svg-okeytasi` | 2.059 | %99,56 | %97,38 |
| Görülmemiş ışık `sari_ampul` | 6.232 | %99,57 | %99,97 |
| Görülmemiş gerçek takım `kuleuven-a` | 1.089 | **%96,97** | etiket yok |

Gerçek takımdaki 33 hatanın çoğu 3, 5 ve 8 karışması (mavi-3→9/8/5, kırmızı-3→8, sarı-5→8/9).
Bu taşlar fotoğrafta 30–60° eğik duruyor ve kırpıntıya komşu taşlar da giriyor.

**Denenip bırakılan:** ±40° döndürme artırmasıyla ikinci sürüm eğitildi (v2).
- Gerçek takımda doğruluk %96,97'den %95,68'e düştü.
- `svg-okeytasi` yön doğruluğu %97,4'ten %94,4'e düştü.
- İlk sürüm tutuldu. v2 `vision/data/models/classifier-v2.pt` olarak duruyor.

### Güven kalibrasyonu ve "emin değilse sor"

Test bölmesinde, sayı başlığının (sıcaklık ölçekli) güvenine göre:

| Güven | Kırpıntı | Doğruluk |
|---|---:|---:|
| < 0,90 | 162 | %61,1 |
| 0,90 – 0,99 | 272 | %98,2 |
| 0,99 – 0,999 | 688 | %100 |
| ≥ 0,999 | 8.258 | %99,99 |

Gerçek takımdaki hataların hepsinin güveni 0,99'un altında; ortanca güven 0,60.

0,99 altını oyuncuya sormak şu sonucu verir:
- Taşların %4,6'sı sorulur.
- Kalan %95,4'te doğruluk %99,99 olur: 8.946 kırpıntıda 1 hata.

Bu kural Faz 10'da (canlı okuma) uygulanacak. Ölçümü buradadır.

### Istaka okuma

Ayrılmış koşullarda 400 yeni sentetik ıstaka üretildi:
- 200'ü görülmemiş set,
- 200'ü görülmemiş ışık.

Her ıstakadan farklı ışık, gürültü ve bulanıklıkla 5 kare alındı. Toplam 7.879 taş var.

| Ölçü | torch tek kare | torch oylama | TFLite tek kare | TFLite oylama |
|---|---:|---:|---:|---:|
| **Oyun bilgisi** (sayı, renk, sahte) | **%98,25** | **%98,25** | **%98,25** | **%98,25** |
| Yön dahil | %87,0 | %89,0 | %87,5 | %88,0 |
| İlk tanım (ölçüm düzeltmesinden önce) | %81,5 | – | %81,75 | – |

Taş düzeyinde (torch, ilk kare):
- kaçırılan taş 0,
- fazla kutu 0,
- oyun bilgisi yanlış 10 taş,
- yalnız yönü yanlış 63 taş.

**Ölçüm tanımı iki kez düzeltildi.** İkisi de ilk ölçümün hatalarını inceledikten sonra yapıldı. İlk tanımla sonuç
tabloda duruyor.

1. *Kadraj kenarındaki etiketsiz taşlar.*
   - İlk tanımdaki "fazla kutu"ların hepsi görüntünün sol ya da sağ kenarında, kadrajın kestiği gerçek taşlardı.
   - Sahne üreticisi görünür kısmı %40'ın altındaki taşı çizer ama etikete yazmaz.
   - Kenara değen ve hiçbir gerçek taşla eşleşmeyen kutu artık fazla sayılmıyor (yok sayılan bölge).
   - Uygulama da aynı kuralı izleyecek: kenara değen taş okunmaz, ıstakayı kadraja tam almak istenir.
2. *Yön oyun bilgisi değil.*
   - Asıl ölçü sayı, renk ve sahteyi tutar. 6/9 ayrımını sayı başlığı zaten yapar.
   - Yön hatalarının hepsi `svg-okeytasi` setinin sahte okeyinde. Bu tasarım eğitimde hiç görülmemiş yeşil bir yıldız; model onu sistematik olarak ters okuyor.

**Oylama hedefi neden tutmuyor.** Kalan hatalar kareye değil taşa bağlı:
- Aynı taş 5 karede de yanlış okunuyor.
- Bu ölçümde kareler yalnız ışık ve gürültüde farklı; taşın görüntüsü aynı.
- Gerçek kamerada açı ve mesafe de değişir; oylama orada daha çok işe yarayabilir. Bu bir varsayım, ölçülmedi.

Hedefe giden yollar:
- düşük güvenli taşı sormak,
- daha çeşitli gerçek veri (Faz 8'deki açık).

### TFLite dönüşümü

İki model ONNX üzerinden onnx2tf ile TFLite'a çevrildi. Gerekçe: Ultralytics'in TFLite dışa aktarımı yalnız
Linux/macOS'ta çalışıyor. Ayrıntılar ADR 0010 bölüm 5'te.

**Tam INT8 iki modelde de kullanılamadı:**

| Model | Tam INT8 | Seçilen türev |
|---|---|---|
| Sınıflandırıcı | taş %21,2 | float16: %99,25 (torch ile aynı) |
| Dedektör | kesinlik ~0,45, duyarlılık ~0,86 | dinamik aralık: kesinlik ~0,99, duyarlılık torch ile aynı |

INT8'in çökme nedeni: iki modelde de ilk evrişimin çıktısı yaklaşık ±100 aralığına yayılıyor. Tek tensör
ölçeği küçük aktivasyonları siliyor.

Tam INT8 için nicelemeye duyarlı eğitim (QAT) gerekir; ertelendi.

Yol boyunca düzeltilen üç sorun daha:
- **Dedektör çıktısı.** Kutular (0–640) ve skorlar (0–1) tek bir `Concat` çıktısındaydı. INT8'de ortak ölçek yüzünden bütün skorlar 0 oluyordu. Çıktı ikiye ayrıldı.
- **Sınıflandırıcının iki ölü SE bloğu.** INT8'de XNNPACK modeli açmıyordu. Bloklar verdikleri sabit katsayıyla değiştirildi; logit farkı 0.
- **Çıktı adları.** onnx2tf çıktı adlarını yazmıyor (`flatc` ve ağ istiyor). Telefondaki kod adla eşlediği için kırılacaktı. Çıktılar artık boyutla eşleniyor.

Seçilen modellerle TFLite doğruluğu (test bölmesi):
- **Sınıflandırıcı:** %99,25; gerçek takım %96,97.
- **Dedektör:** kesinlik / duyarlılık 0,991 / 1,000 (`sari_ampul`), 0,989 / 0,976 (`kuleuven-a`), 0,991 / 1,000 (`svg-okeytasi`).
- **Torch ile karşılaştırma:** iki model de torch'a eşit ya da biraz üstünde.

### Gecikme

**Masaüstü CPU** (Python, LiteRT 2.4, XNNPACK; dedektör + 15 taş sınıflandırma):

| İş parçacığı | Dedektör | 15 taş | Toplam |
|---|---:|---:|---:|
| 1 | 162 ms | 13 ms | 175 ms |
| 4 | 68–106 ms | 20 ms | 88–126 ms |

Dörtlü ölçüm iki koşuda 68 ve 106 ms çıktı. Masaüstü yükü sonucu etkiliyor.

**Emülatör** (Android x86_64, debug yapı, uygulamadaki ölçüm ekranı, 30 tekrarın ortancası; 1280×960 örnek sahne):

| İş parçacığı | Ön işleme | Dedektör | 15 taş | Toplam | p90 |
|---|---:|---:|---:|---:|---:|
| 1 | 91,3 ms | 52,0 ms | 12,3 ms | 151,6 ms | 178,6 ms |
| 4 | 85,0 ms | 46,2 ms | 9,9 ms | 140,5 ms | 155,6 ms |

Aynı ekranın eşlik denetimleri:
- **Örnek kırpıntılar:** 280'den 277'si doğru. Python TFLite aynı dosyalarda da 277 veriyor; Kotlin ön işlemesi Python'la eşleşiyor.
- **Örnek sahne:** 18 taşın 18'i bulundu.

İki model birlikte yaklaşık 56 ms. Süreyi büyüten ön işleme, yani 1280×960 karenin 640'a küçültülmesi.
- İlk Kotlin sürümünde ön işleme 290 ms'ydi (kutulanmış ağırlık listeleri, tek tek `putFloat`).
- İlkel dizilere geçince 85 ms'ye indi. Sonuç bit düzeyinde aynı.
- Canlı kamerada (Faz 10) kare doğrudan 640×480 istenirse küçültme kalkar; letterbox yalnız kopyalamaya iner.

**Telefon** (Xiaomi Poco X6 Pro, 2311DRK48G, Dimensity 8300 / MT6897, Android 16; release yapı,
30 tekrarın ortancası):

| İş parçacığı | Ön işleme | Dedektör | 15 taş | Toplam | p90 |
|---|---:|---:|---:|---:|---:|
| 4 | 35,2 ms | 102,2 ms | 11,9 ms | 148,8 ms | 156,0 ms |
| 1 | 34,4 ms | 100,8 ms | 11,7 ms | 146,4 ms | 151,3 ms |
| 4 (tekrar) | 35,0 ms | 103,5 ms | 11,7 ms | 150,0 ms | 156,9 ms |

Telefonda da eşlik tutuyor: örnek kırpıntılarda 277/280, örnek sahnede 18/18 taş.

Gözlemler:
- **Hedef tutmuyor.** Kare başına ~148 ms; hedef 60 ms. Dimensity 8300 orta-üst sınıf bir yonga; gerçek orta seviye telefonda süre daha uzun olur.
- **Dedektör iş parçacığıyla hızlanmıyor.** 1 ve 4 iş parçacığı aynı (~101 ms). Ölçüm sırasında birden çok çekirdek çalışıyor, yani ayar etkili; ama süre değişmiyor. Olası neden: XNNPACK dinamik aralık türevinin evrişimlerini hızlandırmıyor ve bunlar TFLite'ın yedek çekirdeklerine düşüyor. Doğrulanmadı.
- **float16 dedektör telefonda daha yavaş.** Debug yapıda, 1 iş parçacığıyla 238 ms.
- **Debug ile release farkı.** Debug yapıda ön işleme 135–824 ms arasında oynuyordu; release'de 35 ms. Ölçümler release ile yapılmalı.
- **Release yapı R8 ile açılışta çöküyor.** R8, WorkManager'ın Room veritabanı sınıfını siliyor. Ölçüm R8 kapalı yapıldı (`-Pandroid.enableMinifyInReleaseBuilds=false`). Dağıtımdan önce R8 kuralı eklenmeli.

Masaüstü ve emülatör, telefonun yerine geçmez.
- Dinamik aralık türevi ARM'da XNNPACK'in INT8 çekirdekleriyle çalışır. x86'daki oran telefona taşınmaz.
- Telefonda hedef tutmadı. Yollar, beklenen etkiye göre:
  - dedektörü 480 ya da 416 px girişe indirmek (kare başına iş ~%45–60 azalır),
  - QAT ile tam INT8 (XNNPACK'in INT8 evrişimleri çok iş parçacığına ölçeklenir),
  - dedektörü her karede değil, ıstaka değiştiğinde çalıştırmak (taşlar takip edilir, yalnız
    sınıflandırıcı ~12 ms),
  - NNAPI ya da GPU temsilcisini denemek.

## Uygulama

Yerel Expo modülü `app/modules/okey-vision` (Kotlin, LiteRT 2.4.2) ve ana ekrandaki **"Algı ölçümü"** ekranı eklendi. Ekranın yaptıkları:
- modelleri yükler;
- 280 örnek kırpıntıda Python'la aynı ön işlemeyle doğruluğu denetler;
- örnek sahnede taşları sayar;
- ön işleme, dedektör ve 15 taş sınıflandırma sürelerini ortanca ve p90 olarak verir (1 ve 4 iş parçacığı).

Kotlin ön işlemesi Python'la birebir aynıdır:
- beyaz dengesi,
- INTER_AREA küçültme,
- letterbox (INTER_LINEAR, tam sayı kaydırma),
- kutu çözme ve sınıf başına NMS.

Notlar:
- **Model dosyaları git'te değil.** Veri lisansı ve boyut nedeniyle. Üretmek için: `python -m vision.perception.appassets`.
- **Kotlin sürümü.** LiteRT 2.4 Kotlin 2.4 ile derlenmiş, Expo SDK 58 Kotlin 2.2 kullanıyor. Modül yalnız Java API'sini çağırdığı için metadata sürüm denetimi bu modülde kapalı.

## Doğrulama

| Denetim | Sonuç |
|---|---|
| Python testleri (`pytest`, perception grubuyla) | 432 geçti, 7 beklenen hata (xfail) |
| CI benzeri ortam (perception grubu olmadan) | 411 geçti, 3 atlandı (torch ya da Ultralytics gerektiren testler), 7 xfail |
| `ruff check`, `ruff format --check` | temiz |
| Uygulama: `tsc`, `lint`, `npm test` | temiz, 18 test geçti |
| Android `assembleDebug` (x86_64) ve emülatörde ölçüm ekranı | başarılı |

## Planla farklar

- **Niceleme:** INT8 yerine float16 (sınıflandırıcı) ve dinamik aralık (dedektör). Gerekçe ölçüm; ADR 0010 bölüm 5.
- **Ölçüm tanımları:** ıstaka okuma iki ölçüyle raporlanıyor. Kadraj kenarı yok sayılıyor. İlk tanımın sonucu da veriliyor.
- **Cihaz testi:** emülatör kararlaştırılmıştı. Sonradan kullanıcının isteğiyle bağlı telefonda da ölçüldü.
  - 15 dakikalık ısınma testi bekliyor.
- **CoreML / iOS:** ertelendi (ADR 0008).

## Faz 10'a notlar

- **"Emin değilse sor".** Sayı güveni < 0,99 olan taşı oyuncuya sor. Test bölmesinde taşların %4,6'sı sorulur; kalanlarda doğruluk %99,99.
- **Kadraj kuralı.** Kenara değen taşı okuma; ıstakayı kadraja tam almayı iste.
- **Yön başlığı.** Oyunda kullanılmıyor. Gerçek yön etiketi gelene kadar (Faz 8 açığı) karar verdirmemeli.
- **Gecikme.** Telefonda ~148 ms, hedef 60 ms.
  - Önce dedektör girişini küçült (416 px).
  - Sonra dedektörü yalnız ıstaka değişince çalıştır.
  - Sonra QAT dene.
  - Kameradan doğrudan 640×480 kare iste.
- **Release yapı.** R8 açıkken açılışta çöküyor (WorkManager/Room). Keep kuralı gerekli.
- **Gerçek Okey verisi.** Roboflow setleri ve yön etiketi (Faz 8) gerçek takım doğruluğunu artırmanın en doğrudan yolu.
