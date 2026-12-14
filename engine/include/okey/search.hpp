#pragma once
// Katman 4: ileriye dönük arama (proje planı Faz 5, docs/kararlar/0006-faz5-arama.md).
//
// Determinize edilmiş düz Monte Carlo:
//  - Gizli bilgi (rakip elleri + deste sırası) N kez örneklenir ("dünya").
//  - Aday hamleler K1–K3 skoruyla budanır (en iyi K atış; çekme evresinde çek / al).
//  - Her dünyada her aday uygulanır, oyun hızlı politikayla (dört oyuncu için de) sonuna kadar
//    oynanır. Adaylar aynı dünyaları ve aynı rastgele sayıları paylaşır (ortak rastgele sayılar):
//    farkları gürültüden ayırmak için gereken örnek sayısını büyük ölçüde azaltır.
//  - Değer: ben bitirirsem +puan, rakip bitirirse −puan, berabere 0 (puanlar kural profilinden).

#include <array>
#include <cstdint>
#include <functional>
#include <vector>

#include "okey/bots.hpp"
#include "okey/decision.hpp"
#include "okey/game.hpp"
#include "okey/opponent_model.hpp"
#include "okey/tracker.hpp"

namespace okey {

// Tam bilgili oyun durumu (bir determinizasyon). Game'den çok daha hafiftir: olay günlüğü,
// gözlem ve kural dışı hamle denetimi yoktur; atık yığınlarının yalnız üst taşı tutulur.
struct World {
  Tile okey = 0;
  int starting_seat = 0;
  std::array<TileCounts, kNumSeats> hands{};
  std::vector<Tile> pile;                 // sonuncusu destenin üstü
  int last_discard_seat = -1;
  int last_discard = -1;                  // son atılan taş; alındıysa -1
  int turn_seat = 0;
  Phase phase = Phase::Draw;
  int turn_index = 0;
  int taken_this_turn = -1;

