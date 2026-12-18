#pragma once
// React Native "pure C++ Turbo Module": C++ motoru JSI üzerinden JS'e açar.
// Spec: app/modules/okey-engine/src/NativeOkeyEngine.ts
// Autolinking, sınıf adını başlık adıyla aynı bekler (OkeyEngineModule.h ->
// facebook::react::OkeyEngineModule) ve kaydı kModuleName ile yapar.

#include <OkeyEngineSpecJSI.h>
#include <react/bridging/Promise.h>

#include <memory>
#include <string>

namespace facebook::react {

class OkeyEngineModule : public NativeOkeyEngineCxxSpec<OkeyEngineModule> {
 public:
  explicit OkeyEngineModule(std::shared_ptr<CallInvoker> jsInvoker);

  std::string engineVersion(jsi::Runtime& rt);
  std::string hello(jsi::Runtime& rt, std::string who);
  int okeyFromGosterge(jsi::Runtime& rt, int gosterge);
  std::string tileName(jsi::Runtime& rt, int tile);
  // Faz 7: elle girilen masa. events: [tür, koltuk, taş] üçlüleri (tür = okey::EventType değeri).
  // Dönüş okey::analyze_table_json'un JSON metni.
  std::string analyze(jsi::Runtime& rt, int gosterge, int startingSeat, jsi::Array hand, jsi::Array events,
                      std::string engine, double budgetMs, int threads);
  // Faz 12 (ADR 0013): analyze ile aynı, hesap ayrı iş parçacığında. Geçersiz girdi hemen hata atar.
  AsyncPromise<std::string> analyzeAsync(jsi::Runtime& rt, int gosterge, int startingSeat, jsi::Array hand,
                                         jsi::Array events, std::string engine, double budgetMs, int threads);
};

}  // namespace facebook::react
