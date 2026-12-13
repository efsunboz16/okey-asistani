# ADR 0001 — Faz 0 altyapı kararları

- **Tarih:** 2026-12-13
- **Durum:** Kabul edildi

## Bağlam

Faz 0'da bir C++ çekirdeği hem Python'dan (simülasyon, ayar) hem de telefondan
(React Native) çağrılabilir hale getirmek gerekiyor. Geliştirme makinesi Windows.

## Kararlar

### 1. Kural profili C++ içinde okunmaz
`rules/<profil>.yaml` Python'da (`sim/rules.py`) ve ileride uygulamada okunur.
C++ tarafında aynı alanlara sahip bir `RulesProfile` yapısı vardır. Telefona YAML
ayrıştırıcı eklememek için bu yolu seçtik.
`sim/tests/test_rules_profile.py` iki şeyi denetler:
- YAML ile C++ varsayılanları birebir aynı mı,
- her profil alanı `docs/kurallar.md` içinde belgelenmiş mi.

### 2. Python bağlantısı: pybind11 + scikit-build-core + uv
`uv sync`, C++ çekirdeğini `okey_engine` modülü olarak derleyip kurar.
`tool.uv.cache-keys` ayarı sayesinde C++ kaynakları değişince modül yeniden derlenir.
python.org Python'u MSVC ile derlendiği için Windows'ta eklenti MSVC ile derlenir.
MinGW ABI uyumsuzluğu çıkarır.

### 3. Mobil bağlantı: Expo + "pure C++ Turbo Module"
- Uygulama Expo (SDK 58, React Native 0.88, New Architecture) ile yazılır.
  `android/` ve `ios/` klasörleri prebuild ile üretilir ve git'e girmez (CNG).
- Motor, `app/modules/okey-engine` adlı yerel bir paketle bağlanır. Bu paketin
  `react-native.config.js` dosyası `cxxModuleCMakeListsPath` / `cxxModuleHeaderName`
  alanlarını tanımlar. React Native autolinking, codegen'i ve C++ modülün kaydını
  kendisi üretir. Böylece Kotlin/Java kodu yazılmaz ve `android/` elle düzenlenmez.
- JSI sınıfı `engine/bindings/jsi/` altındadır. Çekirdek kaynak listesi
  `engine/sources.cmake` ile CMake, pybind11 ve Android derlemesi arasında ortaktır.
- **Geçici çözüm (Windows):** React Native 0.88 gradle eklentisi, pure C++ bağımlılığın
  codegen CMake yolunu Windows'ta ters eğik çizgiyle yazıyor. Sondaki `\"` tırnağı
  kaçırdığı için CMake ayrıştırma hatası çıkıyor. Bu yüzden `react-native.config.js`
  içinde `cmakeListsPath` açıkça verildi; Expo autolinking bu yolu `/` ile normalize ediyor.
  React Native bu hatayı düzeltirse alan kaldırılabilir.
- **Android 37 (geliştirme):** Dev client açılışta "yakındaki cihazlar"
  (`ACCESS_LOCAL_NETWORK`) izni ister. Emülatörde izin reddedilince Metro'ya
  (`ws://10.0.2.2:8081`) bağlanamadı; izin verilince bağlandı. Geliştirmede bu izni
  vermek gerekiyor. Bu izin yalnızca dev client'ın Metro'yu bulması için isteniyor;
  ileride ikinci ekran modu (Faz 11) da yerel ağ iznine gerçekten ihtiyaç duyacak.

### 4. iOS ertelendi
iOS derlemesi Mac (Xcode) ister, geliştirme makinesi ise Windows. Faz 0'ın iOS ayağı,
`okey-engine` paketine bir podspec eklenerek Mac'te veya EAS Build ile yapılacak.
`react-native.config.js` içinde `ios: null` bu yüzden bilinçli olarak bırakıldı.

### 5. CI: GitHub Actions
Dört iş tanımlıdır:
- `engine`: GoogleTest,
- `python`: pytest + ruff,
- `app`: ESLint + tsc,
- `android`: prebuild + assembleDebug ile JSI modülünün derlendiğinin kanıtı.

## Sonuçlar

- C++ ile yazılan her yeni motor dosyası `engine/sources.cmake` listesine eklenmelidir.
- JS'e açılan her yeni motor fonksiyonu için iki yer güncellenir:
  - `NativeOkeyEngine.ts` (spec),
  - `OkeyEngineModule.{h,cpp}`.
