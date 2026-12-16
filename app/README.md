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
| `src/engine/` | Yerel `analyze` çağrısının sarmalayıcısı ve JSON türleri |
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

Windows notu: Metro'yu `C:\…` yolundan başlatın. Sürücü harfi küçükken (`c:\…`) Metro bağlantılı
yerel paketi (`okey-engine`) çözemiyor.

## Denetimler

```sh
npm run lint
npm run typecheck
npm test                 # src/model ve src/vision testleri, Node'un yerleşik test koşucusu (Node ≥ 22.18)
```

## iOS

Mac gerektirir; henüz yapılandırılmadı (ADR 0001 madde 4, ADR 0008: Faz 7'de ertelendi).
