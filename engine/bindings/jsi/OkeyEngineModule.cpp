#include "OkeyEngineModule.h"

#include "okey/tile.hpp"
#include "okey/version.hpp"

namespace facebook::react {

OkeyEngineModule::OkeyEngineModule(std::shared_ptr<CallInvoker> jsInvoker)
    : NativeOkeyEngineCxxSpec(std::move(jsInvoker)) {}

std::string OkeyEngineModule::engineVersion(jsi::Runtime& /*rt*/) {
  return okey::engine_version();
}

std::string OkeyEngineModule::hello(jsi::Runtime& /*rt*/, std::string who) {
  return okey::hello(who);
}

int OkeyEngineModule::okeyFromGosterge(jsi::Runtime& rt, int gosterge) {
  if (!okey::is_valid_tile(gosterge) ||
      !okey::is_valid_gosterge(static_cast<okey::Tile>(gosterge))) {
    throw jsi::JSError(rt, "gösterge normal bir taş (0..51) olmalı");
  }
  return okey::okey_from_gosterge(static_cast<okey::Tile>(gosterge));
}

std::string OkeyEngineModule::tileName(jsi::Runtime& rt, int tile) {
  if (!okey::is_valid_tile(tile)) {
    throw jsi::JSError(rt, "taş 0..52 olmalı");
  }
  return okey::tile_name(static_cast<okey::Tile>(tile));
}

}  // namespace facebook::react
