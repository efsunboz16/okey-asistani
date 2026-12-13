#define _CRT_SECURE_NO_WARNINGS  // MSVC: std::getenv (yalnızca okuma)
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "okey/bots.hpp"
#include "okey/hand_solver.hpp"
#include "okey/win.hpp"
#include "test_util.hpp"

using namespace okey;
using namespace okey::test;

namespace {

const Tile J = kOkey;      // fiziksel okey taşı = joker (siyah 10)
const Tile F = kFakeOkey;  // sahte okey = siyah 10 değerinde

RulesProfile klasik() { return klasik_profile(); }

RulesProfile no_wrap() {
  RulesProfile r;
  r.gruplar.seri_12_13_1_gecerli = false;
  return r;
}

RulesProfile no_pairs() {
  RulesProfile r;
  r.cift.cift_bitis_gecerli = false;
  return r;
}

RulesProfile okey_no_pair() {
  RulesProfile r;
  r.cift.okey_cift_tamamlayabilir = false;
  return r;
}

std::vector<Tile> winning14() {
  auto w = winning15();
  w.pop_back();  // K2
  return w;
}

// Uzun doğrulama koşuları için ölçek: OKEY_SOLVER_SCALE=50 gibi.
int scaled(int n) {
  const char* s = std::getenv("OKEY_SOLVER_SCALE");
  int k = s ? std::atoi(s) : 1;
  return n * std::max(1, k);
}

std::string hand_str(const TileCounts& h) {
  std::string out;
  for (Tile t : tiles_of(h)) {
    if (!out.empty()) out += ", ";
    out += tile_name(t);
  }
  return out;
}

// --- Kaba kuvvet referansı ---

bool complete14(const TileCounts& h, Tile okey, const RulesProfile& r) {
  const MeldView v = meld_view(h, okey);
  if (can_form_groups(v, r)) return true;
  return r.cift.cift_bitis_gecerli && can_form_pairs(v, r);
}

// 14'lük el için d <= k mı? Her adımda fiziksel olarak mümkün bir taş alınır
// (eldeki kopya < 2), bir taş atılır; k = 1'de 15'lik el finish_options ile denetlenir.
bool ref_within(const TileCounts& h, int k, Tile okey, const RulesProfile& r) {
  if (complete14(h, okey, r)) return true;
  if (k == 0) return false;
  for (int u = 0; u < kNumTileTypes; ++u) {
    if (h[u] >= 2) continue;
    TileCounts h15 = h;
    ++h15[u];
    if (k == 1) {
      if (!finish_options(h15, okey, r).empty()) return true;
      continue;
    }
    for (int x = 0; x < kNumTileTypes; ++x) {
      if (h15[x] == 0 || x == u) continue;
      TileCounts h14 = h15;
      --h14[x];
      if (ref_within(h14, k - 1, okey, r)) return true;
    }
  }
  return false;
}

// min(d, cap + 1)
int ref_deficiency_capped(const TileCounts& h14, int cap, Tile okey, const RulesProfile& r) {
  for (int k = 0; k <= cap; ++k)
    if (ref_within(h14, k, okey, r)) return k;
  return cap + 1;
}

// --- Bağımsız kesin referans: alt küme taraması ---
//
// K ⊆ el tamamlanabilir mi: K'nin taşları + (14 - |K|) eksik slot geçerli bir 14'lüğe
// dizilebilir mi? Eksik slotlar ve K'deki okeyler "joker" gibi her konuma konabilir;
// her slot bir değer taşır, değer çokluğunun 2'yi aşan kısmı fiziksel okey olmalıdır
// (toplam en çok 2). Arama win.cpp'deki gruplama aramasıyla aynı biçimdedir: en küçük
// gerçek taşı içeren tüm per/seri adayları, her konum için gerçek taş ya da joker.
// Çözücüden farklı olarak değiş-tokuş varsayımı, sınır ya da biçim ertelemesi yoktur.
class RefSearch {
 public:
  RefSearch(const MeldView& v, int wild, const RulesProfile& r) : c_(v.counts), wild_(wild), r_(r) {}

  bool solve() {
    int t = -1;
    for (int i = 0; i < kNumNormalTypes; ++i)
      if (c_[i] > 0) {
        t = i;
        break;
      }
    if (t < 0) return finish();
    const int color = t / kNumNumbers, number = t % kNumNumbers + 1;
    --c_[t];
    use(t);
    bool ok = overflow_ <= 2 && (sets(color, number) || runs(color, number));
    unuse(t);
    ++c_[t];
    return ok;
  }

 private:
  static int value(int color, int pos) { return color * kNumNumbers + ((pos == 14 ? 1 : pos) - 1); }

  void use(int v) {
    if (++usage_[v] > 2) ++overflow_;
  }
  void unuse(int v) {
    if (usage_[v]-- > 2) --overflow_;
  }

