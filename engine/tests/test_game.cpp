#include <gtest/gtest.h>

#include <algorithm>
#include <vector>

#include "okey/game.hpp"
#include "test_util.hpp"

using namespace okey;
using namespace okey::test;

namespace {

// Rastgele ama geçerli hamlelerle oyunu sonuna kadar oynatır.
void play_random(Game& g, Rng& rng) {
  while (!g.finished()) {
    auto acts = g.legal_actions();
    ASSERT_FALSE(acts.empty());
    g.apply(g.turn_seat(), acts[rng.below(static_cast<std::uint32_t>(acts.size()))]);
    ASSERT_TRUE(g.check_invariants());
  }
}

bool contains(const std::vector<Action>& v, const Action& a) {
  return std::find(v.begin(), v.end(), a) != v.end();
}

}  // namespace

// --- Dağıtım ---

TEST(GameDeal, SizesAndGosterge) {
  for (std::uint64_t seed = 0; seed < 200; ++seed) {
    int start = static_cast<int>(seed % 4);
    Game g(klasik_profile(), seed, start);
    for (int s = 0; s < kNumSeats; ++s)
      EXPECT_EQ(tile_count(g.hand(s)), s == start ? 15 : 14);
    EXPECT_EQ(g.draw_pile_count(), 48);
    EXPECT_TRUE(is_normal(g.gosterge()));
    EXPECT_EQ(g.okey(), okey_from_gosterge(g.gosterge()));
    EXPECT_EQ(g.turn_seat(), start);
    EXPECT_EQ(g.phase(), Phase::Discard);
    EXPECT_TRUE(g.check_invariants());
  }
}

TEST(GameDeal, SameSeedSameDeal) {
  Game a(klasik_profile(), 123), b(klasik_profile(), 123), c(klasik_profile(), 124);
  for (int s = 0; s < kNumSeats; ++s) EXPECT_EQ(a.hand(s), b.hand(s));
  EXPECT_EQ(a.gosterge(), b.gosterge());
  bool differs = a.gosterge() != c.gosterge();
  for (int s = 0; s < kNumSeats; ++s) differs = differs || a.hand(s) != c.hand(s);
  EXPECT_TRUE(differs);
}

TEST(GameDeal, FromDealRejectsBrokenConservation) {
  std::array<std::vector<Tile>, kNumSeats> hands;
  EXPECT_THROW(Game::from_deal(klasik_profile(), hands, kGosterge, {}, 0), std::invalid_argument);
}

// --- Sıra akışı ---

TEST(GameFlow, StartingPlayerDiscardsWithoutDrawing) {
  Game g(klasik_profile(), 5, 2);
  auto acts = g.legal_actions();
  EXPECT_FALSE(contains(acts, Action::draw_pile()));
  EXPECT_TRUE(std::any_of(acts.begin(), acts.end(),
                          [](const Action& a) { return a.type == ActionType::Discard; }));
}

TEST(GameFlow, DiscardPassesTurnToTheRight) {
  Game g = make_game(winning15());
  g.apply(0, Action::discard(T(K, 2)));
  EXPECT_EQ(g.turn_seat(), 1);
  EXPECT_EQ(g.phase(), Phase::Draw);
  EXPECT_EQ(g.discards(0).back(), T(K, 2));
  EXPECT_EQ(g.turn_index(), 1);
}

TEST(GameFlow, DrawPileTakesTopTile) {
  Game g = make_game(winning15(), {T(S, 13)});
  g.apply(0, Action::discard(T(K, 2)));
  g.apply(1, Action::draw_pile());
  EXPECT_EQ(g.hand(1)[T(S, 13)], 1);
  EXPECT_EQ(g.phase(), Phase::Discard);
  EXPECT_EQ(tile_count(g.hand(1)), 15);
}

