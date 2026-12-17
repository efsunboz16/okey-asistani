# ADR 0012 — Faz 11 yönlendirme arayüzü

- **Tarih:** 2026-12-16
- **Durum:** Kabul edildi (2026-12-16). Uygulamada değişenler en altta ("Uygulamada netleşenler"). Rapor: [faz11.md](../raporlar/faz11.md).

## Bağlam ve amaç

Faz 11'in amacı: Okey bilmeyen biri, yalnız ekrana ve sese bakarak doğru hamleyi yapabilsin.

Faz 7'den beri olanlar:
- öneri kartı (`actionText`): "Desteden çek", "Soldakini al: …", "… at", "Bitir: … at",
- gerekçe metni ve alternatifler (`reasonText`, `alternativeText`),
- Türkçe sesli okuma (`expo-speech`),
- ekrandaki ıstakada atılacak taşın vurgusu (`Rack` `highlight`).

Faz 10'dan beri olanlar:
- kamera paneli (önizleme, sorular, bildirimler),
- kamera hattı: iz kutuları, bölgeler, ıstakanın fiziksel sırası (`rackRows`).

Eksik olanlar: kamera üstü vurgular, ıstaka düzenleme okları, uyarı bandı, titreşim, durum
göstergeleri, "Neden?" ekranı, erişilebilirlik.

### Kullanıcı kararları (2026-12-16)

- **Test yolu: video tekrar modu.** Kullanıcının taş takımı yok. Faz 10'un sentetik oyun videoları
  kamera yerine oynatılır.
- **"5 kullanıcı" kriteri açık kalır.** Okey bilmeyen 5 kişinin oyunu tamamlaması ve talimatı
  yanlış uygulama oranı ≤ %2, takım gelince ölçülür.
- **Tekrar yolu: videodan canlı algı.** Kamera görünümü kamera yerine bir video dosyasını karelere
  açar ve telefondaki modellerle canlı işler. Kamera dışında her şey gerçektir: algı, takip, motor
  ve yönlendirme telefonda uçtan uca sınanır.
- **İkinci ekran ertelendi.**
- **Titreşim:** React Native `Vibration`. Yeni bağımlılık yok. `VIBRATE` izni Expo'nun ürettiği
  manifestte zaten var.
- **Istaka okları her iki yerde:** ekrandaki ıstaka çiziminde ve kamera görüntüsünde. Bir seferde
  en çok 3 taşıma gösterilir.

### Hedefler ve hedef dışı

Hedefler:
- Her karar anında tek, büyük, kısa bir talimat.
- Talimatın gösterdiği taşın kamera görüntüsünde doğru taş olması.
- Okey bilmeyen biri için "şimdi ne yapayım" sorusunu cevapsız bırakmamak.

Hedef dışı:
- İkinci ekran.
- Kural öğretimi ya da eğitim modu.
- Yeni motor ya da algı modeli.

Başarısızlık sayılanlar:
- Kamera üstü vurgunun yanlış taşı göstermesi. Bu, vurgunun hiç olmamasından kötüdür.
- Uyarının titremesi: talimat kararsız karelerde gidip gelmemeli.
- Animasyonların pili ve ısıyı belirgin artırması.

## Yaklaşımlar

| Yol | Artısı | Eksisi | Karar |
|---|---|---|---|
| Videodan canlı algı (Kotlin video çözer, aynı `Perception`) | Telefonda uçtan uca sınama; yeni bağımlılık yok | Kotlin'de ikinci bir kare kaynağı | **Seçildi** |
| Hazır gözlemleri JS'te oynat | Basit | Algı telefonda sınanmaz; kareler için yüzlerce resim dosyası gerekir | Bırakıldı |
| Taşsız test yok | En kısa | Yönlendirme hiç görülmeden faz kapanır | Bırakıldı |

## Tasarım

### 1. Video kaynağı (`okey-vision`, Kotlin)

`OkeyCameraView`'a `source` özelliği eklenir:
- **`source` yoksa** bugünkü CameraX hattı çalışır.
- **`source` bir video yolu ise** CameraX bağlanmaz. Bir iş parçacığı videoyu
  `MediaMetadataRetriever.getFrameAtIndex` ile kare kare açar:
  - Kare bir `ImageView`'da gösterilir.
  - Kare, aynı `Perception.process` ile işlenir. Değişmeyen karede dedektörü atlama kuralı aynen
    uygulanır.
  - Gözlem zamanı `t` videodaki zamandır: kare sırası × `frame_ms`.
- **Hız.** Kareler gerçek hızda (`frame_ms`, 150 ms) oynar. İşleme geride kalırsa ara kareler
  atlanır; kameradaki "en sonuncuyu tut" davranışının aynısı.
- **Video bitince** `onReplayEnd` olayı gönderilir.