  bool sets(int color, int number) {
    for (unsigned mask = 0; mask < 16; ++mask) {
      if (!(mask & (1u << color))) continue;
      int vals[4], n = 0, size = 0;
      for (int c = 0; c < kNumColors; ++c)
        if (mask & (1u << c)) {
          ++size;
          if (c != color) vals[n++] = value(c, number);
        }
      if (size < r_.gruplar.per_en_az || size > r_.gruplar.per_en_cok) continue;
      if (fill(vals, 0, n)) return true;
    }
    return false;
  }

  bool runs(int color, int number) {
    const int max_pos = r_.gruplar.seri_12_13_1_gecerli ? 14 : 13;
    int anchors[2] = {number, 14};
    const int n_anchors = (number == 1 && max_pos == 14) ? 2 : 1;
    for (int a = 0; a < n_anchors; ++a) {
      const int p = anchors[a];
      for (int lo = std::max(1, p - (kNumNumbers - 1)); lo <= p; ++lo)
        for (int hi = p; hi <= std::min(max_pos, lo + kNumNumbers - 1); ++hi) {
          if (hi - lo + 1 < r_.gruplar.seri_en_az) continue;
          int vals[kNumNumbers], n = 0;
          for (int q = lo; q <= hi; ++q)
            if (q != p) vals[n++] = value(color, q);
          if (fill(vals, 0, n)) return true;
        }
    }
    return false;
  }

  // vals[i..n) için gerçek taş ya da joker (eksik slot / okey) seç.
  bool fill(const int* vals, int i, int n) {
    if (i == n) return solve();
    const int v = vals[i];
    use(v);
    bool ok = false;
    if (overflow_ <= 2) {
      if (c_[v] > 0) {
        --c_[v];
        ok = fill(vals, i + 1, n);
        ++c_[v];
      }
      if (!ok && wild_ > 0) {
        --wild_;
        ok = fill(vals, i + 1, n);
        ++wild_;
      }
    }
    unuse(v);
    return ok;
  }

  // Gerçek taş kalmadı: artan jokerler kullanılmamış değerlerle yeni serilere konur.
  bool finish() {
    int w = wild_;
    if (w == 0) return overflow_ <= 2;
    if (w < r_.gruplar.seri_en_az) return false;
    std::array<std::uint8_t, kNumNormalTypes> u = usage_;
    const int max_pos = r_.gruplar.seri_12_13_1_gecerli ? 14 : 13;
    while (w > 0) {
      const int len = (w <= kNumNumbers) ? w : r_.gruplar.seri_en_az;
      bool placed = false;
      for (int c = 0; c < kNumColors && !placed; ++c)
        for (int lo = 1; lo + len - 1 <= max_pos && !placed; ++lo) {
          bool free = true;
          for (int q = lo; q < lo + len && free; ++q) free = u[value(c, q)] < 2;
          if (!free) continue;
          for (int q = lo; q < lo + len; ++q) ++u[value(c, q)];
          placed = true;
        }
      if (!placed) return false;
      w -= len;
    }
    return overflow_ <= 2;
  }

