#include <gtest/gtest.h>

#include <algorithm>
#include <set>
#include <string>
#include <vector>

#include "okey/decision.hpp"
#include "okey/hand_solver.hpp"
#include "okey/opponent_net.hpp"
#include "test_util.hpp"

using namespace okey;
using namespace okey::test;

namespace {

const Tile J = kOkey;

Decision decide_for(const Game& g, int seat, const EngineParams& p = {}) {
  const Observation obs = g.observe(seat, true);
  return decide_v1(obs, Tracker::from_observation(obs), p);
}

// Koltuk 1: K2 gelirse biter (S6-S10, M1-M4, Si1-Si3, K3 K4).
std::vector<Tile> seat1_needs_k2() {
  return {T(S, 6), T(S, 7), T(S, 8), T(S, 9), T(S, 10), T(M, 1), T(M, 2),
          T(M, 3), T(M, 4), T(Si, 1), T(Si, 2), T(Si, 3), T(K, 3), T(K, 4)};
}

// Koltuk 1: 13 taş gruplu + yalnız Si7; M12 işine yaramaz.
std::vector<Tile> seat1_m12_useless() {
  return {T(S, 6), T(S, 7),  T(S, 8),  T(S, 9),  T(S, 10), T(S, 11), T(Si, 1),
          T(Si, 2), T(Si, 3), T(Si, 4), T(M, 1),  T(M, 2),  T(M, 3),  T(Si, 7)};
}

std::vector<Tile> seat1_with_gosterge() {
  return {kGosterge, T(S, 6), T(S, 7), T(S, 8), T(S, 9), T(S, 10), T(S, 11),
          T(M, 1),   T(M, 2), T(M, 3), T(M, 4), T(Si, 1), T(Si, 2), T(Si, 3)};
}

const std::set<std::string>& known_keys() {
  static const std::set<std::string> keys = {
      "gosterge_goster",   "bitir_normal",        "bitir_okey_atarak",   "bitir_cift",
      "bitir_okey_atarak_cift", "al_okey",        "al_bitiriyor",        "al_eksik_azaliyor",
      "al_ilerleten_artiyor",   "al_zorunlu",     "cek_desteden",        "at_en_az_eksik",
      "at_ilerleten_en_cok",    "at_tehlikeden_kacin", "at_zorunlu",        "at_savunma"};
  return keys;
}

}  // namespace

// --- Bitirme, gösterge, alma ---

TEST(Decision, FinishesWhenPossible) {
  Game g = make_game(winning15());
  Decision d = decide_for(g, 0);
  EXPECT_EQ(d.action, Action::finish(T(K, 2)));
  EXPECT_EQ(d.explanation_key, "bitir_normal");
}

TEST(Decision, PrefersFinishingWithOkey) {
  auto hand = winning15();
  hand.back() = J;  // K2 yerine okey: okeyi atarak da, başka taş atarak da biter
  Game g = make_game(hand);
  Decision d = decide_for(g, 0);
  EXPECT_EQ(d.action, Action::finish(J));
  EXPECT_EQ(d.explanation_key, "bitir_okey_atarak");
}

TEST(Decision, ShowsGostergeWhenAllowed) {
  Game g = make_game(winning15(), {}, klasik_profile(), 1000, seat1_with_gosterge());
  g.apply(0, Action::discard(T(K, 2)));
  Decision d = decide_for(g, 1);
  EXPECT_EQ(d.action, Action::show_gosterge());
  EXPECT_EQ(d.explanation_key, "gosterge_goster");
}

TEST(Decision, TakesOkeyFromLeft) {
  auto hand = winning15();
  hand.back() = J;
  Game g = make_game(hand, {}, klasik_profile(), 1000, seat1_m12_useless());
  g.apply(0, Action::discard(J));
  Decision d = decide_for(g, 1);
  EXPECT_EQ(d.action, Action::take_discard(J));
  EXPECT_EQ(d.explanation_key, "al_okey");
}

