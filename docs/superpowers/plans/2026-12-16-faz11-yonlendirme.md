# Faz 11 Yönlendirme Arayüzü — Uygulama Planı

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Amaç:** Okey bilmeyen biri ekrana ve sese bakarak doğru hamleyi yapabilsin. Bunun için:
- uyarı bandı,
- kamera üstü vurgular,
- ıstaka okları,
- titreşim,
- "Neden?" bölümü.

Taş takımı olmadan sınamak için de video tekrar modu kurulur.

**Mimari:**
- Talimat, hedef ve ıstaka taşımaları saf TypeScript'tir (`app/src/guide/`) ve Node testlidir.
- RN bileşenleri bunları çizer.
- Kotlin `OkeyCameraView`, kamera yerine bir video dosyasından kare üretebilir; aynı `Perception` ile.
- Vurgu isabeti sentetik test setinde Node betiğiyle ölçülür.

**Teknoloji:** TypeScript (Node `--test`), React Native (Expo SDK 58), Kotlin (CameraX, MediaMetadataRetriever), Python (gamevideo).

**Tasarım:** [docs/kararlar/0012-faz11-yonlendirme.md](../../kararlar/0012-faz11-yonlendirme.md)

## Genel kısıtlar

- Yeni bağımlılık yok. Titreşim: `Vibration` (react-native). `VIBRATE` izni manifestte zaten var.
- Animasyonlar yalnız `opacity` ve `transform`, `useNativeDriver: true`.
- Renk her vurguda bir şekil ya da simgeyle birlikte:
  - atış: kırmızı çerçeve + "✕",
  - alış: yeşil çerçeve + "▲ AL",
  - çekiş: mavi kesikli çerçeve + "▼ ÇEK",
  - oklar: sarı, numaralı.
- Istaka okları en çok 3 taşıma gösterir, yalnız sıra bende değilken.
- Vurgu çizilmez: hedef izin güveni < `ASK_CONF` (0,99) ise ya da hedef ize ait cevaplanmamış soru varsa.
- Python dosyaları LF; `ruff` temiz.
- Bitti sayılmak için: `npm run lint`, `npm run typecheck` ve `npm test` geçmeli.
- Üretilmiş `app/android/` elle düzenlenmez. `modules/okey-vision/android/` bizimdir.
- Commit sonu: `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`.
- Telefona yeni kurulumdan önce kullanıcıya sorulur.

## İnceleme odağı

1. **Istaka okuması motorun eliyle uyuşmuyor** (yanlış okuma, eksik taş). Taşıma önerisi yanlış taşı oynatmamalı. 2'den çok uyuşmazlıkta `rackMoves` boş döner. Test Görev 4'te.
2. **Atılacak taşın iki kopyası ıstakada.** Güveni yüksek olan seçilir; ikisi de isabet sayılır. Test Görev 3 ve 5'te.
3. **Alınacak taş görünmüyor ya da etiketi farklı** (atık yığını örtülü). Vurgu çizilmez, bant kalır. Test Görev 3'te.
4. **Karar yokken** (hesaplanıyor) ya da oyun bitmişken. Bant "Hesaplanıyor…" ya da "Oyun bitti" der; vurgu yok. Test Görev 2'de.
5. **Video bitti ya da dosya bozuk.** `onReplayEnd` ya da `onCameraError` gelir. Panel "Video bitti" ya da hata gösterir, çökmez. Telefonda Görev 8'de denenir.

---

### Görev 1: Görülen taşa kutu

**Dosyalar:**
- Değiştir: `app/src/vision/table.ts` (`Seen`), `app/src/vision/pipeline.ts` (`snapshot`)
- Test: `app/src/vision/pipeline.test.ts`

**Arayüz:**
- Üretir: `Seen { track; tile; conf; box?: Box }`. `box` normalize `[x, y, w, h]` (0–1). Tablo testleri kutusuz `Seen` kurabilsin diye isteğe bağlıdır.