  std::array<std::uint8_t, kNumNormalTypes> c_;
  std::array<std::uint8_t, kNumNormalTypes> usage_{};
  int overflow_ = 0;
  int wild_;
  const RulesProfile& r_;
};

bool ref_normal_completes(const TileCounts& k, Tile okey, const RulesProfile& r) {
  const MeldView v = meld_view(k, okey);
  RefSearch search(v, v.jokers + (14 - tile_count(k)), r);
  return search.solve();
}

// Çift yolu: K'nin her değeri bir çift olur (tekin eşi eksik slot ya da okey); artan
// okeyler kendi aralarında (ya da çekilecek okeyle) çift olur. Toplam çift <= cift_sayisi.
bool ref_pairs_completes(const TileCounts& k, Tile okey, const RulesProfile& r) {
  if (!r.cift.cift_bitis_gecerli || r.cift.cift_sayisi * 2 != 14) return false;
  const MeldView v = meld_view(k, okey);
  int p2 = 0, p1 = 0;
  for (auto c : v.counts) {
    p2 += c == 2;
    p1 += c == 1;
  }
  const int free_jokers = r.cift.okey_cift_tamamlayabilir ? std::max(0, v.jokers - p1) : v.jokers;
  return p2 + p1 + (free_jokers + 1) / 2 <= r.cift.cift_sayisi;
}

// Elden `size` taşlık her alt çoklu küme için f'yi çağırır; f true dönerse durur.
template <class F>
bool any_submultiset(const TileCounts& hand, int size, F&& f) {
  TileCounts cur{};
  std::function<bool(int, int)> rec = [&](int type, int left) -> bool {
    if (left == 0) return f(cur);
    if (type == kNumTileTypes) return false;
    int rest = 0;
    for (int t = type; t < kNumTileTypes; ++t) rest += hand[t];
    if (rest < left) return false;
    for (int take = std::min<int>(hand[type], left); take >= 0; --take) {
      cur[type] = static_cast<std::uint8_t>(take);
      if (rec(type + 1, left - take)) return true;
    }
    cur[type] = 0;
    return false;
  };
  return rec(0, size);
}

// Kesin denetim: d'den daha iyisi yok mu? (14 - d + 1 taşlık hiçbir alt küme tamamlanamaz.)
bool ref_no_better(const TileCounts& hand, int d, Tile okey, const RulesProfile& r, TileCounts* witness) {
  const int k = 14 - d + 1;
  if (k > 14) return true;
  return !any_submultiset(hand, k, [&](const TileCounts& sub) {
    if (ref_pairs_completes(sub, okey, r) || ref_normal_completes(sub, okey, r)) {
      if (witness) *witness = sub;
      return true;
    }
    return false;
  });
}

// --- Sertifika denetimi: çözümün hedef eli W gerçekten geçerli ve eldeki taşlarla tutarlı mı? ---

Tile effective_value(Tile t, Tile okey) { return t == kFakeOkey ? okey : t; }

void expect_valid_certificate(const TileCounts& hand, Tile okey, const RulesProfile& r,
                              const HandSolution& s) {
  TileCounts w{}, kept{};
  int slots = 0, kept_n = 0;
  RulesProfile one_pair = r;
  one_pair.cift.cift_sayisi = 1;
  for (const auto& g : s.groups) {
    TileCounts gw{};
    int missing = 0;
    for (const auto& sl : g.slots) {
      ++slots;
      Tile phys;
      if (sl.tile >= 0) {
        phys = static_cast<Tile>(sl.tile);
        ++kept[phys];
        ++kept_n;
        if (phys != okey) {
          EXPECT_EQ(effective_value(phys, okey), sl.value) << "slot değeri eldeki taşla uyuşmuyor";
        }
        EXPECT_FALSE(sl.joker_only);
      } else {
        ++missing;
        phys = sl.joker_only ? okey : (sl.value == okey ? kFakeOkey : sl.value);
      }
      ++w[phys];
      ++gw[phys];
    }
    EXPECT_EQ(g.missing(), missing);
    const MeldView gv = meld_view(gw, okey);
    if (g.kind == GroupKind::Cift) {
      EXPECT_TRUE(s.pairs_path);
      EXPECT_TRUE(can_form_pairs(gv, one_pair)) << "geçersiz çift";
    } else {
      EXPECT_FALSE(s.pairs_path);
      EXPECT_TRUE(can_form_groups(gv, r)) << "geçersiz grup";
    }
  }
  EXPECT_EQ(slots, 14);
  for (int t = 0; t < kNumTileTypes; ++t) EXPECT_LE(w[t], 2) << "W fiziksel değil: " << tile_name(static_cast<Tile>(t));
  const MeldView wv = meld_view(w, okey);
  if (s.pairs_path)
    EXPECT_TRUE(can_form_pairs(wv, r));
  else
    EXPECT_TRUE(can_form_groups(wv, r));
  TileCounts all = kept;
  for (Tile t : s.leftovers) ++all[t];
  EXPECT_EQ(all, hand) << "W'deki taşlar + artanlar eli vermiyor";
  EXPECT_EQ(kept_n, 14 - s.deficiency);
  EXPECT_EQ(s.deficiency, std::min(s.deficiency_normal, s.deficiency_pairs));
  EXPECT_EQ(s.pairs_path, s.deficiency_pairs < s.deficiency_normal);
}

// Rastgele bitmiş elden `swaps` rastgele değişimle uzaklaştırılmış el (14 ya da 15 taş).
bool perturbed_hand(Rng& rng, int swaps, bool fifteen, TileCounts& out) {
  Stock stock;
  std::vector<Tile> tiles;
  if (!random_winning14(rng, 2, stock, tiles)) return false;
  for (int i = 0; i < swaps; ++i) {
    std::size_t idx = rng.below(static_cast<std::uint32_t>(tiles.size()));
    Tile in;
    if (!random_stock_tile(rng, stock, in)) return false;
    ++stock.left[tiles[idx]];
    --stock.left[in];
    tiles[idx] = in;
  }
  if (fifteen) {
    Tile extra;
    if (!random_stock_tile(rng, stock, extra)) return false;
    --stock.left[extra];
    tiles.push_back(extra);
  }
  out = counts_of(tiles);
  return true;
}

// Açgözlü botların oyun ortasındaki 15'lik elleri (atış evresi) ve okeyleri.
std::vector<std::pair<TileCounts, Tile>> greedy_midgame_hands(int n) {
  auto bot = make_bot("greedy");
  std::vector<std::pair<TileCounts, Tile>> out;
  for (std::uint64_t seed = 0; static_cast<int>(out.size()) < n; ++seed) {
    Game g(klasik(), seed, 0);
    Rng rng(seed);
    while (!g.finished() && static_cast<int>(out.size()) < n) {
      int s = g.turn_seat();
      if (g.phase() == Phase::Discard && g.turn_index() % 7 == 3) out.emplace_back(g.hand(s), g.okey());
      g.apply(s, bot->act(g.observe(s), rng));
    }
  }
  return out;
}

const SolvedGroup* find_group_with_tile(const HandSolution& s, Tile t) {
  for (const auto& g : s.groups)
    for (const auto& sl : g.slots)
      if (sl.tile == t) return &g;
  return nullptr;
}

}  // namespace