TEST(Decision, TakesTileThatFinishesThenFinishes) {
  Game g = make_game(winning15(), {}, klasik_profile(), 1000, seat1_needs_k2());
  g.apply(0, Action::discard(T(K, 2)));
  Decision d = decide_for(g, 1);
  EXPECT_EQ(d.action, Action::take_discard(T(K, 2)));
  EXPECT_EQ(d.explanation_key, "al_bitiriyor");
  g.apply(1, d.action);
  Decision d2 = decide_for(g, 1);
  EXPECT_EQ(d2.action.type, ActionType::Finish);
}

TEST(Decision, DrawsWhenLeftTileDoesNotHelp) {
  Game g = make_game(winning15(), {}, klasik_profile(), 1000, seat1_m12_useless());
  g.apply(0, Action::discard(T(M, 12)));
  Decision d = decide_for(g, 1);
  EXPECT_EQ(d.action, Action::draw_pile());
  EXPECT_EQ(d.explanation_key, "cek_desteden");
  EXPECT_EQ(d.deficiency, 1);
}

// --- Atış ---

TEST(Decision, DiscardsTheIsolatedTile) {
  // 13 taş gruplu + K2 + Si7 (ikisi de yalnız) ... + M13 ile tamamlanan M11 M12: Si7 ya da K2 gider.
  std::vector<Tile> hand = {T(S, 1), T(S, 2),  T(S, 3),  T(M, 5),  T(Si, 5), T(K, 5),  T(S, 5), T(K, 7),
                            T(K, 8), T(K, 9),  T(K, 10), T(M, 11), T(M, 12), T(M, 13), T(Si, 12)};
  Game g = make_game(hand);
  Decision d = decide_for(g, 0);
  ASSERT_EQ(d.action.type, ActionType::Finish);  // Si12 atılarak biter
  hand.back() = T(Si, 7);
  hand[13] = T(K, 1);  // M13 yerine K1: M11 M12 eksik, K1 ve Si7 yalnız
  Game g2 = make_game(hand);
  Decision d2 = decide_for(g2, 0);
  ASSERT_EQ(d2.action.type, ActionType::Discard);
  EXPECT_TRUE(d2.action.tile == T(Si, 7) || d2.action.tile == T(K, 1)) << tile_name(static_cast<Tile>(d2.action.tile));
  EXPECT_EQ(d2.deficiency, 1);
  EXPECT_FALSE(d2.discards.empty());
}

TEST(Decision, AvoidsFeedingTheRightPlayer) {
  // Koltuk 0; sağdaki (koltuk 1) daha önce benden K7 aldı. K8 ve S12 ikisi de yalnız:
  // tehlike olmadan eşitlikte büyük kimlik (K8) atılır, tehlikeyle S12.
  const RulesProfile rules = klasik_profile();
  std::vector<Tile> hand = {T(S, 1),   T(S, 2),   T(S, 3),   T(M, 5),  T(Si, 5), T(K, 5),  T(S, 5), T(M, 11),
                            T(M, 12),  T(M, 13),  T(Si, 1),  T(Si, 2), T(Si, 3), T(K, 8),  T(S, 12)};
  Observation obs;
  obs.rules = &rules;
  obs.seat = 0;
  obs.turn_seat = 0;
  obs.phase = Phase::Discard;
  obs.gosterge = kGosterge;
  obs.okey = kOkey;
  obs.hand = counts_of(hand);
  for (int t = 0; t < kNumTileTypes; ++t)
    if (obs.hand[t] > 0) obs.legal_actions.push_back(Action::discard(static_cast<Tile>(t)));
  Tracker tr(0, initial_pile_count(rules));
  tr.apply({EventType::Deal, -1, kGosterge, 0});
  tr.apply({EventType::Discard, 0, T(K, 7), 0});
  tr.apply({EventType::TakeDiscard, 1, T(K, 7), 1});

  EXPECT_GT(simple_danger(T(K, 8), tr, kOkey, rules), 0.0);
  EXPECT_EQ(simple_danger(T(S, 12), tr, kOkey, rules), 0.0);

  EngineParams no_danger{100.0, 0.0, 0.0, 3};
  Decision d0 = decide_v1(obs, tr, no_danger);
  EXPECT_EQ(d0.action, Action::discard(T(K, 8)));

  EngineParams with_danger{100.0, 0.0, 1.0, 3};
  Decision d1 = decide_v1(obs, tr, with_danger);
  EXPECT_EQ(d1.action, Action::discard(T(S, 12)));
  EXPECT_EQ(d1.explanation_key, "at_tehlikeden_kacin");
}

