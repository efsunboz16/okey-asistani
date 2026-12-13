# ADR 0003 — Faz 2 el çözücü kararları

- **Tarih:** 2026-12-13
- **Durum:** Kabul edildi

## Bağlam

Faz 2, herhangi bir 14/15 taşlık eli hatasız çözen bir katman istiyor:
- eksik sayısı (bitirmeye uzaklık),
- ilerleten taşlar,
- ıstaka dizilimi.

Kabul kriterleri:
- referans çözücüyle %100 uyum,
- 15 taşlık elde p99 < 0,2 ms masaüstünde, < 1 ms telefonda.

Kod: `engine/include/okey/hand_solver.hpp`, `engine/src/hand_solver.cpp`.

## Kararlar

### 1. Eksik sayısının tanımı

```
d(El) = 14 - max |El ∩ W|
```

W fiziksel olarak mümkün, bitmiş bir 14'lük eldir:
- her taş tipinden en çok 2 kopya,
- en çok 2 okey,
- sahte okey okeyin değerinde sayılır.

W iki yoldan biriyle bitmiş sayılır:
- **normal yol:** geçerli per/serilere ayrılır,
- **çift yolu:** `cift_sayisi` çiftten oluşur.

d, iki yolun en küçüğüdür. Anlamı, bitmiş ele ulaşmak için gereken en az taş değişimi
(bir taş al + bir taş at) sayısıdır:
- **14'lük elde:** d = 0 elin hazır olduğu, d = 1 tek taşla biteceği anlamına gelir.
- **15'lik elde:** d = 0 bitiren bir atış olduğu anlamına gelir. Bu, `finish_options`'un boş
  olmamasıyla birebir aynıdır ve testle kilitlidir. 15'lik elin d'si, en iyi atıştan sonraki
  14'lük elin d'sine eşittir.

Görünmeyen taşlar (başkalarının elindekiler, atıklar) burada hesaba katılmaz. Bu Faz 3'ün işidir.
Çözücü "fiziksel olarak var olabilecek" taşlara bakar.

### 2. Normal yol: yapı sınıfları üzerinde dal-sınır araması

Arama, kalan en küçük değerli taştan başlar. Taş ya atılır ya da bir grubun en küçük tutulan
taşı olur. Bu biçimiyle win.cpp'deki bitiş aramasının akrabasıdır.

Doğruluğu üç gözleme dayanır:

- **Kopyalar özdeştir.** Bir taş atılacaksa tüm kopyaları birlikte atılır.
- **Değiş-tokuş savı.** Bir serinin tutulan uçları arasında elde bulunan taşlar hep tutulur.
  O taşın kopyası başka bir grupta olsa bile, iki grup yer değiştirebilir. Değer çoklukları ve
  slot sayısı değişmez, tutulan taş sayısı ise azalmaz.
- **Biçim ertelemesi.** Gruplar "yapı sınıfı" olarak seçilir: tutulan taşlar ve en kısa slot
  sayısı. Eksik slotların somut değerleri (perde hangi renk, seride hangi yan) sonuca yalnızca
  kopya sınırı ve dolgu üzerinden etki eder. Bu yüzden bu değerler yalnızca iyileştiren bir
  yaprakta, küçük bir kısıt aramasıyla seçilir. Tek taşlık grubun altı biçimi tek dala iner.

Yaprakta iki kısıt denetlenir:

- **Kopya aşımı.** Bir değerin (tutulan + eksik slot) çokluğu 2'yi aşarsa aşan slot okeyle
  doldurulmalıdır. W'de en çok 2 okey olduğundan toplam aşım ≤ 2 olmalıdır.
- **Dolgu.** 14'e kalan r slot şöyle doldurulur:
  - r ≥ en kısa seri boyu ise kullanılmamış değerlerle yeni dolgu gruplarıyla. Böyle bir yer her
    zaman bulunur: en çok 11 slot kullanılmışken boş bir 3'lü pencere vardır.
  - r ∈ {1, 2} ise mevcut gruplar uzatılarak (perde eksik renk, seride iki yan).

Sınır her taş için kökte bir kez hesaplanır: taşı içerebilecek herhangi bir per/seri penceresinde
en düşük "slot / eldeki taş" oranı. Taş çıktıkça bu oranlar yalnızca artar, bu yüzden sınır tüm
alt dallarda geçerlidir. Kalan taşlar bu oranlarla kalan slotlara kesirli sırt çantası gibi
yerleştirilir; sonuç tutulabilecek taş sayısına bir üst sınırdır.

İlk sürüm biçimleri dallarda açıyordu ve sınırı zayıftı: p99 8,5 ms idi. Sınıf ertelemesi ve oran
sınırı aynı sonucu yaklaşık 100 kat hızlı veriyor. Plandaki "memo" bu yüzden gerekmedi.

