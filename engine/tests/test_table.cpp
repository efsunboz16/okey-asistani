// Faz 7: elle girilen masa (Table) ve uygulama arayüzü (analyze_table_json).

#include <gtest/gtest.h>

#include <optional>
#include <string>

#include "okey/bots.hpp"
#include "okey/decision.hpp"
#include "okey/table.hpp"
#include "test_util.hpp"

using namespace okey;
using namespace okey::test;

namespace {

// Game'in olayını kullanıcının girdiği olaya çevirir (deste bitişini Table kendisi uygular).
std::optional<TableInput> input_of(const Event& e) {
  switch (e.type) {
    case EventType::DrawPile:
      return TableInput{e.type, e.seat, e.seat == kMe ? e.tile : -1};
    case EventType::TakeDiscard:
      return TableInput{e.type, e.seat, -1};
    case EventType::Discard:
    case EventType::Win:
    case EventType::ShowGosterge:
      return TableInput{e.type, e.seat, e.tile};
    default:
      return std::nullopt;
  }
}

void expect_same(const Observation& g, const Observation& t) {
  ASSERT_EQ(g.seat, t.seat);
  ASSERT_EQ(g.turn_seat, t.turn_seat);
  ASSERT_EQ(g.starting_seat, t.starting_seat);
  ASSERT_EQ(g.phase, t.phase);
  ASSERT_EQ(g.gosterge, t.gosterge);
  ASSERT_EQ(g.okey, t.okey);
  ASSERT_EQ(g.hand, t.hand);
  ASSERT_EQ(g.discards, t.discards);
  ASSERT_EQ(g.hand_sizes, t.hand_sizes);
  ASSERT_EQ(g.draw_pile_count, t.draw_pile_count);
  ASSERT_EQ(g.turn_index, t.turn_index);
  ASSERT_EQ(g.takeable_discard, t.takeable_discard);
  ASSERT_EQ(g.gosterge_shown, t.gosterge_shown);
  ASSERT_EQ(g.first_turn, t.first_turn);
  ASSERT_EQ(g.legal_actions, t.legal_actions);
  ASSERT_EQ(g.events.size(), t.events.size());
  for (std::size_t i = 0; i < g.events.size(); ++i) {
    ASSERT_EQ(g.events[i].type, t.events[i].type) << i;
    ASSERT_EQ(g.events[i].seat, t.events[i].seat) << i;
    ASSERT_EQ(g.events[i].tile, t.events[i].tile) << i;
    ASSERT_EQ(g.events[i].turn, t.events[i].turn) << i;
  }
}

TableSetup setup_of(const Game& g) {
  return TableSetup{g.gosterge(), g.starting_seat(), tiles_of(g.initial_hands()[kMe])};
}

// Başlayan koltuk sağ (1): benim elim 14 taş; sağ atar, karşı ve sol oynar, sıra bende.
std::vector<Tile> hand14() {
  return {T(S, 1), T(S, 2), T(S, 3), T(M, 5), T(Si, 5), T(K, 5), T(S, 7),
          T(K, 7), T(K, 8), T(M, 9), T(M, 11), T(M, 12), T(Si, 13), T(S, 13)};
}

}  // namespace

