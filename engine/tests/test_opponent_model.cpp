#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

#include "okey/bots.hpp"
#include "okey/opponent_model.hpp"
#include "test_util.hpp"

using namespace okey;
using namespace okey::test;

namespace {

constexpr int kMe = 0;

// Gözlemdeki yeni olayları modele verir.
void sync(OpponentModel& m, const Game& g, std::size_t& seen) {
  const Observation obs = g.observe(m.seat(), true);
  for (; seen < obs.events.size(); ++seen) m.apply(obs.events[seen]);
}

// Kanıt taşımayan politika: her olabilirlik 1 (ya da sabit), parçacıklar yalnızca kısıtlarla şekillenir.
OpponentModelParams no_evidence(int particles, std::uint64_t seed) {
  OpponentModelParams p;
  p.particles = particles;
  p.use_behavior = false;
  p.seed = seed;
  return p;
}

// Her parçacık oyunun gerçek durumuyla tutarlı olmalı: el büyüklükleri, bilinen taşlar, kopya sayıları.
void expect_particles_consistent(const OpponentModel& m, const Game& g) {
  const Tracker& tr = m.tracker();
  const TileCounts unseen = tr.unseen(g.hand(kMe));
  for (int s = 0; s < kNumSeats; ++s) EXPECT_EQ(m.hand_sizes()[s], tile_count(g.hand(s))) << "koltuk " << s;
  double total_w = 0.0;
  for (const auto& p : m.particles()) {
    total_w += p.weight;
    ASSERT_EQ(tile_count(p.pile), g.draw_pile_count());
    ASSERT_EQ(tile_count(p.hands[kMe]), 0);
    for (int s = 0; s < kNumSeats; ++s) {
      if (s == kMe) continue;
      ASSERT_EQ(tile_count(p.hands[s]), tile_count(g.hand(s))) << "koltuk " << s;
      for (int t = 0; t < kNumTileTypes; ++t) ASSERT_GE(p.hands[s][t], tr.known_in_hand(s)[t]);
    }
    for (int t = 0; t < kNumTileTypes; ++t) {
      int placed = p.pile[t];
      int known = 0;
      for (int s = 0; s < kNumSeats; ++s) {
        if (s == kMe) continue;
        placed += p.hands[s][t];
        known += tr.known_in_hand(s)[t];
      }
      ASSERT_EQ(placed, unseen[t] + known) << tile_name(static_cast<Tile>(t));
    }
  }
  EXPECT_NEAR(total_w, 1.0, 1e-9);
}

double bce(double p, bool y) {
  p = std::clamp(p, 1e-6, 1.0 - 1e-6);
  return y ? -std::log(p) : -std::log(1.0 - p);
}

}  // namespace

TEST(OpponentModel, ParticlesStayConsistentInRealGames) {
  auto bot = make_bot("humanlike");
  for (std::uint64_t seed = 0; seed < 12; ++seed) {
    Game g(klasik_profile(), seed, static_cast<int>(seed % 4));
    OpponentModelParams params;
    params.particles = 64;
    params.seed = seed;
    OpponentModel m(klasik_profile(), kMe, g.starting_seat(), g.initial_hands()[kMe], params);
    std::size_t seen = 0;
    Rng rng(seed);
    while (!g.finished()) {
      sync(m, g, seen);
      expect_particles_consistent(m, g);
      if (HasFatalFailure()) return;
      const int s = g.turn_seat();
      g.apply(s, bot->act(g.observe(s), rng));
    }
  }
}

TEST(OpponentModel, KnownTilesAreCertain) {
  auto bot = make_bot("greedy");
  int checked = 0;
  for (std::uint64_t seed = 0; seed < 20; ++seed) {
    Game g(klasik_profile(), seed + 40, 0);
    OpponentModelParams params;
    params.particles = 32;
    OpponentModel m(klasik_profile(), kMe, 0, g.initial_hands()[kMe], params);
    std::size_t seen = 0;
    Rng rng(seed);
    while (!g.finished()) {
      sync(m, g, seen);
      const SeatTileProbs p = m.hold_probabilities();
      const SeatTileProbs u = uniform_hold_probabilities(m.tracker(), g.hand(kMe), m.hand_sizes());
      for (int s = 1; s < kNumSeats; ++s)
        for (int t = 0; t < kNumTileTypes; ++t)
          if (m.tracker().known_in_hand(s)[t] > 0) {
            ASSERT_NEAR(p[s][t], 1.0, 1e-9);
            ASSERT_EQ(u[s][t], 1.0);
            ++checked;
          }
      const int s = g.turn_seat();
      g.apply(s, bot->act(g.observe(s), rng));
    }
  }
  EXPECT_GT(checked, 20);
}

