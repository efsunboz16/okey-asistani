# ADR 0006 — Faz 5 ileriye dönük arama ve Engine v3

- **Tarih:** 2026-12-14
- **Durum:** Kabul edildi.

## Bağlam

Faz 5 (Katman 4), karar motoruna ileriye dönük arama eklemeyi istiyor. Planın maddeleri:
- rakip modelinden belirlenimleştirme (determinization),
- aday budama (en iyi K),
- rollout politikası,
- değer: EV = P(kazanç)·puan − ΣP(rakip kazanır)·kayıp,
- ISMCTS ya da başlangıç olarak belirlenimleştirilmiş düz Monte Carlo,
- anytime zaman bütçesi (varsayılan 300 ms),
- stratejik kararların aramayla çözülmesi: 7 çift, okey bekleme, gösterge, savunmaya geçiş,
- çoklu iş parçacığı,
- arenada `EngineBotV3`.

Kabul kriterleri:
1. `EngineBotV3` > `EngineBotV2` (duplicate deal, anlamlı fark).
2. Orta segment telefonda karar başına ≤ 500 ms, p99 ≤ 800 ms.
3. 100 ms arama bütçesindeki performans kaybı ölçülüp raporlanmalı.

Faz 4'ün kahin ölçümü bir yol göstermişti: rakip ellerini tam bilmek bile tek adımlık sezgiye en
fazla ~1,2 puan kazandırıyor. Aramanın kazancının başka yerden gelmesi gerekiyordu: kendi elinin
ileriye dönük değeri, alma/çekme kararları, deste sonu.

Kod:
- Arama: `engine/include/okey/search.hpp`, `engine/src/search.cpp`
- Botlar: `fast`, `enginev3` (`engine/src/bots.cpp`)
- Python: `okey_engine.decide_v3`
- Analiz: `okey_bench N fast`, `okey_bench N mc …`, `okey_bench N mcq …`

## Kararlar

### 1. ISMCTS yerine belirlenimleştirilmiş düz Monte Carlo

Her karar için gizli bilgi N kez örneklenir. Gizli bilgi, rakip elleri ve deste sırasıdır; her
örneğe "dünya" denir. Her aday hamle her dünyada uygulanır, oyun hızlı politikayla sonuna kadar
oynanır.

Ağaç araması (ISMCTS) yapılmadı:
- Okey'de bir oyuncunun karar noktaları arasında üç rakip hamlesi ve bir çekiş var. Dallanma büyük,
  bilgi kümeleri çok parçalı. Ağaç birkaç yüz dünyada derinleşemez.
- Faz 4'ün kahin sonucu, kararların çoğunun tek adımda iyi olduğunu gösteriyor. Aramanın işi,
  zaten iyi olan tabanın birkaç kararını düzeltmek.
- Düz MC'de ortak rastgele sayılar (aşağıda) kolayca uygulanıyor; ağaçta uygulanamıyor.

Faz 4'teki tasarım notu ISMCTS'yi "başla, gerekirse geliştir" diye bırakmıştı. Bu karar ölçümle
yeniden açılabilir.

### 2. Hafif dünya ve ortak rastgele sayılar

`World`, oyunun tam bilgili durumudur. `Game`'den çok daha hafiftir: olay günlüğü ve gözlem yoktur,
atık yığınlarının yalnız üst taşı tutulur. `World::apply`, `Game::apply` ile aynı kuralları
uygular. `World.MirrorsGameUnderFastPolicy` testi 200 oyunda ikisinin aynı sonucu verdiğini
denetliyor.

Ortak rastgele sayılar (CRN):
- Bütün adaylar aynı dünyalarda, aynı deste sırasıyla oynanır.
- Dünya i'nin rastgeleliği yalnız (tohum, i)'den gelir. Sonuç iş parçacığı sayısından bağımsızdır;
  `MonteCarlo.ThreadCountDoesNotChangeResult` testi denetliyor.
- Adayların farkı eşli olarak ölçülür. Dünyalar arası şans varyansı farktan düşer; aynı güven için
  gereken dünya sayısı büyük ölçüde azalır.

