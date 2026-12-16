# ADR 0011 — Faz 10 kamera kalibrasyonu ve oyun durumu takibi

- **Tarih:** 2026-12-16
- **Durum:** Kabul edildi.

## Bağlam

Faz 10, kameranın ham kare gözlemlerinden güvenilir bir olay akışı üretmeyi ister. Olaylar
`DRAW`, `TAKE` ve `DISCARD`; Faz 7'deki olay günlüğüne akarlar ve motor önerisini tetiklerler.

Planın görevleri:
- yerleşim rehberi,
- bölge kalibrasyonu,
- taş takibi ve ıstaka sırası,
- zamansal oylama (değişiklik 0,5–1 sn sabit kalmalı ve kadrajda el olmamalı),
- olay durum makinesi,
- tutarlılık kontrolleri,
- düzeltme arayüzü (düzeltmeler etiketli veri olarak kaydedilir),
- kayıt ve tekrar oynatma.

Kabul kriterleri:
- 20 gerçek oyunluk test kümesinde kaçırılan olay ≤ %1, yanlış olay ≤ %0,5,
- tutarsızlıkların %100'ü kullanıcıya doğrulama olarak gösterilir,
- olaydan karar ekranına uçtan uca gecikme ≤ 1,5 sn.

Kullanıcı kararları (2026-12-16):
- **Kamera:** CameraX, kendi `okey-vision` modülümüzde. Kareler doğrudan Kotlin'e gelir.
  `androidx.camera` kütüphaneleri eklenir.
- **Kalibrasyon:** ekranda elle işaretleme. ArUco ertelendi.
- **Test verisi:** sentetik oyun videoları. Olay algılama bunlarla geliştirilir ve ölçülür.
  20 gerçek oyunu kullanıcı sonra kaydeder; o kriter o zamana kadar açık kalır. Kullanıcının
  gerçek Okey takımı yok (Faz 8). Gerçek taşla kamera testi de bu yüzden bekler.
- **Hız:** yalnız gereken yapılır. Kameradan 640×480 kare istenir. Dedektör yalnız görüntü
  değiştiğinde çalışır. Modeller değişmez.

## Kararlar

### 1. Olay mantığı tek yerde: TypeScript

Takip, bölge durumu, zamansal oylama, olay durum makinesi ve tutarlılık kontrolleri
`app/src/vision/` altındadır.
- Uygulamada telefon bu kodu çalıştırır.
- Sentetik oyun değerlendirmesinde Node aynı kodu çalıştırır.

Python ve Kotlin bu mantığı yeniden yazmaz. İkisi de yalnız **kare gözlemi** üretir. Gözlem JSON'dur:

```json
{"t": 1234, "w": 640, "h": 480, "el": false, "hands": [[x, y, w, h]],
 "tiles": [{"b": [x, y, w, h], "s": 4, "r": 2, "c": 0.998}], "run": true, "ms": 41}
```

- `hands`: dedektörün `el` kutuları. `el`, bu listenin boş olmamasıdır.
- `run`: `false` ise kare değişmediği için dedektör çalışmadı; taşlar önceki gözlemin tekrarıdır.

- `s`: sayı başlığının indeksi. 0–12 sayı 1–13'tür, 13 sahte okeydir.
- `r`: renk başlığının indeksi, `vision/schema.py` sırasıyla.
- `c`: sayı başlığının kalibre güvenidir.

Motorun taş koduna çeviri (`colour*13 + sayı-1`; motor renk sırası sarı, mavi, siyah, kırmızı)
tek bir işlevde, testli yapılır.

### 2. Bölgeler ve koltuklar

Koltuklar Faz 7'deki gibidir: 0 ben, 1 sağ, 2 karşı, 3 sol. Sıra 0 → 1 → 2 → 3 ilerler.
Her oyuncu kendi atık yığınına atar. Sağındaki oyuncu bu yığından alabilir.

