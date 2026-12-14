// Faz 5: arama (search.hpp) testleri.

#include <gtest/gtest.h>

#include <algorithm>

#include "okey/bots.hpp"
#include "okey/decision.hpp"
#include "okey/hand_solver.hpp"
#include "okey/search.hpp"
#include "okey/win.hpp"
#include "test_util.hpp"

using namespace okey;
using namespace okey::test;

namespace {

void expect_same_state(const World& w, const Game& g) {
  for (int s = 0; s < kNumSeats; ++s) ASSERT_EQ(w.hands[s], g.hand(s)) << "koltuk " << s;
  ASSERT_EQ(w.turn_seat, g.turn_seat());
  ASSERT_EQ(w.phase, g.phase());
  ASSERT_EQ(w.turn_index, g.turn_index());
  ASSERT_EQ(w.pile, g.pile());
  if (!g.finished() && g.phase() == Phase::Draw)
    ASSERT_EQ(w.takeable(g.rules()), g.observe(g.turn_seat()).takeable_discard);
}

int total_tiles(const TileCounts& c) { return tile_count(c); }

}  // namespace

// World, Game ile aynı kurallarla ilerler: hızlı politikanın her hamlesi Game'de de yasaldır ve
// iki durum her adımda aynıdır; sonuç (kazanan, bitiş türü) aynıdır.
TEST(World, MirrorsGameUnderFastPolicy) {
  const RulesProfile rules = klasik_profile();
  int wins = 0;
  for (int seed = 0; seed < 200; ++seed) {
    Game g(rules, static_cast<std::uint64_t>(seed) + 4100, seed % 4);
    World w = world_from_game(g);
    expect_same_state(w, g);
    FastPolicyCache cache;
    int winner = -1;
    WinType type = WinType::None;
    while (!g.finished()) {
      const Action a = fast_policy(w, rules, cache);
      ASSERT_TRUE(g.is_legal(g.turn_seat(), a)) << action_type_name(a.type) << " " << a.tile;
      g.apply(g.turn_seat(), a);
      w.apply(a, rules, &winner, &type);
      expect_same_state(w, g);
    }
    ASSERT_EQ(winner, g.result().winner);
    ASSERT_EQ(type, g.result().win_type);
    wins += winner >= 0;
  }
  EXPECT_GT(wins, 150);
}

// Oyun ortasından kurulan dünya: son atış ve bu turda alınan taş günlükten doğru okunur.
TEST(World, FromGameMidGame) {
  const RulesProfile rules = klasik_profile();
  auto greedy = make_bot("greedy");
  for (int seed = 0; seed < 50; ++seed) {
    Game g(rules, static_cast<std::uint64_t>(seed) + 4300, 0);
    Rng rng(seed);
    while (!g.finished()) {
      const World w = world_from_game(g);
      expect_same_state(w, g);
      g.apply(g.turn_seat(), greedy->act(g.observe(g.turn_seat()), rng));
    }
  }
}

TEST(Rollout, EndsWithValidResult) {
  const RulesProfile rules = klasik_profile();
  for (int seed = 0; seed < 100; ++seed) {
    Game g(rules, static_cast<std::uint64_t>(seed) + 4500, seed % 4);
    World w = world_from_game(g);
    const RolloutResult r = rollout(w, rules);
    ASSERT_EQ(w.phase, Phase::Finished);
    if (r.winner >= 0) {
      ASSERT_NE(r.type, WinType::None);
      ASSERT_EQ(total_tiles(w.hands[r.winner]), 14);
      EXPECT_EQ(rollout_value(r, r.winner, rules), win_points(r.type, rules));
      EXPECT_EQ(rollout_value(r, right_of(r.winner), rules), -win_points(r.type, rules));
    } else {
      ASSERT_TRUE(w.pile.empty());
      EXPECT_EQ(rollout_value(r, 0, rules), 0.0);
    }
  }
}

// FastBot (gözlemden) ile fast_policy (tam durumdan) aynı hamleyi seçer ve yasal oyun oynar.
TEST(FastBot, MatchesFastPolicyAndPlaysLegally) {
  const RulesProfile rules = klasik_profile();
  auto bot = make_bot("fast");
  for (int seed = 0; seed < 50; ++seed) {
    Game g(rules, static_cast<std::uint64_t>(seed) + 4700, seed % 4);
    Rng rng(seed);
    while (!g.finished()) {
      const int s = g.turn_seat();
      const Observation obs = g.observe(s);
      const Action a = bot->act(obs, rng);
      ASSERT_TRUE(g.is_legal(s, a));
      if (a.type != ActionType::ShowGosterge) {
        FastPolicyCache cache;
        ASSERT_EQ(a, fast_policy(world_from_game(g), rules, cache));
      }
      g.apply(s, a);
      ASSERT_TRUE(g.check_invariants());
    }
  }
}

