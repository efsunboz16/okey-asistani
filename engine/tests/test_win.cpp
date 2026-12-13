#include <gtest/gtest.h>

#include <vector>

#include "okey/hand.hpp"
#include "okey/rng.hpp"
#include "okey/win.hpp"
#include "test_util.hpp"

using namespace okey;

namespace {

constexpr Color S = Color::Sari, M = Color::Mavi, Si = Color::Siyah, K = Color::Kirmizi;
Tile T(Color c, int n) { return make_tile(c, n); }

// Testlerde gösterge siyah 9 -> okey siyah 10.
const Tile kGosterge = T(Si, 9);
const Tile kOkey = okey_from_gosterge(kGosterge);
const Tile J = kOkey;  // fiziksel okey taşı = joker

RulesProfile klasik() { return klasik_profile(); }

WinType win(std::vector<Tile> fourteen, Tile discard, const RulesProfile& r = klasik()) {
  fourteen.push_back(discard);
  return win_type(counts_of(fourteen), discard, kOkey, r);
}

}  // namespace

// --- El gösterimi ---

TEST(Hand, CountsRoundTrip) {
  TileCounts c = counts_of({T(S, 1), T(S, 1), kFakeOkey, T(K, 13)});
  EXPECT_EQ(c[T(S, 1)], 2);
  EXPECT_EQ(c[kFakeOkey], 1);
  EXPECT_EQ(tile_count(c), 4);
  std::vector<Tile> expected = {T(S, 1), T(S, 1), T(K, 13), kFakeOkey};
  EXPECT_EQ(tiles_of(c), expected);
}

TEST(Hand, MeldViewTreatsOkeyAsJokerAndFakeAsOkeyValue) {
  MeldView v = meld_view(counts_of({J, J, kFakeOkey, T(S, 3)}), kOkey);
  EXPECT_EQ(v.jokers, 2);
  EXPECT_EQ(v.counts[kOkey], 1);  // sahte okey, okeyin değerinde
  EXPECT_EQ(v.counts[T(S, 3)], 1);
}

// --- Normal bitiş ---

TEST(Win, SimpleRunsAndSets) {
  // S1-S3 | M5 Si5 K5 S5 | K7-K10 | M11-M13  (3+4+4+3 = 14), K2 atılır
  std::vector<Tile> h = {T(S, 1),  T(S, 2),  T(S, 3),  T(M, 5),  T(Si, 5), T(K, 5),  T(S, 5),
                         T(K, 7),  T(K, 8),  T(K, 9),  T(K, 10), T(M, 11), T(M, 12), T(M, 13)};
  EXPECT_EQ(win(h, T(K, 2)), WinType::Normal);
}

TEST(Win, DiscardingFromAGroupBreaksIt) {
  std::vector<Tile> h = {T(S, 1),  T(S, 2),  T(S, 4),  T(M, 5),  T(Si, 5), T(K, 5),  T(S, 5),
                         T(K, 7),  T(K, 8),  T(K, 9),  T(K, 10), T(M, 11), T(M, 12), T(M, 13)};
  EXPECT_EQ(win(h, T(S, 3)), WinType::None);  // S1 S2 S4 seri değil
}

TEST(Win, TwelveThirteenOneAllowedByProfile) {
  std::vector<Tile> h = {T(M, 12), T(M, 13), T(M, 1),  T(S, 2),  T(S, 3),  T(S, 4),  T(S, 5),
                         T(K, 7),  T(K, 8),  T(K, 9),  T(Si, 3), T(Si, 4), T(Si, 5), T(Si, 6)};
  EXPECT_EQ(win(h, T(K, 2)), WinType::Normal);

  RulesProfile no_wrap = klasik();
  no_wrap.gruplar.seri_12_13_1_gecerli = false;
  EXPECT_EQ(win(h, T(K, 2), no_wrap), WinType::None);
}

TEST(Win, ThirteenOneTwoIsNeverValid) {
  std::vector<Tile> h = {T(M, 13), T(M, 1),  T(M, 2),  T(S, 2),  T(S, 3),  T(S, 4),  T(S, 5),
                         T(K, 7),  T(K, 8),  T(K, 9),  T(Si, 3), T(Si, 4), T(Si, 5), T(Si, 6)};
  EXPECT_EQ(win(h, T(K, 2)), WinType::None);
}

TEST(Win, JokerFillsGapInRun) {
  std::vector<Tile> h = {T(S, 1),  T(S, 2),  J,        T(S, 4),  T(M, 5),  T(Si, 5), T(K, 5),
                         T(K, 7),  T(K, 8),  T(K, 9),  T(K, 10), T(M, 11), T(M, 12), T(M, 13)};
  EXPECT_EQ(win(h, T(K, 2)), WinType::Normal);
}

