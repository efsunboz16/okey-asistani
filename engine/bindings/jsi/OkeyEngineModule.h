#pragma once
// React Native "pure C++ Turbo Module": C++ motoru JSI üzerinden JS'e açar.
// Spec: app/modules/okey-engine/src/NativeOkeyEngine.ts
// Autolinking, sınıf adını başlık adıyla aynı bekler (OkeyEngineModule.h ->
// facebook::react::OkeyEngineModule) ve kaydı kModuleName ile yapar.

#include <OkeyEngineSpecJSI.h>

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
};

}  // namespace facebook::react
