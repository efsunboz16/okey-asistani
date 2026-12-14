# ADR 0005 — Faz 4 rakip modeli ve Engine v2

- **Tarih:** 2026-12-14
- **Durum:** Kabul edildi. "V2 > V1" kriteri karşılanmadı; gerekçesi ve kanıtı aşağıda.

## Bağlam

Faz 4, rakiplerin ellerini olasılıksal olarak tahmin etmeyi ve bunu karara katmayı istiyor:
- **4A:** parçacık filtresi. Davranış olabilirliği açgözlü/v1 politikasından gelir.
- **4B:** öğrenilmiş model (sinir ağı). Uniform tabanla ve 4A ile karşılaştırılır.
- **4C:** tehlike terimi ve savunma modu rakip modelinden beslenir; `EngineBotV2`.

Kabul kriterleri:
1. Rakip modeli uniform tahmine göre log-loss'ta anlamlı iyileşme sağlamalı.
2. `EngineBotV2` > `EngineBotV1` (duplicate deal, anlamlı fark).
3. Rakip modeli güncellemesi olay başına p99 < 20 ms (telefonda).

Kod:
- 4A: `engine/include/okey/opponent_model.hpp`, `engine/src/opponent_model.cpp`
- 4B:
  - özellikler ve veri: `opponent_features.hpp/.cpp`, `sim/datagen.py`
  - eğitim: `sim/ml/train_opponent.py`
  - C++ çıkarımı: `opponent_net.hpp/.cpp`, üretilmiş `opponent_net_weights.cpp`
- 4C: `decision.hpp/.cpp` (`decide_v2`, `EngineBotV2`)
- Analiz: `okey_bench N opponent`, `okey_bench N oracle MOD`

## Kararlar

### 1. Parçacık filtresi: tam kısıtlı parçacıklar, onarım, yumuşatılmış olabilirlik

Her parçacık, görünmeyen taşların üç rakibin eline ve desteye eksiksiz bir dağılımıdır. Taş
sayıları ve kesin bilinen taşlar her parçacıkta tam sağlanır.

Olay işleme:
- Desteden çekişte, parçacığın destesinden rastgele bir taş rakibin eline geçer.
- Gözlenen bir taş (atık, alınan taş) parçacıkta yanlış yerdeyse, hedef yerdeki rastgele bir gizli
  taşla takas edilir ("onarım").

Onarım yaklaşıktır: hiç davranış bilgisi yokken bile çıktıyı düzgün tabandan biraz saptırır.
- Ağırlıkla düzeltme denendi: kütle düzeltmesi ve sayım olabilirliği. Log-loss kötüleşti (0,948 →
  1,024).
- Reddetme örneklemesi parçacıkları çökertti.
- Bu yüzden düz onarım kaldı. Test, bu sapmanın log-loss'ta zararsız olduğunu denetliyor
  (`WithoutBehaviorIsAsGoodAsUniform`, oran 1 ± 0,03).

Davranış olabilirliği açgözlü politikadan gelir:
- **Atış:** `yakınlık(x)` üzerinden softmax, sıcaklık 2, %10 gürültü.
- **Alma/çekme:** `greedy_should_take` ± %15 hata.
- **Göstergeyi göstermeme:** olasılık 0,1.

Ham olabilirlik parçacıkları birkaç olayda çökertiyordu: log-loss uniform'un 1,6 katıydı. Üs 0,25
ile yumuşatıldı. Etkin örneklem N/2'nin altına inince sistematik yeniden örnekleme yapılır.

Gecikme önlemleri:
- **Bitirebilecekken bitirmeme terimi kapalı (`missed_finish = 1`).** Bu terim log-loss'a katkı
  vermiyordu ama tek pahalı adımdı.
- **`has_deficiency_below`:** tek sayılı parçacık ellerinde `finish_options` yerine kullanılıyor.
  15 taşta ortalama 3,8 µs (önceden 25 µs).
- **Önbellek:** olay başına, ele göre anahtarlanmış (FNV) olabilirlik önbelleği.
- **`tile_affinity`:** komşu sayımına dayalı olarak yeniden yazıldı. Değeri aynı; bunu bir tanım
  testi denetliyor.

### 2. Sinir ağı: 490 özellik, MLP, gömülü ağırlıklar

