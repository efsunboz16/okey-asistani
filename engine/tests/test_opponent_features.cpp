#include <gtest/gtest.h>

#include <vector>

#include "okey/bots.hpp"
#include "okey/opponent_features.hpp"
#include "test_util.hpp"

using namespace okey;
using namespace okey::test;

namespace {

OpponentDatasetOptions small_options(std::uint64_t seed) {
  OpponentDatasetOptions o;
  o.bot_pool = {"greedy", "humanlike", "enginev1", "random"};
  o.games = 30;
  o.seed = seed;
  o.points_per_game = 4.0;
  return o;
}

}  // namespace

TEST(OpponentFeatures, DatasetRecordsAreConsistent) {
  const auto data = generate_opponent_dataset(klasik_profile(), small_options(1));
  ASSERT_EQ(data.size() % kOpponentRecordSize, 0u);
  const std::size_t n = data.size() / kOpponentRecordSize;
  ASSERT_GT(n, 150u);  // 30 oyun × ~4 an × 3 rakip
  for (std::size_t i = 0; i < n; ++i) {
    const std::uint8_t* r = data.data() + i * kOpponentRecordSize;
    const std::uint8_t* f = r;
    const std::uint8_t* hold = r + kOpponentFeatureCount;
    const std::uint8_t* mask = hold + kNumTileTypes;
    const int def = mask[kNumTileTypes];
    ASSERT_LE(def, 6);
    int okeys = 0;
    for (int t = 0; t < kNumTileTypes; ++t) {
      const int unseen = f[t], known = f[2 * kNumTileTypes + t];
      ASSERT_LE(hold[t], 1);
      ASSERT_EQ(mask[t], (known == 0 && unseen > 0) ? 1 : 0);
      if (known > 0) ASSERT_EQ(hold[t], 1) << "bilinen taş elde olmalı";
      if (known == 0 && unseen == 0) ASSERT_EQ(hold[t], 0) << "görünmeyen kopyası yoksa elde olamaz";
      okeys += f[8 * kNumTileTypes + t];
    }
    ASSERT_EQ(okeys, 1);
    const std::uint8_t* sc = f + kOpponentBlockCount * kNumTileTypes;
    ASSERT_EQ(sc[0] + sc[1] + sc[2], 1) << "göreli konum tek-sıcak";
    ASSERT_TRUE(sc[4] == 14 || sc[4] == 15);
    // Bitiren taşlar: 14'lük elde "el + t bitebilir"; 15'likte tanımsız (255).
    const std::uint8_t* wait = mask + kNumTileTypes + 1;
    int waits = 0;
    for (int t = 0; t < kNumTileTypes; ++t) {
      if (sc[4] == 15) {
        ASSERT_EQ(wait[t], 255);
        continue;
      }
      ASSERT_LE(wait[t], 1);
      waits += wait[t];
    }
    if (sc[4] == 14) {
      ASSERT_EQ(waits > 0, def <= 1) << "bekleyen taş varsa el bir taş uzakta olmalı";
      if (def == 0) ASSERT_EQ(waits, kNumTileTypes);
    }
  }
}

TEST(OpponentFeatures, DatasetIsDeterministic) {
  EXPECT_EQ(generate_opponent_dataset(klasik_profile(), small_options(7)),
            generate_opponent_dataset(klasik_profile(), small_options(7)));
  EXPECT_NE(generate_opponent_dataset(klasik_profile(), small_options(7)),
            generate_opponent_dataset(klasik_profile(), small_options(8)));
}

// Olay akışından elle sayım: rakibin alabilecekken almadığı, aldığı ve attığı taşlar.
TEST(OpponentFeatures, HistoryBlocksMatchTheLog) {
  auto bot = make_bot("greedy");
  int checked = 0;
  for (std::uint64_t seed = 0; seed < 10; ++seed) {
    Game g(klasik_profile(), seed + 70, static_cast<int>(seed % 4));
    Rng rng(seed);
    for (int step = 0; step < 50 && !g.finished(); ++step) {
      const int s = g.turn_seat();
      g.apply(s, bot->act(g.observe(s), rng));
    }
    const Observation obs = g.observe(0, true);
    const OpponentFeatureBuilder fb(obs);
    for (int opp = 1; opp < kNumSeats; ++opp) {
      TileCounts passed{}, takes{}, discards{};
      int last_seat = -1, last_tile = 0;
      for (const Event& e : g.log()) {
        if (e.type == EventType::Discard) {
          last_seat = e.seat;
          last_tile = e.tile;
          if (e.seat == opp) ++discards[e.tile];
        }
        if (e.seat != opp) continue;
        if (e.type == EventType::TakeDiscard) ++takes[e.tile];
        if (e.type == EventType::DrawPile && last_seat == left_of(opp)) ++passed[last_tile];
      }
      const OpponentFeatures f = fb.features(opp);
      for (int t = 0; t < kNumTileTypes; ++t) {
        ASSERT_EQ(f[3 * kNumTileTypes + t], discards[t]);
        ASSERT_EQ(f[6 * kNumTileTypes + t], takes[t]);
        ASSERT_EQ(f[7 * kNumTileTypes + t], passed[t]);
        ASSERT_EQ(f[2 * kNumTileTypes + t], fb.tracker().known_in_hand(opp)[t]);
      }
      ++checked;
    }
    EXPECT_THROW(fb.features(0), std::invalid_argument);
  }
  EXPECT_EQ(checked, 30);
}