Tekrar listesi:
- Telefonda `getExternalFilesDir("tekrar")/<oyun>/` altındadır (`video.mp4` + `truth.json`).
- Bilgisayardan `adb push` ile kopyalanır. Bu klasör için izin gerekmez.
- Modüle `listReplays()` eklenir: oyun adlarını ve `truth.json` içeriğini döndürür.

### 2. Tekrar akışı (uygulama)

1. "Kamerayla oyna" ekranında yeni bir **"Video tekrarı"** düğmesi.
2. Listeden bir oyun seçilir.
3. Bölgeler `truth.json`'dan gelir; işaretleme atlanır.
4. El okuma adımı canlıdaki gibi çalışır: el videodan okunur.
5. Kurulum ekranına geçilir. Başlayan koltuk `truth.json`'dan önceden doldurulur.
6. Oyun ekranında kamera paneli videoyu oynatır. Olaylar, öneri ve yönlendirme canlıdaki gibi
   çalışır.

Videodaki "benim" hamlelerimi botlar oynamıştır. Öneri her zaman videoda yapılan hamleyle aynı
olmaz. Tekrar, yönlendirmenin **görünüşünü ve isabetini** sınar; kullanıcının talimatı izlemesini
sınamaz.

### 3. Yönlendirme modeli (saf TypeScript, `app/src/guide/`)

Arayüzden bağımsız, testli bir katman:

```ts
type Guide =
  | { kind: 'bekle'; seat: number }                 // "Bekle, sıra Sağ'da"
  | { kind: 'cek' }                                 // "Ortadan çek"
  | { kind: 'al'; tile: number }                    // "Soldakini al"
  | { kind: 'at'; tile: number }                    // "Sarı 7'yi at"
  | { kind: 'bitir'; tile: number; okey: boolean }  // "BİTİR — okeyi ortaya at"
  | { kind: 'goster' }                              // "Göstergeyi göster"
  | { kind: 'bitti' };
```

