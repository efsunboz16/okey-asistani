# Faz 7 raporu — Manuel girişli mobil MVP

- **Tarih:** 2026-12-14
- **Motor sürümü:** 0.0.1
- **Kararlar:** [ADR 0008](../kararlar/0008-faz7-mobil-mvp.md)
- **Ortam:** Android emülatörü (API 37, x86_64), debug derleme (Metro), Windows 11 geliştirme makinesi

## Kabul kriterleri

| Kriter | Hedef | Sonuç | Durum |
|---|---|---|---|
| Gerçek masada baştan sona bir oyun | yalnız bu uygulamayla | Emülatörde oyunun tüm akışları uçtan uca denendi (aşağıda). Gerçek masa denemesi yapılmadı: kullanıcı kararıyla Faz 7 emülatörde doğrulandı | ⏳ bekliyor |
| Karar ekranının güncellenmesi | olay girişinden ≤ 1 sn | V2: girişten ekrana **90–183 ms** (karar 1–8 ms). V3 (400 ms bütçe): girişten ekrana **549 ms** (karar 417 ms) | ✅ emülatörde |

Süreler uygulamanın kendi ölçümüdür. Uygulama dokunuştan kararın ekrana gelmesine kadar geçen
süreyi karar kartında gösterir ve oyun günlüğüne yazar. Ölçümler debug derlemede yapıldı:
- JS geliştirme kipinde çalışıyor.
- Ekran ölçümü bir kare bekleme payını içeriyor.

Release derlemede daha kısa olması beklenir. Telefonda ölçülmedi. V3 bütçeyle sınırlandığı için
yavaş bir cihazda da yaklaşık 400 ms + çizim süresinde kalır.

Gerçek masa kriteri için kalan iş: uygulamayı telefona kurup bir oyunu baştan sona yalnız uygulamayla
oynamak. Kurulum için release APK ya da geliştirme derlemesi gerekir (bkz. [app/README.md](../../app/README.md)).

## Yapılanlar

### Motor: elle girilen masa (`Table`)

`engine/include/okey/table.hpp`, `engine/src/table.cpp`

Motor kararını `Observation` üzerinden verir. Simülatörde bu gözlemi oyunun tam durumu üretir.
Gerçek masada ise kullanıcı yalnız kendi koltuğundan gördüklerini girer. `Table` bu olaylardan aynı
gözlemi kurar.

Denetimleri:
- **Kurallar:** sıra, evre, alınabilecek taş, alınan taşı aynı turda atma (madde 6.4), bitiş,
  gösterge.
- **Olabilirlik:** bir taşın görünür kopyaları 2'yi geçemez. Örneğin iki kopyası da görülen bir taşı
  rakip atamaz.
- **Hata davranışı:** hatalı girişte durum değişmez ve Türkçe bir hata mesajı döner.

**Doğrulama:** 40 rastgele oyun oynatıldı; her olaydan sonra `Game`'in koltuk 0 gözlemi ile
`Table`'ın gözlemi karşılaştırıldı.
- Botların çoğu `enginev1`. Her beş oyundan biri rastgele botlarla oynandı ve deste bitişine
  (berabere) gitti.
- Karşılaştırılan alanlar: el, atıklar, el boyları, deste, sıra, evre, yasal hamleler ve olay günlüğü.
- Benim her kararımda iki gözlemden verilen V2 kararı da karşılaştırıldı.
- Hepsi aynı çıktı. Testte bitiş, berabere, yerden alma ve gösterge yollarının her biri görüldü.

### JSI arayüzü: `analyze`

Tek ve durumsuz bir çağrıdır. Girdisi kurulum, olay listesi ve motor seçimidir. Çıktısı JSON'dur ve
şunları içerir:
- masa durumu,
- karar: hamle, gerekçe, değer ve en iyi 2 alternatif,
- karar süresi,
- ıstaka dizilimi.

Olay günlüğünün sahibi TypeScript'tir. Bu sayede:
- geri almak için son olayı silmek yeter,
- uygulama kapanıp açıldığında oyun günlükten sürer.

### Uygulama

| Ekran | İçerik |
|---|---|
| Ana sayfa | Yeni oyun, yarım oyuna devam, kayıtlı oyunlar, ayarlar (derin analiz V3, sesli okuma) |
| Yeni oyun | Gösterge ızgarası. Başlayan oyuncu (Ben / Sağ / Karşı / Sol). Istaka girişi: 4 renk × 13 sayı + sahte okey ızgarası, taş başına sayaç, göstergenin elde en çok 1 kopyası |
| Oyun | Gösterge, okey ve deste sayısı. Rakiplerin son atıkları, taş sayıları ve ellerinde bilinen taşlar. Karar kartı: önerilen hamle, gerekçe, alternatifler, süre. Istaka dizilimi (önerilen atıştan sonraki el). Sıraya göre hızlı butonlar. Geri al. Son olaylar |
| Kayıtlı oyunlar | Tarih, sonuç, olay sayısı, öneriye uyulan hamle oranı |

Olay girişi sıraya göre değişir:
- **Rakip çekiyorsa:** "Desteden çekti", "Yerden aldı: X" ya da "Gösterge gösterdi".
- **Rakip atıyorsa:** taş ızgarası açılır. Görünür iki kopyası olan taşlar soluk ve dokunulmazdır.
  "Bitirdi" anahtarı açılırsa bitiş türü (normal, okey atarak, çift) seçilir.
