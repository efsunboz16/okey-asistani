# Okey Asistanı — mobil uygulama

Expo (SDK 58) + React Native 0.88 + TypeScript. C++ motor, `modules/okey-engine`
yerel paketi üzerinden JSI ile bağlanır (bkz. [ADR 0001](../docs/kararlar/0001-faz0-altyapi.md)).

Faz 7, manuel girişli MVP'dir ([ADR 0008](../docs/kararlar/0008-faz7-mobil-mvp.md),
[rapor](../docs/raporlar/faz7.md)). Taşlar ve olaylar dokunarak girilir; motor sıra sende iken önerini
verir ve sesli okur.

## Kod düzeni

| Yol | İçerik |
|---|---|
| `App.tsx` | Ekran geçişleri, ayarlar, oturumun kaydı |
| `src/engine/` | Yerel motor çağrılarının sarmalayıcısı ve JSON türleri. Karar arka planda hesaplanır; `runner.ts` aynı anda tek hesap çalıştırır ([ADR 0013](../docs/kararlar/0013-faz12-motor-arka-planda.md)) |
| `src/guide/` | Saf TypeScript yönlendirme: bant metni, vurgu hedefi, ıstaka taşımaları (Faz 11) |
| `src/model/` | Saf TypeScript: taş kodlaması, oturum (olay günlüğü), Türkçe metinler. Testleri `*.test.ts` |
| `src/storage/` | `expo-file-system` ile oyun günlükleri (`<belgeler>/oyunlar/<id>.json`), ayarlar, kamera bölgeleri, gözlem kayıtları ve düzeltmeler |
| `src/vision/` | Saf TypeScript kamera takibi (Faz 10): bölgeler, iz takibi, olay çıkarımı, sorular |
| `scripts/eval-events.ts` | Sentetik oyun gözlemlerini `src/vision/` ile oynatıp olayları ölçer (`vision/README.md`) |
| `src/ui/` | Bileşenler ve ekranlar |

Masa durumu her olaydan sonra C++ tarafında olaylardan baştan kurulur (`okey::Table`). Uygulama
yalnız olay günlüğünü tutar.

## Android'de çalıştırma

Gereksinimler: Android SDK + NDK, JDK 17. `ANDROID_HOME` ortam değişkeni ayarlı olmalı.

```sh
npm install
npm run android          # prebuild + derleme + cihaza/emülatöre kurulum
```

`android/` klasörü üretilir ve git'e girmez. Elle düzenlemeyin; yerel ayarları `app.json` ya da
config plugin ile yapın. Yeniden üretmek için: `npx expo prebuild --platform android --clean`.
Yerel bir modül eklendiğinde (ör. `expo-speech`) prebuild ve derleme yeniden yapılmalıdır.

Algı ölçüm ekranı (`modules/okey-vision`, Faz 9) TFLite modellerini ve örnek kırpıntıları
`modules/okey-vision/android/src/main/assets/` altından okur. Bu klasör git'e girmez (veri lisansı
ve boyut). Depo kökünde `python -m vision.perception.appassets` ile üretilir; yoksa ekran hata gösterir,
uygulamanın geri kalanı etkilenmez.

Kamera ile oyun (Faz 10, deneysel): ana ekrandan "Kamerayla oyna". CameraX önizlemesi ve algı hattı
aynı modüldedir. Kamera bölgeleri `<belgeler>/masa-bolgeleri.json`, gözlem kayıtları
`<belgeler>/kayitlar/<oturum>/`, düzeltmeler `<belgeler>/duzeltmeler/` altına yazılır.

Yönlendirme (Faz 11, [ADR 0012](../docs/kararlar/0012-faz11-yonlendirme.md)): oyun ekranının
üstünde tek satır talimat bandı; kamera panelinde atılacak/alınacak taşa vurgu, desteye ok,
ıstakada numaralı taşıma işaretleri. Mantık `src/guide/` altında, Node testli. Ayarlarda büyük yazı,
titreşim ve derin analiz açıkken arama süresi (0,2 / 0,4 / 1 sn).

### Video tekrarı (taşsız deneme)

Kamera yerine sentetik bir oyun videosu oynatılır; algı, takip ve yönlendirme canlıdaki gibi
çalışır. Oyun klasörü `video.mp4` ve `truth.json` içermeli (`vision/data/gamevideo-test/oyun-…`,
`--video` ile üretilenler). Telefona kopyalama:

```sh
D=/sdcard/Android/data/com.okeyasistani.app/files/tekrar
adb shell mkdir -p $D
adb push ../vision/data/gamevideo-test/oyun-01-000 $D/
adb shell chmod -R a+rwX $D               # adb'nin açtığı klasörleri uygulama başka türlü okuyamıyor
```

Git Bash'te yolların çevrilmemesi için `MSYS_NO_PATHCONV=1` gerekir. Uygulamada: "Kamerayla oyna" →
"Video tekrarı" → oyunu seç → "Bu eli kullan" → "Oyunu başlat". Kamerayla oyunda olduğu
gibi sorular cevaplanmazsa olaylar bekler; bu sırada öneri ve vurgu çıkmaz.

Windows notu: Metro'yu `C:\…` yolundan başlatın. Sürücü harfi küçükken (`c:\…`) Metro bağlantılı
yerel paketi (`okey-engine`) çözemiyor.

## Denetimler

```sh
npm run lint
npm run typecheck
npm test                 # src/ altındaki *.test.ts, Node'un yerleşik test koşucusu (Node ≥ 22.18)
```

## iOS

Mac gerektirir; henüz yapılandırılmadı (ADR 0001 madde 4, ADR 0008: Faz 7'de ertelendi).
