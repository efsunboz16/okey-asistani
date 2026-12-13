// Pure C++ Turbo Module: android/ altında build.gradle veya manifest yok;
// autolinking CMake hedefini doğrudan uygulamanın yerel derlemesine bağlar.
module.exports = {
  dependency: {
    platforms: {
      android: {
        cxxModuleCMakeListsModuleName: 'okey_engine_jsi',
        cxxModuleCMakeListsPath: 'CMakeLists.txt',
        cxxModuleHeaderName: 'OkeyEngineModule',
        // Geçici çözüm (RN 0.88 gradle eklentisi, Windows): bu alan boşken eklenti
        // uygulamanın ürettiği codegen yolunu ters eğik çizgiyle yazıyor ve sondaki
        // `\"` CMake'te tırnağı kaçırıyor. Aynı yolu açıkça verince Expo autolinking
        // onu `/` ile normalize ediyor. Yol, sourceDir'e (bu paketin android/ klasörü)
        // görelidir ve uygulamanın app/android/app/build altındaki codegen çıktısını gösterir.
        cmakeListsPath:
          '../../../android/app/build/generated/source/codegen/pureCxx/OkeyEngineSpec/jni/CMakeLists.txt',
      },
      // iOS: Mac gerektirir; podspec ile eklenecek (bkz. docs/kararlar/0001).
      ios: null,
    },
  },
};
