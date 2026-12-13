# Klasik Okey — Kural Şartnamesi

Bu belge, motorun, simülatörün ve uygulamanın uyguladığı kuralların tek kaynağıdır.
Masadan masaya değişebilen her kural **değişken kural** olarak işaretlenmiştir ve
`rules/<profil>.yaml` içindeki bir alana karşılık gelir: `` `[profil: alan.adı]` ``.
İşaretsiz kurallar sabittir; değiştirilmeleri yeni bir oyun türü (ör. 101) demektir.

Varsayılan profil: `rules/klasik.yaml`.

---

## 1. Taşlar

1.1. Oyunda **106 taş** vardır:
- 4 renk × 13 sayı (1–13) × 2 kopya = 104 normal taş,
- 2 **sahte okey**.

1.2. Renkler ve kodları: `0 = sarı`, `1 = mavi`, `2 = siyah`, `3 = kırmızı`.

1.3. Taş kimliği (tip):
- Normal taş: `id = renk × 13 + (sayı − 1)` → `0..51`
- Sahte okey: `id = 52`

Her normal tipten tam 2, sahte okeyden tam 2 fiziksel taş vardır.

## 2. Oyuncular ve yön

2.1. Masada 4 oyuncu vardır. Koltuklar `0..3` olarak numaralanır.

2.2. **Sıra sağa doğru ilerler.** Koltuk `s`'den sonra oynayan oyuncu `(s + 1) mod 4`'tür.
Bu oyuncu, `s`'nin **sağındaki** oyuncudur.

2.3. Bir oyuncu attığı taşı **sağına** koyar. Bir oyuncunun alabileceği taş,
**solundaki** oyuncunun (`(s − 1) mod 4`) attığı en son taştır.

## 3. Dağıtım ve gösterge

3.1. Taşlar karıştırılır. **Başlayan oyuncu** 15 taş alır, diğer üç oyuncu 14'er taş alır.
`[profil: dagitim.baslayan_tas_sayisi, dagitim.diger_tas_sayisi]`

3.2. Dağıtımdan sonra kalan taşlardan biri **gösterge** olarak açılır.
Gösterge sahte okey olamaz. Sahte okey denk gelirse yerine başka bir taş açılır.
Gösterge masada açık kalır ve oyunda kullanılmaz.

3.3. Geri kalan taşlar **desteyi** oluşturur. Başta destede
`106 − (15 + 3 × 14) − 1 = 48` taş vardır.

3.4. Taş sayısı korunur. Herhangi bir anda tüm ellerdeki, tüm atıklardaki,
destedeki taşlar ve gösterge toplamı 106'dır.

## 4. Okey ve sahte okey

4.1. **Okey**, göstergeyle aynı renkte ve sayısı bir fazla olan taştır.
Gösterge 13 ise okey aynı rengin 1'idir.
Formül: `okey = renk × 13 + (sayı mod 13)`; burada `sayı` göstergenin sayısıdır (1–13).

4.2. Okey taşının iki kopyası da **joker**dir. Bir grupta veya çiftte
herhangi bir taşın yerine geçebilir.

4.3. **Sahte okey**, okeyin gerçek değerini (rengini ve sayısını) taşıyan normal bir taş
gibi davranır. Joker değildir.
Örnek: gösterge kırmızı 5 ise okey kırmızı 6'dır. Bu durumda iki kırmızı 6 da jokerdir;
iki sahte okey ise "kırmızı 6" olarak kullanılır.

## 5. Geçerli gruplar

5.1. **Per:** Aynı sayıda, birbirinden farklı renklerde 3 veya 4 taş.
`[profil: gruplar.per_en_az, gruplar.per_en_cok]`

5.2. **Seri:** Aynı renkte, sayıları ardışık en az 3 taş.
`[profil: gruplar.seri_en_az]`
- 1 serinin başında kullanılabilir (1-2-3).
- 1, 13'ün ardından serinin sonunda kullanılabilir (12-13-1, 11-12-13-1).
  `[profil: gruplar.seri_12_13_1_gecerli]`
- Seri 1'in ötesine sarmaz: 13-1-2 geçersizdir. Bir seride aynı sayı iki kez bulunamaz.
  Bu yüzden en uzun seri 13 taştır.

5.3. Jokerler (okey) bir gruptaki herhangi bir taşın yerine geçebilir. Her grupta en az
bir joker olmayan taş bulunur; zaten oyunda yalnızca 2 joker vardır.

5.4. Bir taş aynı anda yalnızca bir grupta yer alabilir.

## 6. Sıra akışı

6.1. Oyunu başlayan oyuncu açar. Bu oyuncu 15 taşla başladığı için ilk turunda
**çekmeden** bir taş atar ya da bitirir (madde 7.5).

6.2. Diğer turlar iki adımdan oluşur:
1. **Çek:** Oyuncu ya desteden bir taş çeker ya da solundakinin attığı en son taşı alır.
   `[profil: hamle.soldaki_tas_alinabilir]`
2. **At:** Oyuncu 15 taşından birini sağına atar ya da bitirir (madde 7).

6.3. Yalnızca soldaki oyuncunun **en son** attığı taş alınabilir. Daha önceki atıklar
ve diğer oyuncuların atıkları alınamaz.

6.4. Soldan alınan taş aynı turda geri atılabilir.
`[profil: hamle.alinan_tas_ayni_tur_atilabilir]`

6.5. Okey dahil her taş atılabilir. Okey atmak kural ihlali değildir; okey atarak
bitirmek ise ayrı bir bitiş türüdür (madde 7.3).

## 7. Bitirme

