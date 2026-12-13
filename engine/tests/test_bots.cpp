#include <gtest/gtest.h>

#include <algorithm>

#include "okey/bots.hpp"
#include "test_util.hpp"

using namespace okey;
using namespace okey::test;

namespace {

Action act_for(Bot& bot, const Game& g, std::uint64_t seed = 1) {
  Rng rng(seed);
  return bot.act(g.observe(g.turn_seat()), rng);
}

}  // namespace

// --- Fabrika ---

TEST(Bots, FactoryBuildsKnownSpecs) {
  EXPECT_EQ(make_bot("random")->name(), "random");
  EXPECT_EQ(make_bot("greedy")->name(), "greedy");
  EXPECT_EQ(make_bot("greedy:3")->name(), "greedy");
  EXPECT_EQ(make_bot("humanlike")->name(), "humanlike");
  EXPECT_EQ(make_bot("humanlike:2.0:0.2")->name(), "humanlike");
  EXPECT_THROW(make_bot("yok"), std::invalid_argument);
}

// --- Bağ skoru ---

TEST(Affinity, LonelyTileScoresLowerThanConnectedTile) {
  TileCounts h = counts_of({T(S, 4), T(S, 5), T(M, 5), T(K, 13)});
  RulesProfile r = klasik_profile();
  EXPECT_GT(tile_affinity(h, T(S, 5), kOkey, r), tile_affinity(h, T(K, 13), kOkey, r));
  EXPECT_EQ(tile_affinity(h, T(K, 13), kOkey, r), 0.0);
}

TEST(Affinity, OkeyIsNeverLonely) {
  TileCounts h = counts_of({kOkey, T(K, 13)});
  EXPECT_GT(tile_affinity(h, kOkey, kOkey, klasik_profile()), 1000.0);
}

TEST(Affinity, FakeOkeyUsesOkeyValue) {
  // Okey siyah 10; sahte okey siyah 11'in komşusu sayılır.
  TileCounts h = counts_of({kFakeOkey, T(Si, 11)});
  EXPECT_GT(tile_affinity(h, kFakeOkey, kOkey, klasik_profile()), 0.0);
}

TEST(Affinity, WrapNeighborsCountWhenAllowed) {
  TileCounts h = counts_of({T(M, 13), T(M, 1)});
  RulesProfile r = klasik_profile();
  EXPECT_GT(tile_affinity(h, T(M, 1), kOkey, r), 0.0);
  r.gruplar.seri_12_13_1_gecerli = false;
  EXPECT_EQ(tile_affinity(h, T(M, 1), kOkey, r), 0.0);
}

// --- Karar davranışı ---

TEST(Bots, AllBotsFinishWhenTheyCan) {
  for (const char* spec : {"random", "greedy", "humanlike"}) {
    Game g = make_game(winning15());
    auto bot = make_bot(spec);
    Action a = act_for(*bot, g);
    EXPECT_EQ(a.type, ActionType::Finish) << spec;
  }
}

TEST(Bots, GreedyPrefersFinishingWithOkey) {
  auto h = winning15();
  h.back() = kOkey;  // K2 yerine okey: okeyle bitebilir
  Game g = make_game(h);
  GreedyBot bot;
  EXPECT_EQ(act_for(bot, g), Action::finish(kOkey));
}

TEST(Bots, GreedyDiscardsLoneliestTile) {
  // Gruplar + yalnız K13: bitmeyen el (S4 eksik), K13 atılmalı.
  std::vector<Tile> h = {T(S, 1),  T(S, 2),  T(S, 3),  T(M, 5),  T(Si, 5), T(K, 5),  T(K, 13),
                         T(K, 7),  T(K, 8),  T(K, 9),  T(K, 10), T(M, 11), T(M, 12), T(M, 6),
                         T(M, 7)};
  Game g = make_game(h);
  GreedyBot bot;
  EXPECT_EQ(act_for(bot, g), Action::discard(T(K, 13)));
}

TEST(Bots, GreedyTakesUsefulDiscardAndDrawsOtherwise) {
  std::vector<Tile> seat1 = {T(K, 3), T(K, 4),  T(M, 1),  T(M, 2),  T(M, 3),  T(Si, 1), T(Si, 2),
                             T(Si, 3), T(S, 7), T(S, 8),  T(S, 9),  T(S, 10), T(S, 11), T(M, 9)};
  GreedyBot bot;
  {
    Game g = make_game(winning15(), {}, klasik_profile(), 1000, seat1);
    g.apply(0, Action::discard(T(K, 2)));  // K2, K3 K4'ü tamamlar
    EXPECT_EQ(act_for(bot, g), Action::take_discard(T(K, 2)));
  }
  {
    Game g = make_game(winning15(), {}, klasik_profile(), 1000, seat1);
    g.apply(0, Action::discard(T(M, 13)));  // koltuk 1 için işe yaramaz
    EXPECT_EQ(act_for(bot, g), Action::draw_pile());
  }
}