- **Ben çekiyorsam:** "Soldakini aldım: X" ya da çektiğim taşı ızgaradan seçerim.
- **Ben atıyorsam:** "Önerileni attım" ya da "Bitirdim". Başka bir taş attıysam ıstakadan seçip
  "Bunu attım" derim.

**Sesli okuma:** öneri `expo-speech` ile `tr-TR` dilinde okunur ("Kırmızı 5 at."). Emülatörde her
kararda Google TTS motorunun bir konuşma ses kaydı açtığı görüldü. Türkçe sesin kalitesi dinlenerek
denetlenmedi.

**Oyun günlüğü:** her olaydan sonra `<belgeler>/oyunlar/<id>.json` dosyasına yazılır. İçeriği:
- kurulum,
- zaman damgalı olaylar,
- benim her sıramda motorun önerisi (motor tanımı, gerekçe, karar süresi, girişten ekrana süre),
- sonuç.

Bu dosyalar ileride algı testleri için gerçek oyun verisidir.

| Kurulum | Atış önerisi | Derin analiz (V3) | Sonuç |
|---|---|---|---|
| ![](faz7-ekran/1-kurulum.png) | ![](faz7-ekran/2-atis-onerisi.png) | ![](faz7-ekran/3-derin-analiz.png) | ![](faz7-ekran/4-sonuc.png) |

### Emülatörde uçtan uca denenen akışlar

Uygulama `adb` ve `uiautomator` ile, RN `testID`'leri üzerinden sürüldü:

1. Yeni oyun: gösterge siyah 9, başlayan sağ, 14 taşlık ıstaka.
2. Rakip turu. Sağ attı. Karşı yerden alıp attı; ekranda "elinde" bilgisi çıktı. Sol çekip attı.
3. Benim çekişim. Öneri "Desteden çek" geldi, alternatifi "Soldakini al". Çektiğim taşı ızgaradan
   girdim. Öneri "Kırmızı 8 at" geldi; ıstaka dizilimi o taş atılınca kalan ele göre gösterildi.
4. Uygulama kapatılıp açıldı. Yarım oyun günlükten "devam et" ile sürdü.
5. V3 açıldı. Karar 420 ms'de geldi. Arama farkı anlamlı bulmadığı için V2'nin seçiminin korunduğu
   yazıldı.
6. "Önerileni attım" girildi. Sağ yerden aldı, ardından geri alındı.
7. Sağ "okey atarak" bitirdi. Sonuç kartı göründü. Günlükte 9 olay, sonuç ve iki öneri vardı.
8. Benim başladığım, elimde göstergenin olduğu oyun. Öneri "Göstergeyi göster" geldi, "Gösterdim"
   girildi, sonra atış önerisi geldi.
9. Bitmiş 15 taşlık elle başlayan oyun. Öneri "Bitir: kırmızı 2 at" geldi, "Bitirdim" girildi, sonuç
   "Ben bitirdim (normal)" oldu.
10. Android geri tuşu ana sayfaya döndürdü.

Denemede bulunan ve düzeltilen hatalar:
- Elimde gösterge yokken çekme evresinde "Gösterge gösterdim" butonu çıkıyordu. Artık benim için
  motorun yasal hamlelerine bakılıyor.
- Ayar değişince yeniden hesaplanan karar "girişten ekrana" süresi olarak eski girişten bu yana
  geçen süreyi gösteriyordu. Artık süre yalnız olay girişinden sonra ölçülüyor.
- V3 alternatiflerinde "+0,37 ± 0,00" gibi yanıltıcı metinler vardı. Standart hata aramanın en
  iyisine göre olduğundan o aday için yazılmıyor. Arama daha iyi görünen bir hamleyi anlamlı
  bulmadıysa bu açıkça söyleniyor.
- Eşit skorlu alternatifler "(−0.0)" yerine "(eşit)" yazılıyor.

## Denetimler

| Denetim | Sonuç |
|---|---|
| C++ (ctest) | 189/189. Yeni: 14 `Table` / `TableJson` testi |
| Python (pytest, ruff) | 315 geçti, 7 bilinen hata (xfail). Ruff temiz |
| Uygulama: `npm test` (Node yerleşik test koşucusu) | 18/18. Taş kodlaması, oturum, geri alma, öneriye uyma, metinler. Bir test motorun C++ kaynaklarındaki her gerekçe anahtarının metni olduğunu denetler |
| Uygulama: ESLint, `tsc` | temiz |
| Android `assembleDebug` (x86_64) | başarılı |
| CI | `npm test` uygulama işine eklendi |

## Kalanlar

- **Gerçek masa denemesi:** kullanıcı yapacak.
- **iOS:** kullanıcı kararıyla ertelendi. Podspec ve Mac ya da EAS derlemesi gerekiyor.
- **Telefonda süre ölçümü:** release derlemede, Faz 9 cihaz testleriyle birlikte yapılabilir.
- **V3'ün eşzamanlı çalışması:** V3 kararı JS iş parçacığında eşzamanlı verilir ve bütçe boyunca
  (400 ms) arayüz donar. Ekran önce "hesaplanıyor" yazar. Daha akıcı bir deneyim için karar ileride
  arka plan iş parçacığına (JSI `Promise`) taşınabilir.
- **Geliştirme derlemesinde dokunma çakışması:** dev client'ın yüzen araç butonu oyun ekranındaki
  "Çık" butonunun üstüne geliyor. Release derlemede bu buton yok. Geri tuşu da ana sayfaya döner.
- **Test türleri:** `npm test` dosyaları `tsc` denetimine girmiyor, çünkü `node:test` türleri için
  ek paket eklenmedi. Node bu dosyaları tür bilgisini silerek çalıştırıyor.