// --- Elle hazırlanmış vakalar ---

TEST(HandSolver, CompleteHandHasZeroDeficiency) {
  TileCounts h = counts_of(winning14());
  HandSolution s = solve_hand(h, kOkey, klasik());
  EXPECT_EQ(s.deficiency, 0);
  EXPECT_EQ(s.deficiency_normal, 0);
  EXPECT_FALSE(s.pairs_path);
  EXPECT_TRUE(s.leftovers.empty());
  for (const auto& g : s.groups) EXPECT_TRUE(g.complete());
  expect_valid_certificate(h, kOkey, klasik(), s);
}

TEST(HandSolver, FinishingFifteenHasZeroAndLeavesTheDiscard) {
  TileCounts h = counts_of(winning15());
  HandSolution s = solve_hand(h, kOkey, klasik());
  EXPECT_EQ(s.deficiency, 0);
  EXPECT_EQ(s.leftovers, std::vector<Tile>{T(K, 2)});
  expect_valid_certificate(h, kOkey, klasik(), s);
}

TEST(HandSolver, OneTileAwayIsOne) {
  auto w = winning14();
  std::replace(w.begin(), w.end(), T(M, 13), T(S, 9));
  TileCounts h = counts_of(w);
  HandSolution s = solve_hand(h, kOkey, klasik());
  EXPECT_EQ(s.deficiency, 1);
  EXPECT_EQ(s.leftovers, std::vector<Tile>{T(S, 9)});
  expect_valid_certificate(h, kOkey, klasik(), s);
}

TEST(HandSolver, RejectsWrongHandSize) {
  auto w = winning14();
  w.pop_back();
  EXPECT_THROW(solve_hand(counts_of(w), kOkey, klasik()), std::invalid_argument);
}

TEST(HandSolver, SevenPairsUsePairsPath) {
  TileCounts h = counts_of({T(S, 1), T(S, 1), T(M, 3), T(M, 3), T(Si, 7), T(Si, 7), T(K, 9), T(K, 9),
                            T(S, 12), T(S, 12), T(M, 8), T(M, 8), T(K, 2), T(K, 2)});
  HandSolution s = solve_hand(h, kOkey, klasik());
  EXPECT_EQ(s.deficiency, 0);
  EXPECT_EQ(s.deficiency_pairs, 0);
  EXPECT_GT(s.deficiency_normal, 0);
  EXPECT_TRUE(s.pairs_path);
  expect_valid_certificate(h, kOkey, klasik(), s);
}

TEST(HandSolver, PairsPathCountsSinglesAndJokers) {
  // 5 çift + 3 tek + joker: 10 + 2 tek + joker = 13 taş tutulur.
  TileCounts h = counts_of({T(S, 1), T(S, 1), T(M, 3), T(M, 3), T(Si, 7), T(Si, 7), T(K, 9), T(K, 9),
                            T(S, 12), T(S, 12), T(M, 8), J, T(K, 2), T(Si, 1)});
  HandSolution s = solve_hand(h, kOkey, klasik());
  EXPECT_EQ(s.deficiency_pairs, 1);
  expect_valid_certificate(h, kOkey, klasik(), s);

  // Okey çifti tamamlayamıyorsa joker yalnızca jokerle çift olur: 5 çift + 2 tek = 12,
  // ya da 5 çift + 1 tek + (joker + eksik okey) = 12. d = 2.
  HandSolution s2 = solve_hand(h, kOkey, okey_no_pair());
  EXPECT_EQ(s2.deficiency_pairs, 2);
  expect_valid_certificate(h, kOkey, okey_no_pair(), s2);
}

TEST(HandSolver, PairsDisabledByProfile) {
  TileCounts h = counts_of({T(S, 1), T(S, 1), T(M, 3), T(M, 3), T(Si, 7), T(Si, 7), T(K, 9), T(K, 9),
                            T(S, 12), T(S, 12), T(M, 8), T(M, 8), T(K, 2), T(K, 2)});
  HandSolution s = solve_hand(h, kOkey, no_pairs());
  EXPECT_EQ(s.deficiency_pairs, kNoPairsPath);
  EXPECT_FALSE(s.pairs_path);
  EXPECT_EQ(s.deficiency, s.deficiency_normal);
  expect_valid_certificate(h, kOkey, no_pairs(), s);
}

