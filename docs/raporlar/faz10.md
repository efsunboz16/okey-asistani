# Faz 10 raporu — Kamera kalibrasyonu ve oyun durumu takibi

- **Tarih:** 2026-12-16
- **Kararlar:** [ADR 0011](../kararlar/0011-faz10-kamera-takip.md)
- **Kullanım:** [vision/README.md](../../vision/README.md) ("Sentetik oyun videosu (Faz 10)"),
  [app/README.md](../../app/README.md)

## Kabul kriterleri

Plan, kriterleri 20 **gerçek** oyunda ister. Gerçek oyunları kullanıcı sonra kaydedecek. Aşağıdaki
sonuçlar 20 **sentetik** oyunluk ayrılmış test setindendir (tohum 1, 1.060 olay). Bu set geliştirme
sırasında hiç kullanılmadı; bir kez, son kodla ölçüldü.

| Kriter | Hedef | Sentetik test seti | Durum |
|---|---|---|---|
| Kaçırılan olay | ≤ %1 | **%2,83** (30 olay) | ❌ |
| Yanlış olay | ≤ %0,5 | **%1,23** (13 olay) | ❌ |
| Tutarsızlıkların kullanıcıya gösterilmesi | %100 | Hatalı 43 olayın 32'sine kart çıktı (**%74**); 11 sessiz hata | ❌ |
| Olaydan karar ekranına gecikme | ≤ 1,5 sn | p50 **0,93 sn**, p90 2,4 sn; olayların **%74'ü** 1,5 sn içinde | ❌ |
| 20 gerçek oyun | ölçüm | yapılmadı (kullanıcı kaydedecek) | ⏳ |

Özet:
- Olay hattı uçtan uca çalışıyor: kalibrasyon, takip, olay çıkarımı, sorular, kayıt.
- Hata oranları hedefin 2–3 katı. Hataların çoğu sınıflandırıcının yanlış okuması ve görülmeyen
  hızlı hamleler.
- Başlangıç eli 20 oyunun 20'sinde doğru okundu, sessiz hata yok. Oyun başına ortalama 0,8 taş
  soruldu.
- Gecikmenin tabanı ~0,93 sn: 600 ms sabitlik bekleme + bir kare (150 ms) + Faz 7 öneri süresi
  (183 ms). Uzun kuyruk, birden çok hamle tek seferde görüldüğünde çıkıyor.

## Yapılanlar

**Uygulama (TypeScript, `app/src/vision/`):** olay mantığı tek yerde. Telefon da masaüstü
değerlendirmesi de aynı kodu çalıştırır.