TEST(GameFlow, RightNeighborCanTakeTheDiscard) {
  Game g = make_game(winning15());
  g.apply(0, Action::discard(T(K, 2)));
  EXPECT_TRUE(contains(g.legal_actions(), Action::take_discard(T(K, 2))));
  g.apply(1, Action::take_discard(T(K, 2)));
  EXPECT_TRUE(g.discards(0).empty());
  EXPECT_GE(g.hand(1)[T(K, 2)], 1);
}

TEST(GameFlow, OnlyLeftNeighborsLatestDiscardIsTakeable) {
  Game g = make_game(winning15(), {T(S, 13)});
  g.apply(0, Action::discard(T(K, 2)));
  g.apply(1, Action::draw_pile());
  g.apply(1, Action::discard(T(S, 13)));
  // Koltuk 2 yalnızca koltuk 1'in attığını alabilir, koltuk 0'ınkini değil.
  EXPECT_FALSE(g.is_legal(2, Action::take_discard(T(K, 2))));
  EXPECT_TRUE(g.is_legal(2, Action::take_discard(T(S, 13))));
}

// --- Kural ihlalleri (madde 11) ---

TEST(GameIllegal, WrongSeat) {
  Game g = make_game(winning15());
  EXPECT_THROW(g.apply(1, Action::discard(T(K, 2))), IllegalAction);
}

TEST(GameIllegal, DiscardTileNotInHand) {
  Game g = make_game(winning15());
  EXPECT_THROW(g.apply(0, Action::discard(T(S, 13))), IllegalAction);
}

TEST(GameIllegal, DiscardWithoutDrawing) {
  Game g = make_game(winning15());
  g.apply(0, Action::discard(T(K, 2)));
  Tile any = tiles_of(g.hand(1)).front();
  EXPECT_THROW(g.apply(1, Action::discard(any)), IllegalAction);
}

TEST(GameIllegal, DrawTwice) {
  Game g = make_game(winning15());
  g.apply(0, Action::discard(T(K, 2)));
  g.apply(1, Action::draw_pile());
  EXPECT_THROW(g.apply(1, Action::draw_pile()), IllegalAction);
}

TEST(GameIllegal, StartingPlayerCannotDraw) {
  Game g = make_game(winning15());
  EXPECT_THROW(g.apply(0, Action::draw_pile()), IllegalAction);
}

TEST(GameIllegal, FinishWithNonWinningHand) {
  Game g = make_game(winning15());
  EXPECT_THROW(g.apply(0, Action::finish(T(S, 1))), IllegalAction);
  EXPECT_FALSE(g.finished());
}

TEST(GameIllegal, StateUnchangedAfterRejection) {
  Game g = make_game(winning15());
  auto before = g.hand(0);
  EXPECT_THROW(g.apply(0, Action::discard(T(S, 13))), IllegalAction);
  EXPECT_EQ(g.hand(0), before);
  EXPECT_EQ(g.turn_seat(), 0);
}

TEST(GameIllegal, TakenTileCannotBeDiscardedWhenProfileForbids) {
  RulesProfile r = klasik_profile();
  r.hamle.alinan_tas_ayni_tur_atilabilir = false;
  Game g = make_game(winning15(), {}, r);
  g.apply(0, Action::discard(T(K, 2)));
  g.apply(1, Action::take_discard(T(K, 2)));
  if (g.hand(1)[T(K, 2)] == 1) EXPECT_THROW(g.apply(1, Action::discard(T(K, 2))), IllegalAction);
}

TEST(GameIllegal, TakingDisabledByProfile) {
  RulesProfile r = klasik_profile();
  r.hamle.soldaki_tas_alinabilir = false;
  Game g = make_game(winning15(), {}, r);
  g.apply(0, Action::discard(T(K, 2)));
  EXPECT_THROW(g.apply(1, Action::take_discard(T(K, 2))), IllegalAction);
}

// --- Bitiş ve puan ---

