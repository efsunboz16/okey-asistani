# Okey Asistanı

Okey oynarken hangi hamleyi yapman gerektiğini söyleyen Android uygulaması. Taşlarını elle
girersin ya da telefonun kamerası okur. Uygulama her turda ne yapacağını ekranda ve sesle söyler:
ortadan çek, soldakini al, şu taşı at, bitir.

| 1. Kamera ıstakayı okur | 2. Eli kontrol edersin | 3. Atacağın taşı gösterir | 4. Nedenini açıklar |
|:---:|:---:|:---:|:---:|
| <img src="docs/gorseller/1-kamera-okuma.png" width="200" alt="Kamera görüntüsünde ıstaka, deste ve atık bölgeleri; altında okunan 15 taş"> | <img src="docs/gorseller/2-kurulum.png" width="200" alt="Yeni oyun ekranı: gösterge, başlayan oyuncu ve ıstaka"> | <img src="docs/gorseller/3-oyun-kamera.png" width="200" alt="Oyun ekranı: Kırmızı 13 at bandı ve ıstakada kırmızı çerçeveyle gösterilen taş"> | <img src="docs/gorseller/4-karar.png" width="200" alt="Öneri kartı: Kırmızı 8 at, gerekçesi ve önerilen ıstaka dizilimi"> |

<sub>İlk üç ekran bilgisayarda çizilmiş bir oyun videosuyla alındı (ilk ikisi telefonda, üçüncüsü
emülatörde). Dördüncüsü taşların elle girildiği bir oyundan (emülatör, Faz 7 sürümü).</sub>

## Ne durumda?

| Özellik | Durum |
|---|---|
| Taşları elle girerek oynama | ✅ Çalışıyor. Gerçek masada denenmedi. |
| Hamle önerisi, gerekçesi ve ıstaka dizilimi | ✅ Çalışıyor |
| Sesli okuma, titreşim, büyük yazı | ✅ Çalışıyor |
| Kamerayla oynama | 🧪 Deneysel. Yalnız yapay videolarla denendi, gerçek taşla hiç denenmedi. |
| iPhone | ❌ Yok |

## Nasıl çalışır?

```mermaid
flowchart LR
    K["📷 Kamera"] --> A["Taşları tanı<br/>(sayı ve renk)"]
    A --> T["Masayı izle<br/>(kim çekti, kim attı)"]
    E["✋ Elle giriş"] --> M
    T --> M["Karar motoru"]
    T -. "emin değilse" .-> S["Sana sorar"]
    S -.-> T
    M --> Y["🔊 Öneri<br/>bant, ses, vurgu"]
```

1. **Taşları tanır.** Bir yapay zekâ modeli görüntüde taşları bulur, ikincisi sayısını ve rengini
   okur.
2. **Masayı izler.** Kareler arasındaki değişimden kimin çektiğini, aldığını ve attığını çıkarır.
   Emin olamadığı taşı sana sorar.
3. **Hamleyi hesaplar.** Karar motoru elinin bitmeye kaç taş uzak olduğunu kesin olarak bulur.
   Görünmeyen taşları sayar, rakiplerin elini tahmin eder. "Derin analiz" açıkken
   oyunun olası devamlarını da dener.
4. **Söyler.** Öneriyi ekranda ve sesle verir. "Neden?" düğmesi gerekçeyi gösterir.

## Motor ne kadar iyi?

Motor, bilgisayarda botlara karşı on binlerce oyun oynadı. Dört oyuncu eşit güçte olsaydı herkes
oyunların %25'ini kazanırdı.

| Rakipler (üçü de aynı bot) | Motorun kazanma oranı |
|---|---:|
| Rastgele oynayan | **%92** |
| İnsan gibi hata yapan | **%63** |
| Eline en az uyan taşı atan (basit kural) | **%51** |

Gerçek insanlara karşı ölçüm yapılmadı. Ayrıntı: [sürüm ligi](docs/raporlar/surum-ligi.md),
[Faz 6 raporu](docs/raporlar/faz6.md).

## Kamera ne kadar iyi?

Elde etiketli gerçek Okey fotoğrafı yoktu. Modeller bilgisayarda çizilmiş sahneler ve gerçek Rummikub
fotoğraflarıyla eğitildi. Çizilmiş sahnelerden örnekler:

<img src="docs/raporlar/faz8-ornek/sentetik-sahneler.jpg" width="640" alt="Eğitim için çizilmiş dört sahne: farklı ışık, zemin ve taş takımları; taşların çevresinde etiket kutuları">

| Ölçüm | Sonuç | Hedef |
|---|---:|---:|
| Tek taşı doğru tanıma, modelin hiç görmediği çizim takım | %99,6 | %99,5 ✅ |
| Tek taşı doğru tanıma, modelin hiç görmediği gerçek takım (Rummikub) | %97,0 | %99,5 ❌ |
| Yapay oyunlarda kaçırılan hamle | %2,8 | %1 ❌ |
| Bir karenin telefonda işlenmesi (Poco X6 Pro) | ~148 ms | 60 ms ❌ |
| Yapay oyunlarda yanlış taşı vurgulama | %0 | %2 ✅ |