| Bölge | Anlamı |
|---|---|
| `istaka` | benim ıstakam |
| `atik_0` (benim atığım) | benim attıklarım; sağ buradan alır |
| `atik_1` | sağın attıkları; karşı alır |
| `atik_2` | karşının attıkları; sol alır |
| `atik_3` (sol atık) | solun attıkları; ben alırım |
| `deste` | deste ve gösterge |

Plandaki tek "diğer atıklar" bölgesi koltuklara ayrıldı. Olayı doğru oyuncuya yazmak için bu
gerekli.

Bir kutu, merkezinin düştüğü bölgeye atanır. Istakadaki sıra, kutu merkezlerinin ıstaka
dörtgeninin uzun eksenine izdüşümüyle bulunur.

### 3. Takip ve zamansal oylama

Takip basit IoU eşlemesiyle yapılır; ByteTrack gerekmez, çünkü taşlar çoğunlukla durur.
- İz 2 karede onaylanır, 2 kare görülmezse silinir.
- Her iz, sınıflandırıcı oylarını biriktirir. İzin etiketi **güvenle tartılmış** çoğunluk oyudur
  (toplam güveni en yüksek etiket).
- Yalnız dedektörün çalıştığı kareler (`run`) oy verir. Değişmeyen karelerde aynı düşük güvenli
  yanlış okumanın tekrar tekrar oylanması etiketi çeviriyordu (geliştirme setinde ölçüldü).
- **Taş üstüne taş.** Atık yığınında yeni taş eskisinin yerine konur; kutu aynı kalır, iz
  değişmez. İzin etiketinden farklı aynı taş üst üste 3 kare ≥ 0,9 güvenle okunursa oylar
  sıfırlanır. Bunun için son 2 sn içinde ya bir el kutusu taşa değmiş ya da iz bir kare örtülmüş
  olmalıdır. Kadrajın başka yerindeki el sayılmaz. Bu kural olmadan durağan taşın yanlış okuması
  etiketi çeviriyordu.
- Bir bölgenin durumu, izlerin etiket dizisidir.
- Bu durum en az `STABLE_MS` (600 ms) boyunca değişmezse ve bu sürede kadrajda `el` yoksa kabul
  edilir.

### 4. Olay durum makinesi

Kabul edilen iki durum karşılaştırılır. Atık yığınlarının içeriği olaylardan bilinir; kamera
yalnız üstteki taşı görür.
- **Üst taş değişti.** Yeni üst taş yığındaki bir öncekiyle aynıysa (ya da yığın boşaldıysa)
  `TAKE` olur. Yoksa `DISCARD` olur.
- **Benim sıram.**
  - Istaka 14 → 15 ve `atik_3` üstü alındı: `TAKE(ben, taş)`.
  - Istaka 14 → 15 ve `atik_3` değişmedi: `DRAW(ben, yeni taş)`. Yeni taş, ıstakanın önceki ve
    yeni çoklu kümesinin farkıdır.
  - Istaka 15 → 14 ve `atik_0`'a yeni taş: `DISCARD(ben, taş)`.
- **Başkasının sırası.**
  - `atik_k`'ye yeni taş geldi. O oyuncunun sırasında `atik_{k-1}` üstü alındıysa
    `TAKE(k, taş)` + `DISCARD(k, taş)` olur. Alınmadıysa `DRAW(k, -1)` + `DISCARD(k, taş)` olur.

Olaylar sıra kuralına uymalıdır. Uymayan değişiklik olay üretmez; doğrulama kartı olur.

Kabul edilen iki durum arasında birden çok hamle geçebilir. Gerçek oyunda da olur: sağdaki
oyuncu benim attığımı hemen alır ve kendi taşını atar. Bu yüzden şu çıkarımlar eklendi:
- **Görülmeyen atış.** Bir sonraki oyuncunun yığından aldığı görülürse önceki oyuncunun attığı
  çıkarılır. Benim atışımda taş ıstakanın farkıdır. Başkasının atışında, kararsız karelerde
  görülen taş ipucu olarak kullanılır. İpucu yoksa taş `-1` yazılır ve bir kart çıkar.