// Rastgele oyunlarda Game'in koltuk 0 gözlemi ile aynı olayları alan Table'ın gözlemi aynı;
// koltuk 0'ın her kararında motor iki gözlemde de aynı kararı veriyor.
TEST(Table, MatchesGameObservationAndDecisions) {
  const RulesProfile rules = klasik_profile();
  // Rastgele bot bitiremez: oyun deste bitince berabere biter (madde 10.2 yolu).
  auto engine_bot = make_bot("enginev1");
  auto random_bot = make_bot("random");
  int draws = 0, wins = 0, takes = 0, shows = 0, my_decisions = 0;
  for (int seed = 0; seed < 40; ++seed) {
    Game g(rules, 9100 + static_cast<std::uint64_t>(seed), seed % 4);
    Table table(setup_of(g), rules);
    expect_same(g.observe(kMe, true), table.observe());
    Rng rng(seed);
    Bot& bot = seed % 5 == 4 ? *random_bot : *engine_bot;
    std::size_t seen = g.log().size();
    while (!g.finished()) {
      const int s = g.turn_seat();
      const Observation obs = g.observe(s, true);
      if (s == kMe) {
        const Decision a = decide_v2(obs);
        const Decision b = decide_v2(table.observe());
        ASSERT_EQ(a.action, b.action);
        ASSERT_EQ(a.explanation_key, b.explanation_key);
        ++my_decisions;
      }
      g.apply(s, bot.act(obs, rng));
      for (; seen < g.log().size(); ++seen) {
        const Event& e = g.log()[seen];
        if (e.type == EventType::TakeDiscard) ++takes;
        if (e.type == EventType::ShowGosterge) ++shows;
        if (auto in = input_of(e)) table.apply(*in);
      }
      expect_same(g.observe(kMe, true), table.observe());
      if (::testing::Test::HasFatalFailure()) return;
    }
    ASSERT_TRUE(table.finished());
    ASSERT_EQ(table.outcome(), g.result().outcome);
    ASSERT_EQ(table.winner(), g.result().winner);
    (g.result().outcome == Outcome::Win ? wins : draws) += 1;
  }
  // Karşılaştırma tüm olay türlerini görmüş olmalı.
  EXPECT_GT(wins, 0);
  EXPECT_GT(draws, 0);
  EXPECT_GT(takes, 0);
  EXPECT_GT(shows, 0);
  EXPECT_GT(my_decisions, 100);
}

TEST(Table, RejectsBadSetup) {
  auto bad = [](TableSetup s) { EXPECT_THROW(Table{s}, TableError); };
  std::vector<Tile> h = hand14();
  bad({kGosterge, 0, h});                // başlıyorsam 15 taş
  bad({kGosterge, 1, {h.begin(), h.end() - 1}});
  bad({kGosterge, 4, h});                // koltuk 0..3
  bad({kFakeOkey, 1, h});                // gösterge normal taş
  std::vector<Tile> three = h;
  three[1] = three[2] = three[0];        // aynı taştan 3
  bad({kGosterge, 1, three});
  std::vector<Tile> g2 = h;
  g2[0] = g2[1] = kGosterge;             // biri masada: elde en çok 1
  bad({kGosterge, 1, g2});
  EXPECT_NO_THROW(Table(TableSetup{kGosterge, 1, h}));
}

TEST(Table, EnforcesTurnOrderAndPhase) {
  Table t({kGosterge, 1, hand14()});
  EXPECT_THROW(t.apply({EventType::DrawPile, kMe, T(S, 4)}), TableError);  // sıra sağda
  EXPECT_THROW(t.apply({EventType::DrawPile, 1, -1}), TableError);        // başlayan çekmez, atar
  t.apply({EventType::Discard, 1, T(M, 1)});
  EXPECT_THROW(t.apply({EventType::Discard, 2, T(M, 2)}), TableError);    // önce çeker
  EXPECT_THROW(t.apply({EventType::DrawPile, 2, T(M, 2)}), TableError);   // başkasının taşı görünmez
  t.apply({EventType::TakeDiscard, 2, -1});                                // sağın attığını alır
  EXPECT_EQ(t.tracker().known_in_hand(2)[T(M, 1)], 1);
  t.apply({EventType::Discard, 2, T(M, 1)});
  t.apply({EventType::DrawPile, 3, -1});
  t.apply({EventType::Discard, 3, T(K, 1)});
  EXPECT_EQ(t.turn_seat(), kMe);
  EXPECT_EQ(t.takeable_tile(), T(K, 1));
  EXPECT_EQ(t.hand_sizes(), (std::array<int, 4>{14, 14, 14, 14}));
  EXPECT_EQ(t.draw_pile_count(), initial_pile_count(t.rules()) - 1);
  EXPECT_THROW(t.apply({EventType::TakeDiscard, kMe, T(K, 2)}), TableError);  // üst taş K1
  t.apply({EventType::TakeDiscard, kMe, T(K, 1)});
  EXPECT_EQ(t.hand()[T(K, 1)], 1);
  EXPECT_EQ(t.phase(), Phase::Discard);
}