- [ ] **Adım 1:** `pipeline.test.ts`'e test ekle: `'snapshot kutuyu normalize verir'`.
  - 640×480 gözlemde `[64, 240, 32, 48]` kutulu taş iki kare verilir.
  - `snapshot()` içindeki `Seen.box` `[0.1, 0.5, 0.05, 0.1]` olmalı (her biri ±1e-9).
- [ ] **Adım 2:** `npm test` → yeni test FAIL.
- [ ] **Adım 3:** `snapshot()` içinde `box: [b[0]/w, b[1]/h, b[2]/w, b[3]/h]` ekle.
- [ ] **Adım 4:** `npm test` → hepsi PASS.
- [ ] **Adım 5:** commit: `Faz 11: görülen taşa normalize kutu`.

### Görev 2: Talimat modeli

**Dosyalar:**
- Oluştur: `app/src/guide/guide.ts`
- Test: `app/src/guide/guide.test.ts`

**Arayüz:**
- Kullanır: `TableState`, `EngineDecision` (`src/engine/types.ts`), `ME`, `SEAT_NAMES`, `tileName`, `tileTitle`.
- Üretir:
  - `Guide` birleşim tipi: ADR 0012 §3'teki gibi (`bekle | cek | al | at | bitir | goster | bitti`).
  - `guideFor(state: TableState, decision: EngineDecision | null): Guide | null`
  - `bannerText(g: Guide | null): string`
  - `GUIDE_TONE: Record<Guide['kind'], 'gri' | 'mavi' | 'yesil' | 'kirmizi' | 'altin'>`

- [ ] **Adım 1:** testleri yaz.
  - `outcome !== 'devam'` → `{kind:'bitti'}`.
  - `turnSeat === 1` → `{kind:'bekle', seat:1}`. Banner: `"Bekle — sıra Sağ'da"`.
  - Benim sıram, karar null → `null`. Banner: `"Hesaplanıyor…"`.
  - Karar → talimat:
    - `draw` → `cek` → `"Ortadan çek"`
    - `take`, taş 6 → `al` → `"Soldakini al: sarı 7"`
    - `discard`, taş 45 → `at` → `"Kırmızı 7 at"`
    - `finish`, taş = `state.okey` → `bitir` (`okey: true`) → `"BİTİR — okeyi ortaya at"`
    - `finish`, başka taş → `"BİTİR — sarı 3 ortaya at"`
    - `gosterge` → `"Göstergeyi göster"`
  - `bitti` → `"Oyun bitti"`.
- [ ] **Adım 2:** `npm test` → FAIL (modül yok).
- [ ] **Adım 3:** `guide.ts`'i yaz. Tonlar:
  - `bekle` gri, `cek` mavi, `al` yeşil, `at` kırmızı,
  - `bitir` ve `goster` altın, `bitti` gri.
- [ ] **Adım 4:** `npm test` → PASS.
- [ ] **Adım 5:** commit: `Faz 11: talimat modeli ve bant metinleri`.

### Görev 3: Kamera hedefleri

**Dosyalar:**
- Oluştur: `app/src/guide/targets.ts`
- Test: `app/src/guide/targets.test.ts`

**Arayüz:**
- Kullanır: `Guide` (Görev 2), `Snapshot`/`Seen` (Görev 1), `ASK_CONF`, `Zones`, `Quad`.
- Üretir:
  - `type Target = { kind: 'at' | 'al'; track: number; box: Box } | { kind: 'cek'; quad: Quad }`
  - `targetsFor(g: Guide | null, s: Snapshot, zones: Zones, asked: ReadonlySet<number>): Target[]`
    - `asked`: cevaplanmamış soruların iz kimlikleri.

- [ ] **Adım 1:** testleri yaz.
  - **at, tek kopya:** ıstakada taş 45, `conf` 0,999 → bir `at` hedefi, o izin kutusu.
  - **at, iki kopya:** `conf` 0,995 ve 0,999 → güveni 0,999 olan iz.
  - **at, düşük güven:** tek kopya `conf` 0,9 → `[]`.
  - **at, soru bekliyor:** `asked` iz kimliğini içeriyor → `[]`.
  - **at, taş görünmüyor:** ıstakada taş yok → `[]`.
  - **al:** `piles[3]` içinde etiketi `g.tile` olan iz → `al` hedefi. Etiket farklıysa `[]`.
  - **cek:** `zones.deste` → `{kind:'cek', quad}`. Deste bölgesi yoksa `[]`.
  - **bitir:** `at` gibi davranır, `kind: 'at'`.
  - **bekle, goster, bitti, null** → `[]`.
