#pragma once
// Katman 2: ilk karar motoru (proje planı Faz 3, docs/kararlar/0004-faz3-karar-motoru.md).
//
// Kurallar ve el çözücü üzerine kurulu, aramasız karar fonksiyonu:
//  - Bitirebiliyorsan en çok puanla bitir (okey atarak bitiş önce gelir).
//  - Göstergeyi gösterebiliyorsan göster.
//  - Atış: her aday için skor = -w1·eksik + w2·(ilerleten görünmeyen taş) - w3·tehlike.
//  - Alma: soldaki taş eksik sayısını düşürüyorsa ya da (aynı eksikte) ilerleten
//    görünmeyen taş sayısını en az `take_margin` artırıyorsa al; okeyi ve bitiren taşı hep al.
//  - Okeyi asla atma.
// Her karar arayüz için bir gerekçe anahtarı (explanation_key) taşır.

#include <string>
#include <vector>

#include "okey/bots.hpp"
#include "okey/tracker.hpp"

namespace okey {

struct EngineParams {
  // Eksik sayısı baskın: ilerleten sayısı eksik büyüdükçe kendiliğinden artar (eksik 2'lik
  // elde neredeyse her taş ilerletir), bu yüzden w1 ilerleten farkının alabileceği değerden büyük.
  double w_deficiency = 100.0;  // w1: eksik sayısı başına
  double w_ukeire = 1.0;        // w2: ilerleten görünmeyen taş başına
  double w_danger = 1.0;        // w3: tehlike puanı başına
  int take_margin = 6;          // aynı eksikte almak için gereken ek ilerleten görünmeyen taş
  // Açıklama alanları (value, alternatives) hesaplansın mı? Kararı değiştirmez; arena botları kapatır
  // (çekmede ek ilerleten hesabı gerekir).
  bool explain = true;
  // Varsayılanlar Faz 3 arena taramasından (docs/raporlar/faz3.md).
};

// Bir atış adayının değerlendirmesi.
struct DiscardEval {
  Tile tile = 0;
  int deficiency = 0;  // atıştan sonraki 14'lük elin eksik sayısı
  int ukeire = -1;     // ilerleten görünmeyen taş sayısı; skor kazanamayacağı için hesaplanmadıysa -1
  double danger = 0.0;
  double score = 0.0;  // ukeire hesaplanmadıysa üst sınır
};

// Açıklanabilirlik (Faz 6): seçilmeyen bir hamle ve değeri.
struct Alternative {
  Action action;
  double value = 0.0;   // aynı birimde değer (Decision::value_kind)
  double delta = 0.0;   // seçilen değer − bu değer; çekmede alma payı yüzünden negatif olabilir
  double se = 0.0;      // yalnız "ev": eşli farkın standart hatası
  int deficiency = -1;  // bu hamleden sonraki el (skor türünde)
  int ukeire = -1;
};

struct Decision {
  Action action;
  // Gerekçe anahtarları:
  //   gosterge_goster, bitir_normal, bitir_okey_atarak, bitir_cift, bitir_okey_atarak_cift,
  //   al_okey, al_bitiriyor, al_eksik_azaliyor, al_ilerleten_artiyor, al_zorunlu, cek_desteden,
  //   at_en_az_eksik, at_ilerleten_en_cok, at_tehlikeden_kacin, at_zorunlu,
  //   at_savunma (yalnız v2: sağdaki bitirmeye yakınken ona yarayacak taştan kaçınıldı)
  std::string explanation_key;
  int deficiency = -1;  // karardan sonraki elin eksik sayısı (bilinmiyorsa -1)
  int ukeire = -1;      // karardan sonraki ilerleten görünmeyen taş sayısı (bilinmiyorsa -1)
  std::vector<DiscardEval> discards;  // atış kararında tüm adaylar (en iyi skordan kötüye)
  // Değer türü:
  //   "skor": sezgisel skor −w1·eksik + w2·ilerleten (− tehlike, yalnız atışta)
  //   "ev":   aramanın beklenen puanı (v3)
  //   "kural": kuralla verilen karar (bitiş, gösterge, okey/bitiren taşı alma, zorunlu hamle)
  std::string value_kind = "kural";
  double value = 0.0;                     // seçilen hamlenin değeri
  std::vector<Alternative> alternatives;  // en iyi 2 alternatif (değeri büyükten küçüğe)
};

// Basit tehlike: sağdaki oyuncunun (benim atıklarımı alan) elinde olduğu bilinen
// taşlarla bağ: aynı değer, aynı renkte 1 ya da 2 uzak, aynı sayı başka renk.
double simple_danger(Tile tile, const Tracker& tracker, Tile okey, const RulesProfile& rules);

// 15 taşlık elden atış adaylarını değerlendirir (okey yalnızca tek seçenekse aday olur).
// candidates boşsa elin tüm tipleri adaydır.
std::vector<DiscardEval> evaluate_discards(const TileCounts& hand15, Tile okey, const RulesProfile& rules,
                                           const TileCounts& unseen, const Tracker& tracker,
                                           const EngineParams& params, const std::vector<Tile>& candidates = {});

Decision decide_v1(const Observation& obs, const Tracker& tracker, const EngineParams& params = {});

// --- Engine v2 (Faz 4C): rakip modeli (sinir ağı) ile ---
// Atığımı yalnız sağdaki alabilir. Tehlike, v1'in basit teriminin yanında sinir ağının
// "bitiren taş" çıktısıdır: P(sağdakinin 14'lük eli x ile biter).
//  - tehlike(x) = base.w_danger·basit_tehlike(x) + wait_weight·P_bitiren(x)
//  - Savunma: P_bitiren(x) > defense_threshold ise x atılmaz (ceza eksik ağırlığını da aşar);
//    yalnız tüm adaylar böyleyse en az tehlikelisi atılır.
//  - live_ukeire: ilerleten taşlar "canlı" kopyalarla sayılır: görünmeyen − rakip ellerinde
//    beklenen (olasılık), 1/4 taş çözünürlükle.
// Ayrıntılar ve ölçümler: docs/kararlar/0005-faz4-rakip-modeli.md.
// Varsayılanlar Faz 6 CMA-ES ayarından (3×EngineBotV1'e karşı tekrarlı dağıtım skoru; bkz.
// docs/kararlar/0007-faz6-ayar.md). Faz 4 değerleri: w2=1, w3=1, take=6, wait=30, def=0.5.
struct EngineV2Params {
  EngineParams base{100.0, 1.42783, 0.0505991, 10};
  double wait_weight = 0.0;
  double defense_threshold = 0.673403;
  bool live_ukeire = false;
  // Tehlike oyun sonuna doğru büyür: çarpan 1 + danger_late · ilerleme, ilerleme = 1 − deste /
  // dağıtımdan sonraki deste (initial_pile_count; dağıtımdan sonra 0, deste bitince 1). 0: Faz 4
  // davranışı.
  double danger_late = 0.0;
};

// Savunma cezası: eksik ağırlığının (100) çok üstünde, bir aday dışlanır.
inline constexpr double kDefensePenalty = 1000.0;

Decision decide_v2(const Observation& obs, const EngineV2Params& params = {});

// Arena botu: "enginev1" ya da "enginev1:w1:w2:w3:take_margin".
class EngineBotV1 : public Bot {
 public:
  explicit EngineBotV1(EngineParams params = {}) : params_(params) {}
  std::string name() const override { return "enginev1"; }
  bool needs_events() const override { return true; }
  Action act(const Observation& obs, Rng& rng) override;

 private:
  EngineParams params_;
};

// Arena botu: "enginev2", "enginev2:w_danger:wait_weight:defense_threshold:live" ya da isimli
// tanım "enginev2(w2=…,late=…)" (engine_spec.hpp).
class EngineBotV2 : public Bot {
 public:
  explicit EngineBotV2(EngineV2Params params = {}) : params_(params) {}
  std::string name() const override { return "enginev2"; }
  bool needs_events() const override { return true; }
  Action act(const Observation& obs, Rng& rng) override;

 private:
  EngineV2Params params_;
};

}  // namespace okey