- `guideFor(state, decision)`: masa durumu ve motor kararından talimatı üretir.
- `bannerText(guide)`: uyarı bandının metni.
- `speechText`: sesli metin (Faz 7'den).

**Hedefleme (kamera).** `targetsFor(guide, snapshot)` vurgunun hangi kutuya çizileceğini bulur.
- `at` / `bitir`: ıstakada etiketi bu taş olan iz. Aynı taştan iki tane varsa ikisi de doğrudur;
  güveni yüksek olan seçilir.
  - İzin güveni `ASK_CONF` (0,99) altındaysa ya da cevaplanmamış bir soru bu ize aitse vurgu
    **çizilmez**. Yalnız bant ve ses kalır. Yanlış taşı göstermemek, göstermekten önce gelir.
- `al`: `atik_3`'ün üst taşı (`visibleTop`).
- `cek`: `deste` bölgesi.
- Bunun için `Seen`'e kutu eklenir (normalize `box`).

**Istaka düzenleme.** `rackMoves(current, layout, max = 3)`:
- `current`: fiziksel sıra (üst kat soldan sağa, sonra alt kat).
- `layout`: motorun dizilimi (bloklar).
- Hedef sıra: bloklar soldan sağa, aralarında bir boşluk. Üst kat dolunca alt kata geçilir.
- Yerinde kalabilecek en uzun ortak alt dizi bulunur. Aynı taşın iki kopyası açgözlü eşlenir.
- Kalan taşların her biri bir taşımadır: "X'i Y'nin sağına" ya da "X'i katın başına".
- En çok 3 taşıma döner. Önce ilk bloğu tamamlayanlar gelir.
- Oklar yalnız **sıra bende değilken** ve bir önceki taşıma yapılıp ıstaka sabitlendikten sonra
  gösterilir. Karar anında yalnız atış ya da alış vurgusu olur; ekran kalabalıklaşmaz.

### 4. Görsel katman

**Uyarı bandı** (oyun ekranının en üstü, büyük yazı):

| Talimat | Bant |
|---|---|
| bekle | Gri: "Bekle — sıra Sağ'da" |
| cek | Mavi: "Ortadan çek" |
| al | Yeşil: "Soldakini al" + taş |
| at | Kırmızı: "Kırmızı 7'yi at" + taş |
| bitir | Altın: "BİTİR — okeyi ortaya at" |

Renk her zaman bir **şekil ya da simgeyle** birlikte kullanılır (renk körlüğü):

| Hedef | Görünüş |
|---|---|
| Atılacak taş | Kırmızı kalın çerçeve + "✕" rozeti, titreşen (opaklık 1 ↔ 0,4) |
| Alınacak taş | Yeşil çerçeve + "▲ AL" rozeti |
| Deste | Mavi kesikli çerçeve + "▼ ÇEK" rozeti |
| Istaka oku | Sarı ok, ucunda numara (1, 2, 3) |

- Kamera üstü katman `ZoneOverlay` gibi bir RN katmanıdır (`GuideOverlay`). Kutular normalize
  koordinatlarla çizilir.
- Animasyonlar yalnız `opacity` ve `transform` kullanır (`Animated`, `useNativeDriver`).
- Ekrandaki ıstaka (`Rack`): kamera modunda fiziksel sırayı oklarla gösterir; elle modda bugünkü
  gibi motorun dizilimini gösterir, çünkü elle modda fiziksel sıra bilinmez.

**Titreşim.** Sıra bana geçtiğinde bir kez, 150 ms (`Vibration.vibrate`). Ayarlardan kapatılabilir.

**Durum göstergeleri** (kamera panelinde küçük çipler):
- **"El kadrajda — bekleniyor":** son gözlemde el varsa.
- **Algı:** "iyi", ya da "n soru bekliyor".
- **Kaynak:** "Kamera" ya da "Video: <oyun>".
- **Bölgeler:** "kayıtlı bölgeler, <tarih>".

**"Neden?"** Öneri kartında bir düğme açılır alanı gösterir:
- gerekçe,
- alternatifler ve seçilenle değer farkları,
- motor ve süre.

Kart kapalıyken yalnız talimat görünür; kalabalık azalır.

**Ayarlar:** "Büyük yazı" (bant ve kart yazısı 1,3×) ve "Titreşim". İkisi de `Settings`'e eklenir
ve kaydedilir.

**Kararlılık.** Talimat yalnız motor kararı değiştiğinde değişir. Motor kararı kabul edilmiş olaylarla
değişir (Faz 10 `Stabilizer`). Vurgu kutusu her karede izin kutusunu izler; hedef iz kaybolursa
vurgu söner, bant kalır.

### 5. Ölçüm

Plandaki kriterler (5 kullanıcı, yanlış uygulama ≤ %2) gerçek takım gelene kadar açıktır. Yerine
ölçülebilir bir vekil konur.

**Vurgu isabeti** (sentetik test seti, Node):
- Her atışımdan hemen önceki karede atılacak taş `truth` olaylarından bilinir.
- `targetsFor` bir kutu seçer. Kutu, o karede gerçekten o taşın bulunduğu yuvanın üstündeyse
  isabettir.
- Vurgu bilerek çizilmediyse "çekimser" sayılır.
- Ölçülenler: isabet, yanlış vurgu, çekimser oranı.
- **Hedef:** yanlış vurgu ≤ %2 (planın yanlış uygulama sınırına karşılık).
- Bunun için `gamevideo.py`, ıstaka yuvalarının taşını ve merkezini her değişimde `truth.json`'a
  yazar (`rack_truth`). Senaryo tohumdan belirlendiği için mevcut setlere algı yeniden koşulmadan
  eklenir.

**Telefonda tekrar:** en az bir sentetik oyun videosu telefonda baştan sona oynatılır.
- Çökme olmamalı.
- Bant ve vurgular görünmeli.
- Kare işleme süresi kaydedilir.

## Uygulayıcıya bırakılanlar

- Ok çiziminin ayrıntısı (eğri ya da düz, kalınlık).
- Çip ve bant renk tonları; `theme.ts` içinde, yeterli kontrastla.
- Tekrar listesinin görünüşü.

## Ertelenenler

- İkinci ekran.
- 5 kullanıcıyla kabul ölçümü (takım gerekir).
- iOS.

## Uygulamada netleşenler

Uygulama ve gözden geçirme sırasında verilen kararlar:

- **Taşıma okları (§3):** okumada tek taş bile motorun durumuyla uyuşmazsa ok çizilmez (eşik ≤ 2
  yerine 0). Düşük güvenli ya da sorulu taşta da ok yok. Tek yanlış okuma, okun yanlış fiziksel
  taşı göstermesine yetiyordu.
- **Istaka sayısı kapısı:** atış ve bitiş vurgusu ıstakada 15, alış ve çekiş vurgusu 14 taş
  görülünce çizilir. Hamle yapılmış ama henüz kabul edilmemişse eski talimat, aynı taşın ikinci
  kopyasını göstermez.
- **Olay bekleme kapısı:** onay bekleyen olay varken oyun durumu eskidir; vurgu ve oklar çizilmez.
  Bu yüzden kullanıcı soruları cevaplamazsa vurgu çıkmaz (rapor, bulgu 1).
- **Alış vurgusu** da güven ve soru kapısına tabi; ADR yalnız atış için söylüyordu.
- **Ekrandaki ıstaka okları:** `Rack` yerine yeni `PhysicalRack`; fiziksel sırada numaralı taşlar
  ve hedef yerde "↓n" işareti.
- **Vurgu yalnız elsiz karelerde güncellenir** (titreme olmasın).
- **Tekrar videosu** kurulumda oyunun başladığı karede durur; oyun ekranında oradan sürer. Tekrarda
  gözlem günlüğü tutulmaz.
- **Ölçüm (§5):** el bir karede kaçırılabildiği için 300 ms pay; en yakın yuva eşleşmesi; iki
  kullanıcı varsayımı (cevapsız, 3 sn'de cevaplı); sorular ve olaylar `ReviewQueue`'dan geçer.