- [ ] **Adım 2:** `npm test` → FAIL.
- [ ] **Adım 3:** `targets.ts`'i yaz.
- [ ] **Adım 4:** `npm test` → PASS.
- [ ] **Adım 5:** commit: `Faz 11: kamera hedefleri (yanlış taşı gösterme)`.

### Görev 4: Istaka taşımaları

**Dosyalar:**
- Oluştur: `app/src/guide/rackMoves.ts`
- Test: `app/src/guide/rackMoves.test.ts`

**Arayüz:**
- Üretir:
  - `type Move = { track: number; tile: number; after: number | null }`
    - `after`: taşın sağına konacağı izin kimliği; `null` = en başa.
  - `rackMoves(current: readonly Seen[], layout: readonly number[][], max = 3): Move[]`
    - `current`: fiziksel sıra (üst kat soldan sağa, sonra alt kat).

**Algoritma** (testlerin belirlemediği kısım):
1. Hedef dizi = `layout.flat()`.
2. Uyuşmazlık = çoklu küme farkı (`multisetDiff`), iki yöndeki taşların toplamı. 2'den büyükse `[]`.
3. Mevcut etiket dizisi ile hedef dizi arasında LCS (dinamik programlama). LCS'deki mevcut izler yerinde kalır.
4. Hedef dizide soldan sağa yürü. LCS dışındaki her hedef taşa, henüz kullanılmamış ve LCS dışında aynı etiketli ilk mevcut izi eşle.
   - Eşlenecek iz yoksa geç (eksik okuma).
   - `after` = hedef dizide bu taştan önceki en yakın taşa eşlenmiş iz. Yoksa `null`.
5. İlk `max` taşımayı döndür.

- [ ] **Adım 1:** testleri yaz.
  - **Zaten dizili** (`current` etiketleri = `layout.flat()`) → `[]`.
  - **Tek yanlış yer:** mevcut `[1,2,4,3]`, layout `[[1,2,3],[4]]` → bir taşıma. LCS `[1,2,4]` ya da `[1,2,3]` olabilir; test, taşıma uygulanınca sıranın `[1,2,3,4]` olduğunu doğrular (yardımcı `applyMoves`, test dosyasında).
  - **Beş yanlış yer** → en çok 3 taşıma; `max=5` ile hepsi uygulanınca sıra hedefe eşit.
  - **Aynı taşın iki kopyası** (`[7,1,7]` → `[[1,7,7]]`) → uygulanınca hedef.
  - **Üç taş uyuşmuyor** → `[]`.
  - **Bir taş eksik okunmuş** → kalan taşlar için taşımalar; çökme yok.
- [ ] **Adım 2:** `npm test` → FAIL.
- [ ] **Adım 3:** `rackMoves.ts`'i yaz.
- [ ] **Adım 4:** `npm test` → PASS.
- [ ] **Adım 5:** commit: `Faz 11: ıstaka taşıma önerisi`.

### Görev 5: Vurgu isabeti ölçümü

**Dosyalar:**
- Değiştir: `vision/synth/gamevideo.py`. `truth["rack_truth"]` = ıstaka her değiştiğinde `{ "t": ms, "slots": [[cx, cy, tile], ...] }`.
  - Merkezler normalize, `_slot_center`'dan; yalnız dolu yuvalar.
- Oluştur: `vision/synth/racktruth.py`. CLI: `python -m vision.synth.racktruth vision/data/gamevideo-test --seed 1`.
  - `game_specs` ile senaryoyu yeniden kurar, `render=False`.
  - `rack_truth`'u mevcut `truth.json`'lara ekler. Algı yeniden koşulmaz.
- Test: `vision/tests/test_gamevideo.py`
- Oluştur: `app/scripts/eval-guide.ts`