  // turn_seat'in soldan alabileceği taş (yoksa -1).
  int takeable(const RulesProfile& rules) const;
  // Game ile aynı kurallarla bir hamle uygular (denetim yapmaz). Bitişte winner / win_type döner.
  void apply(const Action& a, const RulesProfile& rules, int* winner, WinType* type);
};

// Gerçek oyunun tam bilgili durumu (testler ve kahin ölçümü için); deste sırası dahil.
World world_from_game(const Game& game);

// Gözlemin açık kısmı: kendi elim, sıra, evre, alınabilecek taş. Rakip elleri boş, deste
// yalnız taş sayısı kadar yer tutucu (içerik örnekleyicinin işi). Sıra gözlemcide olmalı.
World observed_world(const Observation& obs);

// Gözlemden bir dünya örnekler (determinizasyon). Rakiplerin elinde kesin bilinen taşlar yerinde
// kalır; kalan görünmeyen taşlar rakiplerin bilinmeyen yuvalarına ve desteye dağıtılır, deste
// karıştırılır. hold == nullptr: düzgün. Aksi halde hold[s][t] rakip modelinin tutma olasılığıdır:
// s'nin yuvası için kopya başına ağırlık = model olasılığı / düzgün olasılık (rakipler rastgele
// sırayla doldurulur).
World sample_world(const Observation& obs, const Tracker& tracker, const SeatTileProbs* hold, Rng& rng);

// --- Hızlı politika (rollout) ---
// El çözücüye dayalı, aramasız: atışta eksik sayısını artırmayan (çözümde artan) taşlardan
// en yalnızını atar, bitirebiliyorsa en çok puanla bitirir; soldaki taşı yalnız eksik sayısını
// düşürüyorsa (ya da okeyse) alır. Okeyi atmaz. Tur başına tek el çözümü.
struct FastPolicyCache {
  std::array<int, kNumSeats> d14{-1, -1, -1, -1};  // 14'lük elin eksik sayısı (-1: bilinmiyor)
};

Action fast_policy(const World& w, const RulesProfile& rules, FastPolicyCache& cache);

struct RolloutResult {
  int winner = -1;  // berabere / sınır aşımı: -1
  WinType type = WinType::None;
  int turns = 0;
};

// Durumu hızlı politikayla sonuna kadar oynar (w değişir). max_turns: güvenlik sınırı (tur).
RolloutResult rollout(World& w, const RulesProfile& rules, int max_turns = 1000);

// Rollout sonucunun koltuk için değeri: kazanırsa +puan, başkası kazanırsa −puan, berabere 0.
double rollout_value(const RolloutResult& r, int seat, const RulesProfile& rules);

// Arena botu: "fast" (rollout politikası, karşılaştırma için).
class FastBot : public Bot {
 public:
  std::string name() const override { return "fast"; }
  Action act(const Observation& obs, Rng& rng) override;
};

// --- Düz Monte Carlo ---
// Bir determinizasyon: o dünyayı (deste sırası dahil) üretir. i: dünya sırası. Birden çok
// iş parçacığından aynı anda çağrılabilir olmalıdır.
using Determinizer = std::function<World(int i, Rng& rng)>;

struct MonteCarloParams {
  int worlds = 64;              // en çok determinizasyon (her aday her dünyada bir kez oynanır)
  int min_worlds = 16;          // zaman bütçesi dolsa da en az bu kadar dünya
  double time_budget_ms = 0.0;  // > 0: bütçe dolunca yeni dünya başlatılmaz (anytime)
  int threads = 1;
  std::uint64_t seed = 1;       // dünya i'nin rastgeleliği (seed, i)'den: sonuç iş parçacığından bağımsız
};

struct CandidateValue {
  Action action;
  double mean = 0.0;  // ortalama değer
  double se = 0.0;    // en iyi adaya göre eşli farkın standart hatası (en iyinin kendisi için 0)
  int n = 0;          // oynanan dünya sayısı
};

// Determinizer'ın ürettiği dünyalarda sıra seat'tedir; candidates onun yasal hamleleridir.
// Dönen liste ortalamaya göre en iyiden kötüye.
std::vector<CandidateValue> monte_carlo(int seat, const std::vector<Action>& candidates, const Determinizer& determinize,
                                        const RulesProfile& rules, const MonteCarloParams& params);

// --- Engine v3 (Faz 5) ---
// Engine v2'nin kararı üzerine arama: v2'nin en iyi K atışı (çekme evresinde çek / al) düz Monte
// Carlo ile karşılaştırılır; aramanın en iyisi v2'nin seçimini eşli farkın z standart hatasından
// fazla geçerse seçilir, yoksa v2'nin kararı kalır (gürültülü tahminler arasında en büyüğü seçmenin
// yanlılığına karşı). Gösterge v2'den. Dünyalar rakip modeli (sinir ağı) ile örneklenir.
// Ayrıntılar ve ölçümler: docs/kararlar/0006-faz5-arama.md.
// Konum değerlendirmesi (Faz 6 regresyon pozisyonları): sırası gelen oyuncunun adaylarının beklenen
// puanı, ortak rastgele sayılarla.
//   Oracle: gerçek rakip elleri, deste karıştırılır (gizli elleri bilen hakem).
//   Model / Uniform: dünyalar gözlemden örneklenir (rakip modeli ağırlıklı / düzgün); oyuncunun
//   bilgisiyle en iyi hamle.
// Rollout'lar hızlı politikayla oynanır; sonuç sıralıdır (en iyi önce).
enum class EvalMode { Oracle, Model, Uniform };
std::vector<CandidateValue> evaluate_actions(const Game& game, const std::vector<Action>& candidates, EvalMode mode,
                                             const MonteCarloParams& mc);

struct EngineV3Params {
  EngineV2Params base{};
  int candidates = 4;     // K: aramaya giren en iyi atış sayısı
  double z = 2.0;         // anlamlılık kapısı (0: aramanın en iyisi her zaman)
  bool use_model = true;  // false: dünyalar düzgün örneklenir
  // Okey eldeyken bitirmek yerine beklemek de aday olur (okey atarak bitiş daha çok puan getirir).
  bool search_finish = true;
  // Dünya sayısı, zaman bütçesi, iş parçacığı (seed karara göre karıştırılır). Varsayılan 512 dünya,
  // bütçesiz (arena için deterministik); uygulama zaman bütçesi ve iş parçacığı verir.
  MonteCarloParams mc{512};
};

// Gerekçe anahtarları: v2'ninkiler; arama kararı değiştirdiyse
//   arama_atis (başka taş atıldı), arama_al (soldan alındı), arama_cek (desteden çekildi),
//   arama_bekle (bitirilebilirken okey atarak bitiş için beklendi).
// values: verilirse aramanın aday değerleri (arama yapılmadıysa boş).
// Açıklama: arama yapıldıysa value_kind "ev", value seçilenin beklenen puanı, alternatives aramanın
// en iyi 2 diğer adayı (se: aramanın en iyisine göre eşli farkın standart hatası). Arama yapılmadıysa
// v2'nin açıklaması.
Decision decide_v3(const Observation& obs, const EngineV3Params& params = {},
                   std::vector<CandidateValue>* values = nullptr);

// Arena botu: "enginev3" ya da "enginev3:K:dünya:z:model(0/1)".
class EngineBotV3 : public Bot {
 public:
  explicit EngineBotV3(EngineV3Params params = {}) : params_(params) {}
  std::string name() const override { return "enginev3"; }
  bool needs_events() const override { return true; }
  Action act(const Observation& obs, Rng& rng) override;

 private:
  EngineV3Params params_;
};

}  // namespace okey