TEST(Bots, GreedyDoesNotTakeATileItWouldDiscardRightAway) {
  // Koltuk 1'in eli çok bağlantılı ama bitmiyor (Si3 yok). K3'ün skoru 6 (eşik 5'i geçer)
  // ama alınsa elin en yalnız taşı olur ve hemen geri atılırdı.
  std::vector<Tile> seat1 = {T(S, 1), T(S, 2),  T(S, 3),  T(S, 4),  T(S, 5),  T(M, 1),  T(M, 2),
                             T(M, 3), T(M, 4),  T(M, 5),  T(Si, 1), T(Si, 2), T(Si, 4), T(Si, 5)};
  auto seat0 = winning15();
  seat0.back() = T(K, 3);
  Game g = make_game(seat0, {}, klasik_profile(), 1000, seat1);
  g.apply(0, Action::discard(T(K, 3)));
  TileCounts with_k3 = g.hand(1);
  ++with_k3[T(K, 3)];
  ASSERT_EQ(tile_affinity(with_k3, T(K, 3), kOkey, klasik_profile()), 6.0);
  GreedyBot bot;
  EXPECT_EQ(act_for(bot, g), Action::draw_pile());
}

TEST(PlayGame, GreedyDoesNotCycleTilesAroundTheTable) {
  // Regresyon: arena seed=1, dağıtım 806 eskiden 1000 turda iptal oluyordu
  // (dört açgözlü bot aynı taşı sonsuza dek birbirine aktarıyordu).
  const std::uint64_t deal_seed = 1ull * 0x9E3779B97F4A7C15ull + 806;
  const std::uint64_t bot_seed = deal_seed ^ 0xD1B54A32D192ED03ull;
  auto b0 = make_bot("greedy"), b1 = make_bot("greedy"), b2 = make_bot("greedy"), b3 = make_bot("greedy");
  std::array<Bot*, 4> bots = {b0.get(), b1.get(), b2.get(), b3.get()};
  EXPECT_NE(play_game(klasik_profile(), deal_seed, 806 % 4, bots, bot_seed).outcome, Outcome::Aborted);
}

TEST(Bots, GreedyShowsGostergeFirst) {
  auto h = winning15();
  h[0] = kGosterge;  // S1 yerine gösterge: el bitmez ama gösterge gösterilebilir
  Game g = make_game(h);
  GreedyBot bot;
  EXPECT_EQ(act_for(bot, g), Action::show_gosterge());
}

TEST(Bots, HumanLikeIsDeterministicGivenRngSeed) {
  HumanLikeBot bot(3.0, 0.3);
  int differ_from_greedy = 0;
  GreedyBot greedy;
  for (std::uint64_t seed = 0; seed < 50; ++seed) {
    Game g(klasik_profile(), seed, 0);
    Action a1 = act_for(bot, g, seed), a2 = act_for(bot, g, seed);
    EXPECT_EQ(a1, a2);
    differ_from_greedy += (a1 != act_for(greedy, g, seed));
  }
  EXPECT_GT(differ_from_greedy, 0);
}

// --- Oyun oynatma ---

TEST(PlayGame, AllBotsPlayLegalGamesWithConservation) {
  for (const char* spec : {"random", "greedy", "humanlike"}) {
    auto b0 = make_bot(spec), b1 = make_bot(spec), b2 = make_bot(spec), b3 = make_bot(spec);
    std::array<Bot*, 4> bots = {b0.get(), b1.get(), b2.get(), b3.get()};
    for (std::uint64_t seed = 0; seed < 200; ++seed) {
      GameResult r = play_game(klasik_profile(), seed, static_cast<int>(seed % 4), bots, seed * 7, true);
      ASSERT_NE(r.outcome, Outcome::InProgress) << spec;
      ASSERT_NE(r.outcome, Outcome::Aborted) << spec;
    }
  }
}

TEST(PlayGame, SameSeedsSameResult) {
  auto a = make_bot("humanlike"), b = make_bot("greedy"), c = make_bot("random"), d = make_bot("greedy");
  std::array<Bot*, 4> bots = {a.get(), b.get(), c.get(), d.get()};
  for (std::uint64_t seed = 0; seed < 50; ++seed) {
    GameResult r1 = play_game(klasik_profile(), seed, 1, bots, 99);
    GameResult r2 = play_game(klasik_profile(), seed, 1, bots, 99);
    EXPECT_EQ(r1.outcome, r2.outcome);
    EXPECT_EQ(r1.winner, r2.winner);
    EXPECT_EQ(r1.turns, r2.turns);
    EXPECT_EQ(r1.score_delta, r2.score_delta);
  }
}

TEST(PlayGame, GreedyBotsFinishGames) {
  auto b0 = make_bot("greedy"), b1 = make_bot("greedy"), b2 = make_bot("greedy"), b3 = make_bot("greedy");
  std::array<Bot*, 4> bots = {b0.get(), b1.get(), b2.get(), b3.get()};
  int wins = 0;
  for (std::uint64_t seed = 0; seed < 500; ++seed)
    wins += play_game(klasik_profile(), seed, 0, bots, seed).outcome == Outcome::Win;
  EXPECT_GT(wins, 100);  // açgözlü botlar oyunların önemli bir kısmını bitirmeli
}

TEST(PlayGame, GreedyNeverDiscardsOkey) {
  auto b = make_bot("greedy");
  for (std::uint64_t seed = 0; seed < 200; ++seed) {
    Game g(klasik_profile(), seed, 0);
    Rng rng(seed);
    while (!g.finished()) {
      int s = g.turn_seat();
      Action a = b->act(g.observe(s), rng);
      ASSERT_FALSE(a.type == ActionType::Discard && a.tile == g.okey());
      g.apply(s, a);
    }
  }
}