**Arayüz:**
- Kullanır: `targetsFor` (Görev 3), `VisionPipeline`, `guideFor` yerine gerçek olay.
- `eval-guide.ts` yöntemi:
  1. Her benim `DISCARD(0, taş)` olayının `t`'sinden önceki son kabul edilmiş kareyi bul.
  2. `targetsFor({kind:'at', tile}, snapshot, zones, asked)` çağır.
  3. Sonucu say:
     - **isabet:** hedef kutunun merkezi, o andaki `rack_truth`'ta aynı taşı taşıyan bir yuvanın merkezine yarım taş genişliğinden yakın.
     - **yanlış:** hedef var ama isabet değil.
     - **çekimser:** hedef yok.
  4. `eval-guide.json` yaz.

- [ ] **Adım 1:** Python testi: `'rack_truth ilk kaydı başlangıç ıstakasıdır'`.
  - `GameVideo` (küçük senaryo) `truth["rack_truth"][0]["slots"]` taşları, `initial` ıstakanın çoklu kümesine eşit.
  - Tüm merkezler 0–1 arasında.
- [ ] **Adım 2:** `uv run --group ml --group vision pytest vision/tests/test_gamevideo.py -q` → FAIL.
- [ ] **Adım 3:** `gamevideo.py`'ye `rack_truth`'u ekle. `racktruth.py`'yi yaz.
- [ ] **Adım 4:** pytest → PASS. `ruff check vision && ruff format --check vision` temiz.
- [ ] **Adım 5:** `python -m vision.synth.racktruth vision/data/gamevideo-test --seed 1` ve `--seed 0` (geliştirme seti) çalıştır.
- [ ] **Adım 6:** `eval-guide.ts`'i yaz.
  - Önce geliştirme setinde çalıştır.
  - Test setinde bir kez çalıştır; sonucu not et (yanlış vurgu hedefi ≤ %2).
- [ ] **Adım 7:** commit: `Faz 11: vurgu isabeti ölçümü`.

### Görev 6: Bant, "Neden?", titreşim, ayarlar

**Dosyalar:**
- Oluştur: `app/src/ui/GuideBanner.tsx`. Büyük bant; ton rengi ve simge (✕ ▲ ▼ ⏸ ★). Yazı boyutu `settings.largeText ? 1.3 : 1` katı.
- Değiştir: `app/src/storage/files.ts`. `Settings`'e `largeText: boolean`, `vibrate: boolean`; varsayılan `false` ve `true`.
  - Eski kayıtlı ayar dosyası eksik alanlarla okunursa varsayılanlarla birleştirilir.
- Değiştir: `app/src/ui/GameScreen.tsx`:
  - Header'ın üstünde `GuideBanner`.
  - `DecisionCard`'da "Neden?" düğmesi (`testID="why"`). Kapalıyken yalnız talimat; açıkken gerekçe, alternatifler, motor ve süre.
  - Titreşim: `turnSeat` bana geçtiği anda, `settings.vibrate` açıksa `Vibration.vibrate(150)`. Önceki `turnSeat` bir ref'te tutulur.
- Değiştir: `app/src/ui/HomeScreen.tsx`. "Büyük yazı" ve "Titreşim" anahtarları (`home-toggle-large`, `home-toggle-vibrate`).
- Test: `app/src/storage/` saf değilse ayar birleştirme işlevini `src/model/settings.ts`'e çıkar ve test et:
  - `mergeSettings(raw: unknown): Settings`
  - Eksik alanlar varsayılan, bozuk girdi varsayılan.

- [ ] **Adım 1:** `mergeSettings` testleri (eksik alan, bozuk JSON nesnesi, tam nesne).
- [ ] **Adım 2:** `npm test` → FAIL.
- [ ] **Adım 3:** `mergeSettings`'i yaz; `files.ts` onu kullansın.
- [ ] **Adım 4:** `npm test` → PASS.
- [ ] **Adım 5:** `GuideBanner`'ı, "Neden?" bölümünü, titreşimi ve ayar anahtarlarını yaz.
- [ ] **Adım 6:** `npm run lint && npm run typecheck && npm test` → temiz.
- [ ] **Adım 7:** commit: `Faz 11: uyarı bandı, Neden?, titreşim, büyük yazı`.

