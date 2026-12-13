# Okey Asistanı — Uçtan Uca Proje Planı

> Tripoda yerleştirilen telefon masayı ve ıstakayı izler, taşları tanır, oyunun durumunu takip eder ve her an en doğru hamleyi ekranda uyarı yazıları, hafif animasyonlar ve sesle söyler.

---

## İçindekiler

1. [Proje özeti ve ilkeler](#1-proje-özeti-ve-ilkeler)
2. [Sistem mimarisi](#2-sistem-mimarisi)
3. [Teknoloji yığını ve repo yapısı](#3-teknoloji-yığını-ve-repo-yapısı)
4. [Ortak veri formatları](#4-ortak-veri-formatları)
5. [Faz 0 — Kurallar şartnamesi ve kurulum](#faz-0--kurallar-şartnamesi-ve-kurulum)
6. [Faz 1 — Oyun simülatörü ve temel botlar](#faz-1--oyun-simülatörü-ve-temel-botlar)
7. [Faz 2 — Katman 1: Kesin el çözücü](#faz-2--katman-1-kesin-el-çözücü)
8. [Faz 3 — Katman 2: Görünmeyen taş takibi ve ilk karar motoru](#faz-3--katman-2-görünmeyen-taş-takibi-ve-ilk-karar-motoru)
9. [Faz 4 — Katman 3: Rakip modeli](#faz-4--katman-3-rakip-modeli)
10. [Faz 5 — Katman 4: İleriye dönük arama (ISMCTS)](#faz-5--katman-4-ileriye-dönük-arama-ismcts)
11. [Faz 6 — Motor ayarı, kıyaslama ve regresyon](#faz-6--motor-ayarı-kıyaslama-ve-regresyon)
12. [Faz 7 — Manuel girişli mobil MVP](#faz-7--manuel-girişli-mobil-mvp)
13. [Faz 8 — Veri toplama ve etiketleme](#faz-8--veri-toplama-ve-etiketleme)
14. [Faz 9 — Algı modelleri](#faz-9--algı-modelleri)
15. [Faz 10 — Kamera kalibrasyonu ve oyun durumu takibi](#faz-10--kamera-kalibrasyonu-ve-oyun-durumu-takibi)
16. [Faz 11 — Yönlendirme arayüzü](#faz-11--yönlendirme-arayüzü)
17. [Faz 12 — Uçtan uca entegrasyon, saha testi ve yayın](#faz-12--uçtan-uca-entegrasyon-saha-testi-ve-yayın)
18. [Performans bütçesi](#performans-bütçesi)
19. [Riskler ve önlemler](#riskler-ve-önlemler)
20. [Sözlük](#sözlük)

---

## 1. Proje özeti ve ilkeler

### Amaç
Kullanıcı Okey bilmeden oynayabilsin. Uygulama:
- ıstakadaki taşları, göstergeyi, atıkları ve sırayı otomatik algılar,
- her karar anında ("soldakini al / ortadan çek", "hangi taşı at", "ıstakayı nasıl diz", "bitir") en yüksek beklenen değere sahip hamleyi hesaplar,
- bunu ekranda vurgu, ok animasyonu, uyarı bandı ve sesle anlatır.

### Temel ilkeler
- **Karar = kural + arama + olasılık.** Hamle kararı bir sinir ağına bırakılmaz. El çözümü kesindir; belirsizlik olasılıkla ve arama ile ele alınır. Yapay zeka; algıda (taş tanıma) ve rakip modelinde (gizli el tahmini) kullanılır.
- **Önce motor, sonra kamera.** Karar motoru kamerasız, simülatörde doğrulanır. Algı en son bağlanır.
- **Emin değilsen söyleme.** Algı tutarsızsa uygulama tahmin yürütmez, kullanıcıdan tek dokunuşla doğrulama ister.
- **Her şey cihaz üstünde.** İnternet gerekmez; gecikme düşük, gizlilik tam.
- **Ölçülmeyen iyileştirme yoktur.** Her katman, simülatörde kazanma oranını artırdığı kanıtlanınca kabul edilir.
- **Kurallar yapılandırılabilir.** Masadan masaya değişen kurallar (12-13-1 serisi, puanlama, gösterge gösterme) tek bir kural profili dosyasından okunur.

### Kapsam
- **Sürüm 1:** Klasik Okey (4 oyuncu, 106 taş).
- **Sonraki sürüm (opsiyonel):** 101 Okey — ayrı kural profili ve ayrı karar modülü gerektirir.

---

## 2. Sistem mimarisi

```
┌──────────────┐   kareler (5–10 fps)
│ Kamera       │──────────────────────────┐
└──────────────┘                          ▼
                              ┌───────────────────────┐
                              │ ALGI                  │
                              │  • Bölge kırpma       │
                              │  • Taş/el tespiti     │
                              │  • Taş sınıflandırma  │
                              └──────────┬────────────┘
                                         │ kare başına gözlemler
                                         ▼
                              ┌───────────────────────┐
                              │ OYUN DURUMU TAKİBİ    │
                              │  • Zamansal oylama    │
                              │  • Olay algılama      │
                              │  • Tutarlılık kontrol │
                              └──────────┬────────────┘
                                         │ olaylar + GameState
                                         ▼
┌─────────────────────────────────────────────────────────────┐
│ KARAR MOTORU (C++ çekirdek)                                 │
│  K1  Kesin el çözücü      → en iyi dizilim, eksik sayısı    │
│  K2  Görünmeyen taş takibi→ kalan kopyalar, ilerleten taşlar│
│  K3  Rakip modeli         → rakip ellerinin olasılıkları    │
│  K4  ISMCTS arama         → aday hamlelerin beklenen değeri │
└──────────┬──────────────────────────────────────────────────┘
           │ Decision (hamle + gerekçe + güven)
           ▼
┌───────────────────────┐      ┌──────────────────────┐
│ YÖNLENDİRME ARAYÜZÜ   │─────▶│ İkinci ekran / ses   │
│  AR vurgu, ok, bant   │      │ (WebSocket, TTS)     │
└───────────────────────┘      └──────────────────────┘
```

---

## 3. Teknoloji yığını ve repo yapısı

### Yığın
| Katman | Teknoloji | Gerekçe |
|---|---|---|
| Karar motoru çekirdeği | C++17 | Hız; hem Python'a hem mobile bağlanabilir |
| Python bağlantısı | pybind11 | Simülasyon, ayar, eğitim verisi üretimi |
| Mobil bağlantı | React Native JSI / Turbo Module | Kopyasız, senkron çağrı |
| Mobil uygulama | React Native (Expo dev client) + TypeScript | MERN tecrübesiyle hızlı geliştirme |
| Kamera | react-native-vision-camera (frame processor) | Gerçek zamanlı kare erişimi |
| Cihaz üstü çıkarım | react-native-fast-tflite (Android), CoreML delegesi (iOS) | GPU/NPU hızlandırma |
| Model eğitimi | PyTorch + Ultralytics (YOLO) | Tespit + sınıflandırma |
| Rakip modeli ağı | PyTorch → TFLite | Küçük MLP/Transformer |
| Ses | expo-speech (TTS, Türkçe) | Ekranı görmeden yönlendirme |
| Deney takibi | MLflow veya Weights & Biases | Model ve motor sürümlerini karşılaştırma |

### Repo yapısı
```
okey-asistani/
├── docs/
│   ├── kurallar.md                # Faz 0 kural şartnamesi
│   └── kararlar/                  # mimari karar kayıtları (ADR)
├── rules/
│   └── klasik.yaml                # kural profili
├── engine/                        # C++ çekirdek
│   ├── include/okey/
│   │   ├── tile.hpp               # taş kodlama
│   │   ├── rules.hpp
│   │   ├── hand_solver.hpp        # K1
│   │   ├── tracker.hpp            # K2
│   │   ├── opponent_model.hpp     # K3
│   │   ├── search.hpp             # K4
│   │   └── decision.hpp           # dış API
│   ├── src/
│   ├── tests/                     # GoogleTest
│   └── bindings/
│       ├── python/                # pybind11
│       └── jsi/                   # React Native
├── sim/                           # Python simülatör + botlar + kıyaslama
│   ├── game.py
│   ├── bots/
│   ├── arena.py                   # turnuva / duplicate deal
│   ├── tune.py                    # parametre ayarı
│   └── datagen.py                 # rakip modeli eğitim verisi
├── vision/
│   ├── data/                      # (git dışı) ham + etiketli veri
│   ├── synth/                     # sentetik taş üretici
│   ├── train_detector.py
│   ├── train_classifier.py
│   ├── export.py                  # TFLite / CoreML
│   └── eval/
├── opponent_net/                  # K3 sinir ağı eğitimi
├── app/                           # React Native uygulama
│   ├── src/
│   │   ├── camera/
│   │   ├── perception/
│   │   ├── state/                 # GameState takibi
│   │   ├── engine/                # JSI sarmalayıcı
│   │   ├── ui/                    # overlay, animasyon
│   │   └── companion/             # ikinci ekran
│   └── assets/models/
└── positions/                     # regresyon pozisyonları (JSON)
```

---

## 4. Ortak veri formatları

### Taş kodlama
- Renkler: `0=sarı, 1=mavi, 2=siyah, 3=kırmızı`
- Normal taş kimliği: `id = renk * 13 + (sayı - 1)` → `0..51`
- Sahte okey: `id = 52`
- Elde sayaç gösterimi: `counts[4][13]` (her hücre 0–2) + `sahte_okey_sayısı` + `okey_sayısı`

> Not: Okey taşı (göstergenin bir fazlası) fiziksel olarak normal bir taştır; elde **joker** olarak sayılır. Sahte okey, okeyin gerçek değerini (renk+sayı) temsil eden normal bir taştır.

### GameState (motor girdisi)
```json
{
  "rules_profile": "klasik",
  "gosterge": 17,
  "okey": 18,
  "my_seat": 0,
  "turn_seat": 0,
  "phase": "DRAW",
  "my_hand": [3, 3, 17, 22, 30, 52],
  "discards": {
    "0": [5, 40],
    "1": [12],
    "2": [7, 33],
    "3": [44]
  },
  "pickups": {
    "1": [{"tile": 5, "from_seat": 0, "turn": 4}]
  },
  "draw_pile_count": 38,
  "turn_index": 9
}
```

### Olay (Event) türleri
| Olay | Anlamı |
|---|---|
| `DEAL` | Dağıtım tamamlandı, el ve gösterge belli |
| `DRAW_PILE(seat)` | Oyuncu ortadan çekti |
| `TAKE_DISCARD(seat, tile)` | Oyuncu solundakinin attığını aldı |
| `DISCARD(seat, tile)` | Oyuncu taş attı |
| `SHOW_GOSTERGE(seat)` | Gösterge gösterildi |
| `WIN(seat, tile, type)` | Oyuncu bitirdi (normal / okeyle / çift) |
| `PILE_EMPTY` | Deste bitti |

### Decision (motor çıktısı)
```json
{
  "action": "DISCARD",
  "tile": 40,
  "rack_layout": [[3, 4, 5], [17, 30, 43], [52, 18]],
  "explanation_key": "DISCARD_DEFENSIVE",
  "explanation_args": {"danger_seat": 1},
  "confidence": 0.82,
  "alternatives": [{"tile": 22, "ev": 0.31}, {"tile": 12, "ev": 0.29}],
  "ev": 0.34
}
```

---

## Faz 0 — Kurallar şartnamesi ve kurulum

**Amaç:** Herkesin (ve kodun) aynı kurallarla çalışması; altyapının ayağa kalkması.

### Görevler
- [ ] `docs/kurallar.md` yaz:
  - [ ] 106 taş: 4 renk × 1–13 × 2 + 2 sahte okey
  - [ ] Dağıtım: başlayan oyuncu 15, diğerleri 14 taş; gösterge açılır
  - [ ] Okey = göstergeyle aynı renk, sayısı bir fazla; gösterge 13 ise okey 1
  - [ ] Sahte okey okeyin gerçek değerini temsil eder
  - [ ] Sıra yönü; taşın sağa atılması, soldakinin alınabilmesi
  - [ ] Geçerli gruplar: per (aynı sayı, farklı renk, 3–4 taş), seri (aynı renk, ardışık, ≥3 taş)
  - [ ] 12-13-1 serisi geçerli mi (profil ayarı), 13-1-2 geçersiz
  - [ ] Çift bitirme: 7 çift; okeyin çift olarak kullanımı
  - [ ] Bitirme: 15. taşı atarak 14 taşı gruplu göstermek; okey atarak bitirme
  - [ ] Puanlama: normal / okeyle / çiftle bitiş, gösterge gösterme puanı (profil ayarı)
  - [ ] Deste bitince oyunun sonlanması
- [ ] `rules/klasik.yaml` kural profilini oluştur (tüm değişken kurallar burada).
- [ ] Repo iskeletini kur (yukarıdaki yapı).
- [ ] CI kur: C++ derleme + GoogleTest, Python testleri (pytest), TypeScript lint.
- [ ] C++ çekirdek ↔ Python (pybind11) "merhaba dünya" bağlantısını çalıştır.
- [ ] React Native boş uygulama + JSI modülü "merhaba dünya" bağlantısını çalıştır (Android ve iOS).

### Çıktılar
- Kural şartnamesi, kural profili, çalışan CI, iki yönlü bağlantı iskeleti.

### Kabul kriterleri
- Kural şartnamesinde muğlak madde kalmadı; her değişken kural profilde bir alana karşılık geliyor.
- C++ fonksiyonu hem Python'dan hem telefondan çağrılabiliyor.

---

## Faz 1 — Oyun simülatörü ve temel botlar

**Amaç:** Motoru ölçmek için gerçekçi, hızlı, deterministik bir Okey ortamı.

### Görevler
- [ ] **Oyun motoru (C++ veya önce Python, sonra C++'a taşıma):**
  - [ ] Seed'li karıştırma ve dağıtım
  - [ ] Durum makinesi: `DRAW → DISCARD → (WIN?) → sonraki oyuncu`
  - [ ] Geçerli hamle üretimi, kural ihlali kontrolü
  - [ ] Bitirme doğrulama (normal, okeyle, çift)
  - [ ] Puanlama (kural profilinden)
  - [ ] Her oyuncuya yalnızca kendi görebileceği bilgiyi veren gözlem arayüzü (bilgi sızıntısı olmamalı)
  - [ ] Olay günlüğü (Faz 4 eğitim verisi için tam gizli bilgiyle birlikte)
- [ ] **Temel botlar:**
  - [ ] `RandomBot` — rastgele geçerli hamle
  - [ ] `GreedyBot` — K1 olmadan basit sezgisel (grupta olmayan en yalnız taşı at)
  - [ ] `HumanLikeBot` — gürültülü açgözlü; rakip modeli eğitiminde çeşitlilik için
- [ ] **Arena:**
  - [ ] N oyunluk turnuva, paralel çalıştırma
  - [ ] Duplicate deal: aynı dağıtım 4 koltuk rotasyonuyla oynanır (şans varyansını azaltır)
  - [ ] Metrikler: kazanma oranı, ortalama puan, ortalama bitirme turu, %95 güven aralığı
- [ ] Simülatör birim testleri: taş sayısı korunumu, kural ihlallerinin reddi, puanlama.

### Çıktılar
- `sim/` paketi, botlar, `arena.py` raporları.

### Kabul kriterleri
- ≥ 10.000 oyun/dk (tek çekirdek, botlar basitken).
- 1M oyunda hiç taş korunumu ihlali yok.
- 4 `RandomBot` arasında kazanma oranları %25 ± güven aralığı içinde (adillik kontrolü).

---

## Faz 2 — Katman 1: Kesin el çözücü

**Amaç:** Herhangi bir 14/15 taşlık eli hatasız çözmek.

### Görevler
- [ ] **Grup üretimi:** Sayaç dizisi üzerinde tüm per ve seri adaylarını üret; okey (joker) ile boşluk doldurma.
- [ ] **Ayrıştırma araması (DFS + memo):**
  - [ ] En küçük kimlikli taştan başla; seçenekler: seride kullan, perde kullan, çiftte kullan, kullanılmamış bırak
  - [ ] Jokerleri en son, en çok kazandıran yere yerleştir
  - [ ] Durum anahtarı: `(counts hash, kalan joker)` ile memoization
- [ ] **Eksik sayısı (bitirmeye uzaklık):**
  - [ ] Tam gruplar, yarım gruplar (2'si olan per/seri) ve yalnız taşlar üzerinden hesap (Mahjong shanten mantığı)
  - [ ] Normal yol ve 7 çift yolu ayrı hesaplanır; minimumu alınır
- [ ] **İlerleten taşlar:** Her taş tipi için "bu taş gelirse (ve en iyi atışla) eksik sayısı düşer mi" listesi.
- [ ] **Istaka dizilimi:** Gruplar soldan sağa, aralarında boşluk; yarım gruplar sonra; yalnız taşlar en sağa.
- [ ] **Doğrulama:**
  - [ ] Kaba kuvvet referans çözücü (yavaş ama kesin; küçük eksik sayıları için BFS ile hedef ellere uzaklık)
  - [ ] 100.000 rastgele elde hızlı çözücü = referans çözücü
  - [ ] Elle hazırlanmış zor vakalar: çift okey, sahte okeyin okey değerinde kullanılması, 12-13-1, 4'lü per vs seri çakışması, çift ile normal yol eşitliği
- [ ] Mikro kıyaslama (benchmark).

### Çıktılar
- `hand_solver.hpp/.cpp`, test paketi, benchmark raporu.

### Kabul kriterleri
- Referans çözücüyle %100 uyum.
- 15 taşlık elde p99 < 1 ms (telefonda), < 0,2 ms (masaüstü).

---

## Faz 3 — Katman 2: Görünmeyen taş takibi ve ilk karar motoru

**Amaç:** Görülen bilgiyi kullanarak ilk "gerçek" karar motorunu kurmak.

### Görevler
- [ ] **Tracker:**
  - [ ] Her taş tipi için `kalan[t] = 2 − (elimde + atıklarda + gösterge + başkasının aldığı görülen)`
  - [ ] Sahte okeyin okey değeri üzerinden doğru sayılması
  - [ ] Deste kalan taş sayısı
  - [ ] Olay akışıyla artımlı güncelleme
- [ ] **İlk karar fonksiyonu (`Engine v1`):**
  - [ ] Atma kararı: 15 aday için `skor = −w1·eksik + w2·Σ kalan[t] (ilerleten t) − w3·tehlike_basit`
  - [ ] Alma kararı: soldaki taş eksik sayısını düşürüyor ya da ilerleten taş sayısını belirgin artırıyorsa al
  - [ ] Bitirme kontrolü: bitirebiliyorsan bitir; okeyle bitirme fırsatını öncelikle
  - [ ] Okeyi asla atma (kural tabanlı koruma)
  - [ ] Basit tehlike: sağdaki oyuncunun aldığı taşlara komşu taşları atmaktan kaçın
- [ ] `EngineBotV1` olarak arenaya ekle.
- [ ] Karar gerekçesi üretimi (`explanation_key`) — arayüz için.

### Çıktılar
- `tracker.hpp`, `decision.hpp` v1, arena raporu.

### Kabul kriterleri
- `EngineBotV1`, 3 `GreedyBot`'a karşı duplicate-deal ile 20.000 oyunda istatistiksel olarak anlamlı biçimde %25'in üstünde.
- Karar süresi p99 < 5 ms.

---

## Faz 4 — Katman 3: Rakip modeli

**Amaç:** Her rakibin elinde hangi taşların olduğunu olasılıksal olarak tahmin etmek; savunma ve ileri arama için temel oluşturmak.

### 4A — Olasılıksal temel (parçacık filtresi)
- [ ] Gizli bilgi örnekleyici: görünmeyen taşları kısıtlara uygun şekilde (her rakibin taş sayısı, görülmüş taşlar) rakiplere ve desteye dağıt.
- [ ] Davranış olabilirliği: bir rakibin gözlenen hamlesinin (aldı/çekti/attı) o örnek el altında ne kadar olası olduğunu `GreedyBot`/`EngineBotV1`'in softmax politikasıyla hesapla.
- [ ] Parçacık ağırlıklarını her olayda güncelle; ağırlık çökmesinde yeniden örnekle.
- [ ] Çıktı: `P[rakip][taş_tipi]` (taşı en az bir kopya tutma olasılığı) + "bitirmeye yakınlık" tahmini.

### 4B — Öğrenilmiş model (sinir ağı)
- [ ] `sim/datagen.py`: karışık botlarla milyonlarca oyun; her karar anında (gözlem geçmişi, rakibin gerçek eli) kaydı.
- [ ] Girdi özellikleri: rakibin aldığı taşlar, attığı taşlar, çekme/alma tercihleri, tur numarası, kendi elim, görünen atıklar.
- [ ] Model: küçük MLP veya olay dizisi üzerinde hafif Transformer; çıktı 53 taş tipi için olasılık + "eksik sayısı" tahmini.
- [ ] Kayıp: ikili çapraz entropi (taş tutma) + eksik sayısı için sınıflandırma.
- [ ] 4A ile karşılaştır: log-loss, kalibrasyon (reliability diagram), top-k isabet.
- [ ] TFLite'a aktar; C++ motordan çağrılabilir hale getir (veya parçacık filtresine öncül olarak ver).

### 4C — Motora entegrasyon
- [ ] Atma skorundaki tehlike terimini `P[sağdaki][komşu taşlar]` ve "bitirmeye yakınlık" ile değiştir.
- [ ] Oyun sonu savunma modu: bir rakibin bitirmeye yakınlık olasılığı eşik üstündeyse ona yarayacak taşları hiç atma.
- [ ] `EngineBotV2` olarak arenaya ekle.

### Kabul kriterleri
- Rakip modeli, uniform tahmine göre log-loss'ta anlamlı iyileşme sağlıyor.
- `EngineBotV2` > `EngineBotV1` (duplicate deal, anlamlı fark).
- Rakip modeli güncellemesi olay başına p99 < 20 ms (telefonda).

---

## Faz 5 — Katman 4: İleriye dönük arama (ISMCTS)

**Amaç:** Birkaç tur sonrasını hesaba katan, gizli bilgi altında beklenen değeri en yüksek hamleyi seçmek.

### Görevler
- [ ] **Determinizasyon:** Rakip modelinden N gizli dünya örnekle (rakip elleri + deste sırası).
- [ ] **Aday budama:** K1–K3 skoruyla en iyi K aday hamleyi seç (ör. K=5); geri kalanı aramaya sokma.
- [ ] **Rollout politikası:** Hızlı `EngineBotV1` (rakipler için de); 2–4 tur ya da oyun sonuna kadar.
- [ ] **Değer fonksiyonu:** `EV = P(ben bitiririm)·puan − Σ P(rakip bitirir)·kayıp`, puanlar kural profilinden (okeyle/çiftle bitişin katsayıları dahil).
- [ ] **ISMCTS** (Information Set MCTS) veya determinize edilmiş düz Monte Carlo ile başla; gerekirse UCT seçimine geç.
- [ ] **Zaman bütçesi:** Anytime algoritma; bütçe bitince en iyi adayı döndür (varsayılan 300 ms).
- [ ] **Özel stratejik kararlar arama ile çözülür:**
  - [ ] 7 çifte geçmeli mi?
  - [ ] Okeyi tutup okeyle bitirmeyi beklemeli mi, hemen bitirmeli mi?
  - [ ] Gösterge gösterilmeli mi?
  - [ ] Deste azaldığında saldırıdan savunmaya geçiş
- [ ] Çoklu iş parçacığı (telefon çekirdek sayısına göre).
- [ ] `EngineBotV3` olarak arenaya ekle.

### Kabul kriterleri
- `EngineBotV3` > `EngineBotV2` (duplicate deal, anlamlı fark).
- Orta seviye telefonda karar başına ≤ 500 ms, p99 ≤ 800 ms.
- Arama süresi 100 ms'ye düşürüldüğünde performans kaybı ölçülmüş ve raporlanmış (düşük güçlü cihaz modu için).

---

## Faz 6 — Motor ayarı, kıyaslama ve regresyon

**Amaç:** Motoru ölçülebilir şekilde güçlendirmek ve bozulmasını engellemek.

### Görevler
- [ ] **Parametre ayarı:** Tüm ağırlıkları (w1, w2, w3, tehlike eşikleri, arama parametreleri) tek vektörde topla; CMA-ES veya Optuna ile duplicate-deal kazanma oranı / ortalama puan üzerinde optimize et.
- [ ] **Kendi kendine oynama:** Ayarlanmış motoru eski sürümlerine karşı oynat (sürüm ligi).
- [ ] **Regresyon pozisyonları:** `positions/` altında ≥ 200 elle doğrulanmış pozisyon (beklenen hamle + kabul edilebilir alternatifler); CI'da her commit'te çalışsın.
- [ ] **Uzman doğrulaması (opsiyonel):** İyi oynayan birkaç kişiye 50 pozisyon göster; motorla uyuşmadıkları yerleri incele.
- [ ] **Açıklanabilirlik:** Her kararda en iyi 2 alternatifi ve EV farkını kaydet; arayüzde "neden?" ekranı için.
- [ ] **Sürüm raporu:** Her motor sürümü için tablo: rakip tipine göre kazanma oranı, ortalama puan, karar süresi.

### Kabul kriterleri
- Nihai motor, 3 `GreedyBot`'a karşı ve 3 `EngineBotV1`'e karşı raporlanmış, anlamlı üstünlükte.
- Regresyon pozisyonlarında %100 geçme.

---

## Faz 7 — Manuel girişli mobil MVP

**Amaç:** Kamera olmadan, taşları dokunarak girerek motoru gerçek masada kullanmak. Motoru ve arayüzü erken test etmenin en ucuz yolu.

### Görevler
- [ ] C++ motoru JSI modülü olarak bağla (Android + iOS).
- [ ] Giriş ekranları:
  - [ ] Gösterge seçimi
  - [ ] Istaka girişi (4 renk × 13 sayı + sahte okey ızgarası)
  - [ ] Olay girişi: "sol attı: X", "sağ aldı", "ben çektim: Y" vb. hızlı butonlar
- [ ] Karar ekranı: önerilen hamle, ıstaka dizilim önerisi, kısa gerekçe.
- [ ] Sesli okuma (TTS, Türkçe).
- [ ] Oyun günlüğünü kaydet (ileride algı testleri için gerçek oyun verisi).

### Kabul kriterleri
- Gerçek bir masada baştan sona bir oyun yalnızca bu uygulamayla oynanabiliyor.
- Karar ekranı, olay girişinden sonra ≤ 1 sn içinde güncelleniyor.

---

## Faz 8 — Veri toplama ve etiketleme

**Amaç:** Farklı taş setleri, ışıklar ve açılarda sağlam algı için veri.

### Görevler
- [ ] **Hazır veri:** Roboflow Universe'teki Okey setlerini indir, lisanslarını kontrol et, sınıf adlarını kendi şemana eşle (yalnızca başlangıç için; küçük setler).
- [ ] **Taş seti çeşitliliği:** En az 4–5 farklı üretici setini fotoğrafla (farklı yazı tipi, renk tonu, sahte okey deseni: yonca, yıldız, kalp vb.).
- [ ] **Sentetik veri üretici (`vision/synth`):**
  - [ ] Her taş yüzünün düz taramasını al (53 tip × set sayısı)
  - [ ] Perspektif, ışık, gölge, bulanıklık, beyaz dengesi, gürültü, kısmi örtme (el) ile rastgeleleştirme
  - [ ] Istaka ve masa arka planlarına yapıştırma; otomatik etiket
- [ ] **Gerçek video:** Tripod yerleşiminde farklı odalar, gün ışığı / sarı ampul / beyaz LED, farklı masa örtüleri.
- [ ] **Otomatik etiketleme döngüsü:** İlk model → otomatik etiket → elle düzeltme → yeniden eğitim (aktif öğrenme: en düşük güvenli örnekleri önce düzelt).
- [ ] **Etiket şeması:**
  - Tespit: `tas`, `el`
  - Sınıflandırma: `sayi (1–13, sahte)`, `renk (4)`, `yon (dik/ters)`
- [ ] Veri bölme: set bazında ayır (test setinde eğitimde hiç görülmemiş bir taş seti olsun).

### Kabul kriterleri
- ≥ 20.000 taş kırpıntısı (gerçek + sentetik), her sınıfta ≥ 300 gerçek örnek.
- En az 1 taş seti ve 1 aydınlatma koşulu tamamen test için ayrılmış.

---

## Faz 9 — Algı modelleri

**Amaç:** Taşları telefonda hızlı ve neredeyse hatasız tanımak.

### Görevler
- [ ] **Dedektör:** YOLO11n (veya YOLOv8n), sınıflar `tas`, `el`; bölge kırpımları üzerinde 640 px giriş.
- [ ] **Sınıflandırıcı:** MobileNetV3-small tabanlı, ~64×96 kırpıntı, üç başlık (sayı, renk, yön).
  - [ ] 6/9 ayrımı: yön başlığı + taşın altındaki daire/işaret
  - [ ] Renk sağlamlığı: kırpıntıyı taşın kendi beyaz/krem zemininden beyaz dengesine normalize et (sarı ışıkta sarı-kırmızı, loş ışıkta siyah-mavi karışıklığına karşı)
- [ ] **Kalibrasyon:** Sıcaklık ölçekleme (temperature scaling) ile güven skorlarını kalibre et; durum takibindeki eşikler buna dayanır.
- [ ] **Dışa aktarma:** INT8 TFLite (Android), CoreML (iOS); niceleme sonrası doğruluk kaybını ölç.
- [ ] **Cihaz testi:** Hedef cihazlarda gecikme ve ısınma testi (15 dk sürekli).
- [ ] **Hata analizi:** Karışıklık matrisi; en sık karışan çiftler için hedefli veri topla.

### Kabul kriterleri
- Taş bazında sınıflandırma doğruluğu ≥ %99,5 (görülmemiş set dahil test kümesinde).
- Istakanın tamamının hatasız okunma oranı ≥ %97 (tek karede); zamansal oylamayla ≥ %99,5.
- Algı hattı (tespit + 15 sınıflandırma) orta seviye telefonda ≤ 60 ms/kare.

---

## Faz 10 — Kamera kalibrasyonu ve oyun durumu takibi

**Amaç:** Ham kare gözlemlerinden güvenilir olay akışı üretmek.

### Görevler
- [ ] **Yerleşim rehberi:** Uygulama içinde "telefonu şuraya koy" animasyonu; ultra geniş açı önerisi.
- [ ] **Bölge kalibrasyonu:**
  - [ ] Seçenek A: kullanıcı ekranda ıstakayı, sol atık alanını, kendi atık alanını, desteyi/göstergeyi işaretler
  - [ ] Seçenek B (önerilen): ıstakaya ve masa köşelerine ArUco etiketleri → otomatik homografi, telefon kayarsa otomatik düzeltme
- [ ] **Bölge tanımları:** `istaka`, `sol_atik` (alınabilir taş), `benim_atik`, `diger_atiklar`, `deste_gosterge`.
- [ ] **Takip:** Taş kutuları için basit IoU/ByteTrack takibi; ıstakadaki sıra (soldan sağa slot indeksi).
- [ ] **Zamansal oylama:** Bir değişiklik ~0,5–1 sn stabil + kadrajda `el` yok → kabul.
- [ ] **Olay algılama durum makinesi:**
  - [ ] `sol_atik`'a yeni taş → `DISCARD(sol)` → benim sıram
  - [ ] Istaka 14→15 ve `sol_atik` üst taşı kayboldu → `TAKE_DISCARD(ben)`
  - [ ] Istaka 14→15 ve `sol_atik` değişmedi → `DRAW_PILE(ben)` + yeni taşın kimliği
  - [ ] Istaka 15→14 ve `benim_atik`'a yeni taş → `DISCARD(ben)`
  - [ ] Diğer oyuncuların atık alanlarındaki değişimler → ilgili `DISCARD`/`TAKE_DISCARD` olayları
- [ ] **Tutarlılık kontrolleri:**
  - [ ] Her taş tipinden ≤ 2
  - [ ] Istaka 14 veya 15 taş
  - [ ] Olay sırası kurallara uygun
  - [ ] Düşük güvenli sınıflandırma (kalibre güven < eşik)
- [ ] **Düzeltme arayüzü:** Tutarsızlıkta "Şu taşı göremedim / doğrula" kartı; tek dokunuşla düzeltme; düzeltmeler etiketli veri olarak kaydedilir (Faz 8 döngüsüne geri besleme).
- [ ] **Kayıt ve tekrar oynatma:** Video + olay günlüğü kaydı; masaüstünde yeniden oynatarak takip hatalarını ayıklama.

### Kabul kriterleri
- 20 gerçek oyunluk test kümesinde olay algılama: kaçırılan olay ≤ %1, yanlış olay ≤ %0,5.
- Tutarsızlıkların %100'ü kullanıcıya doğrulama olarak gösteriliyor (sessizce yanlış durum yok).
- Olaydan karar ekranına kadar uçtan uca gecikme ≤ 1,5 sn.

---

## Faz 11 — Yönlendirme arayüzü

**Amaç:** Kullanıcı Okey bilmeden, yalnızca ekrana/sese bakarak doğru hamleyi yapabilsin.

### Görevler
- [ ] **AR katmanı (kamera görüntüsü üstünde):**
  - [ ] Atılacak taşa kırmızı titreşen çerçeve
  - [ ] Istaka düzenleme: taşı eski slottan yeni slota taşıyan kısa ok animasyonu (bir seferde en fazla 2–3 hamle göster)
  - [ ] Alınacak taş (sol atık) için yeşil vurgu
- [ ] **Uyarı bandı:** "Ortadan çek", "Soldakini al", "Şunu at", "BİTİR — okeyi ortaya at", "Bekle, sıra sende değil".
- [ ] **Ses ve titreşim:** Kısa Türkçe komutlar; sıra sana geldiğinde titreşim.
- [ ] **İkinci ekran modu:** Aynı Wi-Fi'daki ikinci telefon/tablet WebSocket ile bağlanır, sadece yönlendirme ekranını gösterir (tripoddaki telefonun ekranı sana dönük değilse).
- [ ] **"Neden?" ekranı:** Kararın kısa gerekçesi + alternatiflerle EV farkı (merak edene).
- [ ] **Durum göstergeleri:** Algı güveni, kalibrasyon durumu, "el kadrajda — bekleniyor".
- [ ] **Erişilebilirlik:** Renk körlüğüne uygun vurgular (renk + şekil), büyük yazı seçeneği.
- [ ] Animasyonlar hafif tutulur (yalnızca transform/opacity), pil ve ısı bütçesine uyar.

### Kabul kriterleri
- Okey bilmeyen 5 test kullanıcısı, açıklama almadan bir oyunu baştan sona uygulamayla tamamlayabiliyor.
- Kullanıcıların talimatı yanlış uygulama oranı ≤ %2 (oyun kayıtlarından ölçülür).

---

## Faz 12 — Uçtan uca entegrasyon, saha testi ve yayın

**Amaç:** Tüm parçaları gerçek koşullarda sağlamlaştırmak.

### Görevler
- [ ] Algı → durum → motor → arayüz hattını tek akışta birleştir; iş parçacıklarını ayır (kamera, algı, motor ayrı thread).
- [ ] **Saha testleri:** ≥ 50 gerçek oyun; farklı ev/kahvehane ışıkları, farklı taş setleri, farklı telefonlar.
- [ ] **Uzun oturum testi:** 1 saat kesintisiz; ısınma, pil tüketimi, bellek sızıntısı.
- [ ] **Hata raporlama:** Kullanıcı izniyle, kaydedilmiş zor kareler ve düzeltmeler (yerel; isteğe bağlı paylaşım).
- [ ] **Düşük güç modu:** Daha düşük fps, daha kısa arama bütçesi.
- [ ] **Ayarlar:** Kural profili seçimi, ses açık/kapalı, ikinci ekran, arama süresi.
- [ ] **Yayın hazırlığı:** Uygulama mağazası metinleri, gizlilik metni (görüntü cihazdan çıkmaz), sürüm notları.

### Kabul kriterleri
- 50 saha oyununda uygulamanın yanlış durum yüzünden yanlış hamle önerdiği oyun oranı ≤ %2.
- 1 saatlik oturumda çökme yok; cihaz termal kısıtlamaya girmiyor veya düşük güç moduna otomatik geçiyor.

---

## Performans bütçesi

| Bileşen | Hedef (orta seviye telefon) |
|---|---|
| Kamera kare hızı (işlenen) | 5–10 fps |
| Tespit + sınıflandırma | ≤ 60 ms/kare |
| Durum takibi | ≤ 5 ms/kare |
| K1 el çözücü | ≤ 1 ms |
| K2 tracker güncelleme | ≤ 1 ms |
| K3 rakip modeli güncelleme | ≤ 20 ms/olay |
| K4 arama | ≤ 500 ms/karar (anytime) |
| Olay → ekranda öneri | ≤ 1,5 sn |
| Pil | 1 saatte ≤ %25 |

---

## Riskler ve önlemler

| Risk | Etki | Önlem |
|---|---|---|
| Tripoddaki telefonun ekranı kullanıcıya dönük değil | Yüksek | Ses + titreşim + ikinci ekran modu |
| Taş setleri arasında görsel farklar | Yüksek | Çok setli veri, görülmemiş set testi, sentetik veri |
| Sarı ışıkta renk karışması | Yüksek | Taş zemininden beyaz dengesi normalizasyonu |
| 6/9 ve ters taşlar | Orta | Yön başlığı + alt işaret |
| El kadrajı kapatıyor | Orta | `el` sınıfı → durum dondurma |
| Telefonun kayması | Orta | ArUco ile otomatik yeniden kalibrasyon |
| Masaya göre değişen kurallar | Orta | Kural profili sistemi |
| Kaçırılan olay → yanlış durum | Yüksek | Tutarlılık kontrolleri + doğrulama kartı + sayım korunumu |
| Arama telefonda yavaş | Orta | Anytime arama, aday budama, düşük güç modu |
| Motorun "güçlü" olduğunu kanıtlayamamak | Orta | Duplicate deal kıyaslamaları, sürüm ligi, regresyon pozisyonları |
| Şans faktörü | Kaçınılmaz | Beklenti yönetimi: hedef uzun vadeli kazanma oranı, her oyun değil |

---

## Sözlük

- **Gösterge:** Dağıtımdan sonra açılan, okeyi belirleyen taş.
- **Okey:** Göstergeyle aynı renkte, bir fazla sayıdaki taş; joker görevi görür.
- **Sahte okey:** Okeyin gerçek değerini temsil eden özel taş.
- **Per:** Aynı sayıda, farklı renkte 3–4 taş.
- **Seri:** Aynı renkte ardışık en az 3 taş.
- **Çift:** Aynı iki taş; 7 çiftle bitirilebilir.
- **Eksik sayısı:** Elin bitirmeye kaç taş uzak olduğu.
- **İlerleten taş:** Gelirse eksik sayısını düşüren taş.
- **Duplicate deal:** Aynı dağıtımın koltuklar döndürülerek tekrar oynanması; şans etkisini azaltır.
- **Determinizasyon:** Gizli bilginin olası bir örneğini seçip oyunu tam bilgiliymiş gibi simüle etmek.
- **ISMCTS:** Gizli bilgili oyunlar için Monte Carlo ağaç araması.
- **Parçacık filtresi:** Olası gizli durumları ağırlıklı örneklerle temsil edip gözlemlerle güncelleme yöntemi.

---

## Faz sırası ve bağımlılıklar

```
Faz 0 ─▶ Faz 1 ─▶ Faz 2 ─▶ Faz 3 ─▶ Faz 4 ─▶ Faz 5 ─▶ Faz 6
                              │
                              └──▶ Faz 7 (manuel MVP, Faz 3'ten sonra başlayabilir)

Faz 8 ─▶ Faz 9 ─▶ Faz 10 ─┐
 (Faz 1 ile paralel       ├─▶ Faz 11 ─▶ Faz 12
  başlayabilir)           │
             Faz 6 ───────┘
```

- **Motor hattı (Faz 0–6)** ve **algı hattı (Faz 8–10)** paralel yürüyebilir.
- **Faz 7**, motorun gerçek masadaki ilk testidir; algı hazır olmadan değer üretir.
- **Faz 11–12**, iki hattın birleştiği yerdir.
