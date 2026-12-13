# Faz 2 raporu — Katman 1: Kesin el çözücü

- **Tarih:** 2026-12-13
- **Motor sürümü:** 0.0.1
- **Makine:** Windows 11, 20 mantıksal çekirdek, MSVC Release
- **Kararlar:** [ADR 0003](../kararlar/0003-faz2-el-cozucu.md)

## Kabul kriterleri

| Kriter | Hedef | Sonuç | Durum |
|---|---|---|---|
| Referansla uyum | %100 | **100.800** elde bağımsız alt küme referansıyla **0 uyuşmazlık** (d = 0…6). Ayrıca BFS referansıyla (d ≤ 2) 20 kat ölçekli koşu temiz | ✅ |
| 15 taş, masaüstü | p99 < 0,2 ms | Dağıtım elleri p99 **0,039 ms**, oyun ortası p99 **0,049 ms** | ✅ |
| 15 taş, telefon | p99 < 1 ms | Ölçülmedi: gerçek cihazda Faz 7'de ölçülecek (emülatör masaüstü işlemcide çalışır, temsili değil). Masaüstündeki 4–5 kat pay yeterli görünüyor | ⏳ |

## Doğrulama

### Bağımsız kesin referans (tüm eksik sayıları)

Doğrulama iki adımdan oluşuyor:
- **Üst sınır:** Çözücünün verdiği hedef el (sertifika) d'ye ulaşılabildiğini kanıtlar.
- **Alt sınır:** Elin 14 − d + 1 taşlık hiçbir alt kümesinin bitmiş bir ele tamamlanamadığı kaba
  kuvvetle denetlenir.

Ayrıntılar için bkz. ADR 0003, madde 6.

```
OKEY_SOLVER_SCALE=280 build/engine/Release/okey_tests --gtest_filter='*NoLargerSubset*'
```

- **El:** 100.800. Üç kaynaktan geliyor:
  - rastgele bitmiş ellerden 0–7 değişimle uzaklaştırılmış eller, dört kural profiliyle;
  - rastgele dağıtılmış 14/15'lik eller;
  - açgözlü botların oyun ortası elleri.
- **Eksik sayısı dağılımı:**

  | d | 0 | 1 | 2 | 3 | 4 | 5 | 6 |
  |---|---|---|---|---|---|---|---|
  | el | 6.478 | 14.613 | 23.754 | 24.905 | 21.896 | 8.742 | 412 |

- **Uyuşmazlık:** 0
- **Süre:** 5 dk 24 sn (20 iş parçacığı)

**Referansın hata yakaladığının kanıtı:** Geliştirme sırasında sınır hesabında gerçek bir hata
çıktı. Bu hata bazı ellerde eksik sayısını 1 fazla veriyordu. Hata geri konunca:
- BFS tabanlı d ≤ 1 testi geçti,
- alt küme referansı hatayı yakaladı.

### Diğer kontroller (20 kat ölçek)

| Test | Ne denetliyor | Sonuç |
|---|---|---|
| `CertificatesAreValidOnManyHands` | Her çözümün hedef eli fiziksel ve geçerli; tutulan + artan = el. Dört profil; dağıtım ve oyun ortası elleri | ✅ |
| `MatchesReferenceUpToOne` | BFS referansı (`finish_options` ile) d ≤ 1 için birebir | ✅ |
| `MatchesReferenceUpToTwoOnSample` | BFS referansı d = 2 örneklemi | ✅ |
| `FifteenTileZeroMatchesFinishOptions` | 15'lik elde d = 0 ⇔ bitiren atış var | ✅ |
| `FifteenEqualsBestDiscard` | d(15'lik) = en iyi atıştan sonraki d | ✅ |
| `OneSwapChangesDeficiencyByAtMostOne` | Tek değişim d'yi en çok 1 değiştirir | ✅ |
| `ImprovingTilesProperty` | d = 1 ellerde ilerleten taşlar = bitiren taşlar | ✅ |

### Elle hazırlanmış zor vakalar

Plandaki vakaların hepsi var:
- çift okey (iki okeyin de tutulması),
- sahte okeyin okey değerinde kullanılması (ve joker sayılmaması),
- 12-13-1 (profile göre) ve geçersiz 13-1-2,
- 4'lü per ile seri çakışması (M3–M7, K3–K7, S5 M5 Si5 K5),
- çift ve normal yol eşitliği (eşitlikte normal yol, iki değer de raporlanır),
- çift yolunda okey tamamlama kuralı,
- çift yolunun profille kapatılması.

## Mikro kıyaslama (`okey_bench 0 solver`)

İki koşudan ikincisi:

| Ölçüm | n | Ortalama | p50 | p99 | p99,9 | En kötü |
|---|---|---|---|---|---|---|
| `solve_hand`, dağıtım, 15 taş | 20.000 | 14,6 µs | 12,8 | 38,4 | 65,2 | 189,7 |
| `solve_hand`, dağıtım, 14 taş | 20.000 | 12,6 µs | 11,4 | 30,4 | 52,9 | 215,2 |
| `solve_hand`, oyun ortası, 15 taş | 20.000 | 15,0 µs | 12,7 | 46,6 | 76,3 | 262,6 |
| `improving_tiles`, oyun ortası, 14 taş | 2.000 | 463,6 µs | 401,5 | 1.310,5 | 2.302,1 | 2.385,9 |

**Gelişim:** İlk sürüm, eksik slot biçimlerini dallarda açıyordu ve sınırı zayıftı:
- ortalama 1.372 µs, p99 8.531 µs;
- çok çiftli bir elde tek çözüm 7 ms.

Yapı sınıfı ertelemesi ve taş başına oran sınırıyla iki sürüm karşılaştırması:

| | Ortalama | p99 |
|---|---|---|
| İlk sürüm | 1.372 µs | 8.531 µs |
| Son sürüm | 14,6 µs | 38,4 µs |

Yaklaşık 95 kat ve 220 kat hızlanma.

`improving_tiles` 53 tam çözüm yapıyor. Tek çağrısı yaklaşık 0,5 ms, bu bir hamle kararı için
yeterli. Faz 3'te bütün atış adayları için çağrılacaksa artımlı hale getirilecek.

## Test kapsamı

- **C++ (GoogleTest):** 112 test. Bunların 26'sı yeni el çözücü testleri:
  - 15 elle hazırlanmış vaka,
  - ilerleten taşlar ve ıstaka için 3 test,
  - 8 özellik / referans testi.

  Rastgele kazanan el üreticisi `test_util.hpp`'ye taşındı; `test_win.cpp` de onu kullanıyor.
- **Python (pytest):** 39 test. Bunların 8'i yeni el çözücü bağlama testleri:
  - sözlük çıktısı, ıstaka, ilerleten taşlar,
  - çift yolu ve profil,
  - toplu çağrı,
  - geçersiz girdiler.

## Sonraki faza notlar

- Çözücü görünmeyen taşları bilmiyor. Bir taş "ilerletiyor" ama tüm kopyaları görünmüşse Faz 3'ün
  takipçisi onu elemeli.
- Çift ve normal yol eşitliğinde puan farkı (4'e karşı 2) Faz 3'ün değerlendirmesine bırakıldı.
- Telefon gecikmesi ilk gerçek cihaz derlemesinde (Faz 7) ölçülecek. Çözücü JSI modülüne o fazda
  bağlanacak.
