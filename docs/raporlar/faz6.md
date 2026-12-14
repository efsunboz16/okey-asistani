# Faz 6 raporu — Motor ayarı, kıyaslama ve regresyon

- **Tarih:** 2026-12-14
- **Motor sürümü:** 0.0.1
- **Makine:** Windows 11, 20 mantıksal çekirdek, MSVC Release
- **Kararlar:** [ADR 0007](../kararlar/0007-faz6-ayar.md)
- **Nihai motor:** ayarlı `enginev2`
  (`enginev2(w1=100,w2=1.42783,w3=0.0505991,take=10,wait=0,def=0.673403,live=0,late=0)`)

## Kabul kriterleri

| Kriter | Hedef | Sonuç | Durum |
|---|---|---|---|
| Nihai motor – 3×`GreedyBot` | anlamlı üstünlük | 10.000 dağıtım × 4 rotasyon: kazanma **%51,49** (%95 GA %51,03 – %51,95), oyun başına −1,337 puan; greedy −2,079 | ✅ |
| Nihai motor – 3×`EngineBotV1` | anlamlı üstünlük | 10.000 dağıtım × 4 rotasyon: kazanma **%25,45** (%95 GA %25,18 – %25,72), oyun başına −1,909 puan; V1 −1,923 | ✅ dar farkla |
| Regresyon pozisyonları | ≥ 200, %100 | **244** regresyon pozisyonu, hepsi geçiyor. Ek olarak 7 bilinen hata (xfail) | ✅ |

"Anlamlı" şu demek: %95 güven aralığının alt sınırı eşit güçteki %25'in üstünde. GA'lar dağıtım
bazında kümelenmiş.

V1'e karşı üstünlük dar: V1'in kendine karşı oranının yaklaşık 0,5 puan üstünde. Alt sınır %25'i
yalnız 0,18 puan aşıyor.

Faz 4'te ayarsız V2 aynı kriteri geçememişti. 3×V1'e karşı %24,74 almıştı (%95 GA 24,28 – 25,20;
[faz4.md](faz4.md)). Bu fazın ligindeki `v2-faz4` hücresi de aynı sonucu veriyor: %24,73. Kriteri
geçiren değişiklik bu fazın ayarı.

Rapor dosyaları:
- 3×Greedy: [faz6-kabul-greedy.md](faz6-kabul-greedy.md)
- 3×V1: [faz6-kabul-v1.md](faz6-kabul-v1.md)

## Ayar (CMA-ES)

Kendi CMA-ES uygulamamız kullanıldı (`sim/tune.py`, numpy). Kuruluş:
- 6 ağırlık, birim küpte.
- Popülasyon 9 aday, artı her nesilde CMA ortalaması.
- 20 nesil, toplam 8033 s.
- Amaç: 3×enginev1'e karşı duplicate deal'de oyun başına puan. Aday başına 1000 dağıtım × 4
  rotasyon.
- Bir nesildeki tüm adaylar aynı dağıtımlarda oynar. Nesiller arasında dağıtımlar değişir.

| | w2 | w3 | take | wait | def | late |
|---|---|---|---|---|---|---|
| Faz 4 varsayılanı | 1 | 1 | 6 | 30 | 0,5 | 0 |
| Seçilen | 1,428 | 0,051 | 10 | 0 | 0,673 | 0 |

**Doğrulama:** son üç neslin en iyileri ve CMA ortalaması, yeni 5000 dağıtımda varsayılanla eşli
olarak karşılaştırıldı.

| Aday | Fark (puan/oyun) |
|---|---|
| w2=1,18, w3=0, take=8, wait=0,8, def=0,67 | +0,0073 ± 0,0044 |
| w2=1,60, w3=0, take=10, wait=18,6, def=0,68 | +0,0117 ± 0,0051 |
| **w2=1,43, w3=0,05, take=10, wait=0, def=0,67** | **+0,0118 ± 0,0065** |
| w2=1,43, w3=0,13, take=10, wait=4,5, def=0,68 | +0,0098 ± 0,0045 |

**Teyit:** seçilen aday başka 5000 dağıtımda yeniden ölçüldü.
- Fark: +0,0106 ± 0,0063 puan/oyun (≈1,7 SE).
- Kazanma oranı: %24,75'ten %25,34'e.

Kazanç küçük; teyit tek başına %95 düzeyinde anlamlı değil. Yine de tutarlı: dört finalist de
pozitif, ayrı tohumlu teyit de pozitif. Kullanıcı kararıyla ayarlı değerler V2'nin varsayılanı
oldu.

Finalistlerin ortak yönü:
- Basit tehlike terimi neredeyse kapalı.
- Sinir ağının bitiren taş terimi küçük ya da sıfır.
- Savunma daha geç devreye giriyor (def 0,5'ten ≈0,67'ye).
- Soldan daha seyrek alınıyor (take 6'dan 10'a).
- Oyun sonu tehlike çarpanı (`late`) sıfır.