### Kamerayla oynarken bilmen gerekenler

- **Soruları cevapla.** Uygulama emin olmadığı taşı sorar ve cevap gelene kadar oyunu ilerletmez.
  Bu sırada öneri vermez, üstte "Önce aşağıdaki soruyu cevapla" yazar.
- **Telefonu oynatma.** Telefon kayarsa masa bölgelerini yeniden işaretlemen gerekir.
- **Karşı oyuncunun eli çoğu zaman görülmüyor.** Bu yüzden onun hamleleri daha sık karışabilir.

## Kurulum

Uygulama mağazada yok; kaynaktan derlenir. Gerekenler: Node 22.18+, JDK 17, Android SDK ve NDK.

```sh
git clone https://github.com/efsunboz16/okey-asistani.git
cd okey-asistani/app
npm install
npm run android      # derler, bağlı telefona ya da emülatöre kurar
```

Elle girişli oyun böyle çalışır. Kamera için gereken modeller depoda yok; önce
[vision/README.md](vision/README.md) içindeki adımlarla üretilmeleri gerekir.

## Gizlilik

Görüntüler ve oyunlar telefonda kalır. Uygulamanın kendi kodu internete hiçbir şey göndermez; hesap,
reklam ve takip yoktur. Kameralı oyunda gözlem kayıtları, düşük çözünürlüklü video ve düzelttiğin
taşların görüntüleri uygulamanın kendi klasöründe saklanır.

## Geliştirme süreci

Proje 12 faza bölündü. Her fazın ölçümleri ve tutmayan hedefleri raporunda yazıyor.

| Faz | Konu | Sonuç |
|---|---|---|
| 0 | Kurallar ve altyapı | [Kural şartnamesi](docs/kurallar.md) |
| 1 | Oyun simülatörü | 1 milyon oyunda taş sayısı hiç bozulmadı · [rapor](docs/raporlar/faz1.md) |
| 2 | El çözücü | 100.800 elde bağımsız referansla aynı sonuç · [rapor](docs/raporlar/faz2.md) |
| 3 | İlk karar motoru | Basit botlara karşı %51,7 kazanma · [rapor](docs/raporlar/faz3.md) |
| 4 | Rakip tahmini | Tahmin iyileşti, kazanma oranı artmadı · [rapor](docs/raporlar/faz4.md) |
| 5 | Derin analiz | Küçük kazanç ölçüldü; botlarla tam karşılaştırma yapılmadı · [rapor](docs/raporlar/faz5.md) |
| 6 | Motor ayarı | 244 sınama pozisyonunun hepsi geçiyor · [rapor](docs/raporlar/faz6.md) |
| 7 | Elle girişli uygulama | Emülatörde öneri 0,2 saniyeden kısa sürede ekranda · [rapor](docs/raporlar/faz7.md) |
| 8 | Taş görüntüleri | 31.521 örnek, 4.050'si gerçek · [rapor](docs/raporlar/faz8.md) |
| 9 | Taş tanıma modelleri | 4 hedefin 1'i tuttu · [rapor](docs/raporlar/faz9.md) |
| 10 | Kamerayla oyun takibi | Çalışıyor, hata hedefleri tutmadı · [rapor](docs/raporlar/faz10.md) |
| 11 | Yönlendirme arayüzü | Yapay oyunlarda yanlış vurgu yok · [rapor](docs/raporlar/faz11.md) |
| 12 | Kapanış | Derin analiz sırasında arayüz donmuyor (emülatör) · [rapor](docs/raporlar/faz12.md) |

## Depo yapısı

| Klasör | İçerik |
|---|---|
| `engine/` | Karar motoru (C++17) |
| `sim/` | Simülatör, botlar ve turnuva araçları (Python) |
| `vision/` | Görüntü verisi, sahne üretici ve modeller (Python) |
| `app/` | Android uygulaması (React Native, Expo) |
| `rules/`, `positions/` | Kural profili ve motorun sınama pozisyonları |
| `docs/` | Kurallar, kararlar ve raporlar |

Derleme, test ve ölçüm komutları: [docs/gelistirme.md](docs/gelistirme.md) ·
uygulama: [app/README.md](app/README.md) · algı: [vision/README.md](vision/README.md) ·
proje planı: [okey-asistani-proje-plani.md](okey-asistani-proje-plani.md)

## Kaynaklar

- Taş çizimleri: [okey-tasi-svg](https://github.com/sercanesiktas/okey-tasi-svg), © 2026 Sercan
  Eşiktaş, MIT.
- Gerçek taş fotoğrafları: KU Leuven, Rummikub Images Annotated Dataset,
  [doi:10.48804/AXW1W4](https://doi.org/10.48804/AXW1W4), CC BY 4.0.
- Taş bulma modeli Ultralytics YOLO11 ile eğitildi (AGPL-3.0).

Ayrıntı: [vision/SOURCES.md](vision/SOURCES.md)
