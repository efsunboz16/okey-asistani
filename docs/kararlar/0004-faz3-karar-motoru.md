# ADR 0004 — Faz 3 görünmeyen taş takibi ve ilk karar motoru

- **Tarih:** 2026-12-14
- **Durum:** Kabul edildi

## Bağlam

Faz 3, görülen bilgiyi kullanan ilk gerçek karar motorunu istiyor:
- **Tracker:** her taş tipi için görünmeyen kopya sayısı, deste sayısı, olay akışıyla artımlı güncelleme.
- **Engine v1:** aramasız, kurallı karar: atış skoru, alma kuralı, bitirme, okeyi koruma, basit tehlike.
- Her karar için arayüze gidecek bir gerekçe anahtarı (`explanation_key`).

Kabul kriterleri:
- `EngineBotV1`, 3 `GreedyBot`'a karşı duplicate deal ile 20.000 oyunda istatistiksel olarak
  anlamlı biçimde %25'in üstünde kazanmalı.
- Karar süresi p99 < 5 ms.

Kod:
- `engine/include/okey/tracker.hpp`, `engine/src/tracker.cpp`
- `engine/include/okey/decision.hpp`, `engine/src/decision.cpp`
- `hand_solver` eklentileri: `improving_weight`, `improving_superset`

## Kararlar

### 1. Tracker yalnızca olaylardan beslenir

Tracker bir koltuğun bakış açısıdır. Oyunun iç durumuna değil, yalnızca o koltuğun görebileceği
olaylara (`Observation::events`) dayanır. Böylece kameradan gelecek olay akışıyla (Faz 10) aynı
arayüzü kullanır.

Sayımlar fiziksel taş tipi üzerinden tutulur:
- Sahte okey kendi tipiyle (52) sayılır. Okeyin değerini taşıması gruplama içindir; görünmeyen
  sayımında ayrı bir fiziksel taştır.
- `unseen[t] = max(0, 2 − elimde[t] − görülen[t])`, sahte okey için üst sınır da 2.

Olaylara göre güncelleme:

| Olay | Etki |
|---|---|
| Dağıtım | Gösterge görülür. Deste = 106 − 1 − 15 − 3·14 = 48 (profilden hesaplanır) |
| Desteden çekme | Deste − 1 |
| Soldan alma | Taş masadan kalkar. Alan başkasıysa taş "onun elinde bilinen" olur; görülmüş kalır |
| Atış / bitiş | Taş masaya gelir. Atan, o taşı elinde bilinen olarak tutuyorsa bilinen sayısı düşer (zaten görülmüştü); değilse taş yeni görülür |
| Gösterge gösterme | Gösteren başkasıysa ve elinde o tipten bilinen yoksa, ikinci kopya görülür ve onun elinde bilinir |

Bitişte atılan taş da görülür. Tutarlılık testi gerçek oyunlarda her olaydan sonra şunu denetler:
`unseen[t]` = diğer elerde gizli olan + destede kalan kopyalar.

### 2. Atış skoru

```
skor(x) = −w1·eksik(El − x) + w2·ilerleten(El − x) − w3·tehlike(x)
ilerleten(H) = Σ unseen[u]  (u, H'ye gelince eksik sayısını düşüren tipler)
```

Varsayılan ağırlıklar: w1 = 100, w2 = 1, w3 = 1, alma payı = 6. w3 ve alma payı küçük bir arena
taramasıyla seçildi (raporda tablo var):
- w3 = 3 kendi kazancımızı %51,4'ten %49,4'e düşürüyordu. w3 = 1 kazancı korurken sağdaki oyuncunun
  kazancını en çok düşüren değer oldu.
- Alma payı 6, 3'e göre biraz daha iyi; 1 belirgin kötü, "hiç almama" (99) da kötü.
- w2 = 0 (yalnız eksik sayısı) kazancı %29'a düşürüyor: ilerleten sayısı motorun asıl kazancı.

**Neden w1 bu kadar büyük:** İlerleten sayısı eksik sayısıyla birlikte büyür. Eksik sayısı 4–5
olan bir elde neredeyse her taş ilerletir. İlk denemedeki w1 = 10, w2 = 0,3 ile motor eksik 2'lik
eli bozup eksik 3'lük ama "çok ilerleten" bir el tutuyordu (test yakaladı). Eksik sayısı bu yüzden
sözlük sırasında birinci ölçüt gibi davranmalı. w1 = 100, görünmeyen taş toplamının (en çok 91)
üstündedir.

Okey hiçbir zaman aday değildir; yalnızca elde başka tip kalmamışsa atılır (`at_zorunlu`).

### 3. Adayların değerlendirilmesi ve budama

İlerleten sayısı pahalıdır (53 tipe kadar "eksik düşer mi" sorusu). Sonuç kesin kalarak şu
budamalar yapılır:
1. Önce her adayın eksik sayısı ve tehlikesi hesaplanır. Adaylar umut sırasına konur:
   küçük eksik, az tehlike, büyük kimlik.
2. Bir adayın skor üst sınırı, ilerleten = tüm görünmeyenler varsayımıyla bulunur. Bu sınır bile
   en iyi adayı geçemiyorsa ilerleten hesaplanmaz (`ukeire = −1`).
3. Geçebiliyorsa en iyiyi geçmek için gereken ilerleten sayısı (`need`) hesaplanır.
   `improving_weight`, kalan tiplerin hepsi ilerletse bile `need`'e ulaşılamayacağı anlaşıldığında
   durur.
4. Her tip için soru "tam çözüm" değil, eşikli aramadır. Arama, bilinen alt sınırla başlar ve
   yalnızca daha iyisini arar (`deficiency_below`).