### 3. Çift yolu kapalı formülle

Hedef, tam çiftler, sonra tekler (eşi eksik ya da okeyle) ve sonra dolgu çiftleriyle kurulur.
- `okey_cift_tamamlayabilir = false` ise okey yalnızca okeyle çift olur. Okeyli ve okeysiz iki
  seçenekten iyisi alınır.
- `cift_sayisi * 2 != 14` ya da `cift_bitis_gecerli = false` ise çift yolu kapalıdır
  (`kNoPairsPath`).
- Normal ve çift yolu eşitse normal yol seçilir. İki değer de çıktıda verilir; Faz 3 puan
  farkını (çift bitiş 4, normal 2) kendisi tartar.

### 4. Çıktı: sertifikalı çözüm

`solve_hand` yalnızca sayı döndürmez, hedef eli de döndürür. `HandSolution` şunları içerir:
- gruplar ve slotları:
  - her slotun değeri,
  - slotu dolduran eldeki fiziksel taş (yoksa eksik),
  - `joker_only` işareti (değerin iki kopyası da W'de kullanıldığı için yalnızca okeyle dolar);
- elde artan taşlar.

Eldeki okeyler önce aşım slotlarına, sonra en az eksiği olan gruplara konur.

`rack_layout` ıstakayı soldan sağa şöyle dizer:
1. tamamlanmış gruplar,
2. eksik gruplar,
3. en sağda artan taşlar.

Eldeki taşı içermeyen dolgu grupları ıstakada görünmez.

### 5. İlerleten taşlar kesin tanımla

`improving_tiles` her fiziksel taş tipi için `d(El + taş) < d(El)` koşulunu denetler (en çok 53
çözüm). Elde iki kopyası olan tip atlanır. Yalnız bir taş bile ilerletebilir: W'de dolgu grubu
varsa yalnız taş o grubun eksik slotuna oturur. Bu yüzden komşuluk sezgisiyle eleme yapılmadı.
Maliyet yaklaşık 0,5 ms; Faz 3'te gerekirse artımlı hale getirilir.

### 6. Doğrulama: birbirinden bağımsız üç kontrol

1. **Sertifika.** Her çözümün hedef eli bağımsız olarak denetlenir:
   - fiziksel W kurulur (her tip ≤ 2),
   - tüm W `can_form_groups` / `can_form_pairs` ile geçerli olmalıdır,
   - her grup tek başına geçerli olmalıdır,
   - tutulan taşlar + artanlar eli vermelidir,
   - tutulan taş sayısı 14 − d olmalıdır.

   Bu, d'nin ulaşılabilir olduğunu kanıtlar (üst sınır).
2. **Alt küme referansı (tüm d için kesin).** Elin 14 − d + 1 taşlık hiçbir alt kümesi bitmiş
   bir ele tamamlanamamalıdır. Bu, d'nin alt sınır olduğunu kanıtlar; tamamlanabilirlik monoton
   olduğu için yeterlidir.
   - Tamamlanabilirlik, win.cpp aramasının bir benzeriyle denetlenir: eksik slotlar her konuma
     konabilen joker gibidir, kopya aşımı sayılır.
   - Bu referansta değiş-tokuş savı, oran sınırı ya da biçim ertelemesi yoktur.
   - Mutasyon testi: düzeltilen sınır hatası geri konunca yalnızca bu referans hatayı yakaladı.
3. **BFS referansı (d ≤ 2).** Planın önerdiği "hedef ellere uzaklık" araması. Her adımda bir taş
   alınır ve bir taş atılır; son adım `finish_options` ile denetlenir.

Ek özellik testleri:
- tek değişim eksik sayısını en çok 1 değiştirir;
- 15'lik elin d'si en iyi atıştan sonraki d'ye eşittir;
- d = 1 ellerde `improving_tiles`, `finish_options` ile aynı sonucu verir.

Kurallar dört profilde sınanır: klasik, 12-13-1 kapalı, çift kapalı, okey çift tamamlamaz.

Uzun koşular için `OKEY_SOLVER_SCALE=N` testleri N katına çıkarır. Alt küme referansı
iş parçacıklarına bölünür.

### 7. Python bağlaması

Fonksiyonlar:
- `solve_hand(hand, okey, rules=None)`: sözlük döndürür (gruplar, slotlar, artanlar, ıstaka).
- `deficiency`,
- `deficiencies` (toplu; GIL bırakılır),
- `improving_tiles`.

Geçersiz el (`std::invalid_argument`) Python'da `ValueError` olur. Örnekler:
- 14/15 olmayan taş sayısı,
- bir tipten 2'den fazla kopya,
- geçersiz okey.

## Sonuçlar

Ölçülen değerler için bkz. [docs/raporlar/faz2.md](../raporlar/faz2.md).