TEST(HandSolver, JokerFillsRunGap) {
  auto w = winning14();
  std::replace(w.begin(), w.end(), T(K, 8), J);
  TileCounts h = counts_of(w);
  HandSolution s = solve_hand(h, kOkey, klasik());
  EXPECT_EQ(s.deficiency, 0);
  expect_valid_certificate(h, kOkey, klasik(), s);
}

TEST(HandSolver, FakeOkeyPlaysAtOkeyValue) {
  // Okey siyah 10: Si8 Si9 sahte Si11 geçerli seri.
  TileCounts h = counts_of({T(S, 1), T(S, 2), T(S, 3), T(M, 5), T(Si, 5), T(K, 5), T(S, 5), T(Si, 8),
                            T(Si, 9), F, T(Si, 11), T(M, 11), T(M, 12), T(M, 13)});
  HandSolution s = solve_hand(h, kOkey, klasik());
  EXPECT_EQ(s.deficiency, 0);
  const SolvedGroup* g = find_group_with_tile(s, F);
  ASSERT_NE(g, nullptr);
  for (const auto& sl : g->slots)
    if (sl.tile == F) EXPECT_EQ(sl.value, kOkey);
  expect_valid_certificate(h, kOkey, klasik(), s);
}

TEST(HandSolver, FakeOkeyIsNotAJoker) {
  auto w = winning14();
  std::replace(w.begin(), w.end(), T(K, 8), F);
  TileCounts h = counts_of(w);
  HandSolution s = solve_hand(h, kOkey, klasik());
  EXPECT_EQ(s.deficiency, 1);
  expect_valid_certificate(h, kOkey, klasik(), s);
}

TEST(HandSolver, TwelveThirteenOneFollowsProfile) {
  TileCounts h = counts_of({T(S, 12), T(S, 13), T(S, 1), T(M, 5), T(Si, 5), T(K, 5), T(S, 5), T(K, 7),
                            T(K, 8), T(K, 9), T(K, 10), T(M, 11), T(M, 12), T(M, 13)});
  HandSolution s = solve_hand(h, kOkey, klasik());
  EXPECT_EQ(s.deficiency, 0);
  expect_valid_certificate(h, kOkey, klasik(), s);

  HandSolution s2 = solve_hand(h, kOkey, no_wrap());
  EXPECT_EQ(s2.deficiency, 1);
  expect_valid_certificate(h, kOkey, no_wrap(), s2);
}

TEST(HandSolver, ThirteenOneTwoIsNotARun) {
  TileCounts h = counts_of({T(S, 13), T(S, 1), T(S, 2), T(M, 5), T(Si, 5), T(K, 5), T(S, 5), T(K, 7),
                            T(K, 8), T(K, 9), T(K, 10), T(M, 11), T(M, 12), T(M, 13)});
  HandSolution s = solve_hand(h, kOkey, klasik());
  EXPECT_EQ(s.deficiency, 1);
  expect_valid_certificate(h, kOkey, klasik(), s);
}

TEST(HandSolver, FourSetVersusRunConflict) {
  // M5 ve K5'in ikinci kopyaları perde: M3-M7, K3-K7 ve S5 M5 Si5 K5.
  TileCounts h = counts_of({T(M, 3), T(M, 4), T(M, 5), T(M, 5), T(M, 6), T(M, 7), T(K, 3), T(K, 4),
                            T(K, 5), T(K, 5), T(K, 6), T(K, 7), T(S, 5), T(Si, 5)});
  HandSolution s = solve_hand(h, kOkey, klasik());
  EXPECT_EQ(s.deficiency, 0);
  expect_valid_certificate(h, kOkey, klasik(), s);
}

TEST(HandSolver, PairsAndNormalTiePrefersNormal) {
  // Normal: S1-S4, S1-S3, M5-M7 x2 (+1 eksik) ; çift: 6 çift + S4 + K11. İkisi de 1.
  TileCounts h = counts_of({T(S, 1), T(S, 1), T(S, 2), T(S, 2), T(S, 3), T(S, 3), T(S, 4), T(M, 5),
                            T(M, 5), T(M, 6), T(M, 6), T(M, 7), T(M, 7), T(K, 11)});
  HandSolution s = solve_hand(h, kOkey, klasik());
  EXPECT_EQ(s.deficiency, 1);
  EXPECT_EQ(s.deficiency_normal, 1);
  EXPECT_EQ(s.deficiency_pairs, 1);
  EXPECT_FALSE(s.pairs_path);
  expect_valid_certificate(h, kOkey, klasik(), s);
}