Eşitlikte büyük kimlikli taş seçilir; sonuç belirlenimcidir.

### 4. Ortak ilerleten süzgeci

15'lik el H, en az eksik D = d(H) olsun. Eksik sayısı D olan her x atışı için:

```
u, H − x'i ilerletiyorsa:  d(H + u) ≤ d(H − x + u) < d(H − x) = D
```

Yani 16 taştan en iyi 14'ün eksiği D'nin altına düşmeyen tipler, en az eksikli hiçbir aday için
ilerleten olamaz. `improving_superset(H)` bu tipleri bir kez eler; sonraki adaylar yalnızca kalan
tiplerde denenir. Bu yalnızca ikinci en az eksikli adaydan itibaren kullanılır: tek adayda süzgeç
kendi maliyetini çıkarmaz.

Doğruluk testle kilitli: rastgele ve oyun ortası 15'lik ellerde, eksik sayısı D olan her atış için
süzgeçli ve süzgeçsiz `improving_weight` eşit olmalı (`ImprovingSuperset`). Süzgeç eşiği bir
kaydırılınca test kırılıyor.

Komşuluk sezgisiyle eleme yapılmadı. "Yalnız" taşlar (elde aynı renkte ±2 içinde ve aynı sayıda
başka renkte taşı olmayan) ölçümde eksik 3–5'lik ellerde %2–7 oranında yine de ilerletti
(dolgu grupları). Böyle bir eleme sonucu değiştirirdi.

### 5. Alma kuralı

Soldaki taş t için, almanın sonucu "t'yi al, en iyi başka bir taşı at" elidir. t'nin kendisini
atmak almamakla aynı eli verir, bu yüzden t ve okey seçenek değildir.

Sıra:
1. Gösterge gösterilebiliyorsa önce gösterilir.
2. Alma yasal değilse çekilir; çekme yasal değilse (deste bitti) alınır: `al_zorunlu`.
3. t okeyse al: `al_okey`.
4. t ile bitiren atış varsa al: `al_bitiriyor`.
5. Bir x için eksik(H + t − x) < eksik(H) ise al: `al_eksik_azaliyor`.
6. Eksik aynı kalıyorsa: bir x için ilerleten(H + t − x) ≥ ilerleten(H) + alma payı ise al:
   `al_ilerleten_artiyor`. Bu denetim `need = ilerleten(H) + pay` ile erken durur.
7. Aksi halde desteden çek: `cek_desteden`.

Tehlike alma kararına girmez. Alınan taş zaten herkesin gördüğü taştır; alınca atılacak taşın
tehlikesi bir sonraki atış kararında hesaba katılır. Bu tanım testle kilitli: gerçek oyunlarda
motorun her alma/çekme kararı, süzgeçsiz kaba kuvvet hesabıyla karşılaştırılır.

### 6. Bitiş ve gösterge

- Bitiş varsa en çok puanlı bitiş seçilir. Okey atarak bitiş daha çok puan getirdiği için
  kendiliğinden önce gelir.
- Gösterge gösterilebiliyorsa her zaman gösterilir (puanı var, maliyeti yok).

### 7. Basit tehlike

Sağdaki oyuncu benim atıklarımı alabilir. Onun elinde olduğu kesin bilinen taşlarla (soldan
aldığı, henüz geri atmadığı taşlar) bağı olan taşlar tehlikelidir:

| Bağ | Ağırlık |
|---|---|
| Aynı değer | 1 |
| Aynı renk, 1 uzak (12-13-1 profile göre) | 1 |
| Aynı renk, 2 uzak | 0,5 |
| Aynı sayı, başka renk | 1 |

Değerler etkin değer üzerinden (sahte okey = okeyin değeri) karşılaştırılır. Okeyin tehlikesi 0'dır.
Olasılıksal rakip modeli Faz 4'ün işidir.

### 8. Gerekçe anahtarları

Her `Decision` bir `explanation_key` taşır:
- `gosterge_goster`
- `bitir_normal`, `bitir_okey_atarak`, `bitir_cift`, `bitir_okey_atarak_cift`
- `al_okey`, `al_bitiriyor`, `al_eksik_azaliyor`, `al_ilerleten_artiyor`, `al_zorunlu`
- `cek_desteden`
- `at_en_az_eksik`, `at_ilerleten_en_cok`, `at_tehlikeden_kacin`, `at_zorunlu`

Atış anahtarı şöyle seçilir:
- `at_tehlikeden_kacin`: tehlike terimi olmasa kesin değerlendirilmiş başka bir aday seçilecekti.
- `at_ilerleten_en_cok`: aynı eksikli, daha az ilerleten bir aday vardı.
- `at_en_az_eksik`: diğer durumlar.

### 9. Arena ve Python

- `Bot::needs_events()`: Engine v1 olay akışı ister. `play_game` ve Python döngüsü bu botlara
  olaylı gözlem verir; diğer botlar eski, ucuz gözlemi alır.
- Bot tanımı: `enginev1` ya da `enginev1:w1:w2:w3:pay`.
- Python: `Tracker`, `Event`, `initial_pile_count`, `decide_v1` (sözlük döner).

## Sonuçlar

- Kabul ölçümleri: [Faz 3 raporu](../raporlar/faz3.md).
- Tracker kesin bilgiyle çalışır. Rakiplerin elindeki gizli taşlar için olasılık yoktur; Faz 4'ün
  parçacık filtresi bu sayımları kısıt olarak kullanacak.
- Engine v1, Faz 4'te davranış olabilirliği için softmax politikası olarak da kullanılabilir.
  Bunun için skorlar `discards` listesinde açıkça döner.