TEST(Table, ChecksTileAvailability) {
  std::vector<Tile> h = hand14();
  h[13] = T(S, 1);  // S1'in iki kopyası da bende
  Table t({kGosterge, 3, h});
  // Sol başlar: S1'i atamaz (iki kopya da bende), göstergenin ikinci kopyası olabilir.
  EXPECT_THROW(t.apply({EventType::Discard, 3, T(S, 1)}), TableError);
  t.apply({EventType::Discard, 3, kGosterge});
  // Göstergenin iki kopyası da görüldü: ben çekemem.
  EXPECT_THROW(t.apply({EventType::DrawPile, kMe, kGosterge}), TableError);
  EXPECT_THROW(t.apply({EventType::DrawPile, kMe, T(S, 1)}), TableError);
  EXPECT_THROW(t.apply({EventType::DrawPile, kMe, 53}), TableError);
  t.apply({EventType::DrawPile, kMe, T(S, 4)});
  EXPECT_THROW(t.apply({EventType::Discard, kMe, T(S, 5)}), TableError);  // elimde yok
  t.apply({EventType::Discard, kMe, T(S, 1)});
  // Sağ benim attığım S1'i alır ve atabilir (elinde bilinen taş).
  t.apply({EventType::TakeDiscard, 1, -1});
  t.apply({EventType::Discard, 1, T(S, 1)});
  EXPECT_EQ(t.discards()[1].back(), T(S, 1));
}

TEST(Table, InvalidInputLeavesStateUnchanged) {
  Table t({kGosterge, 1, hand14()});
  t.apply({EventType::Discard, 1, T(M, 1)});
  const Observation before = t.observe();
  EXPECT_THROW(t.apply({EventType::Discard, 1, T(M, 2)}), TableError);
  EXPECT_THROW(t.apply({EventType::Win, 2, T(M, 2)}), TableError);
  expect_same(before, t.observe());
}

TEST(Table, TakenTileRuleFollowsProfile) {
  RulesProfile r = klasik_profile();
  r.hamle.alinan_tas_ayni_tur_atilabilir = false;
  Table t({kGosterge, 3, hand14()}, r);
  t.apply({EventType::Discard, 3, T(K, 1)});
  t.apply({EventType::TakeDiscard, kMe, -1});
  EXPECT_THROW(t.apply({EventType::Discard, kMe, T(K, 1)}), TableError);  // madde 6.4
  for (const Action& a : t.legal_actions()) EXPECT_NE(a.tile, T(K, 1));
  t.apply({EventType::Discard, kMe, T(S, 1)});
}

TEST(Table, MyFinishMustBeAWin) {
  Table t({kGosterge, 0, winning15()});
  EXPECT_THROW(t.apply({EventType::Win, kMe, T(S, 1)}), TableError);
  t.apply({EventType::Win, kMe, T(K, 2)});
  EXPECT_TRUE(t.finished());
  EXPECT_EQ(t.outcome(), Outcome::Win);
  EXPECT_EQ(t.winner(), kMe);
  EXPECT_THROW(t.apply({EventType::DrawPile, 1, -1}), TableError);  // oyun bitti
}

TEST(Table, OpponentFinish) {
  Table t({kGosterge, 1, hand14()});
  t.apply({EventType::Win, 1, T(M, 1)});  // sağ elden bitirdi
  EXPECT_TRUE(t.finished());
  EXPECT_EQ(t.winner(), 1);
  EXPECT_TRUE(t.legal_actions().empty());
}

TEST(Table, ShowGostergeOnlyOnFirstTurnWithTheTile) {
  std::vector<Tile> h = hand14();
  Table t({kGosterge, 0, [&] {
             std::vector<Tile> x = h;
             x.push_back(T(K, 13));
             return x;
           }()});
  EXPECT_THROW(t.apply({EventType::ShowGosterge, kMe, -1}), TableError);  // göstergem yok
  std::vector<Tile> withg = h;
  withg.push_back(kGosterge);
  Table u({kGosterge, 0, withg});
  u.apply({EventType::ShowGosterge, kMe, -1});
  EXPECT_TRUE(u.gosterge_shown());
  EXPECT_EQ(u.gosterge_shown_by(), kMe);
  EXPECT_THROW(u.apply({EventType::ShowGosterge, kMe, -1}), TableError);
  // Rakip gösterir: göstergenin ikinci kopyası onun elinde bilinir.
  Table v({kGosterge, 1, h});
  v.apply({EventType::ShowGosterge, 1, -1});
  EXPECT_EQ(v.tracker().known_in_hand(1)[kGosterge], 1);
  EXPECT_EQ(v.unseen()[kGosterge], 0);
}

