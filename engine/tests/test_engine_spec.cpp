// Faz 6: motor parametre vektörü (engine_spec.hpp) testleri.

#include <gtest/gtest.h>

#include <stdexcept>

#include "okey/bots.hpp"
#include "okey/engine_spec.hpp"
#include "test_util.hpp"

using namespace okey;
using namespace okey::test;

TEST(EngineSpec, ParsesNamedParameters) {
  const EngineSpec s = parse_engine_spec("enginev2(w1=90,w2=1.5,w3=0.5,take=3,wait=10,def=0.3,live=1,late=2)");
  ASSERT_EQ(s.version, 2);
  EXPECT_DOUBLE_EQ(s.v2.base.w_deficiency, 90.0);
  EXPECT_DOUBLE_EQ(s.v2.base.w_ukeire, 1.5);
  EXPECT_DOUBLE_EQ(s.v2.base.w_danger, 0.5);
  EXPECT_EQ(s.v2.base.take_margin, 3);
  EXPECT_DOUBLE_EQ(s.v2.wait_weight, 10.0);
  EXPECT_DOUBLE_EQ(s.v2.defense_threshold, 0.3);
  EXPECT_TRUE(s.v2.live_ukeire);
  EXPECT_DOUBLE_EQ(s.v2.danger_late, 2.0);
}

TEST(EngineSpec, EmptyParenthesesAreDefaults) {
  const EngineV2Params d{};
  for (const char* spec : {"enginev2", "enginev2()"}) {
    const EngineSpec s = parse_engine_spec(spec);
    ASSERT_EQ(s.version, 2);
    EXPECT_EQ(to_spec(s.v2), to_spec(d)) << spec;
  }
  EXPECT_EQ(parse_engine_spec("enginev1()").version, 1);
  EXPECT_EQ(parse_engine_spec("enginev3").version, 3);
}

TEST(EngineSpec, ColonFormsStillWork) {
  const EngineSpec a = parse_engine_spec("enginev2:2:15:0.4:1");
  EXPECT_DOUBLE_EQ(a.v2.base.w_danger, 2.0);
  EXPECT_DOUBLE_EQ(a.v2.wait_weight, 15.0);
  EXPECT_DOUBLE_EQ(a.v2.defense_threshold, 0.4);
  EXPECT_TRUE(a.v2.live_ukeire);
  const EngineSpec b = parse_engine_spec("enginev1:100:2:0:4");
  EXPECT_DOUBLE_EQ(b.v1.w_ukeire, 2.0);
  EXPECT_EQ(b.v1.take_margin, 4);
  const EngineSpec c = parse_engine_spec("enginev3:3:64:1.5:0");
  EXPECT_EQ(c.v3.candidates, 3);
  EXPECT_EQ(c.v3.mc.worlds, 64);
  EXPECT_DOUBLE_EQ(c.v3.z, 1.5);
  EXPECT_FALSE(c.v3.use_model);
}

TEST(EngineSpec, V3AcceptsSearchAndBaseKeys) {
  const EngineSpec s = parse_engine_spec("enginev3(K=2,worlds=32,z=1,model=0,w2=2,wait=5)");
  EXPECT_EQ(s.v3.candidates, 2);
  EXPECT_EQ(s.v3.mc.worlds, 32);
  EXPECT_DOUBLE_EQ(s.v3.z, 1.0);
  EXPECT_FALSE(s.v3.use_model);
  EXPECT_DOUBLE_EQ(s.v3.base.base.w_ukeire, 2.0);
  EXPECT_DOUBLE_EQ(s.v3.base.wait_weight, 5.0);
}

TEST(EngineSpec, RejectsBadSpecs) {
  for (const char* bad : {"enginev2(foo=1)", "enginev2(w2=x)", "enginev2(w2)", "enginev1(wait=3)",
                          "enginev2(w2=1", "enginev3(K=0)", "enginev3(worlds=0)", "enginev4", "greedy()",
                          "enginev2(take=1.5)", "enginev2(live=2)", "enginev2(w2=1,w2=2)"}) {
    EXPECT_THROW(parse_engine_spec(bad), std::invalid_argument) << bad;
  }
}