TEST(GameFinish, NormalFinishScoresOthers) {
  Game g = make_game(winning15());
  EXPECT_TRUE(contains(g.legal_actions(), Action::finish(T(K, 2))));
  g.apply(0, Action::finish(T(K, 2)));
  ASSERT_TRUE(g.finished());
  const auto& r = g.result();
  EXPECT_EQ(r.outcome, Outcome::Win);
  EXPECT_EQ(r.winner, 0);
  EXPECT_EQ(r.win_type, WinType::Normal);
  EXPECT_EQ(r.finishing_tile, T(K, 2));
  std::array<int, 4> expected = {0, -2, -2, -2};
  EXPECT_EQ(r.score_delta, expected);
  EXPECT_TRUE(g.check_invariants());
}

TEST(GameFinish, OkeyFinishScoresDouble) {
  auto h = winning15();
  h.back() = kOkey;
  Game g = make_game(h);
  g.apply(0, Action::finish(kOkey));
  EXPECT_EQ(g.result().win_type, WinType::OkeyAtarak);
  std::array<int, 4> expected = {0, -4, -4, -4};
  EXPECT_EQ(g.result().score_delta, expected);
}

TEST(GameFinish, EldenBitisDisabledByProfile) {
  RulesProfile r = klasik_profile();
  r.hamle.elden_bitis_gecerli = false;
  Game g = make_game(winning15(), {}, r);
  EXPECT_FALSE(contains(g.legal_actions(), Action::finish(T(K, 2))));
}

TEST(GameFinish, FinishWithTakenDiscard) {
  // Koltuk 1: K3 K4 (K2 bekliyor) | M1-M3 | Si1-Si3 | S7-S11 | M9 (fazla)
  std::vector<Tile> seat1 = {T(K, 3), T(K, 4),  T(M, 1),  T(M, 2),  T(M, 3),  T(Si, 1), T(Si, 2),
                             T(Si, 3), T(S, 7), T(S, 8),  T(S, 9),  T(S, 10), T(S, 11), T(M, 9)};
  Game g = make_game(winning15(), {}, klasik_profile(), 1000, seat1);
  g.apply(0, Action::discard(T(K, 2)));
  g.apply(1, Action::take_discard(T(K, 2)));
  g.apply(1, Action::finish(T(M, 9)));
  ASSERT_TRUE(g.finished());
  EXPECT_EQ(g.result().winner, 1);
  EXPECT_EQ(g.result().win_type, WinType::Normal);
  std::array<int, 4> expected = {-2, 0, -2, -2};
  EXPECT_EQ(g.result().score_delta, expected);
  EXPECT_EQ(g.result().turns, 2);
}

// --- Gösterge ---

TEST(GameGosterge, ShowOnFirstTurnCostsOthersOnePoint) {
  auto h = winning15();
  h.back() = kGosterge;  // K2 yerine göstergenin diğer kopyası
  Game g = make_game(h);
  EXPECT_TRUE(contains(g.legal_actions(), Action::show_gosterge()));
  g.apply(0, Action::show_gosterge());
  EXPECT_FALSE(contains(g.legal_actions(), Action::show_gosterge()));  // iki kez gösterilemez
  g.apply(0, Action::finish(kGosterge));
  // Normal bitiş (-2) + gösterge (-1)
  std::array<int, 4> expected = {0, -3, -3, -3};
  EXPECT_EQ(g.result().score_delta, expected);
  EXPECT_EQ(g.result().gosterge_shown_by, 0);
}

TEST(GameGosterge, NotAllowedAfterFirstDiscard) {
  auto h = winning15();
  h.back() = kGosterge;
  Game g = make_game(h);
  g.apply(0, Action::discard(T(S, 1)));
  // Tur bir kez döner; koltuk 0 ikinci turunda gösteremez.
  for (int s = 1; s < 4; ++s) {
    g.apply(s, Action::draw_pile());
    g.apply(s, Action::discard(tiles_of(g.hand(s)).back()));
  }
  g.apply(0, Action::draw_pile());
  EXPECT_THROW(g.apply(0, Action::show_gosterge()), IllegalAction);
}

TEST(GameGosterge, ShowerWithoutTileRejected) {
  Game g = make_game(winning15());  // göstergenin kopyası koltuk 0'da değil
  EXPECT_THROW(g.apply(0, Action::show_gosterge()), IllegalAction);
}