TEST(Decision, EvaluationMatchesFormula) {
  auto greedy = make_bot("greedy");
  const EngineParams p;
  int checked = 0;
  for (std::uint64_t seed = 0; seed < 40; ++seed) {
    Game g(klasik_profile(), seed, 0);
    Rng rng(seed);
    while (!g.finished()) {
      const int s = g.turn_seat();
      if (g.phase() == Phase::Discard && g.turn_index() % 5 == 2) {
        const Observation obs = g.observe(s, true);
        const Tracker tr = Tracker::from_observation(obs);
        const TileCounts unseen = tr.unseen(obs.hand);
        const auto evals = evaluate_discards(obs.hand, obs.okey, *obs.rules, unseen, tr, p);
        ASSERT_FALSE(evals.empty());
        double best = evals.front().score;
        ASSERT_GE(evals.front().ukeire, 0) << "en iyi adayın ilerleten sayısı hesaplanmalı";
        for (const auto& e : evals) {
          TileCounts h14 = obs.hand;
          --h14[e.tile];
          ASSERT_NE(e.tile, obs.okey);
          ASSERT_EQ(e.deficiency, deficiency(h14, obs.okey, *obs.rules));
          ASSERT_DOUBLE_EQ(e.danger, simple_danger(e.tile, tr, obs.okey, *obs.rules));
          if (e.ukeire >= 0) {
            ASSERT_EQ(e.ukeire, improving_weight(h14, obs.okey, *obs.rules, unseen));
            ASSERT_NEAR(e.score, -p.w_deficiency * e.deficiency + p.w_ukeire * e.ukeire - p.w_danger * e.danger,
                        1e-9);
          } else {
            // Budanan aday: skoru gerçek skorun üst sınırı, gerçek skor da seçilenin altında.
            const DiscardEval& top = evals.front();
            const double real = -p.w_deficiency * e.deficiency +
                                p.w_ukeire * improving_weight(h14, obs.okey, *obs.rules, unseen) -
                                p.w_danger * e.danger;
            ASSERT_GE(e.score + 1e-9, real);
            ASSERT_TRUE(real < top.score - 1e-9 || (real <= top.score + 1e-9 && e.tile < top.tile))
                << "budanan aday en iyiyi geçiyor: " << e.tile;
          }
          ASSERT_LE(e.score, best + 1e-9) << "adaylar skora göre sıralı olmalı";
          best = e.score;
        }
        ++checked;
      }
      g.apply(s, greedy->act(g.observe(s), rng));
    }
  }
  EXPECT_GT(checked, 100);
}

// --- Oyunlar ---

TEST(EngineBotV1, PlaysLegalGamesAndNeverDiscardsOkey) {
  auto e0 = make_bot("enginev1"), e1 = make_bot("enginev1"), g2 = make_bot("greedy"), g3 = make_bot("greedy");
  std::array<Bot*, kNumSeats> bots = {e0.get(), g2.get(), e1.get(), g3.get()};
  int finished = 0;
  for (std::uint64_t seed = 0; seed < 60; ++seed) {
    Game g(klasik_profile(), seed, static_cast<int>(seed % 4));
    std::array<Rng, kNumSeats> rngs = {Rng(seed), Rng(seed + 1), Rng(seed + 2), Rng(seed + 3)};
    while (!g.finished()) {
      const int s = g.turn_seat();
      const Observation obs = g.observe(s, bots[s]->needs_events());
      const Action a = bots[s]->act(obs, rngs[s]);
      ASSERT_TRUE(g.is_legal(s, a)) << action_type_name(a.type) << " " << a.tile;
      if (s % 2 == 0 && a.type == ActionType::Discard) ASSERT_NE(a.tile, g.okey()) << "motor okey attı";
      if (s % 2 == 0) {
        const Decision d = decide_v1(obs, Tracker::from_observation(obs));
        ASSERT_TRUE(known_keys().count(d.explanation_key)) << "bilinmeyen anahtar: " << d.explanation_key;
      }
      g.apply(s, a);
      ASSERT_TRUE(g.check_invariants());
    }
    EXPECT_NE(g.result().outcome, Outcome::Aborted);
    finished += g.result().outcome == Outcome::Win;
  }
  EXPECT_GT(finished, 30);
}