Tohum karara göre karıştırılır (tur, koltuk, evre, el). Aynı gözlem aynı kararı verir.

### 3. Hızlı rollout politikası

Rollout'ta dört oyuncu da aynı hızlı politikayı oynar (`fast_policy`):
- **Çekme:** soldaki taş okeyse ya da deste boşsa al. Değilse taş eksik sayısını düşürüyorsa al
  (`has_deficiency_below`), düşürmüyorsa desteden çek.
- **Atış:** el çözücüyle çöz. Eksik 0 ise ve bitiş serbestse en çok puanlı bitişi seç. Değilse çözümde
  artan taşlardan yakınlığı en düşük olanı at. Okey hiç atılmaz.

Hız: tur başına ~20–45 µs, dağıtımdan bitişe bir oyun ~0,6–1,5 ms.

Gücü: 3×enginev1'e karşı %20,15 (aynı tohumlarda V1 %24,27), 3×greedy'ye karşı %42,18. V1'den
zayıf ama makul. Rollout'ta önemli olan, oyunun gerçekçi uzunlukta ve gerçekçi bitişlerle bitmesi.

Denenip geri alınan kısayol: "çekilen taş işe yaramıyorsa doğrudan at".
- Tur başına süre 45,8 µs'den 28,6 µs'ye indi.
- Ama rollout oyunları uzadı (31,8 → 35,3 tur), bitirme oranı düştü (%96,5 → %88).
- Rollout gerçekçiliğini bozduğu için kaldırıldı.

### 4. Aday budama ve değer

Adaylar:
- **Çekme evresi:** desteden çek ve soldan al.
- **Atış evresi:** v2'nin sıraladığı en iyi K atış (varsayılan K = 4).
- **Okey eldeyken bitirebiliyorsam ve bitiş okey atarak değilse:** bitir ya da en iyi atışla bekle
  (`search_finish`). Okey atarak bitiş iki kat puan getirir. Bu, planın "okey bekle vs bitir"
  maddesi.
- **Gösterge:** her zaman gösterilir, aranmaz. Göstermek puan getirir ve bedeli yoktur; karar
  baskın.

Değer, rollout sonucundan gelir:
- Ben bitirirsem +puan.
- Bir rakip bitirirse −puan.
- Berabere (deste biter) 0.

Puanlar kural profilinden gelir: normal 2, okey atarak 4, çift 4, okey atarak çift 8. Bu, planın
EV = P(kazanç)·puan − ΣP(rakip)·kayıp tanımının örneklem ortalamasıdır.

Planın diğer iki stratejik maddesi ayrı aday olarak eklenmedi:
- **7 çift:** el çözücü çift yolunu zaten içeriyor. Adaylar ve rollout'lar onu kendiliğinden
  değerlendiriyor.
- **Savunmaya geçiş:** rollout'larda rakiplerin bitişi zaten değere giriyor; savunma ayrıca
  modellenmedi.

### 5. Anlamlılık kapısı

Arama, tabanın (v2) seçimini yalnız şu durumda değiştirir:

    en_iyi.ort − taban.ort > z · SE(eşli fark)

Varsayılan z = 2. Kapı olmadan arama gürültüyü kovalıyor. Kahin dünyalarda bile kapısız arama
kazanmayı %24,50'den %22,35'e düşürdü; z = 2 ile %27,00'ye çıkardı (`okey_bench 2000 mc 1 4 64`).

Gerekçe anahtarları v2'ninkiler. Arama kararı değiştirdiyse yerine şunlardan biri yazılır:
- `arama_atis`: başka taş atıldı,
- `arama_al`: soldan alındı,
- `arama_cek`: desteden çekildi,
- `arama_bekle`: bitirilebilirken okey atarak bitiş için beklendi.

### 6. Belirlenimleştirme: rakip modeli kullanılıyor, katkısı küçük

