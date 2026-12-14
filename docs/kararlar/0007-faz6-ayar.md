# ADR 0007 — Faz 6 motor ayarı, sürüm ligi, regresyon pozisyonları ve açıklanabilirlik

- **Tarih:** 2026-12-14
- **Durum:** Kabul edildi.

## Bağlam

Faz 6 motoru ölçülebilir şekilde güçlendirmeyi ve bozulmasını engellemeyi istiyor. Planın maddeleri:
- tüm ağırlıkları tek vektörde toplayıp CMA-ES ya da Optuna ile ayarlamak,
- sürüm ligi,
- en az 200 elle doğrulanmış regresyon pozisyonu (CI'da),
- isteğe bağlı uzman doğrulaması,
- her kararda en iyi 2 alternatif ve beklenen değer farkı,
- sürüm raporu.

Kabul kriterleri: nihai motor 3×`GreedyBot`'a ve 3×`EngineBotV1`'e karşı anlamlı üstün olmalı;
regresyon pozisyonlarında %100 geçmeli.

Kullanıcı kararları (2026-12-14):
- **Nihai motor:** ayarlı V2. V3'ün (512 dünya) arenaları saatler sürdüğü için kabul arenaları V2
  ile yapılır. V3, ayarlı V2'yi taban alır; arenaları ayrıca koşulur.
- **Pozisyonların doğrulanması:** makineyle. Kullanıcı bir inceleme sayfasında istediği kadarına
  bakar.

Kod:
- Parametre vektörü: `engine/include/okey/engine_spec.hpp`, `engine/src/engine_spec.cpp`
- Açıklanabilirlik: `decision.hpp` (`Alternative`, `Decision::value_kind/value/alternatives`),
  `search.cpp`
- Değerlendirme: `evaluate_actions` (`search.hpp`)
- Ayar: `sim/tune.py`
- Lig: `sim/league.py`
- Pozisyonlar: `sim/positions.py`, `sim/positions_page.html`, `positions/`

## Kararlar

### 1. Parametre vektörü: isimli motor tanımı

Tüm ağırlıklar tek bir isimli tanımda toplanır, örneğin
`enginev2(w1=100,w2=1,w3=1,take=6,wait=30,def=0.5,live=0,late=0)`. Ayar, arena, lig ve pozisyonlar
aynı dili kullanır:
- Eksik anahtar varsayılanını alır.
- Bilinmeyen ya da tekrarlanan anahtar ve geçersiz değer reddedilir.
- `canonical_spec` tanımı tüm anahtarlarıyla yazar.
- Eski iki nokta üst üste biçimleri geçerli kalır.

Yeni bir ağırlık eklendi: `late`. Tehlike terimi oyun sonuna doğru büyür; çarpan
1 + late·(1 − deste / ilk deste). Faz 4'ün bulgusu şuydu: oyun bir hücum yarışı, savunmanın yeri
dar. Bu ağırlık, savunmanın yalnız deste azalınca önem kazanıp kazanmadığını ayarın sınamasına
izin verir. Varsayılan 0, yani Faz 4 davranışı.

Ayar uzayı:

| Anahtar | Anlam | Aralık | Faz 4 varsayılanı |
|---|---|---|---|
| `w2` | ilerleten görünmeyen taş başına | 0 – 4 | 1 |
| `w3` | basit tehlike | 0 – 4 | 1 |
| `take` | aynı eksikte almak için ek ilerleten (tam sayı) | −6 – 14 | 6 |
| `wait` | sağdakinin bitiren taşı olasılığı | 0 – 100 | 30 |
| `def` | savunma eşiği | 0,05 – 1 | 0,5 |
| `late` | tehlikenin oyun sonuna doğru büyümesi | 0 – 4 | 0 |

Ayarlanmayanlar:
- `w1`: 100'de sabit, çünkü atış skoru ölçekten bağımsız.
- `live`: kapalı; Faz 4 kahin ölçümünde bile kazandırmadı.
- Arama parametreleri (K, dünya sayısı, z): Faz 5'te `mcq` ile ayarlandı. Arena tabanlı ayar V3 için
  çok pahalı.

### 2. CMA-ES: kendi uygulamamız, duplicate deal amacı

Optuna ya da `cma` paketi eklenmedi. Altı boyutlu bir uzay için standart (μ/μ_w, λ)-CMA-ES yaklaşık
80 satır. Onaylı `numpy` (ml grubu) yeterli. Yeni bağımlılık eklenmedi.

Ayarın kuruluşu:
- **Arama alanı:** her ağırlık [lo, hi]'den [0, 1]'e ölçeklenir. Başlangıç Faz 4 varsayılanları,
  σ = 0,2. Popülasyon 9, artı her nesilde CMA ortalaması.
- **Amaç:** adayın 3×enginev1'e karşı duplicate deal'de oyun başına puanı. Aday başına 1000
  dağıtım × 4 rotasyon. Puan, kazanma oranından daha az gürültülü; kazanmayı ve bitiş türünü birlikte
  ölçer.
- **Gürültü kontrolü:** bir nesildeki tüm adaylar aynı dağıtımlarda oynar (ortak rastgele sayılar).
  Nesiller arasında dağıtımlar değişir, yani ayar tek bir dağıtım kümesine uymaz.
- **Doğrulama:** adaylar CMA ortalaması ve son üç neslin en iyileri. Her biri yeni 5000 dağıtımda
  varsayılanla eşli karşılaştırılır.
- **Teyit:** seçilen aday başka 5000 dağıtımda bir kez daha ölçülür. Seçim aynı dağıtımlarda
  yapıldığı için iyimser; bu iyimserlik (kazananın laneti) teyitte düşer.

**Sonuç** (20 nesil, 8033 s; `data/tune/v2/summary.json`):

| | w2 | w3 | take | wait | def | late |
|---|---|---|---|---|---|---|
| Faz 4 | 1 | 1 | 6 | 30 | 0,5 | 0 |
| Seçilen | 1,428 | 0,051 | 10 | 0 | 0,673 | 0 |

Ölçümler, varsayılana göre eşli fark (puan/oyun):
- Doğrulama: +0,0118 ± 0,0065.
- Teyit: +0,0106 ± 0,0063, yani yaklaşık 1,7 SE. Kazanma oranı %24,75'ten %25,34'e çıkıyor.

Kazanç küçük ve teyit tek başına %95 düzeyinde anlamlı değil. Yine de tutarlı: dört finalist de varsayılandan iyi çıktı (+0,007 – +0,012), ayrı tohumlu teyit de pozitif. Finalistlerin ortak yönleri:
- Basit tehlike terimi neredeyse kapalı (w3 ≈ 0).
- Sinir ağının bitiren taş terimi (wait) küçük ya da sıfır.
- Savunma eşiği daha yüksek: savunma daha geç devreye giriyor.
- Alma payı daha büyük: soldan daha seyrek alınıyor.
- Oyun sonu çarpanı (`late`) sıfır.

Bu, Faz 4 bulgusunu ("oyun bir hücum yarışı") destekliyor.

Kullanıcı kararı (2026-12-14): ayarlı değerler V2'nin varsayılanı oldu. Faz 4 değerleri ligde `v2-faz4` olarak karşılaştırılır. Ayrıntı: `docs/raporlar/faz6.md`.

### 3. Açıklanabilirlik: değer türü, değer, en iyi 2 alternatif

Her `Decision` şunları taşır:
- `value_kind`:
  - `skor`: v1/v2 sezgisi, −w1·eksik + w2·ilerleten (atışta − tehlike).
  - `ev`: v3 aramasının beklenen puanı.
  - `kural`: bitiş, gösterge, okey ya da bitiren taşı alma, zorunlu hamle.
- `value`: seçilen hamlenin değeri.
- `alternatives`: en iyi iki diğer hamle; değer, fark, SE, eksik ve ilerleten.

Plan "EV farkı" diyor; sezgisel motorlarda beklenen değer yok. Bu yüzden değer türü açıkça
taşınıyor. Uygulamadaki "neden?" ekranı skor farkını "ilerleten/eksik" diliyle, arama farkını puanla
anlatabilir.

Atışta alternatiflerin değeri kesin olmalı. Atış değerlendirmesi, en iyiyi geçemeyecek adayların
ilerleten hesabını budar; bu adayların skoru yalnız üst sınırdır. Açıklama istendiğinde ilk üç
adayın budanmışları kesin hesaplanır. Kesinleşen skor yalnız düşer; en iyi aday değişmez
(`Explain.ChosenDiscardIsTheExactArgmax`).

Çekmede iki seçenek karşılaştırılır:
- alınca en iyi atıştan sonraki el,
- çekince bugünkü el.

Çekme kararı alma payıyla (`take`) verildiği için fark negatif olabilir. Bu bilinçli: alma payı
sezgiyi bilerek tutucu yapıyor.

Açıklama hesabı kararı değiştirmez. Arena botları ek hesaptan kaçınmak için açıklamayı kapatır
(`EngineParams::explain`).

### 4. Regresyon pozisyonları: makine doğrulaması ve iki durum

Pozisyonlar karışık bot dizilimleriyle oynanan oyunlardan alınır. Dizilimler enginev2, enginev1,
greedy ve humanlike'tan rastgele seçilir. Her pozisyon tohum, başlayan koltuk ve hamle listesiyle
saklanır; okunur bir özet de taşır. Test, kural motoru değişirse "kurallar değişti" diye düşer.

Doğrulama iki türlü:
- **Kural kategorileri:** gösterge, bitiş (en çok puan; puan oyun bitirilerek ölçülür), eli bitiren
  taşı alma, okeyi alma, okeyi atmama.
- **Monte Carlo kategorileri** (atış, al/çek): iki ayrı değerlendirme yapılır.
  - Kahin: gerçek rakip elleri.
  - Bilgi kümesi: gözlemden rakip modeli ağırlıklı örneklenen dünyalar.
  - İki değerlendirme de hızlı politika rollout'larıyla yapılır; bu, doğrulamanın varsayımıdır.

**Açıkça kötü hamle:** bir değerlendirmede, o değerlendirmenin en iyisinden farkı
≥ max(4·SE, 0,08 puan) olan hamle.

**Kabul kümesi:** en az bir değerlendirmede açıkça kötü olmayan hamleler.

Kategorilerin kuralı:
- **Al/çek:** kümede tek hamle olmalı. Bu, iki değerlendirmenin de aynı seçeneği açık farkla
  seçmesine denk.
- **Atış:** küme en çok adayların yarısı olmalı ve en az bir taş dışarıda kalmalı. Test "açıkça
  kötü taşı atma" anlamına gelir.

Atış için tek kazanan da denendi. 3692 denemenin 9'u sonuç verdi (%0,24); en iyi birkaç taş
çoğu zaman birbirine çok yakın. Tanı ölçümünde (40 atış anı) kabul kümesi çoğunlukla 6–13 taş
çıktı; bazen hiçbir taş açıkça kötü değildi.

Seçim motordan bağımsız. Motor pozisyonların bir kısmında yanlış oynayabilir. Kabul kriteri ise
regresyonda %100. Bu yüzden her pozisyonun bir durumu var:
- `regresyon`: motor şu an doğru oynuyor; CI'da geçmesi zorunlu.
- `bilinen_hata`: makine doğrulamalı ama motor yanlış oynuyor. CI'da beklenen hata (xfail) olarak
  koşar. Düzelirse XPASS görünür ve `ayir` ile regresyona alınır.

Regresyon kümesi böylece "motorun bugün doğru yaptığı ve bozulmaması gereken" kararlardır. Bilinen
hatalar da motorun zayıf yerlerinin ölçüsü olur.

**Elle doğrulama:** `positions/inceleme.html`, her pozisyonu taşlarla gösterir. Kullanıcı "katılıyorum
/ katılmıyorum" ve not ile işaretler, sonuçları JSON olarak dışa aktarır. Plandaki "uzman doğrulaması
(opsiyonel)" maddesi bu sayfayla yapılabilir.

### 5. Sürüm ligi ve sürüm raporu

`sim/league.py` her sürümü her rakip tipinin üç kopyasına karşı duplicate deal ile oynatır.
- Sürümler: random, greedy, humanlike, fast, v1, Faz 4 v2, ayarlı v2.
- Rakip tipleri: random, greedy, humanlike, v1.
- Her hücrede kazanma oranı ve oyun başına puan, dağıtım bazında %95 güven aralığıyla raporlanır.
- Karar süresi `time_decisions` ile ölçülür: rakipler v1, tek iş parçacığı.

V3 ligde yok: tek hücresi bile saatler sürüyor. V3'ün kabul arenası (V3 – 3×V2) Faz 5 raporundaki
komutla ayrıca koşulur.

## Sonuçlar

- `enginev2` tanımının anlamı değişti; artık ayarlı değerler. Faz 4 değerleri ligde
  `v2-faz4` olarak açıkça yazılı.
- V3'ün tabanı da ayarlı V2 oldu. Faz 5 `mcq` ölçümleri Faz 4 değerleriyle yapılmıştı.
- Atış adaylarının sırası, açıklama açıkken ilk üçte kesinleşiyor. V3'ün aday listesi (ilk K atış)
  Faz 5'tekinden bu nedenle çok az farklı olabilir.
- CI'daki Python işi pozisyon testlerini de koşar: 200'den fazla pozisyon, yeniden kurma ve v2
  kararı, birkaç saniye.