Ağ, gözlemci–rakip çifti başına 490 adet uint8 özellik alır:
- 9 blok × 53 taş tipi:
  - görünmeyen
  - elim
  - rakipte kesin bilinen
  - rakibin atıkları
  - son 3 atığı
  - ilk 3 atığı
  - aldıkları
  - alabilecekken almadıkları
  - okey
- 13 sayısal alan:
  - göreli konum
  - tur
  - el ve deste sayısı
  - atma/alma/çekme sayıları
  - gösterge
  - başlayan koltuk
  - sıra kimde
  - bilinen taş sayısı

Veri üretimi C++'ta, karışık bot havuzuyla yapılır (`sim/datagen.py`):
- greedy, humanlike çeşitleri, enginev1 çeşitleri, random.
- 200.000 eğitim oyunu (1,92 M kayıt), 20.000 doğrulama, 20.000 test; tohumlar ayrı.

Model `490 → 128 → 128 → 113`, ReLU. Çıktılar:
- **53 tutma:** "elde en az bir kopya", sigmoid. Kayıp yalnız kesin olmayan tiplerde.
- **7 eksik sınıfı:** 0..5 ve 6+, softmax.
- **53 bitiren:** "14'lük el bu tipteki taşla bitebilir", sigmoid. Kayıp yalnız 14'lük ellerde.

Eğitim:
- Kayıp = tutma BCE + 0,2·eksik CE + 1,0·bitiren BCE.
- AdamW, OneCycle, 20 dönem, RTX 5050 GPU'da dönem başına ~3,5 sn.
- PyTorch yalnız isteğe bağlı `ml` bağımlılık grubunda.

Ağırlıklar float32 bit desenleri olarak C++ kaynağına gömülür (`opponent_net_weights.cpp`, ~1,2 MB):
- Çalışma zamanı kütüphanesi gerekmez; telefonda da aynı kod çalışır.
- Dosyada PyTorch çıktısıyla dört altın örnek var. `OpponentNet.MatchesTrainingFramework`, C++
  çıkarımının 1e-4 içinde aynı olduğunu denetliyor.
- TFLite'a aktarım planda vardı. Bu boyutta gereksiz olduğu için yapılmadı; gerekirse Faz 9'da.

### 3. 4A ile 4B karşılaştırması: karar sinir ağının

Ölçüm `okey_bench 200 opponent opp=<bot>` ile yapıldı: gözlemcinin her çekme anında rakip ellerine
göre log-loss, uniform'a oranla (küçük daha iyi).

| Rakipler | Parçacık filtresi (512) | Sinir ağı |
|---|---|---|
| greedy | 0,931 | **0,824** |
| humanlike | 0,945 | **0,862** |
| enginev1 | 1,002 | **0,960** |
| random | 1,020 | 1,074 |

Sinir ağı:
- Her gerçekçi rakipte daha iyi; v1'e karşı da bilgi çıkarabiliyor.
- Üç rakip için özellik çıkarımı dahil ~0,25 ms sürüyor.
- Rastgele rakipte uniform'dan kötü. Rastgele bot eğitim havuzunun küçük bir parçası; gerçek
  oyuncu davranışı değil.

Parçacık filtresi kütüphanede kalıyor: davranış olabilirliği kurala göre ayarlanabildiği için Faz 5
araması için bir seçenek. Ama `EngineBotV2` sinir ağını kullanıyor.

### 4. Kahin üst sınırı: rakip bilgisinin karara değeri küçük

Arenada ilk V2 denendi. Tehlike tanımı:

    Σ_u bağ(x, u) · P[sağdaki][u] · (1 + 2·P(eksik ≤ 1))

Ek olarak savunma modu ve "canlı" ilerleten sayımı vardı. Bu V2, V1'i geçmedi; değişkenleri V1'den
kötüydü. Neden böyle olduğunu ayırmak için tam bilgili kahinler ölçüldü
(`okey_bench 8000 oracle MOD`). Koltuk 0 v1 gibi oynuyor, 3×enginev1'e karşı, aynı dağıtımlar:

| Mod | Kazanma | Sağdakini bitiren atık / oyun | Değişen atış / oyun |
|---|---|---|---|
| 0: düz v1 | %24,27 | 0,111 | – |
| 1: sağdakini bitirecek taşı atma (aynı eksikte) | **%25,46** | 0,015 | 0,19 |
| 2: bitirecek taşı hiç atma | %25,47 | 0,000 | 0,22 |
| 3: sağdakinin eksiğini azaltacak taşı atma | %20,95 | 0,024 | 2,91 |
| 4: ilerletenleri gerçek deste içeriğiyle say | %23,86 | 0,120 | 1,21 |

