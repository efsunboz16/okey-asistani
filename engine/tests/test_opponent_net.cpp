#include <gtest/gtest.h>

#include <cstring>

#include "okey/bots.hpp"
#include "okey/opponent_net.hpp"
#include "test_util.hpp"

using namespace okey;
using namespace okey::test;

// C++ çıkarımı, eğitimdeki PyTorch çıktısıyla aynı olmalı (ağırlık dosyasındaki altın örnekler).
TEST(OpponentNet, MatchesTrainingFramework) {
  using namespace opponent_net_data;
  if (kGoldenCount == 0) GTEST_SKIP() << "eğitilmiş ağ yok";
  for (int g = 0; g < kGoldenCount; ++g) {
    OpponentFeatures f{};
    std::memcpy(f.data(), kGoldenFeatures + g * kOpponentFeatureCount, kOpponentFeatureCount);
    double hold[kNumTileTypes], def[7], wait[kNumTileTypes];
    opponent_net_forward(f, hold, def, wait);
    for (int k = 0; k < kOpponentNetOutputs; ++k) {
      float expected;
      std::memcpy(&expected, &kGoldenOutput[g * kOpponentNetOutputs + k], sizeof(float));
      const double got = k < kNumTileTypes       ? hold[k]
                         : k < kNumTileTypes + 7 ? def[k - kNumTileTypes]
                                                 : wait[k - kNumTileTypes - 7];
      ASSERT_NEAR(got, expected, 1e-4) << "örnek " << g << " çıktı " << k;
    }
  }
}

TEST(OpponentNet, PredictionRespectsCertainties) {
  auto bot = make_bot("greedy");
  Game g(klasik_profile(), 21, 0);
  Rng rng(21);
  for (int step = 0; step < 45 && !g.finished(); ++step) {
    const int s = g.turn_seat();
    g.apply(s, bot->act(g.observe(s), rng));
  }
  const Observation obs = g.observe(0, true);
  const OpponentFeatureBuilder fb(obs);
  for (int opp = 1; opp < kNumSeats; ++opp) {
    const OpponentPrediction p = predict_opponent(fb, opp);
    double dsum = 0.0;
    for (double q : p.deficiency) dsum += q;
    EXPECT_NEAR(dsum, 1.0, 1e-9);
    for (int t = 0; t < kNumTileTypes; ++t) {
      ASSERT_GE(p.hold[t], 0.0);
      ASSERT_LE(p.hold[t], 1.0);
      ASSERT_GE(p.wait[t], 0.0);
      ASSERT_LE(p.wait[t], 1.0);
      if (fb.tracker().known_in_hand(opp)[t] > 0) ASSERT_EQ(p.hold[t], 1.0);
      else if (!fb.uncertain(opp, t)) ASSERT_EQ(p.hold[t], 0.0);
    }
  }
}