TEST(EngineSpec, RoundTrip) {
  const EngineSpec s = parse_engine_spec("enginev2(w1=80,w2=0.7,w3=1.25,take=-2,wait=42.5,def=0.65,live=1,late=1.5)");
  const EngineSpec t = parse_engine_spec(to_spec(s.v2));
  EXPECT_EQ(to_spec(t.v2), to_spec(s.v2));
  EXPECT_DOUBLE_EQ(t.v2.danger_late, 1.5);
  EXPECT_EQ(t.v2.base.take_margin, -2);
}

namespace {

std::vector<GameResult> play(const std::string& spec, int games) {
  const RulesProfile rules = klasik_profile();
  auto a = make_bot(spec);
  auto b1 = make_bot("enginev1"), b2 = make_bot("enginev1"), b3 = make_bot("enginev1");
  std::vector<GameResult> out;
  for (int i = 0; i < games; ++i)
    out.push_back(play_game(rules, 6100 + i, i % 4, {a.get(), b1.get(), b2.get(), b3.get()}, 77 + i));
  return out;
}

}  // namespace

TEST(EngineSpec, NamedBotPlaysLikeColonBot) {
  const auto a = play("enginev2(w3=2,wait=15,def=0.4,live=0)", 20);
  const auto b = play("enginev2:2:15:0.4:0", 20);
  for (std::size_t i = 0; i < a.size(); ++i) {
    EXPECT_EQ(a[i].winner, b[i].winner) << i;
    EXPECT_EQ(a[i].turns, b[i].turns) << i;
  }
}

// late > 0 yalnız deste azaldıkça etki eder: dağıtımdan hemen sonra karar aynıdır; oyun boyunca en az
// bir kararı değiştirir.
TEST(EngineSpec, DangerLateActsOnlyAsPileShrinks) {
  const RulesProfile rules = klasik_profile();
  // Faz 4 değerleri: tehlike terimi belirgin (ayarlı varsayılanlarda w3≈0, wait=0 olduğundan
  // çarpanın etkisi görünmez; burada sınanan çarpanın kendisidir).
  EngineV2Params plain;
  plain.base = EngineParams{100.0, 1.0, 1.0, 6};
  plain.wait_weight = 30.0;
  plain.defense_threshold = 0.5;
  EngineV2Params late = plain;
  late.danger_late = 20.0;
  auto bot = make_bot("enginev1");
  int full_pile = 0, changed = 0;
  for (int seed = 0; seed < 40; ++seed) {
    Game g(rules, static_cast<std::uint64_t>(seed) + 6300, seed % 4);
    Rng rng(seed);
    const int start_pile = g.observe(0).draw_pile_count;
    while (!g.finished()) {
      const int s = g.turn_seat();
      const Observation obs = g.observe(s, true);
      if (obs.phase == Phase::Discard) {
        const Decision a = decide_v2(obs, plain), b = decide_v2(obs, late);
        if (obs.draw_pile_count == start_pile) {
          ++full_pile;
          EXPECT_EQ(a.action, b.action);
        } else if (!(a.action == b.action)) {
          ++changed;
        }
      }
      g.apply(s, bot->act(obs, rng));
    }
  }
  EXPECT_GT(full_pile, 10);
  EXPECT_GT(changed, 0);
}

TEST(EngineSpec, DecideDispatchesByVersion) {
  const RulesProfile rules = klasik_profile();
  Game g(rules, 6500, 0);
  auto bot = make_bot("greedy");
  Rng rng(1);
  for (int step = 0; step < 12 && !g.finished(); ++step) {
    const int s = g.turn_seat();
    const Observation obs = g.observe(s, true);
    EXPECT_EQ(decide(obs, parse_engine_spec("enginev1(w2=2)")).action,
              decide_v1(obs, Tracker::from_observation(obs), EngineParams{100.0, 2.0, 1.0, 6}).action);
    EXPECT_EQ(decide(obs, parse_engine_spec("enginev2")).action, decide_v2(obs).action);
    EngineV3Params p3;
    p3.mc.worlds = 4;
    EXPECT_EQ(decide(obs, parse_engine_spec("enginev3(worlds=4)")).action, decide_v3(obs, p3).action);
    g.apply(s, bot->act(obs, rng));
  }
}