// Örneklenen dünya gözlemle tutarlıdır: kendi elim ve rakiplerde bilinen taşlar yerinde,
// el boyutları ve deste sayısı doğru, taş korunumu tam (eller + deste + görülen = 2).
TEST(SampleWorld, ConsistentWithObservation) {
  const RulesProfile rules = klasik_profile();
  auto greedy = make_bot("greedy");
  int checked = 0;
  for (int seed = 0; seed < 30; ++seed) {
    Game g(rules, static_cast<std::uint64_t>(seed) + 4900, seed % 4);
    Rng rng(seed);
    while (!g.finished()) {
      const int s = g.turn_seat();
      const Observation obs = g.observe(s, true);
      const Tracker tr = Tracker::from_observation(obs);
      SeatTileProbs hold{};
      for (auto& row : hold) row.fill(0.3);
      const std::array<const SeatTileProbs*, 2> variants = {nullptr, &hold};
      for (const SeatTileProbs* h : variants) {
        Rng srng(seed * 1000 + g.turn_index());
        const World w = sample_world(obs, tr, h, srng);
        ASSERT_EQ(w.hands[s], obs.hand);
        ASSERT_EQ(static_cast<int>(w.pile.size()), obs.draw_pile_count);
        ASSERT_EQ(w.turn_seat, s);
        ASSERT_EQ(w.phase, obs.phase);
        ASSERT_EQ(w.takeable(rules), obs.takeable_discard);
        TileCounts total = tr.seen();
        for (int q = 0; q < kNumSeats; ++q) {
          ASSERT_EQ(total_tiles(w.hands[q]), obs.hand_sizes[q]) << "koltuk " << q;
          if (q != s)
            for (int t = 0; t < kNumTileTypes; ++t) ASSERT_GE(w.hands[q][t], tr.known_in_hand(q)[t]);
          // Bilinen taşlar görülenlerde de sayılır: bir kez say.
          for (int t = 0; t < kNumTileTypes; ++t)
            total[t] = static_cast<std::uint8_t>(total[t] + w.hands[q][t] - (q != s ? tr.known_in_hand(q)[t] : 0));
        }
        for (Tile t : w.pile) ++total[t];
        for (int t = 0; t < kNumTileTypes; ++t) ASSERT_EQ(total[t], 2) << tile_name(static_cast<Tile>(t));
        ++checked;
      }
      g.apply(s, greedy->act(g.observe(s), rng));
    }
  }
  EXPECT_GT(checked, 1000);
}

// Model olasılıkları örneklemeyi yönlendirir: bir tipin olasılığı 1'e yakın verilen rakip o tipi
// düzgün örneklemeden çok daha sık alır.
TEST(SampleWorld, HoldProbabilitiesBiasSampling) {
  const RulesProfile rules = klasik_profile();
  Game g(rules, 5100, 0);
  const Observation obs = g.observe(0, true);
  const Tracker tr = Tracker::from_observation(obs);
  const TileCounts unseen = tr.unseen(obs.hand);
  int target = -1;
  for (int t = 0; t < kNumTileTypes && target < 0; ++t)
    if (unseen[t] == 2) target = t;
  ASSERT_GE(target, 0);
  SeatTileProbs hold = uniform_hold_probabilities(tr, obs.hand, obs.hand_sizes);
  hold[2][target] = 0.99;
  int uniform_hits = 0, model_hits = 0;
  for (int i = 0; i < 400; ++i) {
    Rng r1(i), r2(i);
    uniform_hits += sample_world(obs, tr, nullptr, r1).hands[2][target] > 0;
    model_hits += sample_world(obs, tr, &hold, r2).hands[2][target] > 0;
  }
  EXPECT_GT(model_hits, uniform_hits + 100);
}