Sonuçlar:
- Rakiplerin ellerini **tam bilmek** bile v1'e en fazla ~1,2 puan kazandırıyor.
- Kazancın tamamı tek bir şeyden geliyor: sağdakini **bitirecek** taşı atmamak.
- Sağdakini ilerletmekten kaçınmak, hücumu bozduğu için çok zararlı.
- Kusursuz canlı sayım işe yaramıyor.
- Oyunlar kısa: oyuncu başına ~7 atış. Oyun hücum yarışı; savunmanın yeri dar.

### 5. Engine v2: tehlike = P(sağdaki bu taşla biter)

Kahin sonucuna göre tehlike doğrudan öğrenilen "bitiren" çıktısına bağlandı:

    tehlike(x) = w_danger · basit_tehlike(x) + wait_weight · P_bitiren[sağ](x)
    P_bitiren[sağ](x) > defense_threshold ise x atılmaz (ceza 1000; eksik ağırlığı 100)

Savunma kuralı, planın "bitirmeye yakın rakibe yarayacak taşları hiç atma" maddesidir. Yalnız tüm
adaylar eşiği aşarsa en az tehlikelisi atılır; bunu `DefenseNeverDiscardsLikelyFinishingTile` testi
denetliyor. Gerekçe anahtarı `at_savunma`.

`live_ukeire` seçenek olarak kaldı ama varsayılanda kapalı: kahinde bile kazandırmıyor.

Varsayılanlar: `w_danger 1`, `wait_weight 30`, `defense_threshold 0,5`, `live_ukeire false`.
- Tanım: `enginev2:w_danger:wait_weight:defense_threshold:live`.
- `enginev2:1:0:2:0` tam olarak v1'dir; `WithoutModelTermsEqualsV1` testi denetliyor.

### 6. "V2 > V1" neden karşılanmadı

Bitiren çıktısının kalitesi (test kümesi, sağdaki rakip, gözlemcinin elindeki tipler):
- AUC 0,844. Taban oran %1,2.
- Eşik 0,1'de: işaretlenen adayların %18'i gerçekten bitiriyor; bitirenlerin %21'i yakalanıyor.
- Eşik 0,3'te: isabet %38, yakalama %5.

Kahinin +1,2 puanlık tavanının ancak küçük bir kesri erişilebilir. Yanlış alarmlar da hücumdan
götürüyor. Ölçülen tüm V2 değişkenleri %24,4–24,9 aralığında kaldı (3×v1'e karşı, eşit güçte
beklenen %25). Güven aralıklarının hepsi %25'i içeriyor. Ayrıntılar: `docs/raporlar/faz4.md`.

Karar: Faz 4 bu durumla kapatıldı (kullanıcı onayı, 2026-12-14). Rakip modelinin asıl kullanım yeri
Faz 5:
- ISMCTS gizli elleri belirlenimleştirirken (determinization) uniform yerine bu modelden
  örnekleyecek.
- Orada tek adımlık tehlike sezgisinden daha fazla bilgi kullanılabilir: rakiplerin olası
  bitişleri, deste sırası.

## Sonuçlar

- **Kütüphanede iki rakip modeli var:**
  - `OpponentModel`: parçacık filtresi, ayarlanabilir davranış modeli.
  - `predict_opponent`: sinir ağı; tutma, eksik dağılımı ve bitiren taş tahmini.
- **Yeniden eğitim:** `uv run --group ml python -m sim.ml.train_opponent` ağırlık dosyasını yeniden
  üretir. Kayıt düzeni ya da özellikler değişirse ağırlık dosyası da yeniden üretilmeli; C++ yanlış
  boyutta ağı yüklemeyi reddeder.
- **Bitiren taş etiketi:** veri üretiminde her 14'lük rakip eli için 53 `has_deficiency_below`
  çağrısı yapılıyor. Üretim süresi kabul edilebilir: 200k oyun ~7 dk, 20 çekirdek.
- **Android/CI:** derlemeye ~1,2 MB'lık üretilmiş kaynak eklendi.
- **CI'daki Python işi:** düz `uv sync` kullanıyor; torch kurulmuyor, eğitim betiği test edilmiyor.
