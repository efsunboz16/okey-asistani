#include <gtest/gtest.h>

#include <vector>

#include "okey/bots.hpp"
#include "okey/tracker.hpp"
#include "test_util.hpp"

using namespace okey;
using namespace okey::test;

namespace {

// Koltuk 1: gösterge (siyah 9) elinde.
std::vector<Tile> seat1_with_gosterge() {
  return {kGosterge, T(S, 6), T(S, 7), T(S, 8), T(S, 9), T(S, 10), T(S, 11),
          T(M, 1),   T(M, 2), T(M, 3), T(M, 4), T(Si, 1), T(Si, 2), T(Si, 3)};
}

TileCounts count_table(const Game& g) {
  TileCounts c{};
  for (int s = 0; s < kNumSeats; ++s)
    for (Tile t : g.discards(s)) ++c[t];
  return c;
}

// Tam bilgiyle denetim: tracker'ın bildiği her şey doğru, görünmeyen sayısı da tam.
void expect_consistent(const Game& g, const Tracker& tr) {
  const int me = tr.seat();
  for (int s = 0; s < kNumSeats; ++s) EXPECT_EQ(tr.table_discards(s), g.discards(s)) << "koltuk " << s;
  EXPECT_EQ(tr.draw_pile_count(), g.draw_pile_count());
  EXPECT_EQ(tr.gosterge(), g.gosterge());
  const TileCounts table = count_table(g);
  const TileCounts unseen = tr.unseen(g.hand(me));
  for (int t = 0; t < kNumTileTypes; ++t) {
    int all_hands = 0, hidden_in_others = 0;
    for (int s = 0; s < kNumSeats; ++s) {
      all_hands += g.hand(s)[t];
      if (s == me) {
        EXPECT_EQ(tr.known_in_hand(s)[t], 0);
        continue;
      }
      ASSERT_LE(tr.known_in_hand(s)[t], g.hand(s)[t])
          << "koltuk " << s << " elinde olmayan " << tile_name(static_cast<Tile>(t)) << " biliniyor";
      hidden_in_others += g.hand(s)[t] - tr.known_in_hand(s)[t];
    }
    const int pile = 2 - all_hands - table[t] - (t == g.gosterge() ? 1 : 0);
    ASSERT_EQ(unseen[t], hidden_in_others + pile) << tile_name(static_cast<Tile>(t));
  }
}

}  // namespace

TEST(Tracker, InitialPileFromProfile) { EXPECT_EQ(initial_pile_count(klasik_profile()), 48); }

TEST(Tracker, DealShowsOnlyGosterge) {
  Game g = make_game(winning15());
  Tracker tr = Tracker::from_observation(g.observe(0, true));
  EXPECT_EQ(tr.gosterge(), kGosterge);
  EXPECT_EQ(tr.draw_pile_count(), 48);
  TileCounts expected_seen{};
  expected_seen[kGosterge] = 1;
  EXPECT_EQ(tr.seen(), expected_seen);
  const TileCounts unseen = tr.unseen(g.hand(0));
  for (int t = 0; t < kNumTileTypes; ++t) EXPECT_EQ(unseen[t], 2 - g.hand(0)[t] - expected_seen[t]);
}

TEST(Tracker, TakenTileIsKnownUntilDiscardedAgain) {
  Game g = make_game(winning15(), {}, klasik_profile(), 1000, seat1_with_gosterge());
  g.apply(0, Action::discard(T(K, 2)));
  Tracker tr = Tracker::from_observation(g.observe(2, true));
  EXPECT_EQ(tr.table_discards(0), std::vector<Tile>{T(K, 2)});

  g.apply(1, Action::take_discard(T(K, 2)));
  tr = Tracker::from_observation(g.observe(2, true));
  EXPECT_TRUE(tr.table_discards(0).empty());
  EXPECT_EQ(tr.known_in_hand(1)[T(K, 2)], 1);
  EXPECT_EQ(tr.taken_by(1), std::vector<Tile>{T(K, 2)});
  EXPECT_EQ(tr.seen()[T(K, 2)], 1);
  expect_consistent(g, tr);

  g.apply(1, Action::discard(T(K, 2)));
  tr = Tracker::from_observation(g.observe(2, true));
  EXPECT_EQ(tr.known_in_hand(1)[T(K, 2)], 0);
  EXPECT_EQ(tr.table_discards(1), std::vector<Tile>{T(K, 2)});
  EXPECT_EQ(tr.seen()[T(K, 2)], 1);
  expect_consistent(g, tr);
}

TEST(Tracker, ShowingGostergeRevealsTheSecondCopy) {
  Game g = make_game(winning15(), {}, klasik_profile(), 1000, seat1_with_gosterge());
  g.apply(0, Action::discard(T(K, 2)));
  ASSERT_TRUE(g.is_legal(1, Action::show_gosterge()));
  g.apply(1, Action::show_gosterge());
  Tracker tr = Tracker::from_observation(g.observe(0, true));
  EXPECT_EQ(tr.known_in_hand(1)[kGosterge], 1);
  EXPECT_EQ(tr.unseen(g.hand(0))[kGosterge], 0);  // biri masada, biri koltuk 1'de
  expect_consistent(g, tr);
}

TEST(Tracker, FakeOkeyIsCountedAsItsOwnType) {
  std::vector<Tile> hand = winning15();
  hand.back() = kFakeOkey;  // K2 yerine sahte okey
  Game g = make_game(hand);
  g.apply(0, Action::discard(kFakeOkey));
  Tracker tr = Tracker::from_observation(g.observe(1, true));
  EXPECT_EQ(tr.seen()[kFakeOkey], 1);
  EXPECT_EQ(tr.seen()[kOkey], 0);
  expect_consistent(g, tr);
}

TEST(Tracker, IncrementalUpdatesMatchFullReplayInRealGames) {
  auto greedy = make_bot("greedy");
  auto human = make_bot("humanlike");
  int checks = 0;
  for (std::uint64_t seed = 0; seed < 150; ++seed) {
    Game g(klasik_profile(), seed, static_cast<int>(seed % 4));
    Rng rng(seed);
    std::vector<Tracker> inc;
    std::vector<std::size_t> applied(kNumSeats, 0);
    for (int s = 0; s < kNumSeats; ++s) inc.emplace_back(s, initial_pile_count(klasik_profile()));
    while (!g.finished()) {
      for (int s = 0; s < kNumSeats; ++s) {
        const Observation obs = g.observe(s, true);
        for (; applied[s] < obs.events.size(); ++applied[s]) inc[s].apply(obs.events[applied[s]]);
        Tracker full = Tracker::from_observation(obs);
        ASSERT_EQ(full.seen(), inc[s].seen());
        expect_consistent(g, inc[s]);
        if (HasFatalFailure()) return;
        ++checks;
      }
      const int s = g.turn_seat();
      Bot* bot = (seed % 2 == 0) ? greedy.get() : human.get();
      g.apply(s, bot->act(g.observe(s), rng));
    }
  }
  EXPECT_GT(checks, 10000);
}
