#pragma once
// Katman 3: rakip modeli (proje planı Faz 4A, docs/kararlar/0005-faz4-rakip-modeli.md).
//
// Parçacık filtresi: her parçacık, görünmeyen taşların rakiplerin ellerine ve desteye bir
// dağılımıdır. Kısıtlar (taş sayıları, rakibin elinde kesin bilinen taşlar) her parçacıkta tam
// sağlanır. Her olayda:
//  - rakip desteden çektiyse parçacığın destesinden rastgele bir taş onun eline geçer;
//  - gözlenen bir taş parçacıkta yanlış yerdeyse, doğru yerdeki rastgele bir gizli taşla
//    takas edilerek onarılır;
//  - rakibin kararı (aldı / çekti / attı / bitirmedi / göstergeyi göstermedi), o parçacıktaki
//    eli altında açgözlü politikanın gürültülü sürümüne göre olabilirlikle ağırlıklandırılır.
// Etkin örneklem N/2'nin altına düşünce sistematik yeniden örnekleme yapılır.

#include <array>
#include <cstdint>
#include <vector>

#include "okey/game.hpp"
#include "okey/tracker.hpp"

namespace okey {

using SeatTileProbs = std::array<std::array<double, kNumTileTypes>, kNumSeats>;

struct OpponentModelParams {
  // Varsayılanlar Faz 4 ölçümünden (docs/raporlar/faz4.md).
  int particles = 512;
  // Rakibin atış politikası: P(x) = noise/n + (1-noise)·softmax(-yakınlık(x)/sıcaklık).
  double discard_temperature = 2.0;
  double discard_noise = 0.1;
  // Alma kararı açgözlü kuraldan bu olasılıkla sapar.
  double take_mistake = 0.15;
  // Bitirebilecekken bitirmeme / gösterebilecekken göstergeyi göstermeme olasılığı.
  // missed_finish = 1 bu terimi kapatır (varsayılan: ölçümde log-loss'a katkısı yok, maliyeti yüksek).
  double missed_finish = 1.0;
  double missed_show = 0.1;
  double take_threshold = 5.0;  // açgözlü botun alma eşiği
  // false: davranış olabilirliği kullanılmaz, yalnızca kısıtlar (düzgün tabanın parçacık sürümü).
  bool use_behavior = true;
  // Olabilirlik bu üsle yumuşatılır (1: olduğu gibi). Küçük değer parçacık çökmesini azaltır.
  double likelihood_power = 0.25;
  // Çıktı olasılıkları düzgün tabanla karıştırılır: (1-m)·parçacık + m·düzgün.
  double uniform_mix = 0.0;
  std::uint64_t seed = 1;
};

class OpponentModel {
 public:
  // my_initial_hand: dağıtımda elime gelen taşlar. İlk olay Deal olmalı.
  OpponentModel(const RulesProfile& rules, int seat, int starting_seat, const TileCounts& my_initial_hand,
                OpponentModelParams params = {});

  // Gözlemin olay günlüğünden (observe(seat, true)) baştan kurar.
  static OpponentModel from_observation(const Observation& obs, OpponentModelParams params = {});

  void apply(const Event& e);

  int seat() const { return seat_; }
  const Tracker& tracker() const { return tracker_; }
  const std::array<int, kNumSeats>& hand_sizes() const { return hand_sizes_; }
  int particle_count() const { return static_cast<int>(particles_.size()); }

  // P[s][t]: s'nin elinde t'den en az bir kopya olma olasılığı (kendi koltuğum için 0).
  SeatTileProbs hold_probabilities() const;
  // E[s][t]: s'nin elindeki t kopyalarının beklenen sayısı.
  SeatTileProbs expected_counts() const;
  // s'nin elinin eksik sayısının en çok k olma olasılığı ("bitirmeye yakınlık"). Pahalıdır:
  // en ağır max_particles parçacığın eli çözülür.
  double deficiency_at_most(int s, int k, int max_particles = 64) const;

  double effective_sample_size() const;
  int resample_count() const { return resamples_; }
  int repair_count() const { return repairs_; }

  // Testler için: parçacıkların elleri ve desteleri.
  struct Particle {
    std::array<TileCounts, kNumSeats> hands{};  // kendi koltuğum boş
    TileCounts pile{};
    double weight = 1.0;
  };
  const std::vector<Particle>& particles() const { return particles_; }

 private:
  static constexpr int kPile = -1;

  void deal(Tile gosterge);
  // tile'ı loc'un (koltuk ya da deste) gizli kısmına getirir; gerekirse takas eder.
  void ensure(Particle& p, int loc, Tile tile);
  // Gözlem: tile, loc'un gizli kısmındaydı; eksik parçacıklar takasla onarılır. Onarım yaklaşıktır:
  // onarılan parçacık "tek kopya" durumuna gider, iki kopyalı durum biraz az temsil edilir.
  // Kütleyi düzelten yeniden ağırlıklandırma ölçümde varyansı artırıp sonucu kötüleştirdi (ADR 0005).
  void condition(int loc, Tile tile);
  int hidden(const Particle& p, int loc, int t) const;
  void normalize_and_maybe_resample();
  double like(double x) const;
  double discard_likelihood(const TileCounts& hand15, Tile tile, bool forbid_taken, int taken) const;

  RulesProfile rules_;
  int seat_;
  int starting_seat_;
  TileCounts my_hand_;
  OpponentModelParams params_;
  Tracker tracker_;
  Rng rng_;
  Tile okey_ = 0;
  bool dealt_ = false;
  bool gosterge_shown_ = false;
  std::array<int, kNumSeats> hand_sizes_{};
  std::array<bool, kNumSeats> first_turn_{true, true, true, true};
  std::array<int, kNumSeats> taken_this_turn_{-1, -1, -1, -1};
  int last_discard_seat_ = -1;
  std::vector<Particle> particles_;
  int resamples_ = 0;
  int repairs_ = 0;
};

// Düzgün (olabilirliksiz) taban: görünmeyen her kopya, gizli yuvalara (rakiplerin bilinmeyen
// taşları + deste) eşit olasılıkla dağılmış sayılır. Bilinen taşlar kesindir.
SeatTileProbs uniform_hold_probabilities(const Tracker& tracker, const TileCounts& my_hand,
                                         const std::array<int, kNumSeats>& hand_sizes);

}  // namespace okey