// Çekme kararı tanımına göre (süzgeçsiz, kaba kuvvet): eksik düşüyorsa ya da aynı eksikte
// ilerleten görünmeyen taş en az take_margin artıyorsa al.
TEST(EngineBotV1, DrawDecisionMatchesDefinition) {
  auto engine = make_bot("enginev1"), greedy = make_bot("greedy");
  const EngineParams params;
  int checked = 0, taken = 0;
  for (std::uint64_t seed = 0; seed < 40; ++seed) {
    Game g(klasik_profile(), seed + 500, static_cast<int>(seed % 4));
    Rng rng(seed);
    while (!g.finished()) {
      const int s = g.turn_seat();
      const Observation obs = g.observe(s, s == 0);
      if (s == 0 && obs.phase == Phase::Draw && obs.takeable_discard >= 0 &&
          obs.takeable_discard != obs.okey &&
          std::count(obs.legal_actions.begin(), obs.legal_actions.end(), Action::draw_pile()) > 0 &&
          std::count(obs.legal_actions.begin(), obs.legal_actions.end(), Action::show_gosterge()) == 0) {
        const Tile t = static_cast<Tile>(obs.takeable_discard);
        TileCounts h15 = obs.hand;
        ++h15[t];
        if (finish_options(h15, obs.okey, *obs.rules).empty()) {
          const Tracker tracker = Tracker::from_observation(obs);
          const TileCounts unseen = tracker.unseen(obs.hand);
          int d0 = 0;
          const int uk0 = improving_weight(obs.hand, obs.okey, *obs.rules, unseen, &d0);
          bool expect_take = false;
          for (int x = 0; x < kNumTileTypes && !expect_take; ++x) {
            if (h15[x] == 0 || x == t || x == obs.okey) continue;
            TileCounts h14 = h15;
            --h14[x];
            int dx = 0;
            const int ukx = improving_weight(h14, obs.okey, *obs.rules, unseen, &dx);
            expect_take = dx < d0 || (dx == d0 && ukx >= uk0 + params.take_margin);
          }
          const Decision d = decide_v1(obs, tracker, params);
          ASSERT_EQ(d.action.type == ActionType::TakeDiscard, expect_take)
              << "tohum " << seed << " " << d.explanation_key << " d=" << d.deficiency << " uk=" << d.ukeire;
          ++checked;
          taken += expect_take;
        }
      }
      const Action a = s == 0 ? engine->act(obs, rng) : greedy->act(g.observe(s), rng);
      g.apply(s, a);
    }
  }
  EXPECT_GT(checked, 200);
  EXPECT_GT(taken, 10);
}

TEST(EngineBotV1, SpecParsing) {
  EXPECT_EQ(make_bot("enginev1")->name(), "enginev1");
  EXPECT_TRUE(make_bot("enginev1:10:0.5:2:4")->needs_events());
  EXPECT_THROW(make_bot("enginev1:1:2"), std::invalid_argument);
  EXPECT_FALSE(make_bot("greedy")->needs_events());
}

// --- Engine v2 ---