// --- Deste bitişi ve güvenlik sınırı ---

TEST(GameEnd, PileExhaustionIsBerabere) {
  Game g(klasik_profile(), 77, 0);
  // Herkes desteden çekip çektiğini atar; kimse bitirmez.
  g.apply(0, Action::discard(tiles_of(g.hand(0)).back()));
  while (!g.finished()) {
    int s = g.turn_seat();
    int before = g.draw_pile_count();
    g.apply(s, Action::draw_pile());
    const auto& log = g.log();
    Tile drawn = static_cast<Tile>(log.back().tile);
    EXPECT_EQ(g.draw_pile_count(), before - 1);
    g.apply(s, Action::discard(drawn));
  }
  EXPECT_EQ(g.result().outcome, Outcome::Berabere);
  EXPECT_EQ(g.result().turns, 49);
  std::array<int, 4> zero{};
  EXPECT_EQ(g.result().score_delta, zero);
  EXPECT_EQ(g.log().back().type, EventType::PileEmpty);
}

TEST(GameEnd, MaxTurnsAborts) {
  Game g(klasik_profile(), 77, 0, 5);
  g.apply(0, Action::discard(tiles_of(g.hand(0)).back()));
  while (!g.finished()) {
    int s = g.turn_seat();
    g.apply(s, Action::draw_pile());
    g.apply(s, Action::discard(static_cast<Tile>(g.log().back().tile)));
  }
  EXPECT_EQ(g.result().outcome, Outcome::Aborted);
  EXPECT_EQ(g.result().turns, 5);
}

TEST(GameEnd, NoActionsAfterFinish) {
  Game g = make_game(winning15());
  g.apply(0, Action::finish(T(K, 2)));
  EXPECT_TRUE(g.legal_actions().empty());
  EXPECT_THROW(g.apply(1, Action::draw_pile()), IllegalAction);
}

// --- Gözlem: bilgi sızıntısı yok ---

TEST(GameObservation, OthersSeeNoLegalActionsOrHiddenDraws) {
  Game g = make_game(winning15(), {T(S, 13)});
  g.apply(0, Action::discard(T(K, 2)));
  g.apply(1, Action::draw_pile());

  Observation own = g.observe(1, true);
  Observation other = g.observe(2, true);
  EXPECT_FALSE(own.legal_actions.empty());
  EXPECT_TRUE(other.legal_actions.empty());

  auto find_draw = [](const Observation& o) {
    for (const auto& e : o.events)
      if (e.type == EventType::DrawPile) return e.tile;
    return -2;
  };
  EXPECT_EQ(find_draw(own), T(S, 13));
  EXPECT_EQ(find_draw(other), -1);  // koltuk 2, koltuk 1'in çektiği taşı göremez
  EXPECT_EQ(other.hand, g.hand(2));
  EXPECT_EQ(other.hand_sizes[1], 15);
  EXPECT_EQ(other.draw_pile_count, g.draw_pile_count());
}

TEST(GameObservation, TakeableDiscardShownOnlyToTheTaker) {
  Game g = make_game(winning15());
  g.apply(0, Action::discard(T(K, 2)));
  EXPECT_EQ(g.observe(1).takeable_discard, T(K, 2));
  EXPECT_EQ(g.observe(2).takeable_discard, -1);
}

// --- Korunum: rastgele oyunlar ---

TEST(GameProperty, RandomPlayKeepsInvariantsAndTerminates) {
  Rng rng(31);
  int wins = 0;
  for (std::uint64_t seed = 0; seed < 300; ++seed) {
    Game g(klasik_profile(), seed, static_cast<int>(seed % 4));
    play_random(g, rng);
    if (HasFatalFailure()) return;
    EXPECT_NE(g.result().outcome, Outcome::InProgress);
    int sum = 0;
    for (int d : g.result().score_delta) sum += d;
    EXPECT_LE(sum, 0);
    wins += g.result().outcome == Outcome::Win;
  }
  (void)wins;
}
