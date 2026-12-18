#include "OkeyEngineModule.h"

#include <cmath>
#include <exception>
#include <thread>
#include <utility>
#include <vector>

#include "okey/table.hpp"
#include "okey/tile.hpp"
#include "okey/version.hpp"

namespace facebook::react {

namespace {

// JS sayı dizisini tam sayılara çevirir; tam sayı olmayan ya da [lo, hi] dışındaki değerde hata.
std::vector<int> int_array(jsi::Runtime& rt, const jsi::Array& a, int lo, int hi, const char* what) {
  const std::size_t n = a.size(rt);
  std::vector<int> out;
  out.reserve(n);
  for (std::size_t i = 0; i < n; ++i) {
    const jsi::Value v = a.getValueAtIndex(rt, i);
    const double d = v.isNumber() ? v.asNumber() : NAN;
    if (!(d >= lo && d <= hi) || d != std::floor(d)) {
      throw jsi::JSError(rt, std::string(what) + ": geçersiz değer");
    }
    out.push_back(static_cast<int>(d));
  }
  return out;
}

struct ParsedTable {
  okey::TableSetup setup;
  std::vector<okey::TableInput> inputs;
};

// JS girdisini denetler ve kopyalar. Yalnız JS iş parçacığında çağrılır.
ParsedTable parse_table(jsi::Runtime& rt, int gosterge, int startingSeat, const jsi::Array& hand,
                        const jsi::Array& events) {
  if (!okey::is_valid_tile(gosterge)) {
    throw jsi::JSError(rt, "gösterge 0..52 olmalı");
  }
  ParsedTable out;
  okey::TableSetup& setup = out.setup;
  setup.gosterge = static_cast<okey::Tile>(gosterge);
  setup.starting_seat = startingSeat;
  for (int t : int_array(rt, hand, 0, okey::kNumTileTypes - 1, "hand")) {
    setup.hand.push_back(static_cast<okey::Tile>(t));
  }
  const std::vector<int> flat = int_array(rt, events, -1, 255, "events");
  if (flat.size() % 3 != 0) {
    throw jsi::JSError(rt, "events: [tür, koltuk, taş] üçlüleri olmalı");
  }
  std::vector<okey::TableInput>& inputs = out.inputs;
  inputs.reserve(flat.size() / 3);
  for (std::size_t i = 0; i < flat.size(); i += 3) {
    // Tanımsız tür Aborted olarak geçer; Table onu "girilemez" diye reddeder.
    const int type = flat[i] >= 0 && flat[i] <= static_cast<int>(okey::EventType::Aborted)
                         ? flat[i]
                         : static_cast<int>(okey::EventType::Aborted);
    inputs.push_back({static_cast<okey::EventType>(type), flat[i + 1], flat[i + 2]});
  }
  return out;
}

}  // namespace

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

std::string OkeyEngineModule::analyze(jsi::Runtime& rt, int gosterge, int startingSeat, jsi::Array hand,
                                      jsi::Array events, std::string engine, double budgetMs, int threads) {
  const ParsedTable t = parse_table(rt, gosterge, startingSeat, hand, events);
  return okey::analyze_table_json(t.setup, t.inputs, engine, budgetMs, threads);
}

AsyncPromise<std::string> OkeyEngineModule::analyzeAsync(jsi::Runtime& rt, int gosterge, int startingSeat,
                                                         jsi::Array hand, jsi::Array events, std::string engine,
                                                         double budgetMs, int threads) {
  ParsedTable table = parse_table(rt, gosterge, startingSeat, hand, events);
  AsyncPromise<std::string> promise(rt, jsInvoker_);
  // AsyncPromise her iş parçacığından çözülebilir; sonucu JS'e CallInvoker taşır.
  std::thread([promise, table = std::move(table), engine = std::move(engine), budgetMs, threads]() mutable {
    try {
      promise.resolve(okey::analyze_table_json(table.setup, table.inputs, engine, budgetMs, threads));
    } catch (const std::exception& e) {
      promise.reject(Error(e.what()));
    } catch (...) {
      promise.reject(Error("motor hatası"));
    }
  }).detach();
  return promise;
}

}  // namespace facebook::react