namespace {

// Koltuk 0 ve 2'de verilen bot, 1 ve 3'te enginev1; her hamlede f(gözlem, hamle) çağrılır.
template <class F>
void play_v2_games(const std::string& spec, int games, F&& f) {
  auto e0 = make_bot(spec), e2 = make_bot(spec), v1 = make_bot("enginev1"), v3 = make_bot("enginev1");
  std::array<Bot*, kNumSeats> bots = {e0.get(), v1.get(), e2.get(), v3.get()};
  for (int seed = 0; seed < games; ++seed) {
    Game g(klasik_profile(), static_cast<std::uint64_t>(seed) + 900, seed % 4);
    std::array<Rng, kNumSeats> rngs = {Rng(seed), Rng(seed + 1), Rng(seed + 2), Rng(seed + 3)};
    while (!g.finished()) {
      const int s = g.turn_seat();
      const Observation obs = g.observe(s, bots[s]->needs_events());
      const Action a = bots[s]->act(obs, rngs[s]);
      ASSERT_TRUE(g.is_legal(s, a)) << action_type_name(a.type) << " " << a.tile;
      if (s % 2 == 0) f(obs, a);
      g.apply(s, a);
      ASSERT_TRUE(g.check_invariants());
    }
    EXPECT_NE(g.result().outcome, Outcome::Aborted);
  }
}

}  // namespace

TEST(EngineBotV2, PlaysLegalGamesAndNeverDiscardsOkey) {
  int decisions = 0;
  play_v2_games("enginev2", 30, [&](const Observation& obs, const Action& a) {
    if (a.type == ActionType::Discard) ASSERT_NE(a.tile, obs.okey) << "motor okey attı";
    const Decision d = decide_v2(obs);
    ASSERT_EQ(d.action, a);
    ASSERT_TRUE(known_keys().count(d.explanation_key)) << "bilinmeyen anahtar: " << d.explanation_key;
    ++decisions;
  });
  EXPECT_GT(decisions, 500);
}

// Model terimleri kapalıyken (bitiren ağırlığı 0, savunma yok, canlı sayım yok) v2 = v1.
TEST(EngineBotV2, WithoutModelTermsEqualsV1) {
  EngineV2Params p;
  p.wait_weight = 0.0;
  p.defense_threshold = 2.0;
  p.live_ukeire = false;
  int checked = 0;
  play_v2_games("enginev1", 30, [&](const Observation& obs, const Action&) {
    const Decision d1 = decide_v1(obs, Tracker::from_observation(obs), p.base);
    const Decision d2 = decide_v2(obs, p);
    ASSERT_EQ(d1.action, d2.action);
    ASSERT_EQ(d1.explanation_key, d2.explanation_key);
    ++checked;
  });
  EXPECT_GT(checked, 500);
}

// Savunma: sağdakini bitirme olasılığı eşiği aşan taş, eşiğin altında aday varken atılmaz.
TEST(EngineBotV2, DefenseNeverDiscardsLikelyFinishingTile) {
  const EngineV2Params p;
  int discards = 0;
  play_v2_games("enginev2", 30, [&](const Observation& obs, const Action& a) {
    if (a.type != ActionType::Discard) return;
    const OpponentFeatureBuilder fb(obs);
    const OpponentPrediction right = predict_opponent(fb, right_of(obs.seat));
    if (right.wait[a.tile] <= p.defense_threshold) return;
    for (const auto& b : obs.legal_actions)
      if (b.type == ActionType::Discard && b.tile != obs.okey)
        ASSERT_GT(right.wait[b.tile], p.defense_threshold) << "güvenli aday varken tehlikeli taş atıldı";
    ++discards;
  });
  SUCCEED() << discards << " zorunlu tehlikeli atış";
}

TEST(EngineBotV2, SpecParsing) {
  EXPECT_EQ(make_bot("enginev2")->name(), "enginev2");
  EXPECT_TRUE(make_bot("enginev2:1:30:0.5:0")->needs_events());
  EXPECT_THROW(make_bot("enginev2:1:2"), std::invalid_argument);
  EXPECT_THROW(make_bot("enginev2:1:2:3:4:5:6"), std::invalid_argument);
}