TEST(Table, CopiedTableKeepsItsOwnRules) {
  RulesProfile r = klasik_profile();
  r.hamle.alinan_tas_ayni_tur_atilabilir = false;
  std::optional<Table> a(Table({kGosterge, 1, hand14()}, r));
  Table b = *a;
  a.reset();
  EXPECT_EQ(b.observe().rules, &b.rules());
  EXPECT_FALSE(b.observe().rules->hamle.alinan_tas_ayni_tur_atilabilir);
}

// --- JSON arayüzü ---

namespace {
bool has(const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; }
}  // namespace

TEST(TableJson, DecisionOnMyTurn) {
  const std::string out = analyze_table_json({kGosterge, 0, winning15()}, {}, "enginev2");
  EXPECT_TRUE(has(out, "\"ok\":true")) << out;
  EXPECT_TRUE(has(out, "\"phase\":\"discard\"")) << out;
  EXPECT_TRUE(has(out, "\"decision\":{\"action\":{\"type\":\"finish\",\"tile\":" + std::to_string(T(K, 2)) + "}"))
      << out;
  EXPECT_TRUE(has(out, "\"key\":\"bitir_normal\"")) << out;
  EXPECT_TRUE(has(out, "\"layout\":[[")) << out;
  EXPECT_TRUE(has(out, "\"layoutAfter\":" + std::to_string(T(K, 2)))) << out;
  EXPECT_TRUE(has(out, "\"engine\":\"enginev2(")) << out;
  EXPECT_TRUE(has(out, "\"ms\":")) << out;
}

TEST(TableJson, NoDecisionWithoutEngineOrOnOpponentTurn) {
  const std::string a = analyze_table_json({kGosterge, 0, winning15()}, {}, "");
  EXPECT_TRUE(has(a, "\"ok\":true"));
  EXPECT_TRUE(has(a, "\"decision\":null")) << a;
  const std::string b = analyze_table_json({kGosterge, 1, hand14()}, {}, "enginev2");
  EXPECT_TRUE(has(b, "\"turnSeat\":1")) << b;
  EXPECT_TRUE(has(b, "\"decision\":null")) << b;
  EXPECT_TRUE(has(b, "\"legal\":[]")) << b;
  // Sırası gelen rakibin alabileceği taş da verilir (olay girişindeki "yerden aldı" için).
  const std::string c = analyze_table_json({kGosterge, 1, hand14()}, {{EventType::Discard, 1, T(M, 1)}}, "");
  EXPECT_TRUE(has(c, "\"turnSeat\":2")) << c;
  EXPECT_TRUE(has(c, "\"takeable\":" + std::to_string(T(M, 1)))) << c;
}

TEST(TableJson, ReportsErrorsWithIndex) {
  const std::string a = analyze_table_json({kGosterge, 0, hand14()}, {}, "");
  EXPECT_TRUE(has(a, "\"ok\":false")) << a;
  EXPECT_TRUE(has(a, "\"index\":-1")) << a;
  const std::vector<TableInput> evs = {{EventType::Discard, 1, T(M, 1)},
                                       {EventType::DrawPile, 2, -1},
                                       {EventType::Discard, 3, T(M, 2)}};
  const std::string b = analyze_table_json({kGosterge, 1, hand14()}, evs, "");
  EXPECT_TRUE(has(b, "\"ok\":false")) << b;
  EXPECT_TRUE(has(b, "\"index\":2")) << b;
  const std::string c = analyze_table_json({kGosterge, 1, hand14()}, {}, "enginev9");
  EXPECT_TRUE(has(c, "\"index\":-2")) << c;
}

TEST(TableJson, V3UsesBudget) {
  const std::vector<TableInput> evs = {{EventType::Discard, 1, T(M, 1)},
                                       {EventType::DrawPile, 2, -1},
                                       {EventType::Discard, 2, T(M, 2)},
                                       {EventType::DrawPile, 3, -1},
                                       {EventType::Discard, 3, T(K, 1)},
                                       {EventType::DrawPile, kMe, T(S, 4)}};
  const std::string out = analyze_table_json({kGosterge, 1, hand14()}, evs, "enginev3", 50.0, 2);
  EXPECT_TRUE(has(out, "\"ok\":true")) << out;
  EXPECT_TRUE(has(out, "\"engine\":\"enginev3(")) << out;
  EXPECT_TRUE(has(out, "\"action\":{\"type\":\"discard\"")) << out;
}
