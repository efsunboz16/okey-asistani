#pragma once
// Motor parametre vektörü (proje planı Faz 6, docs/kararlar/0007-faz6-ayar.md).
//
// Tüm motor ağırlıkları tek bir isimli tanımda toplanır; ayar (sim/tune.py), arena ve
// regresyon pozisyonları aynı dili kullanır:
//   enginev1(w1=…,w2=…,w3=…,take=…)
//   enginev2(<v1 anahtarları>,wait=…,def=…,live=0|1,late=…)
//   enginev3(<v2 anahtarları>,K=…,worlds=…,z=…,model=0|1)
// Anahtarlar:
//   w1 eksik ağırlığı, w2 ilerleten ağırlığı, w3 basit tehlike ağırlığı, take alma payı (tam sayı),
//   wait bitiren taş ağırlığı, def savunma eşiği, live canlı ilerleten sayımı, late tehlikenin
//   oyun sonuna doğru büyüme katsayısı, K aday sayısı, worlds dünya sayısı, z anlamlılık kapısı,
//   model rakip modeliyle örnekleme.
// Verilmeyen anahtar varsayılanını alır. Eski iki nokta üst üste biçimleri de geçerlidir
// (bots.hpp'deki make_bot açıklaması).

#include <string>
#include <vector>

#include "okey/decision.hpp"
#include "okey/search.hpp"

namespace okey {

struct EngineSpec {
  int version = 2;  // 1, 2 ya da 3
  EngineParams v1{};
  EngineV2Params v2{};
  EngineV3Params v3{};
};

// Geçersiz tanımda std::invalid_argument fırlatır (bilinmeyen ya da tekrarlanan anahtar, sayı
// olmayan değer, tam sayı beklenen yerde kesir, K/worlds < 1, motor dışı bot).
EngineSpec parse_engine_spec(const std::string& spec);

// Kanonik isimli tanım (tüm anahtarlar, kısa sayı biçimi): parse_engine_spec ile geri okunur.
std::string to_spec(const EngineParams& p);
std::string to_spec(const EngineV2Params& p);
std::string to_spec(const EngineV3Params& p);

// Tanımdaki sürümle karar verir. values yalnız v3'te doldurulur.
Decision decide(const Observation& obs, const EngineSpec& spec, std::vector<CandidateValue>* values = nullptr);

}  // namespace okey
