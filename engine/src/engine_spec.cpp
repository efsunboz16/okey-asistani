#include "okey/engine_spec.hpp"

#include <cstdio>
#include <set>
#include <sstream>
#include <stdexcept>

#include "okey/tracker.hpp"

namespace okey {

namespace {

[[noreturn]] void bad(const std::string& spec, const std::string& why) {
  throw std::invalid_argument("geçersiz motor tanımı '" + spec + "': " + why);
}

double to_double(const std::string& spec, const std::string& v) {
  std::size_t pos = 0;
  double x = 0.0;
  try {
    x = std::stod(v, &pos);
  } catch (const std::logic_error&) {
    bad(spec, "sayı değil: " + v);
  }
  if (pos != v.size()) bad(spec, "sayı değil: " + v);
  return x;
}

int to_int(const std::string& spec, const std::string& v) {
  std::size_t pos = 0;
  int x = 0;
  try {
    x = std::stoi(v, &pos);
  } catch (const std::logic_error&) {
    bad(spec, "tam sayı değil: " + v);
  }
  if (pos != v.size()) bad(spec, "tam sayı değil: " + v);
  return x;
}

bool to_bool(const std::string& spec, const std::string& v) {
  if (v == "0") return false;
  if (v == "1") return true;
  bad(spec, "0 ya da 1 olmalı: " + v);
}

std::string num(double x) {
  char buf[32];
  std::snprintf(buf, sizeof buf, "%.12g", x);
  return buf;
}

// v1 anahtarı mı? Uyguladıysa true.
bool set_v1(EngineParams& p, const std::string& spec, const std::string& k, const std::string& v) {
  if (k == "w1") p.w_deficiency = to_double(spec, v);
  else if (k == "w2") p.w_ukeire = to_double(spec, v);
  else if (k == "w3") p.w_danger = to_double(spec, v);
  else if (k == "take") p.take_margin = to_int(spec, v);
  else return false;
  return true;
}

bool set_v2(EngineV2Params& p, const std::string& spec, const std::string& k, const std::string& v) {
  if (set_v1(p.base, spec, k, v)) return true;
  if (k == "wait") p.wait_weight = to_double(spec, v);
  else if (k == "def") p.defense_threshold = to_double(spec, v);
  else if (k == "live") p.live_ukeire = to_bool(spec, v);
  else if (k == "late") p.danger_late = to_double(spec, v);
  else return false;
  return true;
}

bool set_v3(EngineV3Params& p, const std::string& spec, const std::string& k, const std::string& v) {
  if (set_v2(p.base, spec, k, v)) return true;
  if (k == "K") p.candidates = to_int(spec, v);
  else if (k == "worlds") p.mc.worlds = to_int(spec, v);
  else if (k == "z") p.z = to_double(spec, v);
  else if (k == "model") p.use_model = to_bool(spec, v);
  else return false;
  return true;
}

void check_v3(const EngineV3Params& p, const std::string& spec) {
  if (p.candidates < 1) bad(spec, "K >= 1 olmalı");
  if (p.mc.worlds < 1) bad(spec, "worlds >= 1 olmalı");
}

int version_of(const std::string& kind, const std::string& spec) {
  if (kind == "enginev1") return 1;
  if (kind == "enginev2") return 2;
  if (kind == "enginev3") return 3;
  bad(spec, "motor değil (enginev1/2/3)");
}

// Eski biçim: enginev1:w1:w2:w3:take, enginev2:w3:wait:def:live, enginev3:K:worlds:z:model.
EngineSpec parse_colon(const std::string& spec) {
  std::vector<std::string> parts;
  std::stringstream ss(spec);
  std::string item;
  while (std::getline(ss, item, ':')) parts.push_back(item);
  EngineSpec s;
  s.version = version_of(parts.at(0), spec);
  if (parts.size() == 1) return s;
  if (parts.size() != 5) bad(spec, "dört parametre bekleniyor");
  if (s.version == 1) {
    s.v1.w_deficiency = to_double(spec, parts[1]);
    s.v1.w_ukeire = to_double(spec, parts[2]);
    s.v1.w_danger = to_double(spec, parts[3]);
    s.v1.take_margin = to_int(spec, parts[4]);
  } else if (s.version == 2) {
    s.v2.base.w_danger = to_double(spec, parts[1]);
    s.v2.wait_weight = to_double(spec, parts[2]);
    s.v2.defense_threshold = to_double(spec, parts[3]);
    s.v2.live_ukeire = to_int(spec, parts[4]) != 0;
  } else {
    s.v3.candidates = to_int(spec, parts[1]);
    s.v3.mc.worlds = to_int(spec, parts[2]);
    s.v3.z = to_double(spec, parts[3]);
    s.v3.use_model = to_int(spec, parts[4]) != 0;
    check_v3(s.v3, spec);
  }
  return s;
}

}  // namespace

EngineSpec parse_engine_spec(const std::string& spec) {
  const auto open = spec.find('(');
  if (open == std::string::npos) return parse_colon(spec);
  if (spec.back() != ')') bad(spec, "')' eksik");
  EngineSpec s;
  s.version = version_of(spec.substr(0, open), spec);
  const std::string body = spec.substr(open + 1, spec.size() - open - 2);
  std::set<std::string> seen;
  std::stringstream ss(body);
  std::string item;
  while (std::getline(ss, item, ',')) {
    if (item.empty()) continue;
    const auto eq = item.find('=');
    if (eq == std::string::npos) bad(spec, "anahtar=değer bekleniyor: " + item);
    const std::string k = item.substr(0, eq), v = item.substr(eq + 1);
    if (!seen.insert(k).second) bad(spec, "tekrarlanan anahtar: " + k);
    const bool ok = s.version == 1   ? set_v1(s.v1, spec, k, v)
                    : s.version == 2 ? set_v2(s.v2, spec, k, v)
                                     : set_v3(s.v3, spec, k, v);
    if (!ok) bad(spec, "bilinmeyen anahtar: " + k);
  }
  if (s.version == 3) check_v3(s.v3, spec);
  return s;
}

namespace {

std::string v1_body(const EngineParams& p) {
  return "w1=" + num(p.w_deficiency) + ",w2=" + num(p.w_ukeire) + ",w3=" + num(p.w_danger) +
         ",take=" + std::to_string(p.take_margin);
}

std::string v2_body(const EngineV2Params& p) {
  return v1_body(p.base) + ",wait=" + num(p.wait_weight) + ",def=" + num(p.defense_threshold) +
         ",live=" + (p.live_ukeire ? "1" : "0") + ",late=" + num(p.danger_late);
}

}  // namespace

std::string to_spec(const EngineParams& p) { return "enginev1(" + v1_body(p) + ")"; }
std::string to_spec(const EngineV2Params& p) { return "enginev2(" + v2_body(p) + ")"; }
std::string to_spec(const EngineV3Params& p) {
  return "enginev3(" + v2_body(p.base) + ",K=" + std::to_string(p.candidates) +
         ",worlds=" + std::to_string(p.mc.worlds) + ",z=" + num(p.z) + ",model=" + (p.use_model ? "1" : "0") + ")";
}

Decision decide(const Observation& obs, const EngineSpec& spec, std::vector<CandidateValue>* values) {
  if (spec.version == 1) return decide_v1(obs, Tracker::from_observation(obs), spec.v1);
  if (spec.version == 2) return decide_v2(obs, spec.v2);
  return decide_v3(obs, spec.v3, values);
}

}  // namespace okey