- **Görülmeyen çekiş.** Başkasının atışı görüldüyse önce `DRAW(k, -1)` yazılır.
- **Benim çekişim.** Istaka farkı bir kabul edilmiş durumdan diğerine bakılarak bulunur. Okuma
  hatası bilinen ıstakayı bozsa da önceki gözlemle fark tek taşsa çekiş yazılır.

`TableGame(başlayan koltuk, el)` başlangıç elini kurulumdan (Faz 7 kurulum ekranı ya da kamera
okuması) alır. Başlayan koltuk 15 taşla oynar ve çekmeden atar.

### 5. Tutarlılık ve doğrulama

Aşağıdaki durumların her biri bir **doğrulama kartı** üretir. Sessiz yanlış durum olmaz.
- Bir taş tipinden ikiden fazla görünüyor. Bilinen taşlar: ıstaka, atık yığınları ve gösterge.
- Istakada 14 ya da 15 dışında taş var.
- Olay sırası kurala uymuyor.
- Bir izin sayı güveni `ASK_CONF` (0,99) altında.

Faz 9 ölçümüne göre bu eşik taşların ~%4,6'sını sorar. Kalanlarda doğruluk %99,99'dur.

Kullanıcı kartta taşı tek dokunuşla düzeltir. Düzeltme, o karedeki kırpıntıyla birlikte etiketli
veri olarak kaydedilir (Faz 8 döngüsü).

Kartlar `ReviewQueue`'da toplanır:
- Düşük güven kartı bir **sorudur**. Taşı sorulan olay ve ardından gelenler cevap gelene kadar
  bekletilir; öneri yanlış taşla verilmez. Aynı ize bir kez sorulur.
- Öteki kartlar **bildirimdir**; olayları bekletmez.
- Düzeltme gelince bekleyen olaydaki taş değiştirilir ve takipçideki iz sabitlenir.

### 6. Sentetik oyun videosu

`vision/synth/gamevideo.py` şu adımları izler:
1. Faz 5 simülatöründe (`okey_engine.Game`, C++ botları) bir oyun oynatır.
2. Oyunu sabit bir kameradan masa görünümüne çevirir:
   - perspektifli masa,
   - benim ıstakam ve taşlarım,
   - dört atık yığını (üstteki taş görünür),
   - deste ve gösterge.
3. Her hamle için kareler üretir: el girer, taş taşınır, el çıkar, sahne sabit kalır.
   Kare hızı 8/sn'dir. Işık ve gürültü kareden kareye değişir.
4. Gerçek olayları, bölge dörtgenlerini ve kareleri yazar.

`vision/perception/observe.py` bu karelerden Faz 9 modelleriyle gözlem üretir.
`app/scripts/eval-events.ts` aynı TypeScript koduyla olayları çıkarır ve gerçekle karşılaştırır.

### 7. Kamera hattı (Kotlin)

- CameraX `ImageAnalysis` 640×480 kare verir, en sonuncusunu tutar.
- Kare 80×60 gri küçük görüntüye indirilir. Dedektörün son çalıştığı kareye göre en az 4 hücre
  12 gri düzeyinden fazla değiştiyse dedektör çalışır. Değişmediyse önceki gözlem yeni zamanla
  ve `run: false` ile tekrar gönderilir.
- Taşlar sınıflandırılır. Gözlem JS'e bir olay olarak gider.
- Önizleme bir Expo yerel görünümüdür (`PreviewView`).
- **Kayıt:** gözlem günlüğü (`kayitlar/<oturum>/gozlem.jsonl`, `bilgi.json`) ve düşük
  çözünürlüklü video uygulama klasörüne yazılır. Günlük, masaüstünde aynı TypeScript koduyla
  tekrar oynatılabilir. Bölgeler `masa-bolgeleri.json`'da, düzeltmeler
  `duzeltmeler/etiketler.jsonl` ve kırpıntılarda tutulur.

### 8. Ertelenenler

- ArUco ile otomatik kalibrasyon ve kayma düzeltmesi. Bunun yerine kayma algılanır ve kullanıcıya
  yeniden işaretleme önerilir.
- 20 gerçek oyunluk kabul ölçümü (kullanıcı).
- iOS (ADR 0008).
