# ADR 0010 — Faz 9 algı modelleri

- **Tarih:** 2026-12-15
- **Durum:** Kabul edildi.

## Bağlam

Faz 9 taşları telefonda hızlı ve neredeyse hatasız tanımayı ister. Planın görevleri:
- **Dedektör:** YOLO11n, sınıflar `tas` ve `el`, 640 px giriş.
- **Sınıflandırıcı:** MobileNetV3-small tabanlı, ~64×96 kırpıntı, üç başlık (sayı, renk, yön).
  - 6/9 ayrımı yön başlığıyla yapılır.
  - Renk için kırpıntı, taşın kendi zemininden beyaz dengesine normalize edilir.
- **Güven kalibrasyonu:** sıcaklık ölçekleme.
- **Dışa aktarım:** INT8 TFLite (Android), CoreML (iOS). Niceleme sonrası doğruluk kaybı ölçülür.
- **Cihaz testi** ve **hata analizi**.

Kabul kriterleri:
- taş bazında sınıflandırma doğruluğu ≥ %99,5 (görülmemiş set dahil),
- ıstakanın tamamının hatasız okunması tek karede ≥ %97, zamansal oylamayla ≥ %99,5,
- algı hattı orta seviye telefonda ≤ 60 ms/kare.

Kullanıcı kararları (2026-12-15):
- **Dedektör:** Ultralytics YOLO11n. Kullanıcı AGPL-3.0 lisans yükümlülüğünü kabul etti:
  uygulama dağıtılırsa kaynağı AGPL ile açılır ya da ticari lisans alınır.
- **Mobil çalışma zamanı:** TFLite (onnx2tf + TensorFlow), plandaki gibi.
- **Gerçek test seti:** `kuleuven-a` (beyaz Rummikub takımı) bütünüyle teste ayrılır.
- **Cihaz testi:** uygulamaya bir ölçüm ekranı eklenir ve emülatörde ölçülür. Gerçek telefon
  ölçümü bekliyor kalır.

## Kararlar

### 1. Bağımlılıklar: `perception` uv grubu

Grupta şunlar var:
- `ultralytics`, `torchvision` (cu128),
- `tensorflow`, `tf-keras`,
- `onnx`, `onnx2tf`, `onnxslim`, `onnxruntime`, `onnx-graphsurgeon`, `sng4onnx`,
- `ai-edge-litert`.

Ultralytics kendi bağımlılıklarını da getirir: scipy, matplotlib, polars ve tam `opencv-python`.
scipy daha önce reddedilmişti. Ultralytics onu zorunlu tuttuğu için bu seçimle birlikte gelir.

Grup ağırdır (TensorFlow). Bu yüzden CI'ye kurulmaz. CI'de çalışan testler torch ya da Ultralytics
yoksa atlanır.

### 2. Ultralytics'in dış bağlantıları kapalı

Ultralytics varsayılan olarak:
- kullanım istatistiği ve hata raporu gönderir (`sync`),
- eksik paketleri pip ile kendisi kurar.

`vision/perception/ultra.py` Ultralytics'i yüklemeden önce şunları yapar:
- `YOLO_CONFIG_DIR` değişkenini `vision/data/ultralytics` olarak ayarlar. Ayar dosyası projeye
  özel olur; kullanıcının genel ayar dosyasına dokunulmaz.
- Bu dosyaya `sync=False` yazar.
- `YOLO_AUTOINSTALL=false` ayarlar.

Ultralytics yalnız şu durumlarda ağa çıkar:
- ön eğitimli ağırlık `yolo11n.pt` indirilirken,
- bağlantı denetimi için.

### 3. Sınıflandırıcı

- **Omurga:** torchvision `mobilenet_v3_small`, ImageNet ön eğitimli.
- **Başlıklar:** üç doğrusal başlık: sayı (14), renk (4), yön (2).
- **Giriş:** 64×96 (G×Y).
- **Kayıp:** başlık başına çapraz entropi. Bilinmeyen alan (-1) kayba katılmaz.
- **Beyaz dengesi:** kırpıntının orta bölgesindeki en parlak piksellerin ortalaması taşın
  zeminini verir. Her kanal bu zemini nötr griye çekecek biçimde ölçeklenir. Aynı hesap telefonda
  da yapılabilecek kadar basittir.