TEST(HandSolver, TwoJokersAreAlwaysKept) {
  auto w = winning14();
  std::replace(w.begin(), w.end(), T(K, 8), J);
  std::replace(w.begin(), w.end(), T(S, 2), J);
  w.push_back(T(Si, 1));
  TileCounts h = counts_of(w);
  HandSolution s = solve_hand(h, kOkey, klasik());
  EXPECT_EQ(s.deficiency, 0);
  // Si1 atılabilir ya da S1 Si1 okey peri kurulup S3 atılabilir; iki okey de tutulur.
  ASSERT_EQ(s.leftovers.size(), 1u);
  EXPECT_NE(s.leftovers[0], J);
  expect_valid_certificate(h, kOkey, klasik(), s);
}

// --- İlerleten taşlar ve ıstaka ---

TEST(ImprovingTiles, OneAwayHand) {
  // M11 M12 eksik bir seri; K2 yalnız. M10, M13 ya da okey gelirse biter.
  TileCounts h = counts_of({T(S, 1), T(S, 2), T(S, 3), T(M, 5), T(Si, 5), T(K, 5), T(S, 5), T(K, 7),
                            T(K, 8), T(K, 9), T(K, 10), T(M, 11), T(M, 12), T(K, 2)});
  EXPECT_EQ(deficiency(h, kOkey, klasik()), 1);
  std::vector<Tile> expected = {T(M, 10), T(M, 13), J};
  EXPECT_EQ(improving_tiles(h, kOkey, klasik()), expected);
}

TEST(ImprovingTiles, CompleteHandHasNone) {
  EXPECT_TRUE(improving_tiles(counts_of(winning14()), kOkey, klasik()).empty());
}

TEST(RackLayout, CompleteGroupsThenPartialThenLeftovers) {
  TileCounts h = counts_of({T(S, 1), T(S, 2), T(S, 3), T(M, 5), T(Si, 5), T(K, 5), T(S, 5), T(K, 7),
                            T(K, 8), T(K, 9), T(K, 10), T(M, 11), T(M, 12), T(K, 2)});
  HandSolution s = solve_hand(h, kOkey, klasik());
  auto layout = rack_layout(s);
  ASSERT_EQ(layout.size(), 5u);
  EXPECT_EQ(layout[3], (std::vector<Tile>{T(M, 11), T(M, 12)}));
  EXPECT_EQ(layout[4], std::vector<Tile>{T(K, 2)});
  int total = 0;
  for (const auto& block : layout) total += static_cast<int>(block.size());
  EXPECT_EQ(total, 14);
  EXPECT_EQ(layout[0].size() + layout[1].size() + layout[2].size(), 11u);
}

// --- Özellik testleri ---

TEST(HandSolverProperty, CertificatesAreValidOnManyHands) {
  const RulesProfile profiles[] = {klasik(), no_wrap(), no_pairs(), okey_no_pair()};
  Rng rng(7);
  int checked = 0;
  for (const auto& r : profiles) {
    for (int i = 0; i < scaled(1500); ++i) {
      TileCounts h;
      const int swaps = static_cast<int>(rng.below(6));
      const bool fifteen = rng.below(2) == 1;
      if (!perturbed_hand(rng, swaps, fifteen, h)) continue;
      HandSolution s = solve_hand(h, kOkey, r);
      expect_valid_certificate(h, kOkey, r, s);
      // Üretilen bitmiş eller 12-13-1 içerebilir: sınır yalnızca o kuralla geçerli.
      if (r.gruplar.seri_12_13_1_gecerli) EXPECT_LE(s.deficiency, swaps) << "el: " << hand_str(h);
      ++checked;
      if (HasFailure()) return;
    }
  }
  for (std::uint64_t seed = 0; seed < static_cast<std::uint64_t>(scaled(2000)); ++seed) {
    Game g(klasik(), seed, static_cast<int>(seed % 4));
    TileCounts h = g.hand(static_cast<int>(seed % 4));
    expect_valid_certificate(h, g.okey(), klasik(), solve_hand(h, g.okey(), klasik()));
    if (HasFailure()) return;
  }
  for (const auto& [h, okey] : greedy_midgame_hands(scaled(2000))) {
    expect_valid_certificate(h, okey, klasik(), solve_hand(h, okey, klasik()));
    if (HasFailure()) return;
  }
  EXPECT_GT(checked, 5000);
}

TEST(HandSolverProperty, MatchesReferenceUpToOne) {
  const RulesProfile profiles[] = {klasik(), no_wrap(), okey_no_pair()};
  Rng rng(11);
  int by_d[3] = {0, 0, 0};
  for (const auto& r : profiles) {
    for (int i = 0; i < scaled(700); ++i) {
      TileCounts h;
      if (!perturbed_hand(rng, static_cast<int>(rng.below(3)), false, h)) continue;
      const int fast = deficiency(h, kOkey, r);
      const int ref = ref_deficiency_capped(h, 1, kOkey, r);
      ASSERT_EQ(std::min(fast, 2), ref) << "el: " << hand_str(h);
      ++by_d[ref];
    }
  }
  EXPECT_GT(by_d[0], 100);
  EXPECT_GT(by_d[1], 300);
  EXPECT_GT(by_d[2], 300);
}