Bu, Faz 4 bulgusunu ("oyun bir hücum yarışı, savunmanın yeri dar") destekliyor.

**Duyarsızlık:** iki yakın aday 5899 kararın yalnız 17'sinde farklı oynadı. Bu yüzden ayar yüzeyi
düz ve gürültülü. Büyük kazanç ağırlıklardan değil, yeni bilgiden (Faz 5 araması) gelecek.

## Sürüm ligi

Kuruluş:
- Her hücre 2000 dağıtım × 4 rotasyon ve aynı tohum (60).
- Sürüm 1 koltukta, rakip tipinin 3 kopyasına karşı oynar.
- Tam tablo: [surum-ligi.md](surum-ligi.md).

Kazanma oranı (%95 GA; eşit güçte %25):

| Sürüm | 3×random | 3×greedy | 3×humanlike | 3×v1 |
|---|---|---|---|---|
| random | %0,16 | %0,11 | %0,18 | %0,06 |
| greedy | %64,46 | %22,84 | %30,19 | %7,96 |
| humanlike | %50,75 | %15,93 | %21,39 | %5,01 |
| fast (Faz 5 rollout) | %85,70 | %41,93 | %52,19 | %20,41 |
| v1 | %92,53 | %52,19 | %62,52 | %24,91 |
| v2-faz4 | %92,10 | %51,19 | %62,41 | %24,73 (23,99 – 25,46) |
| **v2 (ayarlı, nihai)** | %92,41 | %52,38 | %62,54 | %25,31 (24,74 – 25,89) |

Oyun başına puan:

| Sürüm | 3×greedy | 3×humanlike | 3×v1 |
|---|---|---|---|
| v1 | −1,313 | −1,063 | −1,923 |
| v2-faz4 | −1,322 | −1,059 | −1,921 |
| v2 (ayarlı) | −1,310 | −1,064 | −1,910 |

Gözlemler:
- **İki kopukluk var:**
  - Kural tabanlı botlar (greedy, humanlike) ile motorlar arasında. V1, 3×greedy'ye karşı %52
    kazanıyor; greedy ise 3×V1'e karşı %8.
  - Hızlı rollout politikası (`fast`) ile motorlar arasında.
- **V1, v2-faz4 ve ayarlı v2 arasındaki farklar** 2000 dağıtımlık bir hücrenin gürültüsü içinde
  kalıyor.
  - Ayarlı v2 her V1 karşılaşmasında en iyi puanı alıyor: −1,910, karşısında −1,921 ve −1,923.
  - Bu farkı ayırt eden ölçüm, eşli ayar doğrulaması ve 10.000 dağıtımlık kabul arenası.
- **Kural tabanlı rakiplere karşı** üç motor aynı düzeyde. Rakip modeli ve ayar, güçlü rakibe
  karşı küçük bir fark yaratıyor; zayıf rakibe karşı fark görünmüyor.

### Karar süresi

`time_decisions`: rakipler V1, 50 oyun, tek iş parçacığı, masaüstü.

| Sürüm | ort | p99 |
|---|---|---|
| v1 | 0,84 ms | 5,85 ms |
| v2-faz4 | 1,13 ms | 7,19 ms |
| v2 (ayarlı) | 1,05 ms | 4,75 ms |

V3'ün (512 dünya) süreleri Faz 5 raporunda:
- 1 iş parçacığı: ort 754 ms, p99 1314 ms.
- 4 iş parçacığı: ort 205 ms, p99 358 ms.

## Regresyon pozisyonları

- Toplam 251 pozisyon.
- Hepsi oyunlardan alındı ve makineyle doğrulandı.
- CI'da `sim/tests/test_positions.py` ile koşuyor (birkaç saniye).
- Biçim ve yöntem: [positions/README.md](../../positions/README.md).

| Kategori | Doğrulama | Regresyon | Bilinen hata |
|---|---|---|---|
| `gosterge` | kural | 35 | 0 |
| `bitir` | kural (en çok puanlı bitiş) | 50 | 0 |
| `al_bitiriyor` | kural | 35 | 0 |
| `okey_atma` | kural | 30 | 0 |
| `mc_atis` | kahin + bilgi kümesi, kabul kümesi | 34 | 5 |
| `mc_cekme` | kahin + bilgi kümesi, tek kazanan | 60 | 2 |
| **Toplam** | | **244** | **7** |

`okey_al` kategorisinde pozisyon yok, çünkü botlar okeyi hiç atmıyor. Bu kategori doğal oyunda
çıkmıyor.

### Atış pozisyonları neden kabul kümesiyle

İlk üretimde atış için tek kazanan arandı:
- Hem kahin hem bilgi kümesi değerlendirmesi aynı taşı ≥ max(4·SE, 0,08 puan) farkla seçmeliydi.
- 3692 denemenin yalnız 9'u bu koşulu sağladı (%0,24). En iyi birkaç taş çoğu zaman birbirine çok
  yakın.
