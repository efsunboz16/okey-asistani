# ADR 0008 — Faz 7 manuel girişli mobil MVP

- **Tarih:** 2026-12-14
- **Durum:** Kabul edildi.

## Bağlam

Faz 7, kamera olmadan motoru gerçek masada kullanmayı istiyor. Kullanıcı taşları ve olayları
dokunarak girer, uygulama öneri verir. Planın maddeleri:
- C++ motoru JSI ile bağlamak (Android + iOS),
- giriş ekranları: gösterge, ıstaka (4 renk × 13 sayı + sahte okey), olaylar için hızlı butonlar,
- karar ekranı: önerilen hamle, ıstaka dizilimi, kısa gerekçe,
- Türkçe sesli okuma,
- oyun günlüğünü kaydetmek.

Kabul kriterleri:
- gerçek bir masada baştan sona bir oyun yalnız bu uygulamayla oynanabilmeli,
- karar ekranı olay girişinden sonra en geç 1 saniyede güncellenmeli.

Kullanıcı kararları (2026-12-14):
- **Motor:** varsayılan ayarlı V2. Ayarlardan "derin analiz" açılırsa V3 çalışır, zaman bütçesiyle.
- **Bağımlılıklar:** `expo-speech` (sesli okuma) ve `expo-file-system` (günlük). Gezinme
  expo-router olmadan, uygulama içi ekran durumu ile.
- **iOS:** tamamen ertelendi. Faz 7 yalnız Android.
- **Cihaz:** yalnız emülatör. Gerçek masa testi kullanıcıya kalır ve raporda "bekliyor" yazar.

## Kararlar

### 1. Masa durumu C++'ta: `Table`

Motor kararını `Observation` üzerinden verir. Simülatörde bu gözlemi `Game::observe` üretir. Gerçek
masada tam bilgi yoktur: rakiplerin elleri ve deste bilinmez. `okey::Table`
(`engine/include/okey/table.hpp`) kullanıcının koltuğundan girilen olaylarla aynı gözlemi kurar.

Koltuklar:
- kullanıcı 0,
- sağ 1 (benim attığımı alır),
- karşı 2,
- sol 3 (onun attığını ben alırım).

Sıra sağa ilerler (`game.hpp`).

Olaylar:

| Olay | Kim | Taş |
|---|---|---|
| Desteden çekti | herkes | yalnız ben (başkasınınki görünmez) |
| Yerden aldı | herkes | yazılmaz: soldakinin üst taşıdır |
| Attı | herkes | atılan taş |
| Gösterge gösterdi | herkes | yazılmaz: göstergedir |
| Bitirdi | herkes | bitiş taşı |

Deste biterse el berabere biter (madde 10.2). Bunu `Table` kendisi uygular.

Denetimler `Game` ile aynı kurallardır:
- sıra,
- evre,
- alınabilecek taş,
- alınan taşı aynı turda atma (madde 6.4),
- bitiş (madde 7),
- gösterge (madde 8).

Gizli bilgi gerektiren durumlar için olabilirlik denetimi yapılır. Bir taşın görünür kopyası 2'yi
geçemez. Görünür kopyalar benim elimdekiler, gösterge, masadaki atıklar ve rakiplerin elinde
olduğu bilinenlerdir. Örneklerle:
- iki kopyası da görünen bir taşı rakip atamaz,
- iki kopyası da görünen bir taşı ben çekemem.

Hatalı girişte `TableError` fırlatılır ve durum değişmez. Mesajı Türkçedir ve ekranda gösterilir.

Doğrulama: rastgele oyunlarda `Game`'in koltuk 0 gözlemi, aynı olaylar `Table`'a girilerek
karşılaştırılır. Karşılaştırılan alanlar: el, atıklar, el boyları, deste, sıra, evre, yasal
hamleler, olay günlüğü ve motorun kararı.

### 2. JSI arayüzü durumsuz: `analyze`

```ts
analyze(gosterge, startingSeat, hand: number[], events: number[], engine, budgetMs, threads): string
```

Olay günlüğünün sahibi TypeScript'tir. Her çağrıda kurulum ve olaylar verilir, C++ durumu baştan
kurar. Bu iş 100 olay için mikrosaniyeler sürer.

Bunun faydaları:
- Geri almak için son olayı silmek yeter.
- Uygulama yeniden açıldığında günlükten devam edilir.
- JS'te C++ nesnesi tutulmaz, yaşam süresi sorunu çıkmaz.

`events`, `[tür, koltuk, taş]` üçlülerinin düz dizisidir. Dönüş JSON metnidir (`analyze_table_json`).
İçinde şunlar vardır:
- durum: sıra, evre, el, atıklar, deste, görünmeyen sayımlar, sonuç;
- benim sıramda motorun kararı: hamle, gerekçe anahtarı, değer ve en iyi 2 alternatif;
- karar süresi;
- ıstaka dizilimi.

JSON yazımı çekirdekte yapılır. Böylece GoogleTest ile denetlenir. Telefona JSON kütüphanesi
eklenmez, okuma `JSON.parse` ile yapılır. Hatalı girişte `{"ok":false,"error":…,"index":k}` döner.
Uygulama yeni olayı günlüğe eklemeden önce bu çağrıyla doğrular.

`engine` boşsa karar verilmez (rakibin sırasında olduğu gibi). Doluysa isimli motor tanımıdır
(`engine_spec.hpp`). V3 için `budgetMs` ve `threads` dünya aramasını sınırlar. Karar JS iş
parçacığında eşzamanlı verilir:
- V2 yaklaşık 1 ms sürer.
- V3'ün bütçesi 400 ms'dir. Ekran önce "hesaplanıyor" yazar, sonra çağrı yapılır.

### 3. Uygulama yapısı

- `app/src/model/`: saf TypeScript (taş adları, oturum, gerekçe metinleri, konuşma metni).
  Node'un yerleşik test koşucusuyla test edilir (`npm test`, ek bağımlılık yok). Node 24 tür
  bilgisini kendisi siler. Bu yüzden modüller birbirini `.ts` uzantısıyla içe aktarır
  (`allowImportingTsExtensions`). Test dosyaları `tsc` denetimine girmez, çünkü `node:test` türleri
  için paket eklenmedi.
- `app/src/engine/`: yerel `analyze` çağrısının türlü sarmalayıcısı.
- `app/src/storage/`: `expo-file-system` ile oyun günlükleri ve ayarlar.
- `app/src/ui/`: bileşenler (taş, ızgara, ıstaka, karar kartı, olay paneli) ve ekranlar (yeni
  oyun, oyun, kayıtlar).

Günlük her olaydan sonra `oyunlar/<id>.json` dosyasına yazılır. Uygulama kapanırsa yarım oyun
"devam et" ile açılır. Günlükte şunlar bulunur:
- kurulum,
- olaylar (zaman damgalı),
- benim her kararımda motorun önerisi ve süresi,
- sonuç.

Bu, ileride algı testleri için gerçek oyun verisidir.

## Sonuçlar

- Motorun gözlem dili değişirse (`Observation`) `Table` da güncellenmeli. Karşılaştırma testi
  farkı yakalar.
- Rakiplerin bitiş türü (normal, okey atarak, çift) yalnız günlüğe yazılır. Motor ve `Table` için
  oyunun bittiği bilgisi yeterlidir.
- iOS için `okey-engine` paketine podspec eklenmesi ve Mac ya da EAS'ta derleme gerekir (ADR 0001
  madde 4).