TEST(Win, TwoJokersWithOneTileFormGroup) {
  // J J K3 | M5 Si5 K5 S5 | K7-K10 | M11-M13
  std::vector<Tile> h = {J,        J,        T(K, 3),  T(S, 5),  T(M, 5),  T(Si, 5), T(K, 5),
                         T(K, 7),  T(K, 8),  T(K, 9),  T(K, 10), T(M, 11), T(M, 12), T(M, 13)};
  EXPECT_EQ(win(h, T(S, 9)), WinType::Normal);
}

TEST(Win, LeftoverJokerExtendsARun) {
  std::vector<Tile> h = {T(S, 1),  T(S, 2),  T(S, 3),  J,        T(M, 5),  T(Si, 5), T(K, 5),
                         T(K, 7),  T(K, 8),  T(K, 9),  T(K, 10), T(M, 11), T(M, 12), T(M, 13)};
  EXPECT_EQ(win(h, T(K, 2)), WinType::Normal);
}

TEST(Win, FakeOkeyCountsAsOkeyValueNotJoker) {
  // Okey = siyah 10; sahte okey siyah 10 gibi: Si10(sahte) Si11 Si12 geçerli.
  std::vector<Tile> h = {kFakeOkey, T(Si, 11), T(Si, 12), T(S, 2),  T(S, 3),  T(S, 4), T(S, 5),
                         T(K, 7),   T(K, 8),   T(K, 9),   T(M, 3),  T(M, 4),  T(M, 5), T(M, 6)};
  EXPECT_EQ(win(h, T(K, 2)), WinType::Normal);
  // Sahte okey joker değildir: S1 yerine kullanılamaz.
  std::vector<Tile> bad = {kFakeOkey, T(S, 2),  T(S, 3),  T(Si, 2), T(Si, 3), T(Si, 4), T(Si, 5),
                           T(K, 7),   T(K, 8),  T(K, 9),  T(M, 3),  T(M, 4),  T(M, 5),  T(M, 6)};
  EXPECT_EQ(win(bad, T(K, 2)), WinType::None);
}

TEST(Win, FourSetVersusRunConflictIsResolved) {
  // S5 M5 Si5 K5 + S6 S7: doğru ayrım S5-S7 seri + M5 Si5 K5 per.
  std::vector<Tile> h = {T(S, 5), T(M, 5), T(Si, 5), T(K, 5), T(S, 6),  T(S, 7),  T(K, 7),
                         T(K, 8), T(K, 9), T(M, 1),  T(M, 2), T(M, 3),  T(M, 4),  T(K, 10)};
  EXPECT_EQ(win(h, T(S, 13)), WinType::Normal);
}

TEST(Win, SetNeedsDistinctColors) {
  std::vector<Tile> h = {T(S, 5), T(S, 5), T(M, 5), T(S, 1),  T(S, 2),  T(S, 3),  T(K, 7),
                         T(K, 8), T(K, 9), T(M, 1), T(M, 2),  T(M, 3),  T(M, 4),  T(K, 10)};
  EXPECT_EQ(win(h, T(S, 13)), WinType::None);
}

TEST(Win, DiscardingOkeyIsOkeyFinish) {
  std::vector<Tile> h = {T(S, 1),  T(S, 2),  T(S, 3),  T(M, 5),  T(Si, 5), T(K, 5),  T(S, 5),
                         T(K, 7),  T(K, 8),  T(K, 9),  T(K, 10), T(M, 11), T(M, 12), T(M, 13)};
  EXPECT_EQ(win(h, J), WinType::OkeyAtarak);
}

// --- Çift bitiş ---

TEST(Win, SevenPairs) {
  std::vector<Tile> h = {T(S, 1), T(S, 1), T(M, 4),  T(M, 4),  T(Si, 7), T(Si, 7), T(K, 13),
                         T(K, 13), T(S, 9), T(S, 9), T(M, 12), T(M, 12), T(K, 2),  T(K, 2)};
  EXPECT_EQ(win(h, T(S, 13)), WinType::Cift);
  EXPECT_EQ(win(h, J), WinType::OkeyAtarakCift);
}

TEST(Win, OkeyCompletesPair) {
  std::vector<Tile> h = {T(S, 1), T(S, 1), T(M, 4),  T(M, 4),  T(Si, 7), T(Si, 7), T(K, 13),
                         J,       T(S, 9), T(S, 9),  T(M, 12), T(M, 12), T(K, 2),  T(K, 2)};
  EXPECT_EQ(win(h, T(S, 13)), WinType::Cift);

  RulesProfile no_joker_pairs = klasik();
  no_joker_pairs.cift.okey_cift_tamamlayabilir = false;
  EXPECT_EQ(win(h, T(S, 13), no_joker_pairs), WinType::None);
}

TEST(Win, TwoFakeOkeysArePair) {
  std::vector<Tile> h = {kFakeOkey, kFakeOkey, T(M, 4),  T(M, 4),  T(Si, 7), T(Si, 7), T(K, 13),
                         T(K, 13),  T(S, 9),   T(S, 9),  T(M, 12), T(M, 12), T(K, 2),  T(K, 2)};
  EXPECT_EQ(win(h, T(S, 13)), WinType::Cift);
}