| Modül | İşi |
|---|---|
| `observation.ts` | Kare gözlemi tipi; görü kodlarından motor taş koduna çeviri |
| `zones.ts` | Bölge dörtgenleri, nokta-dörtgen testi, ıstakada iki sıra ve sıralama (homografi) |
| `calibration.ts` | Ekranda elle işaretleme adımları (6 bölge, 4'er köşe) |
| `tracker.ts` | IoU takibi, güvenle tartılmış oylama, taş üstüne taş kuralı |
| `table.ts` | Sabitlik bekleme, durum makinesi, görülmeyen hamle çıkarımı, tutarlılık kartları |
| `pipeline.ts` | Gözlemden olay ve karta tam hat |
| `review.ts` | Soru ve bildirim kuyruğu; cevaplanmamış soru olayları bekletir |
| `score.ts` | Olay eşleme ve yüzdelik (değerlendirme için) |

**Arayüz:**
- Ana ekranda "Kamerayla oyna (deneysel)".
- Kamera kurulum ekranı: izin, yerleşim rehberi, bölge işaretleme, başlangıç elini okuma.
- Okunan el, Faz 7 kurulum ekranına doldurulur; emin olunmayan taşlar not edilir.
- Oyun ekranının üstünde kamera paneli: durum, sorular (Doğru / Düzelt), bildirimler.
- Düzeltmeler kırpıntıyla birlikte `duzeltmeler/` altına etiket olarak yazılır (Faz 8 döngüsü).
- Gözlem günlüğü ve düşük çözünürlüklü video `kayitlar/<oturum>/` altına yazılır.

**Android (`okey-vision` modülü, Kotlin):**
- CameraX 1.6.2: önizleme, 640×480 analiz, isteğe bağlı video kaydı.
- Kare değişmediyse dedektör çalışmaz (80×60 gri küçük görüntü, ≥ 4 hücre > 12 gri düzeyi).
- Gözlem, uygulamaya olay olarak gider.
- Derleme denetlendi (`compileDebugKotlin`). **Kamera ekranı telefonda ya da emülatörde
  denenmedi.**

**Sentetik oyun videosu (Python):**
- `vision/synth/gamevideo.py`: Faz 5 simülatöründe bir oyun oynatır ve sabit bir kameradan
  çizer: ıstaka, dört atık yığını, deste, gösterge, taşı taşıyan eller.
- `vision/perception/observe.py`: karelerden Faz 9 modelleriyle (TFLite) gözlem üretir. Telefondaki
  değişmeyen kare kuralı burada da uygulanır.
- `app/scripts/eval-events.ts`: gözlemleri uygulamanın koduyla oynatır, gerçek olaylarla
  karşılaştırır.

## Sonuçlar

### Ayrılmış test seti (tohum 1, 20 oyun)

| Taş seti | Olay | Kaçan | Yanlış | Sessiz hata |
|---|---:|---:|---:|---:|
| `svg-okeytasi` (eğitimde görülmemiş) | 440 | 12 (%2,73) | 8 (%1,82) | 5 |
| Prosedürel setler | 620 | 18 (%2,90) | 5 (%0,81) | 6 |
| **Tümü** | **1.060** | **30 (%2,83)** | **13 (%1,23)** | **11** |

- 20 oyunun 11'i hatasız. 43 hatanın 27'si üç oyunda (002, 013, 000).
- Oyun başına 9 kart: 7 düşük güven sorusu, 1,5 beklenmeyen değişiklik, 0,5 ıstaka sayısı.

### Geliştirme seti (tohum 0, 20 oyun, 1.108 olay)

Olay mantığı bu sette geliştirildi. Her adımda bulunan hata türü için bir kural eklendi.

| Adım | Kaçan | Yanlış |
|---|---:|---:|
| İlk durum makinesi | %17,8 | %9,3 |
| Görülmeyen atış ve çekiş çıkarımı | %9,0 | %5,2 |
| Kararsız karelerden taş ipucu | %8,3 | %5,2 |
| El kutusuyla taş değiştirme kuralı (veri yeniden üretildi) | %8,9 | %3,7 |
| Güvenle tartılmış oy; değişmeyen kareler oy vermez | **%7,2** | **%3,2** |

Geliştirme seti test setinden belirgin kötü. İkisi de aynı üreticiden ve oyun uzunlukları
benzer (55 ve 53 olay). Fark birkaç zor oyundan geliyor; nedeni ayrıca incelenmedi. 20 oyunluk
setler arasındaki bu oynama, sonuçların belirsizliğinin de bir ölçüsü.

## Bulgular

1. **Dedektör karşı oyuncunun elini görmüyor.** El kadrajdayken dedektörün `el` bulma oranı
   (test seti, dedektörün çalıştığı kareler):

   | El hangi taraftan | Kare | El bulundu |
   |---|---:|---:|
   | Ben (alt) | 1.617 | %90,6 |
   | Sağ | 824 | %91,6 |
   | **Karşı (üst)** | 852 | **%19,7** |
   | Sol | 874 | %83,3 |

   Faz 8 sahne üreticisi elleri yalnız alt, sağ ve sol kenarlardan çiziyordu. Üstten giren el
   eğitimde yok. Sonuç: karşının hamlesi sırasında durum "elsiz" sanılıp erken kabul edilebiliyor.
   Gerçek masada da aynı olur. **Düzeltme:** Faz 8 üreticisine üst kenar eli eklenip dedektör
   yeniden eğitilmeli.

2. **Sınıflandırıcının durağan yanlış okumaları.** Örnek: siyah 12 → 11, mavi 10 → 11, sarı 2 → 3.
   Aynı taş, değişmeyen karelerde 0,55 güvenle tekrar tekrar okununca oy çoğunluğunu çeviriyordu.
   Oylar artık güvenle tartılıyor ve yalnız dedektörün çalıştığı kareler oy veriyor.

3. **Aynı taşın ikinci kopyası.** Atık yığınında siyah 10 üstüne siyah 10 atılırsa kamera bir şey
   görmez (oyun 002). Çıkarım bunu sıradaki oyuncunun hamlesinden yakalar. Sıradaki oyuncu da
   hızlı oynarsa iki olay birden kaçar.

4. **Hızlı hamleler.** Gerçekte de olur: sağdaki oyuncu benim attığımı hemen alır. İki sabit durum
   arasında birden çok hamle geçer. Çıkarım kuralları bunların çoğunu kurtarıyor; başkasının atışı
   hiç sabit görülmediyse taş `-1` yazılıp kart çıkıyor.

5. **Sorular işe yarıyor.** Düşük güven eşiği (0,99) kurulumda bütün yanlış okumaları yakaladı:
   20 oyunda sessiz kurulum hatası 0.

## Bilinen sınırlar ve açık işler

- **20 gerçek oyun** ve gerçek taşla kamera testi yapılmadı (kullanıcının takımı yok).
- Kamera ekranı cihazda denenmedi. Telefona kurmadan önce kullanıcıya sorulacak.
- Telefondaki kare süresi ~148 ms (Faz 9); sentetik değerlendirme 150 ms varsaydı.
- ArUco ile otomatik kalibrasyon ve kamera kayması algılama yok. Kamera oynarsa bölgeler yeniden
  işaretlenmeli.
- iOS yok (ADR 0008).
- Süreç notu: `score.ts`, `review.ts` ve `observe.py` testten önce yazıldı; testleri sonradan
  eklendi.

## Denetimler

- `npm test` (98 test), `npm run lint`, `npm run typecheck`: geçti.
- `pytest` (yerel, tüm gruplar): 444 geçti, 7 beklenen hata.
- CI benzeri ortam (`--group vision`): 423 geçti, 3 atlandı, 7 beklenen hata.
- `ruff check`, `ruff format`: temiz.
- `./gradlew :okey-vision:compileDebugKotlin`: başarılı.
