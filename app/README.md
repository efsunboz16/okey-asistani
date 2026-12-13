# Okey Asistanı — mobil uygulama

Expo (SDK 58) + React Native 0.88 + TypeScript. C++ motor, `modules/okey-engine`
yerel paketi üzerinden JSI ile bağlanır (bkz. [ADR 0001](../docs/kararlar/0001-faz0-altyapi.md)).

## Android'de çalıştırma

Gereksinimler: Android SDK + NDK, JDK 17. `ANDROID_HOME` ortam değişkeni ayarlı olmalı.

```sh
npm install
npm run android          # prebuild + derleme + cihaza/emülatöre kurulum
```

`android/` klasörü üretilir ve git'e girmez. Elle düzenlemeyin; yerel ayarları
`app.json` veya config plugin ile yapın. Yeniden üretmek için:
`npx expo prebuild --platform android --clean`.

## Denetimler

```sh
npm run lint
npm run typecheck
```

## iOS

Mac gerektirir; henüz yapılandırılmadı (ADR 0001, madde 4).