`sample_world` dünyayı şöyle kurar:
- Rakiplerin elinde kesin bilinen taşlar yerinde kalır.
- Rakipler rastgele sırayla doldurulur. Kalan görünmeyen taşlar her rakibin bilinmeyen yuvalarına
  ağırlıklı, yerine koymasız örneklenir.
- Kopya başına ağırlık = sinir ağının tutma olasılığı / düzgün olasılık, [0,05, 20] aralığına
  kırpılır.
- Kalan taşlar desteye gider, deste karıştırılır.

`SampleWorld.ConsistentWithObservation` taş korunumunu denetliyor.
`SampleWorld.HoldProbabilitiesBiasSampling` modelin örneklemeyi yönlendirdiğini denetliyor.

Ölçülen katkı küçük (aşağıdaki tarama): sinir ağı ≈ düzgün örnekleme. Yine de açık tutuldu:
- maliyeti karar başına ~0,25 ms,
- ölçümlerde zararı yok.
`enginev3:K:dünya:z:0` ile kapatılabilir.

### 7. Ayar: dünya sayısı asıl kaldıraç

Arena gürültülü olduğundan ayar `mcq` ölçüsüyle yapıldı:
- Taban motor oynar; oyunun gidişatını arama değiştirmez.
- Gerçekçi arama bir kararı değiştirmek istediğinde, iki hamle de kahin MC ile puanlanır. Kahin MC:
  gerçek rakip elleri, karıştırılmış deste, 1000 dünya, CRN.
- Sonuç, oyun başına beklenen puan kazancıdır. Kalibrasyon: +0,01 puan/oyun ≈ +0,3 puan kazanma
  oranı.

Bulgular:
- **Dünya sayısı:** 64 → 256 → 512 dünyada kazanç +0,012 → +0,048 → +0,084 puan/oyun. Aramanın
  değiştirdiği kararların isabeti %56 → %65 → %74.
- **K:** 4 → 8 kazandırmıyor.
- **Kapı:** z = 1 zararlı. z = 3 isabetli ama çok seyrek değiştiriyor.
- **Model:** düzgün örneklemeyle aynı.
- **Kazancın çoğu çekme kararlarından geliyor:** 512 dünyada aramanın değiştirdiği alma/çekme
  kararlarının %82'si gerçekten daha iyi.

Varsayılanlar: K = 4, z = 2, 512 dünya, v2 taban, model açık. Tanım
`enginev3:K:dünya:z:model`, örneğin `enginev3:4:512:2:1`.

### 8. Zaman bütçesi ve iş parçacıkları

`MonteCarloParams`:
- `worlds`: en çok dünya.
- `min_worlds`: bütçe dolsa da en az bu kadar dünya (16).
- `time_budget_ms`: > 0 ise bütçe dolunca yeni dünya başlatılmaz. Arama her an kesilebilir
  (anytime).
- `threads`: dünyalar iş parçacıklarına atomik sayaçla dağıtılır.

Arena botu bütçesiz ve tek iş parçacıklı çalışır, sonuç deterministik olsun diye. Uygulama
`decide_v3(…, time_budget_ms=…, threads=…)` ile bütçe ve iş parçacığı verir. Python bağlaması
hesap boyunca GIL'i bırakır.

## Sonuçlar

- **Arena hızı:** `EngineBotV3` arenada pahalı. Karar başına yüzlerce milisaniye sürüyor; 2000
  dağıtımlık kabul arenası 20 çekirdekte saatler sürüyor. Bu yüzden arenaya `--chunk-size` (yük
  dengesi) ve `--progress` eklendi.
- **Ayarlama ölçüsü:** `okey_bench mcq`, arena yerine kullanılabilecek düşük varyanslı bir ölçü.
  Gelecek ayarlamalarda önce bu kullanılmalı.
- **Telefon süresi:** telefonda ölçülmedi. Masaüstü değerleri ve iş parçacığıyla ölçekleme
  `docs/raporlar/faz5.md`'de; telefon ölçümü Faz 9'da.
- **Rollout politikası:** rollout'un gücü aramanın tavanını belirliyor. Daha güçlü ama yine hızlı
  bir politika, en olası iyileştirme yolu.