### Görev 7: Kamera üstü katman ve durum çipleri

**Dosyalar:**
- Oluştur: `app/src/ui/GuideOverlay.tsx`.
  - Props: `{ width; height; targets: Target[]; moves: Move[]; boxes: Map<number, Box> }`. `boxes`: iz → normalize kutu, okların uçları için.
  - Atış hedefi titreşir: `Animated.loop`, opaklık 1 ↔ 0,4, 600 ms.
  - Oklar: taş kutusunun merkezinden, `after` izinin kutusunun sağ kenarına yarım taş genişliği ekli noktaya. `after` `null` ise ilk izin solu.
  - Döndürülmüş ince `View` gövde + üçgen uç + numara rozeti (`ZoneOverlay`'deki döndürülmüş kesim yöntemi).
- Değiştir: `app/src/ui/CameraPanel.tsx`:
  - `GuideOverlay`'i `OkeyCameraView` üstüne koy.
  - Durum çipleri:
    - `el` son gözlemdeyse "El kadrajda — bekleniyor",
    - "Algı: iyi" ya da "Algı: n soru bekliyor",
    - "Kaynak: Kamera" ya da "Video: <ad>",
    - "Bölgeler: kayıtlı" (kamera) ya da "Bölgeler: videodan".
  - Yeni props: `guide: Guide | null`, `layout: number[][]`, `myTurn: boolean`, `source?: { name: string; path: string } | null`.
  - Hedefler `targetsFor(guide, pipeline.snapshot(), pipeline.zones, review.askedTracks())` ile bulunur.
  - Taşımalar `myTurn ? [] : rackMoves([...rack[0], ...rack[1]], layout)` ile bulunur.
- Değiştir: `app/src/vision/review.ts`. `askedTracks(): Set<number>` eklenir; testi `review.test.ts`'te.
- Değiştir: `app/src/ui/Rack.tsx`. İsteğe bağlı `arrows?: { from: [number, number]; to: [number, number]; n: number }[]`.
- Değiştir: `app/src/ui/GameScreen.tsx`. Kamera modunda ekrandaki ıstaka fiziksel sırayı (snapshot ıstakası) ve aynı taşımaları gösterir.
  - Taşımalar, katman ile aynı `rackMoves` çıktısıdır; ok konumları ıstaka çiziminde blok/taş indeksinden hesaplanır.

- [ ] **Adım 1:** `review.test.ts`: `'askedTracks cevaplanmamış soruların izleri'`.
  - İki soru → iki iz.
  - Biri cevaplanınca bir iz.
- [ ] **Adım 2:** `npm test` → FAIL. Yaz. PASS.
- [ ] **Adım 3:** `GuideOverlay`, çipler, `Rack` okları ve `GameScreen` bağlantısını yaz.
- [ ] **Adım 4:** `npm run lint && npm run typecheck && npm test` → temiz.
- [ ] **Adım 5:** commit: `Faz 11: kamera üstü vurgular, ıstaka okları, durum çipleri`.

### Görev 8: Video tekrar modu

**Dosyalar:**
- Değiştir: `app/modules/okey-vision/android/src/main/java/com/okeyasistani/vision/OkeyCameraView.kt`:
  - `var source: String?`: video yolu. Değişince yeniden başlat.
  - `source` doluysa CameraX bağlanmaz. Tek iş parçacığında `MediaMetadataRetriever` açılır; `frameMs` `truth.json`'dan değil prop'tan gelir (`frameMs`, varsayılan 150).
  - Döngü:
    1. `i`'nci kareyi `getFrameAtIndex(i)` ile al.
    2. Görüntüyü `ImageView`'a koy (ana iş parçacığında).
    3. `Perception.process(frame, t = i*frameMs)` çağır ve gözlemi gönder.
    4. Gerçek zamanın gerisindeyse `i`'yi geçen süreye göre ilerlet (kare atla).
  - Son karede `onReplayEnd` gönder. Hata olursa `onCameraError`.
  - `active=false` ya da görünüm yok olursa iş parçacığı durur, retriever bırakılır.
- Değiştir: `OkeyVisionModule.kt`.
  - Prop'lar: `source`, `frameMs`; olay: `onReplayEnd`.
  - `AsyncFunction listReplays()`: `getExternalFilesDir("tekrar")` altında `video.mp4` ve `truth.json` olan klasörler.
    - Dönüş: `[{ name, path, truth }]`; `truth` ham JSON metni.
- Değiştir: `app/modules/okey-vision/src/index.ts`.
  - Tipler: `source?`, `frameMs?`, `onReplayEnd?`.
  - `listReplays(): Promise<{ name: string; path: string; truth: string }[]>`.
- Oluştur: `app/src/vision/replay.ts`. `parseReplayTruth(text: string): { zones: Zones; startingSeat: number; frameMs: number; name: string }`. Testi `replay.test.ts`'te.
- Değiştir: `app/src/ui/CameraSetupScreen.tsx`:
  - "Video tekrarı" düğmesi (`testID="replay"`) → liste.
  - Seçilince bölgeler `truth`'tan gelir, adım `read` olur.
  - `OkeyCameraView` `source` ile oynar.
  - `onRead(pipeline, reading, replay)` → başlayan koltuk kurulum ekranına önceden doldurulur.
- Değiştir: `App.tsx`. Tekrar bilgisi kamera oturumuna taşınır; `CameraPanel` aynı `source`'u oynatmaya devam eder.
  - Video kurulumda baştan başlar. Oyuna geçince kaldığı kareden sürmesi için `startAt` (ms) prop'u da eklenir ve kurulumun son karesi verilir.

- [ ] **Adım 1:** `replay.test.ts`.
  - `truth.json` örneği (bölgeler, `starting_seat: 2`, `frame_ms: 150`) → doğru alanlar.
  - Bölgesi eksik metin → hata fırlatır (`'tekrar bilgisi bozuk'`).
- [ ] **Adım 2:** `npm test` → FAIL. Yaz. PASS.
- [ ] **Adım 3:** Kotlin ve TS değişikliklerini yaz.
- [ ] **Adım 4:** `ANDROID_HOME=... ./gradlew :okey-vision:compileDebugKotlin` → BUILD SUCCESSFUL. `npm run lint && npm run typecheck && npm test` → temiz.
- [ ] **Adım 5:** commit: `Faz 11: video tekrar modu (videodan canlı algı)`.

### Görev 9: Telefonda deneme, rapor, yayın

- [ ] **Adım 1:** Kullanıcıya telefona kurulumu sor.
- [ ] **Adım 2:** Onay gelince:
  1. Release derle: `-Pandroid.enableMinifyInReleaseBuilds=false -PreactNativeArchitectures=arm64-v8a`.
  2. Kur.
  3. Test setinin videolu iki oyununu kopyala: `adb push <oyun> /sdcard/Android/data/com.okeyasistani.app/files/tekrar/`.
- [ ] **Adım 3:** Tekrarı baştan sona oynat.
  - Her adımdan sonra ekran görüntüsü al ve çökme kaydına bak. Hata olursa dokunmayı bırak.
  - Kaydet: bant, vurgu, oklar, çipler, video sonu, kare işleme süresi.
- [ ] **Adım 4:** Raporu ve belgeleri güncelle:
  - `docs/raporlar/faz11.md`: kabul tablosu (5 kullanıcı açık, vurgu isabeti, telefonda tekrar), bulgular.
  - ADR 0012 durumu "Kabul edildi".
  - `app/README.md` ve `vision/README.md`'ye tekrar ve `eval-guide` komutları.
- [ ] **Adım 5:** Tüm denetimler:
  - `npm run lint`, `npm run typecheck`, `npm test`
  - `ruff check`, `ruff format --check`
  - yerel `pytest` ve CI benzeri `--group vision` ortamı
  - `compileDebugKotlin`
- [ ] **Adım 6:** Commit, push, CI'yi izle. `faz11-durum.md` belleğini ve `MEMORY.md` satırını yaz.