7.1. **Normal bitiş:** Oyuncu, çekme adımından sonra 15 taşından birini **bitiş taşı**
olarak ortaya (destenin üstüne, ters) koyar. Kalan 14 taşın tamamı geçerli gruplara
(madde 5) ayrılabiliyorsa oyuncu bitirmiş olur.

7.2. 14 taş farklı boylarda gruplara ayrılabilir. Örnekler: 3+3+4+4, 3+3+3+5, 3+11.

7.3. **Okey atarak bitiş:** Bitiş taşı okey ise bitiş "okeyle bitiş" sayılır.

7.4. **Çift bitiş:** Kalan 14 taş **7 çift** oluşturuyorsa oyuncu çiftle bitirir.
`[profil: cift.cift_bitis_gecerli, cift.cift_sayisi]`
- Çift, iki aynı taştır (aynı renk ve sayı). İki sahte okey de bir çifttir.
- Okey, herhangi bir taşla çift oluşturabilir. İki okey kendi aralarında da çifttir.
  `[profil: cift.okey_cift_tamamlayabilir]`
- Bitiş taşı okey ise bu bir "okey atarak çift bitiş"tir.

7.5. **Elden bitiş:** Başlayan oyuncu, ilk turunda çekmeden 15 taşıyla bitirebilir.
`[profil: hamle.elden_bitis_gecerli]`

7.6. Soldan alınan taşla bitirmek serbesttir.

7.7. Bir el hem normal hem çift olarak dizilebiliyorsa oyuncu daha çok puan getiren
bitiş türünü seçer.

## 8. Gösterge gösterme

8.1. Göstergeyle aynı taşın (diğer kopyasının) sahibi bu taşı gösterebilir.
`[profil: gosterge.gosterme_gecerli]`

8.2. Gösterme yalnızca oyuncunun **ilk turunda**, ilk atışından önce yapılabilir.
`[profil: gosterge.gosterme_zamani]`

8.3. Gösterilen taş oyuncunun elinde kalır. Gösterme, el sonucunu etkilemez;
puanı ayrıca işlenir (madde 9).

## 9. Puanlama

9.1. Her oyuncu oyuna **20 puanla** başlar. `[profil: puanlama.baslangic_puani]`

9.2. Bir oyuncu bitirdiğinde **diğer üç oyuncunun her biri** puan kaybeder:

| Bitiş türü | Diğer oyuncuların her birinin kaybı | Profil alanı |
|---|---|---|
| Normal bitiş | 2 | `puanlama.normal_bitis` |
| Okey atarak bitiş | 4 | `puanlama.okey_atarak_bitis` |
| Çift bitiş | 4 | `puanlama.cift_bitis` |
| Okey atarak çift bitiş | 8 | `puanlama.okey_atarak_cift_bitis` |

9.3. Gösterge gösterildiğinde **diğer üç oyuncunun her biri** 1 puan kaybeder.
`[profil: puanlama.gosterge_gosterme]`

9.4. Bir oyuncunun puanı 0 veya altına düştüğünde oyun (birden çok elden oluşan maç)
biter. En yüksek puanlı oyuncu kazanır.
`[profil: puanlama.oyun_sonu_esigi]`

9.5. Simülatörde ve motorda temel ölçü birimi **el**dir. Bir elin sonucu, her koltuk
için puan değişimi olarak raporlanır.

## 10. Destenin bitmesi

10.1. Desteden son taşı çeken oyuncu turunu normal oynar ve bitirebilir.

10.2. Bu oyuncu bitirmeden bir taş attığında el **berabere** biter. Kimse puan kaybetmez.
Gösterge puanları geçerliliğini korur.
`[profil: deste_bitince]` (`berabere`)

## 11. Kural ihlalleri

Simülatör aşağıdaki hamleleri reddeder:
- Sırası olmayan oyuncunun hamlesi,
- Çekmeden atma (madde 6.1'deki ilk tur dışında),
- Bir turda iki kez çekme,
- Soldakinin en son atığı dışında bir atığı alma,
- Elde olmayan bir taşı atma,
- Geçerli gruplara ayrılamayan bir eli bitirme olarak bildirme,
- Kural dışı zamanda gösterge gösterme.

## 12. Değişken kurallar özeti

| Profil alanı | Klasik değer | Madde |
|---|---|---|
| `dagitim.baslayan_tas_sayisi` | 15 | 3.1 |
| `dagitim.diger_tas_sayisi` | 14 | 3.1 |
| `gruplar.per_en_az` | 3 | 5.1 |
| `gruplar.per_en_cok` | 4 | 5.1 |
| `gruplar.seri_en_az` | 3 | 5.2 |
| `gruplar.seri_12_13_1_gecerli` | true | 5.2 |
| `hamle.soldaki_tas_alinabilir` | true | 6.2 |
| `hamle.alinan_tas_ayni_tur_atilabilir` | true | 6.4 |
| `hamle.elden_bitis_gecerli` | true | 7.5 |
| `cift.cift_bitis_gecerli` | true | 7.4 |
| `cift.cift_sayisi` | 7 | 7.4 |
| `cift.okey_cift_tamamlayabilir` | true | 7.4 |
| `gosterge.gosterme_gecerli` | true | 8.1 |
| `gosterge.gosterme_zamani` | ilk_tur | 8.2 |
| `puanlama.baslangic_puani` | 20 | 9.1 |
| `puanlama.normal_bitis` | 2 | 9.2 |
| `puanlama.okey_atarak_bitis` | 4 | 9.2 |
| `puanlama.cift_bitis` | 4 | 9.2 |
| `puanlama.okey_atarak_cift_bitis` | 8 | 9.2 |
| `puanlama.gosterge_gosterme` | 1 | 9.3 |
| `puanlama.oyun_sonu_esigi` | 0 | 9.4 |
| `deste_bitince` | berabere | 10.2 |
