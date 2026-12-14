// Faz 6: açıklanabilirlik — her kararda değer türü, seçilen değer ve en iyi 2 alternatif.

#include <gtest/gtest.h>

#include <algorithm>
#include <string>

#include "okey/bots.hpp"
#include "okey/decision.hpp"
#include "okey/hand_solver.hpp"
#include "okey/search.hpp"
#include "test_util.hpp"

using namespace okey;
using namespace okey::test;

namespace {

bool is_rule_key(const std::string& k) {
  return k == "gosterge_goster" || k.rfind("bitir_", 0) == 0 || k == "al_okey" || k == "al_bitiriyor" ||
         k == "al_zorunlu" || k == "at_zorunlu";
}

// v1 ile oynanan oyunların her kararını f'ye verir.
template <class F>
void for_each_decision(int games, std::uint64_t base_seed, F f) {
  const RulesProfile rules = klasik_profile();
  auto bot = make_bot("greedy");
  for (int seed = 0; seed < games; ++seed) {
    Game g(rules, base_seed + static_cast<std::uint64_t>(seed), seed % 4);
    Rng rng(seed);
    while (!g.finished()) {
      const int s = g.turn_seat();
      const Observation obs = g.observe(s, true);
      f(obs);
      g.apply(s, bot->act(obs, rng));
    }
  }
}

}  // namespace

// Atışta iki alternatif, değerleri kesin (tek aday olarak değerlendirilen skorla aynı), sıralı,
// seçilen hamle aralarında yok, fark = seçilen − alternatif ≥ 0.
TEST(Explain, DiscardAlternativesAreExactAndSorted) {
  int checked = 0;
  const EngineParams p{};
  for_each_decision(30, 7100, [&](const Observation& obs) {
    const Tracker tracker = Tracker::from_observation(obs);
    const Decision d = decide_v1(obs, tracker, p);
    if (obs.phase != Phase::Discard || is_rule_key(d.explanation_key)) return;
    ASSERT_EQ(d.value_kind, "skor");
    ASSERT_EQ(d.alternatives.size(), std::min<std::size_t>(2, d.discards.size() - 1));
    const TileCounts unseen = tracker.unseen(obs.hand);
    double prev = d.value;
    for (const auto& a : d.alternatives) {
      ASSERT_EQ(a.action.type, ActionType::Discard);
      ASSERT_FALSE(a.action == d.action);
      const auto one = evaluate_discards(obs.hand, obs.okey, *obs.rules, unseen, tracker, p,
                                         {static_cast<Tile>(a.action.tile)});
      ASSERT_NEAR(a.value, one.front().score, 1e-9);
      ASSERT_EQ(a.deficiency, one.front().deficiency);
      ASSERT_EQ(a.ukeire, one.front().ukeire);
      ASSERT_NEAR(a.delta, d.value - a.value, 1e-9);
      ASSERT_GE(a.delta, -1e-9);
      ASSERT_LE(a.value, prev + 1e-9);
      prev = a.value;
    }
    ++checked;
  });
  EXPECT_GT(checked, 200);
}

// Alternatifleri hesaplamak kararı değiştirmez: seçilen taş tüm adaylar tek tek değerlendirilince de en
// iyisidir.
TEST(Explain, ChosenDiscardIsTheExactArgmax) {
  const EngineParams p{};
  for_each_decision(10, 7300, [&](const Observation& obs) {
    const Tracker tracker = Tracker::from_observation(obs);
    const Decision d = decide_v1(obs, tracker, p);
    if (obs.phase != Phase::Discard || is_rule_key(d.explanation_key)) return;
    const TileCounts unseen = tracker.unseen(obs.hand);
    for (const auto& e : d.discards) {
      const auto one = evaluate_discards(obs.hand, obs.okey, *obs.rules, unseen, tracker, p, {e.tile});
      ASSERT_LE(one.front().score, d.value + 1e-9);
    }
  });
}

// Çekme evresinde, iki seçenek de yasalsa ve karar kural değilse tek alternatif diğer seçenektir.
// Değerler: −w1·eksik + w2·ilerleten (alınca en iyi atıştan sonraki el, çekince bugünkü el).
TEST(Explain, DrawPhaseShowsTheOtherOption) {
  int take = 0, draw = 0;
  const EngineParams p{};
  for_each_decision(30, 7500, [&](const Observation& obs) {
    if (obs.phase != Phase::Draw || obs.takeable_discard < 0) return;
    const Decision d = decide_v1(obs, Tracker::from_observation(obs), p);
    if (is_rule_key(d.explanation_key)) {
      ASSERT_EQ(d.value_kind, "kural");
      ASSERT_TRUE(d.alternatives.empty());
      return;
    }
    ASSERT_EQ(d.value_kind, "skor");
    ASSERT_EQ(d.alternatives.size(), 1u);
    const Alternative& a = d.alternatives.front();
    ASSERT_NE(a.action.type, d.action.type);
    for (const auto* x : {&a}) {
      ASSERT_GE(x->deficiency, 0);
      ASSERT_GE(x->ukeire, 0);
      ASSERT_NEAR(x->value, -p.w_deficiency * x->deficiency + p.w_ukeire * x->ukeire, 1e-9);
    }
    ASSERT_NEAR(a.delta, d.value - a.value, 1e-9);
    (d.action.type == ActionType::TakeDiscard ? take : draw)++;
  });
  EXPECT_GT(take, 5);
  EXPECT_GT(draw, 50);
}

TEST(Explain, RuleDecisionsHaveNoAlternatives) {
  int rules_seen = 0;
  for_each_decision(30, 7700, [&](const Observation& obs) {
    const Decision d = decide_v2(obs);
    if (!is_rule_key(d.explanation_key)) return;
    ASSERT_EQ(d.value_kind, "kural");
    ASSERT_TRUE(d.alternatives.empty());
    ++rules_seen;
  });
  EXPECT_GT(rules_seen, 20);
}

// v3 arama yaptıysa değerler beklenen puandır ve arama değerlerinden gelir.
TEST(Explain, V3UsesSearchValues) {
  EngineV3Params p;
  p.mc.worlds = 8;
  p.candidates = 3;
  int searched = 0;
  for_each_decision(3, 7900, [&](const Observation& obs) {
    std::vector<CandidateValue> values;
    const Decision d = decide_v3(obs, p, &values);
    if (values.empty()) return;
    ASSERT_EQ(d.value_kind, "ev");
    const auto chosen = std::find_if(values.begin(), values.end(), [&](const CandidateValue& v) {
      return v.action == d.action;
    });
    ASSERT_NE(chosen, values.end());
    ASSERT_NEAR(d.value, chosen->mean, 1e-12);
    ASSERT_EQ(d.alternatives.size(), std::min<std::size_t>(2, values.size() - 1));
    for (const auto& a : d.alternatives) {
      ASSERT_FALSE(a.action == d.action);
      ASSERT_NEAR(a.delta, d.value - a.value, 1e-12);
    }
    ++searched;
  });
  EXPECT_GT(searched, 10);
}