// Monte Carlo: aynı tohumla aynı sonuç; bitiren hamlenin değeri tam bitiş puanıdır ve en iyidir.
TEST(MonteCarlo, DeterministicAndFinishIsBest) {
  const RulesProfile rules = klasik_profile();
  // Koltuk 0 bitirebilir: 3 seri + 1 per + 1 fazla taş.
  const std::vector<Tile> hand = {T(S, 1),  T(S, 2),  T(S, 3),  T(M, 4),  T(M, 5),  T(M, 6),  T(K, 7), T(K, 8),
                                  T(K, 9),  T(K, 10), T(S, 11), T(M, 11), T(K, 11), T(Si, 11), T(M, 1)};
  Game g = make_game(hand);
  const World base = world_from_game(g);
  std::vector<Action> cands = {Action::discard(T(S, 1)), Action::finish(T(M, 1)), Action::discard(T(K, 7))};
  ASSERT_TRUE(g.is_legal(0, cands[1]));
  Determinizer det = [&](int, Rng& rng) {
    World w = base;
    rng.shuffle(w.pile);
    return w;
  };
  MonteCarloParams p;
  p.worlds = 16;
  p.seed = 7;
  const auto a = monte_carlo(0, cands, det, rules, p);
  const auto b = monte_carlo(0, cands, det, rules, p);
  ASSERT_EQ(a.size(), 3u);
  for (std::size_t i = 0; i < a.size(); ++i) {
    EXPECT_EQ(a[i].action, b[i].action);
    EXPECT_EQ(a[i].mean, b[i].mean);
    EXPECT_EQ(a[i].n, 16);
  }
  EXPECT_EQ(a.front().action, cands[1]);
  EXPECT_EQ(a.front().mean, win_points(WinType::Normal, rules));
}

namespace {

std::vector<CandidateValue> midgame_search(const MonteCarloParams& p) {
  const RulesProfile rules = klasik_profile();
  auto greedy = make_bot("greedy");
  Game g(rules, 5300, 0);
  Rng rng(1);
  while (g.turn_index() < 12 || g.turn_seat() != 0 || g.phase() != Phase::Discard)
    g.apply(g.turn_seat(), greedy->act(g.observe(g.turn_seat()), rng));
  const Observation obs = g.observe(0, true);
  const Tracker tr = Tracker::from_observation(obs);
  std::vector<Action> cands;
  for (const auto& e : decide_v1(obs, tr).discards) {
    if (cands.size() >= 3) break;
    cands.push_back(Action::discard(e.tile));
  }
  Determinizer det = [&](int, Rng& r) { return sample_world(obs, tr, nullptr, r); };
  return monte_carlo(0, cands, det, rules, p);
}

}  // namespace

// Dünya i'nin rastgeleliği yalnız (seed, i)'den gelir: iş parçacığı sayısı sonucu değiştirmez.
TEST(MonteCarlo, ThreadCountDoesNotChangeResult) {
  MonteCarloParams p;
  p.worlds = 40;
  p.seed = 11;
  p.threads = 1;
  const auto a = midgame_search(p);
  p.threads = 4;
  const auto b = midgame_search(p);
  ASSERT_EQ(a.size(), b.size());
  for (std::size_t i = 0; i < a.size(); ++i) {
    EXPECT_EQ(a[i].action, b[i].action);
    EXPECT_DOUBLE_EQ(a[i].mean, b[i].mean);
    EXPECT_DOUBLE_EQ(a[i].se, b[i].se);
    EXPECT_EQ(a[i].n, 40);
  }
}

// Zaman bütçesi: bütçe dolunca durur ama en az min_worlds dünya oynanır.
TEST(MonteCarlo, TimeBudgetStopsEarlyAfterMinWorlds) {
  MonteCarloParams p;
  p.worlds = 1000000;
  p.min_worlds = 8;
  p.time_budget_ms = 1e-6;
  p.threads = 2;
  const auto a = midgame_search(p);
  EXPECT_GE(a.front().n, 8);
  EXPECT_LT(a.front().n, 1000);
}

namespace {

// Koltuk 0 ve 2'de verilen bot, 1 ve 3'te enginev1; f(obs, action) koltuk 0'ın her kararında.
template <class F>
void play_v3_games(const std::string& spec, int games, F&& f) {
  auto e0 = make_bot(spec), e2 = make_bot(spec), v1 = make_bot("enginev1"), v3 = make_bot("enginev1");
  std::array<Bot*, kNumSeats> bots = {e0.get(), v1.get(), e2.get(), v3.get()};
  for (int seed = 0; seed < games; ++seed) {
    Game g(klasik_profile(), static_cast<std::uint64_t>(seed) + 5500, seed % 4);
    std::array<Rng, kNumSeats> rngs = {Rng(seed), Rng(seed + 1), Rng(seed + 2), Rng(seed + 3)};
    while (!g.finished()) {
      const int s = g.turn_seat();
      const Observation obs = g.observe(s, bots[s]->needs_events());
      const Action a = bots[s]->act(obs, rngs[s]);
      ASSERT_TRUE(g.is_legal(s, a)) << action_type_name(a.type) << " " << a.tile;
      if (s == 0) f(obs, a);
      g.apply(s, a);
      ASSERT_TRUE(g.check_invariants());
    }
    EXPECT_NE(g.result().outcome, Outcome::Aborted);
  }
}

}  // namespace