TEST(Win, PairsDisabledByProfile) {
  std::vector<Tile> h = {T(S, 1), T(S, 1), T(M, 4),  T(M, 4),  T(Si, 7), T(Si, 7), T(K, 13),
                         T(K, 13), T(S, 9), T(S, 9), T(M, 12), T(M, 12), T(K, 2),  T(K, 2)};
  RulesProfile r = klasik();
  r.cift.cift_bitis_gecerli = false;
  EXPECT_EQ(win(h, T(S, 13), r), WinType::None);
}

TEST(Win, PrefersHigherScoringWhenBothPossible) {
  // (S1..S4)x2 ve (M7 Si7 K7)x2: hem 2 seri + 2 per hem 7 çift -> çift (4 puan) seçilir.
  std::vector<Tile> h = {T(S, 1), T(S, 1), T(S, 2),  T(S, 2),  T(S, 3),  T(S, 3),  T(S, 4),
                         T(S, 4), T(M, 7), T(M, 7),  T(Si, 7), T(Si, 7), T(K, 7),  T(K, 7)};
  EXPECT_EQ(win(h, T(K, 1)), WinType::Cift);
}

TEST(Win, PointsFromProfile) {
  RulesProfile r = klasik();
  EXPECT_EQ(win_points(WinType::Normal, r), 2);
  EXPECT_EQ(win_points(WinType::OkeyAtarak, r), 4);
  EXPECT_EQ(win_points(WinType::Cift, r), 4);
  EXPECT_EQ(win_points(WinType::OkeyAtarakCift, r), 8);
  EXPECT_EQ(win_points(WinType::None, r), 0);
}

// --- finish_options: tek tek win_type ile aynı sonuç ---

namespace {
void expect_same_as_win_type(const TileCounts& h, Tile okey, const RulesProfile& r) {
  std::vector<std::pair<int, WinType>> expected, actual;
  for (int t = 0; t < kNumTileTypes; ++t) {
    if (h[t] == 0) continue;
    WinType w = win_type(h, static_cast<Tile>(t), okey, r);
    if (w != WinType::None) expected.emplace_back(t, w);
  }
  for (const auto& o : finish_options(h, okey, r)) actual.emplace_back(o.discard, o.type);
  ASSERT_EQ(actual, expected);
}
}  // namespace

TEST(FinishOptions, MatchesWinTypeOnHandcraftedHands) {
  auto with = [](std::vector<Tile> h, Tile extra) {
    h.push_back(extra);
    return counts_of(h);
  };
  std::vector<Tile> groups = {T(S, 1),  T(S, 2),  T(S, 3),  T(M, 5),  T(Si, 5), T(K, 5),  T(S, 5),
                              T(K, 7),  T(K, 8),  T(K, 9),  T(K, 10), T(M, 11), T(M, 12), T(M, 13)};
  std::vector<Tile> pairs = {T(S, 1), T(S, 1), T(M, 4),  T(M, 4),  T(Si, 7), T(Si, 7), T(K, 13),
                             T(K, 13), T(S, 9), T(S, 9), T(M, 12), T(M, 12), T(K, 2),  T(K, 2)};
  for (Tile extra : {T(K, 2), J, kFakeOkey, T(S, 4), T(M, 10)}) {
    expect_same_as_win_type(with(groups, extra), kOkey, klasik());
    expect_same_as_win_type(with(pairs, extra), kOkey, klasik());
  }
  EXPECT_FALSE(finish_options(with(groups, T(K, 2)), kOkey, klasik()).empty());
}

TEST(FinishOptions, MatchesWinTypeOnRandomHands) {
  Rng rng(5);
  for (int i = 0; i < 20000; ++i) {
    // Rastgele 15 taş (her tipten en çok 2).
    TileCounts h{};
    int n = 0;
    while (n < 15) {
      Tile t = static_cast<Tile>(rng.below(kNumTileTypes));
      if (h[t] < 2) {
        ++h[t];
        ++n;
      }
    }
    expect_same_as_win_type(h, kOkey, klasik());
    if (HasFatalFailure()) return;
  }
}

// --- Özellik testi: rastgele kurulmuş kazanan eller ---

TEST(WinProperty, RandomlyBuiltWinningHandsAreRecognized) {
  Rng rng(2026);
  int built = 0;
  for (int iter = 0; iter < 20000 && built < 5000; ++iter) {
    test::Stock stock;
    std::vector<Tile> tiles;
    if (!test::random_winning14(rng, 2, stock, tiles)) continue;
    // 15. taş: stokta kalan rastgele bir taş.
    Tile discard = kFakeOkey;
    if (!test::random_stock_tile(rng, stock, discard)) continue;
    ++built;
    std::vector<Tile> hand = tiles;
    hand.push_back(discard);
    WinType w = win_type(counts_of(hand), discard, kOkey, klasik());
    ASSERT_NE(w, WinType::None) << "kazanan el tanınmadı, iter=" << iter;
  }
  EXPECT_GE(built, 5000);
}