- 40 atış anında yapılan tanı ölçümü: kabul kümesi çoğunlukla 6–13 taş çıktı. 9 anda hiçbir taş
  açıkça kötü değildi.

Bu yüzden atışta "kabul kümesi" kullanılıyor:
- Kümeye, iki değerlendirmenin en az birinde açıkça kötü olmayan taşlar girer.
- Pozisyon şu koşullarda alınır: en az bir taş dışarıda kalmalı, küme en çok adayların yarısı
  olmalı.
- Test böylece "motor açıkça kötü bir taş atmasın" biçiminde.

Bu yöntemle ilk denemede pozisyon bulma oranı ≈%23 oldu (132 denemede 30). 39 atış pozisyonunda
kabul kümesi boyutları (ortalama aday sayısı 15):

| Kabul kümesi boyutu | 1 | 2 | 3 | 4 | 5 | 6 | 7 |
|---|---|---|---|---|---|---|---|
| Pozisyon sayısı | 10 | 5 | 4 | 6 | 6 | 1 | 7 |

### Bilinen hatalar

Motorun bugün yanlış oynadığı makine doğrulamalı pozisyonlar:
- `mc_atis`: 001, 002, 005, 012, 022.
- `mc_cekme`: 044, 055. İkisinde de motor çekiyor; iki değerlendirme de almayı açık farkla
  seçiyor.

Bunlar xfail olarak koşuyor. Motor düzelirse XPASS görünür; `python -m sim.positions ayir` ile
regresyona alınırlar.

### Elle inceleme

`uv run python -m sim.positions sayfa --out positions/inceleme.html` şu sayfayı üretir:
- Her pozisyon taşlarla gösterilir: el, atıklar, gösterge, kabul edilen hamleler ve MC değer
  tabloları.
- Kullanıcı her birini "katılıyorum / katılmıyorum" ve not ile işaretleyebilir.
- Sonuçlar `inceleme-sonuclari.json` olarak dışa aktarılır.

Plandaki "uzman doğrulaması (opsiyonel)" maddesi bu sayfayla yapılır. İnceleme kullanıcıda; bu
rapor yazılırken sonuç yok.

## Açıklanabilirlik

Her karar şu alanları taşır (`oe.decide`):
- değer türü: `skor`, `ev` ya da `kural`,
- seçilen hamlenin değeri,
- en iyi 2 alternatif: değer, fark, SE, eksik ve ilerleten.

Örnek `mc_atis-003`. Kabul kümesinde tek taş var: sarı 5.

| Motor | Seçim | Değer | 2. alternatif (fark) | 3. alternatif (fark) |
|---|---|---|---|---|
| v2 (`skor`) | at sarı 5 | −78,63 | at mavi 9 (4,23; eksik 1, ilerleten 12) | at sarı 8 (14,23; eksik 1, ilerleten 5) |
| v3, 256 dünya (`ev`) | at sarı 5 | +1,547 puan | at mavi 9 (0,164 ± 0,088) | at sarı 8 (0,922 ± 0,131) |

- V2'nin `skor` değeri sezgisel puandır: −w1·eksik + w2·ilerleten − tehlike. Uygulamada "aynı
  eksikte 3 daha fazla ilerleten taş" diye anlatılabilir.
- V3'ün `ev` değeri aramanın beklenen oyun puanıdır.

Kesinlik garantileri:
- Atışta alternatiflerin değeri kesin hesaplanır (`Explain.DiscardAlternativesAreExactAndSorted`).
- Açıklama kararı değiştirmez (`Explain.ChosenDiscardIsTheExactArgmax`).

## Kontroller

- C++: 175/175 test (`ctest`).
- Python: 315 test geçti, 7 xfail (bilinen hatalar). `uv run --group ml pytest`.
- ruff check ve ruff format temiz.
- CI'da `numpy` olmadığından `test_tune.py` atlanır. Pozisyon testleri CI'da koşar.

## Kalanlar ve notlar

- **V3 arenaları hâlâ ertelendi.**
  - V3'ün tabanı artık ayarlı V2.
  - Faz 5'in `mcq` ölçümleri Faz 4 değerleriyle yapılmıştı. V3 – 3×V2 arenası ayarlı tabanla
    koşulmalı. Komut [faz5.md](faz5.md)'de.
- **Ayar yalnız 3×V1'e karşı yapıldı.**
  - Kural tabanlı rakiplere karşı fark görünmüyor (lig).
  - Gerçek rakip dağılımı bilinmeden başka rakiplere göre ayar yapmak erken.
- **`late` ağırlığı** ayarda sıfıra gitti. Tehlikenin oyun sonunda büyümesi bu rakip ortamında
  kazandırmıyor. Kod yerinde ve varsayılanı 0.