namespace {

// Ortak ölçüm: gözlemcinin her çekme anında rakip elleri için ikili çapraz entropi.
struct Losses {
  double model = 0.0, uniform = 0.0;
  long n = 0;
};

Losses measure(const OpponentModelParams& base, const char* opp_spec, int games, std::uint64_t seed0) {
  auto bot = make_bot(opp_spec);
  Losses out;
  for (int i = 0; i < games; ++i) {
    const std::uint64_t seed = seed0 + static_cast<std::uint64_t>(i);
    Game g(klasik_profile(), seed, static_cast<int>(seed % 4));
    OpponentModelParams params = base;
    params.seed = seed;
    OpponentModel m(klasik_profile(), kMe, g.starting_seat(), g.initial_hands()[kMe], params);
    std::size_t seen = 0;
    Rng rng(seed);
    while (!g.finished()) {
      const int s = g.turn_seat();
      if (s == kMe && g.phase() == Phase::Draw) {
        sync(m, g, seen);
        const SeatTileProbs p = m.hold_probabilities();
        const SeatTileProbs u = uniform_hold_probabilities(m.tracker(), g.hand(kMe), m.hand_sizes());
        for (int o = 1; o < kNumSeats; ++o)
          for (int t = 0; t < kNumTileTypes; ++t) {
            if (u[o][t] <= 0.0 || u[o][t] >= 1.0) continue;  // kesin bilinenler
            const bool y = g.hand(o)[t] > 0;
            out.model += bce(p[o][t], y);
            out.uniform += bce(u[o][t], y);
            ++out.n;
          }
      }
      g.apply(s, bot->act(g.observe(s), rng));
    }
  }
  return out;
}

}  // namespace

// Davranış kullanılmadan parçacıklar yalnızca kısıtları taşır: düzgün tabanla aynı kalitede
// olmalı (takasla onarım yaklaşık olduğu için birebir değil).
TEST(OpponentModel, WithoutBehaviorIsAsGoodAsUniform) {
  OpponentModelParams params;
  params.use_behavior = false;
  params.particles = 256;
  const Losses l = measure(params, "greedy", 20, 300);
  ASSERT_GT(l.n, 10000);
  EXPECT_NEAR(l.model / l.uniform, 1.0, 0.03) << "model " << l.model / l.n << " düzgün " << l.uniform / l.n;
}

TEST(OpponentModel, FromObservationEqualsIncrementalUpdates) {
  auto bot = make_bot("greedy");
  Game g(klasik_profile(), 11, 2);
  OpponentModelParams params;
  params.particles = 48;
  params.seed = 5;
  OpponentModel inc(klasik_profile(), kMe, 2, g.initial_hands()[kMe], params);
  std::size_t seen = 0;
  Rng rng(11);
  for (int step = 0; step < 60 && !g.finished(); ++step) {
    sync(inc, g, seen);
    const int s = g.turn_seat();
    g.apply(s, bot->act(g.observe(s), rng));
  }
  sync(inc, g, seen);
  const OpponentModel full = OpponentModel::from_observation(g.observe(kMe, true), params);
  EXPECT_EQ(full.hold_probabilities(), inc.hold_probabilities());
  EXPECT_EQ(full.resample_count(), inc.resample_count());
}

// Açgözlü rakiplerin davranışı bilgi taşır: model düzgün tabandan daha iyi tahmin etmeli.
TEST(OpponentModel, BeatsUniformAgainstGreedyOpponents) {
  const Losses l = measure(OpponentModelParams{}, "greedy", 30, 900);
  ASSERT_GT(l.n, 10000);
  EXPECT_LT(l.model, 0.96 * l.uniform) << "model " << l.model / l.n << " düzgün " << l.uniform / l.n;
}

TEST(OpponentModel, DeficiencyProbabilityIsAProbability) {
  auto bot = make_bot("greedy");
  Game g(klasik_profile(), 3, 0);
  OpponentModelParams params;
  params.particles = 32;
  OpponentModel m(klasik_profile(), kMe, 0, g.initial_hands()[kMe], params);
  std::size_t seen = 0;
  Rng rng(3);
  for (int step = 0; step < 40 && !g.finished(); ++step) {
    const int s = g.turn_seat();
    g.apply(s, bot->act(g.observe(s), rng));
  }
  sync(m, g, seen);
  for (int s = 1; s < kNumSeats; ++s) {
    if (g.turn_seat() == s) continue;  // sırası gelen 15 taşlıkta olabilir
    double prev = 0.0;
    for (int k = 0; k <= 7; ++k) {
      const double q = m.deficiency_at_most(s, k, 16);
      EXPECT_GE(q, prev - 1e-12);
      EXPECT_LE(q, 1.0 + 1e-12);
      prev = q;
    }
    EXPECT_NEAR(prev, 1.0, 1e-12);
  }
  EXPECT_THROW(m.deficiency_at_most(kMe, 1), std::invalid_argument);
}