- **Artırmalar:**
  - %50 olasılıkla 180° döndürme. Yön etiketi biliniyorsa tersine çevrilir; sayı değişmez.
  - Renk oynatma, gama, bulanıklık ve gürültü.
  - Afin dönüşüm: ±8° döndürme, %90–110 ölçek, küçük kaydırma.
  - Denenip bırakılan: gerçek takımda (`kuleuven-a`) hataların çoğu 30–60° eğik duran
    taşlardan geliyordu. İkinci sürüm %40 olasılıkla ±40° döndürmeyle eğitildi. Gerçek takımda
    taş doğruluğu %96,97'den %95,68'e, `svg-okeytasi` yön doğruluğu %97,4'ten %94,4'e düştü.
    İlk sürüm tutuldu.
- **Kalibrasyon:** her başlık için val bölmesinde NLL'yi en aza indiren sıcaklık.

### 4. Ölçüm

- **Taş doğruluğu:** sayı doğru ve renk doğru (sahte okeyde renk yok sayılır). Yön ayrı raporlanır.
  Test bölmesi alt gruplarına ayrı ayrı bakılır:
  - görülmemiş set `svg-okeytasi`,
  - görülmemiş ışık `sari_ampul`,
  - görülmemiş gerçek takım `kuleuven-a`.
- **Istaka okuma:** ayrılmış koşullarda yeni sentetik ıstaka sahneleri üretilir.
  - Tek karede ıstaka doğru sayılır, eğer:
    - her taş IoU ≥ 0,5 ile bulunur ve doğru sınıflanır,
    - fazladan taş kutusu yoktur.
  - İki ölçü raporlanır. Asıl ölçü **oyun bilgisi**dir: sayı, renk ve sahte. Yön dâhil katı ölçü
    yanında verilir. Yönün oyunda anlamı yoktur; 6/9 ayrımını sayı başlığı zaten yapar.
  - Kadraj kenarına değen ve hiçbir gerçek taşla eşleşmeyen kutu fazla sayılmaz. Sahne üreticisi
    görünür kısmı %40'ın altındaki taşı etikete yazmaz ama çizer; bu yüzden bu bölge yok sayılır.
    Uygulama da kenara değen taşı okumaz ve ıstakayı kadraja tam almayı ister.
  - Bu iki düzeltme ilk ölçümden sonra yapıldı. İlk tanımla sonuç da raporda verilir.
  - Zamansal oylamada aynı ıstaka farklı ışık, perspektif ve gürültüyle 5 kare üretilir. Taş
    başına çoğunluk oyu alınır.
  - El ıstakayı örttüğünde okuma zaten beklenmez; bu sahneler dışarıda tutulur.
- **Gecikme:** önce masaüstünde TFLite INT8 ile tek iş parçacığında ölçülür, sonra uygulamadaki
  ölçüm ekranıyla emülatörde.

### 5. Dedektörün TFLite'a dönüşümü ONNX üzerinden

Ultralytics 8.4'ün kendi TFLite dışa aktarımı yalnız Linux ve macOS'ta çalışıyor ("LiteRT export
only supported on Linux x86 and macOS"). Bu yüzden yol şu:
1. Ultralytics modeli ONNX'e aktarır (Windows'ta çalışır).
2. onnx2tf ONNX'i INT8 TFLite'a çevirir. Niceleme kalibrasyonu için eğitim bölmesinden 200 görüntü
   letterbox edilip kullanılır.

Bu dosyayı Ultralytics'in kendi çalıştırıcısı doğru çözemez. Bu yüzden `export.py` içinde ayrı bir
çalıştırıcı (`TfliteDetector`) var: letterbox, model, kutu çözme ve sınıf başına NMS. Bu adımlar
telefondaki Kotlin `Detector` sınıfıyla birebir aynıdır. Masaüstündeki INT8 ölçümü böylece
telefonun yapacağı hesabı ölçer.

### 6. Ertelenenler

- **CoreML (iOS):** iOS tamamen ertelendi (ADR 0008).
- **Isınma testi (15 dk):** gerçek cihaz gerektirir.
