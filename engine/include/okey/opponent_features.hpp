#pragma once
// Faz 4B: rakip modeli sinir ağının girdileri ve eğitim verisi üretimi
// (docs/kararlar/0005-faz4-rakip-modeli.md).
//
// Özellikler yalnızca gözlemcinin görebildiği bilgiden (Observation + olay günlüğü) hesaplanır.
// Hepsi küçük tam sayılardır ve uint8 olarak saklanır; ağ ölçeklemeyi kendi içinde yapar.

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "okey/game.hpp"
#include "okey/tracker.hpp"

namespace okey {

// 53'lük bloklar (sırasıyla):
//   0 görünmeyen kopya sayısı (benim açımdan)      5 rakibin ilk 3 atışı
//   1 elim                                        6 rakibin soldan aldıkları (hepsi)
//   2 rakibin elinde kesin bilinenler             7 rakibin alabilecekken almadıkları
//   3 rakibin attıkları (hepsi)                   8 okey (tek-sıcak)
//   4 rakibin son 3 atışı (son = 3, önceki 2, 1)
// Sonra sayısal alanlar (kOpponentScalarCount).
inline constexpr int kOpponentBlockCount = 9;
inline constexpr int kOpponentScalarCount = 13;
inline constexpr int kOpponentFeatureCount = kOpponentBlockCount * kNumTileTypes + kOpponentScalarCount;

using OpponentFeatures = std::array<std::uint8_t, kOpponentFeatureCount>;

// Bir gözlem için bütün rakiplerin özellikleri. obs.events dolu olmalı (observe(seat, true)).
class OpponentFeatureBuilder {
 public:
  explicit OpponentFeatureBuilder(const Observation& obs);
  const Tracker& tracker() const { return tracker_; }
  // opp: gözlemci dışında bir koltuk.
  OpponentFeatures features(int opp) const;
  // Kesin olmayan girdiler: rakibin elinde bilinmeyen ve görünmeyen kopyası olan tipler.
  // Diğerleri kesin: bilinen -> 1, görünmeyen kopyası yok -> 0.
  bool uncertain(int opp, int tile) const;

 private:
  struct SeatStats {
    TileCounts discards{};
    TileCounts recent{};
    TileCounts first{};
    TileCounts takes{};
    TileCounts passed{};
    int n_discards = 0, n_takes = 0, n_draws = 0;
    bool showed_gosterge = false;
  };
  const Observation& obs_;
  Tracker tracker_;
  TileCounts unseen_{};
  std::array<SeatStats, kNumSeats> stats_{};
};

// Eğitim verisi: her oyunda rastgele anlarda rastgele bir gözlemci seçilir ve üç rakibin her biri
// için bir kayıt yazılır. Kayıt düzeni (uint8):
//   [özellikler kOpponentFeatureCount][tutma 53: elde >= 1 kopya][maske 53: kesin değil][eksik 1: 0..6]
//   [bitiren 53: 14'lük elde "el + t ile bitebilir" 0/1; 15'lik elde 255 (tanımsız)]
inline constexpr int kOpponentRecordSize = kOpponentFeatureCount + 3 * kNumTileTypes + 1;
inline constexpr std::uint8_t kOpponentWaitUndefined = 255;

struct OpponentDatasetOptions {
  std::vector<std::string> bot_pool;  // her koltuk için bu havuzdan rastgele bot
  int games = 1000;
  std::uint64_t seed = 1;
  double points_per_game = 3.0;  // oyun başına beklenen kayıt anı sayısı
};

std::vector<std::uint8_t> generate_opponent_dataset(const RulesProfile& rules, const OpponentDatasetOptions& options);

}  // namespace okey
