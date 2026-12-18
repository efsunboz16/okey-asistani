# ADR 0013 — Faz 12: motor arka planda ve projenin kapanışı

- **Tarih:** 2026-12-17
- **Durum:** Kabul edildi (2026-12-17).

## Bağlam ve amaç

Faz 12 planı: uçtan uca entegrasyon, saha testi, uzun oturum, düşük güç modu, ayarlar ve yayın.
Kullanıcının kararları:
- **Uygulamayı kendisi kullanacak, mağazaya konmayacak.** Mağaza metinleri, imzalama ve simge
  kapsam dışı.
- **Dayanıklılık testi gerekmiyor.** Kısa sürecek işler yapılıp proje bitirilecek. README, projeyi
  görsellerle anlatacak.
- Yeni sürüm telefona kurulup ölçüm ve ekran görüntüleri alınabilir.

Bu fazın kapsamı (kullanıcı "kolay ve kısa olanları yap" dedi; seçim benim):
1. Motor arka planda (aşağıdaki tasarım).
2. Faz 11'den kalan küçük kusurlar:
   - Motor hata verirse bant "Hesaplanıyor…" yerine hatayı söyler (Faz 11 #7).
   - Video bitince vurgu ve oklar söner (Faz 11 #8).
   - "Video tekrarı" düğmesi kurulum rehberinin üstünde, kaydırmadan görünür.
3. Ana ekranda V3 arama süresi seçimi: 200 / 400 / 1000 ms (varsayılan 400).
4. Kök README baştan:
   - ne yaptığı, mimari şeması (Mermaid), telefondan ekran görüntüleri;
   - fazların sonuçları;
   - gizlilik notu ve sürüm notları.

Bugün kamera (CameraX) ve algı (Kotlin yürütücüsü) kendi iş parçacıklarında çalışıyor. Motor ise
JS iş parçacığında eşzamanlı çağrılıyor (`OkeyEngine.analyze`):
- Derin analiz (V3, 400 ms bütçe) seçiliyken her kararda JS ~400 ms durur.
- Bu sürede dokunuşlar, kamera gözlemlerinin işlenmesi, vurgu animasyonu ve bant bekler.
- Kamerayla oyunda bu, karar anında kareleri biriktirir.

**Amaç:** karar hesabı JS iş parçacığını bekletmesin.

## Hedefler ve hedef olmayanlar

Hedefler:
- Kararlı hesap (motor modu verilen `analyze`) ayrı bir iş parçacığında. JS sonucu Promise olarak
  alır.
- Hesap sürerken yeni olay gelirse eski sonuç kullanılmaz. Aynı anda en çok bir hesap çalışır;
  bittiğinde en son durum yeniden hesaplanır.
- Ölçüm: karar sırasında JS'in en uzun bekleyişi.

Hedef olmayanlar:
- Durum kurma çağrısı (motor modu verilmeyen `analyze`) eşzamanlı kalır. Yalnız olayları oynatır,
  hızlıdır; ekran onu hemen çizmek ister.
- Algı hattının (izleyici, durum makinesi) JS'ten çıkarılması.
- Hesabı yarıda kesme. V3 en çok ~400 ms sürer; sonuç eskiyse atılır.
- iOS.

## Yaklaşımlar

1. **C++ modülüne `analyzeAsync` (seçilen):**
   - Saf C++ TurboModule'e Promise döndüren bir yöntem eklenir.
   - Girdiler JS iş parçacığında okunur. Hesap ayrı bir `std::thread`'de yapılır.
   - Sonuç React Native'in `AsyncPromise`'iyle JS'e döner. `AsyncPromise` her iş parçacığından
     çözülebilir; RN 0.88'de var.
   - Yeni bağımlılık yok.
2. **Worklet ya da arka plan JS kütüphanesi** (ör. react-native-worklets): motor yine JSI
   üzerinden çağrılır ama ikinci bir JS çalışma ortamı gerekir. Yeni bağımlılık, kazanç yok.
3. **Kotlin modülünden çağırmak:** motoru okey-vision'a JNI ile bağlayıp Kotlin iş parçacığında
   çalıştırmak. İkinci bir köprü ve çift derleme; gereksiz.

## Tasarım

**C++ (`engine/bindings/jsi/OkeyEngineModule`):**
- `analyzeAsync(gosterge, startingSeat, hand, events, engine, budgetMs, threads): Promise<string>`.
- Doğrulama ve dönüştürme, `analyze` ile aynı ortak yardımcıdan geçer. Geçersiz girdi Promise'i
  reddeder.
- İş parçacığı: her çağrıda bir `std::thread`, `detach`.
  - Kopyalanmış girdileri ve `AsyncPromise`'i taşır.
  - `analyze_table_json`'u çağırır, sonucu `resolve` eder. C++ istisnası `reject` olur.

**TS:**
- Spec'e yöntem eklenir: `app/modules/okey-engine/src/NativeOkeyEngine.ts`.
- `src/engine/index.ts`'e `analyzeTableAsync(setup, events, mode): Promise<AnalyzeResult>` eklenir.
- Yeni saf modül `src/engine/runner.ts` (`DecisionRunner`), Node testli:
  - `request(key, job)`: en çok bir iş çalışır. Çalışırken gelen istek yalnız "en son istek"
    olarak saklanır; eski bekleyenin yerini alır.
  - İş bitince sonuç, anahtarı hâlâ en son istekle aynıysa teslim edilir. Değilse atılır ve en son
    istek başlatılır.
  - Anahtar: olay sayısı ve motor modu.
- `GameScreen.decide` bu koşucuyu kullanır. "Düşünüyor…" durumu ve `screenMs` ölçümü korunur.

**Ölçüm:**
- Karar beklenirken 16 ms'lik bir zamanlayıcı JS'in en uzun bekleyişini ölçer (`lagMs`).
- Karar süresi satırına eklenir ("Neden?" altında): "arayüz en çok X ms bekledi".
- Telefonda V3 ile video tekrarında, öncesi (eşzamanlı, bir kez ölçülür) ve sonrası
  karşılaştırılır.
- **Hedef:** V3 kararlarında `lagMs` p90 ≤ 50 ms. Önce ~400 ms beklenir.

## Riskler

- Uygulama hesap sürerken yeniden yüklenirse (yalnız geliştirmede) `resolve` ölmüş bir çalışma
  ortamına gider. `AsyncPromise` bunu `CallInvoker` üzerinden yapar; kabul edilir.
- V3, 4 iş parçacığı kullanır, algı da kendi iş parçacığında. Aynı anda tek hesap kuralı CPU'yu
  aşırı yüklemez.

## Uygulayıcıya bırakılanlar

- Ortak doğrulama yardımcısının biçimi.
- `lagMs` metninin tam ifadesi.

## Ertelenenler

- 1 saatlik dayanıklılık testi ve düşük güç modu (kullanıcı gerek görmedi).
- Kural profili seçimi: motorun masa çözümleme çağrısına profil yolu açılmalı. Kısa değil.
- İkinci ekran.
- Hata raporu paylaşma.
- 50 saha oyunu kriteri (taş takımı gerekir).
- Mağaza yayını (kullanıcı istemiyor).

## Uygulama notları (2026-12-18)

- TS'te asenkron çağrının adı `decideTable`; `analyzeTable` yalnız durumu kurar ve eşzamanlı kaldı.
- Anahtar, olay sayısı yerine olayların içeriği, motor modu ve süre bütçesidir. Geri alıp aynı sayıda
  başka olay girilince eski sonuç böylece kullanılmaz.
- Ölçüm telefonda değil emülatörde yapıldı; eşzamanlı sürümün bekleyişi ayrıca ölçülmedi. Sonuç:
  [Faz 12 raporu](../raporlar/faz12.md).
- Sürüm notu yazılmadı; README'deki faz tablosu bu işi görüyor.