TEST(HandSolverProperty, MatchesReferenceUpToTwoOnSample) {
  Rng rng(13);
  int n2 = 0;
  for (int i = 0; i < scaled(40); ++i) {
    TileCounts h;
    if (!perturbed_hand(rng, 2 + static_cast<int>(rng.below(2)), false, h)) continue;
    const int fast = deficiency(h, kOkey, klasik());
    if (fast < 2) continue;  // 0 ve 1 yukarıdaki testte
    const int ref = ref_deficiency_capped(h, 2, kOkey, klasik());
    ASSERT_EQ(std::min(fast, 3), ref) << "el: " << hand_str(h);
    n2 += fast == 2;
  }
  EXPECT_GT(n2, 5);
}

TEST(HandSolverProperty, FifteenTileZeroMatchesFinishOptions) {
  Rng rng(17);
  int zeros = 0;
  for (int i = 0; i < scaled(3000); ++i) {
    TileCounts h;
    if (!perturbed_hand(rng, static_cast<int>(rng.below(2)), true, h)) continue;
    const bool can_finish = !finish_options(h, kOkey, klasik()).empty();
    ASSERT_EQ(deficiency(h, kOkey, klasik()) == 0, can_finish)
        << "el: " << hand_str(h);
    zeros += can_finish;
  }
  EXPECT_GT(zeros, 1000);
}

TEST(HandSolverProperty, FifteenEqualsBestDiscard) {
  Rng rng(19);
  for (int i = 0; i < scaled(600); ++i) {
    TileCounts h;
    if (!perturbed_hand(rng, static_cast<int>(rng.below(6)), true, h)) continue;
    int best = 99;
    for (int x = 0; x < kNumTileTypes; ++x) {
      if (h[x] == 0) continue;
      TileCounts h14 = h;
      --h14[x];
      best = std::min(best, deficiency(h14, kOkey, klasik()));
    }
    ASSERT_EQ(deficiency(h, kOkey, klasik()), best) << "el: " << hand_str(h);
  }
}

TEST(HandSolverProperty, OneSwapChangesDeficiencyByAtMostOne) {
  Rng rng(23);
  for (int i = 0; i < scaled(1500); ++i) {
    TileCounts h;
    if (!perturbed_hand(rng, static_cast<int>(rng.below(8)), false, h)) continue;
    std::vector<Tile> tiles = tiles_of(h);
    Tile out = tiles[rng.below(static_cast<std::uint32_t>(tiles.size()))];
    Tile in = static_cast<Tile>(rng.below(kNumTileTypes));
    if (in == out || h[in] >= 2) continue;
    TileCounts h2 = h;
    --h2[out];
    ++h2[in];
    const int a = deficiency(h, kOkey, klasik());
    const int b = deficiency(h2, kOkey, klasik());
    ASSERT_LE(std::abs(a - b), 1) << "el: " << hand_str(h) << " çıkan "
                                  << tile_name(out) << " giren " << tile_name(in);
  }
}

TEST(ImprovingTilesProperty, MatchesFinishOptionsForOneAwayHands) {
  Rng rng(29);
  int checked = 0;
  for (int i = 0; i < scaled(1500) && checked < scaled(300); ++i) {
    TileCounts h;
    if (!perturbed_hand(rng, 1, false, h)) continue;
    if (deficiency(h, kOkey, klasik()) != 1) continue;
    std::vector<Tile> expected;
    for (int u = 0; u < kNumTileTypes; ++u) {
      if (h[u] >= 2) continue;
      TileCounts h15 = h;
      ++h15[u];
      if (!finish_options(h15, kOkey, klasik()).empty()) expected.push_back(static_cast<Tile>(u));
    }
    ASSERT_EQ(improving_tiles(h, kOkey, klasik()), expected) << "el: " << hand_str(h);
    ++checked;
  }
  EXPECT_GT(checked, 100);
}