TEST(EngineBotV3, PlaysLegalGamesAndNeverDiscardsOkey) {
  EngineV3Params p;
  p.candidates = 3;
  p.mc.worlds = 8;
  p.z = 0.0;  // aramanın en iyisi her zaman: arama yolu sık çalışsın
  int decisions = 0, searched = 0;
  play_v3_games("enginev3:3:8:0:1", 6, [&](const Observation& obs, const Action& a) {
    if (a.type == ActionType::Discard) ASSERT_NE(a.tile, obs.okey) << "motor okey attı";
    std::vector<CandidateValue> values;
    const Decision d = decide_v3(obs, p, &values);
    ASSERT_EQ(d.action, a);  // aynı gözlem aynı aramayı verir
    if (!values.empty()) {
      ++searched;
      ASSERT_GE(values.size(), 2u);
      for (const auto& v : values) ASSERT_EQ(v.n, 8);
      // z = 0: seçilen hamle en yüksek ortalamalıdır (eşitlikte v2'nin kararı kalır).
      const auto chosen = std::find_if(values.begin(), values.end(),
                                       [&](const CandidateValue& v) { return v.action == d.action; });
      ASSERT_NE(chosen, values.end());
      ASSERT_EQ(chosen->mean, values.front().mean);
    }
    ++decisions;
  });
  EXPECT_GT(decisions, 50);
  EXPECT_GT(searched, 25);
}

// Kapı hiç açılmazsa (z çok büyük) v3 = v2.
TEST(EngineBotV3, WithClosedGateEqualsV2) {
  EngineV3Params p;
  p.mc.worlds = 4;
  p.z = 1e9;
  int checked = 0;
  play_v3_games("enginev2", 8, [&](const Observation& obs, const Action& a) {
    const Decision d = decide_v3(obs, p);
    ASSERT_EQ(d.action, a);
    ASSERT_EQ(d.explanation_key, decide_v2(obs, p.base).explanation_key);
    ++checked;
  });
  EXPECT_GT(checked, 50);
}

TEST(EngineBotV3, SpecParsing) {
  EXPECT_EQ(make_bot("enginev3")->name(), "enginev3");
  EXPECT_EQ(make_bot("enginev3:4:32:2:0")->name(), "enginev3");
  EXPECT_THROW(make_bot("enginev3:4:32"), std::invalid_argument);
  EXPECT_THROW(make_bot("enginev3:0:32:2:1"), std::invalid_argument);
  EXPECT_THROW(make_bot("enginev3:x:32:2:1"), std::invalid_argument);
  EXPECT_EQ(make_bot("fast")->name(), "fast");
}

// Konum değerlendirmesi: bitirebilen elde üç modda da bitiş en iyi; sonuç deterministik; yasal
// olmayan aday reddedilir.
TEST(EvaluateActions, FinishIsBestInEveryModeAndIllegalIsRejected) {
  const std::vector<Tile> hand = {T(S, 1),  T(S, 2),  T(S, 3),  T(M, 4),  T(M, 5),  T(M, 6),  T(K, 7), T(K, 8),
                                  T(K, 9),  T(K, 10), T(S, 11), T(M, 11), T(K, 11), T(Si, 11), T(M, 1)};
  const Game g = make_game(hand);
  const std::vector<Action> cands = {Action::discard(T(S, 1)), Action::finish(T(M, 1)), Action::discard(T(K, 7))};
  MonteCarloParams mc;
  mc.worlds = 24;
  mc.seed = 3;
  for (EvalMode mode : {EvalMode::Oracle, EvalMode::Model, EvalMode::Uniform}) {
    const auto a = evaluate_actions(g, cands, mode, mc);
    const auto b = evaluate_actions(g, cands, mode, mc);
    ASSERT_EQ(a.size(), 3u);
    EXPECT_EQ(a.front().action, Action::finish(T(M, 1)));
    for (std::size_t i = 0; i < a.size(); ++i) {
      EXPECT_EQ(a[i].action, b[i].action);
      EXPECT_EQ(a[i].mean, b[i].mean);
      EXPECT_EQ(a[i].n, 24);
      if (i > 0) EXPECT_LE(a[i].mean, a[i - 1].mean);
    }
  }
  EXPECT_THROW(evaluate_actions(g, {Action::discard(T(Si, 5))}, EvalMode::Oracle, mc), std::invalid_argument);
}