// Bağımsız kesin referans (alt küme taraması) ile tüm eksik sayılarında karşılaştırma.
// Uzun koşu: OKEY_SOLVER_SCALE=N ile N katı el; iş parçacıklarına bölünür.
TEST(HandSolverProperty, NoLargerSubsetCompletes) {
  struct Case {
    TileCounts hand;
    Tile okey;
    int profile;
  };
  const RulesProfile profiles[] = {klasik(), no_wrap(), no_pairs(), okey_no_pair()};
  std::vector<Case> cases;
  Rng rng(31);
  const int n = scaled(120);
  while (static_cast<int>(cases.size()) < n) {
    TileCounts h;
    const int swaps = static_cast<int>(rng.below(8));
    if (perturbed_hand(rng, swaps, rng.below(2) == 1, h))
      cases.push_back({h, kOkey, static_cast<int>(rng.below(4))});
  }
  for (std::uint64_t seed = 0; static_cast<int>(cases.size()) < 2 * n; ++seed) {
    Game g(klasik(), seed, 0);
    cases.push_back({g.hand(static_cast<int>(seed % 2)), g.okey(), 0});
  }
  for (const auto& [h, okey] : greedy_midgame_hands(n)) cases.push_back({h, okey, 0});

  std::mutex mu;
  std::vector<std::string> failures;
  std::atomic<std::size_t> next{0};
  std::array<std::atomic<int>, 15> by_d{};
  auto worker = [&] {
    for (std::size_t i = next++; i < cases.size(); i = next++) {
      const Case& c = cases[i];
      const RulesProfile& r = profiles[c.profile];
      const int d = deficiency(c.hand, c.okey, r);
      ++by_d[std::min(d, 14)];
      TileCounts witness{};
      if (!ref_no_better(c.hand, d, c.okey, r, &witness)) {
        std::lock_guard<std::mutex> lock(mu);
        failures.push_back("profil " + std::to_string(c.profile) + ", d=" + std::to_string(d) + ", el: " +
                           hand_str(c.hand) + " | tamamlanan alt küme: " + hand_str(witness));
      }
    }
  };
  const unsigned n_threads = std::max(1u, std::thread::hardware_concurrency());
  std::vector<std::thread> threads;
  for (unsigned i = 0; i < n_threads; ++i) threads.emplace_back(worker);
  for (auto& t : threads) t.join();

  std::string dist;
  for (int d = 0; d < 15; ++d)
    if (by_d[d] > 0) dist += " d" + std::to_string(d) + "=" + std::to_string(by_d[d].load());
  std::printf("  %zu el, dağılım:%s\n", cases.size(), dist.c_str());
  for (std::size_t i = 0; i < std::min<std::size_t>(failures.size(), 5); ++i) ADD_FAILURE() << failures[i];
  EXPECT_TRUE(failures.empty()) << failures.size() << " uyuşmazlık";
}

TEST(ImprovingWeight, EqualsWeightedImprovingTiles) {
  Rng rng(37);
  int checked = 0;
  for (int i = 0; i < scaled(1500); ++i) {
    TileCounts h;
    if (!perturbed_hand(rng, static_cast<int>(rng.below(6)), false, h)) continue;
    TileCounts w{};
    for (int u = 0; u < kNumTileTypes; ++u) w[u] = static_cast<std::uint8_t>(rng.below(3));
    int expected = 0;
    for (Tile u : improving_tiles(h, kOkey, klasik())) expected += w[u];
    int d = -1;
    ASSERT_EQ(improving_weight(h, kOkey, klasik(), w, &d), expected) << "el: " << hand_str(h);
    ASSERT_EQ(d, deficiency(h, kOkey, klasik()));
    ++checked;
  }
  EXPECT_GT(checked, 1000);
}

namespace {

// Süzgeç, eksik sayısı 15'lik elinkine eşit her atış için ilerleten ağırlığı değiştirmemeli.
void expect_superset_exact(const TileCounts& h15, Tile okey, const RulesProfile& rules, const TileCounts& w,
                           int& checked) {
  const TileCounts mask = improving_superset(h15, okey, rules, w);
  for (int u = 0; u < kNumTileTypes; ++u) ASSERT_LE(mask[u], w[u]);
  const int d15 = deficiency(h15, okey, rules);
  for (int x = 0; x < kNumTileTypes; ++x) {
    if (h15[x] == 0) continue;
    TileCounts h14 = h15;
    --h14[x];
    if (deficiency(h14, okey, rules) != d15) continue;
    ASSERT_EQ(improving_weight(h14, okey, rules, mask), improving_weight(h14, okey, rules, w))
        << "el: " << hand_str(h15) << " atılan: " << x;
    ++checked;
  }
}

}  // namespace

TEST(ImprovingSuperset, KeepsWeightOfEveryBestDiscard) {
  Rng rng(41);
  int checked = 0;
  for (int i = 0; i < scaled(300); ++i) {
    TileCounts h;
    if (!perturbed_hand(rng, static_cast<int>(rng.below(7)), true, h)) continue;
    TileCounts w{};
    for (int u = 0; u < kNumTileTypes; ++u) w[u] = static_cast<std::uint8_t>(1 + rng.below(2));
    expect_superset_exact(h, kOkey, (i % 3 == 0) ? no_wrap() : klasik(), w, checked);
    if (HasFatalFailure()) return;
  }
  for (const auto& [h, okey] : greedy_midgame_hands(scaled(300))) {
    TileCounts w{};
    for (auto& c : w) c = 1;
    expect_superset_exact(h, okey, klasik(), w, checked);
    if (HasFatalFailure()) return;
  }
  EXPECT_GT(checked, 1000);
}
