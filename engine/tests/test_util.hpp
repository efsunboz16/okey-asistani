#pragma once
// Testler için ortak yardımcılar.

#include <vector>

#include "okey/game.hpp"
#include "okey/rng.hpp"

namespace okey::test {

constexpr Color S = Color::Sari, M = Color::Mavi, Si = Color::Siyah, K = Color::Kirmizi;
inline Tile T(Color c, int n) { return make_tile(c, n); }

inline const Tile kGosterge = make_tile(Color::Siyah, 9);  // okey = siyah 10
inline const Tile kOkey = okey_from_gosterge(kGosterge);

// Koltuk 0'ın 15 taşı (ve istenirse koltuk 1'in 14 taşı) verilir; kalan taşlar
// diğer ellere ve desteye dağıtılır. pile_top: ilk çekilecek taşlar, sırayla.
inline Game make_game(const std::vector<Tile>& seat0, const std::vector<Tile>& pile_top = {},
                      RulesProfile rules = klasik_profile(), int max_turns = 1000,
                      const std::vector<Tile>& seat1 = {}) {
  TileCounts left{};
  for (auto& c : left) c = 2;
  --left[kGosterge];
  for (Tile t : seat0) --left[t];
  for (Tile t : seat1) --left[t];
  for (Tile t : pile_top) --left[t];
  std::vector<Tile> rest = tiles_of(left);
  std::array<std::vector<Tile>, kNumSeats> hands;
  hands[0] = seat0;
  hands[1] = seat1;
  std::size_t k = 0;
  for (int s = 1; s < kNumSeats; ++s) {
    while (hands[s].size() < 14) hands[s].push_back(rest[k++]);
  }
  std::vector<Tile> pile(rest.begin() + static_cast<long>(k), rest.end());
  for (auto it = pile_top.rbegin(); it != pile_top.rend(); ++it) pile.push_back(*it);
  return Game::from_deal(rules, hands, kGosterge, pile, 0, max_turns);
}

// 14'ü gruplu + K2: K2 atılırsa normal bitiş.
inline std::vector<Tile> winning15() {
  return {T(S, 1),  T(S, 2),  T(S, 3),  T(M, 5),  T(Si, 5), T(K, 5),  T(S, 5), T(K, 7),
          T(K, 8),  T(K, 9),  T(K, 10), T(M, 11), T(M, 12), T(M, 13), T(K, 2)};
}

// --- Rastgele kazanan el üretimi (özellik testleri) ---

// Fiziksel stok: her tipten 2, gösterge tipinden 1 (biri masada).
struct Stock {
  TileCounts left{};
  Stock() {
    for (auto& c : left) c = 2;
    left[kGosterge] = 1;
  }
  // Etkin değer v için fiziksel taş al: okeyin değeri sahte okeyle temsil edilir.
  bool take_value(Tile v, std::vector<Tile>& out) {
    Tile phys = (v == kOkey) ? kFakeOkey : v;
    if (left[phys] == 0) return false;
    --left[phys];
    out.push_back(phys);
    return true;
  }
};

inline bool random_group(Rng& rng, int size, Stock& stock, std::vector<Tile>& out) {
  if (size <= 4 && rng.below(2) == 0) {  // per
    int n = 1 + static_cast<int>(rng.below(13));
    std::vector<int> colors = {0, 1, 2, 3};
    rng.shuffle(colors);
    for (int i = 0; i < size; ++i)
      if (!stock.take_value(make_tile(static_cast<Color>(colors[i]), n), out)) return false;
    return true;
  }
  // seri: başlangıç 1..(14-size+1); 14 = 1 (12-13-1)
  int color = static_cast<int>(rng.below(4));
  int start = 1 + static_cast<int>(rng.below(static_cast<std::uint32_t>(15 - size)));
  if (start == 1 && start + size - 1 == 14) return false;
  for (int p = start; p < start + size; ++p) {
    int n = (p == 14) ? 1 : p;
    if (!stock.take_value(make_tile(static_cast<Color>(color), n), out)) return false;
  }
  return true;
}

// Rastgele bitmiş 14'lük el (0..max_jokers taşı jokerle değiştirilmiş). Stok güncellenir.
// Başarısız denemede false döner; çağıran yeniden dener.
inline bool random_winning14(Rng& rng, int max_jokers, Stock& stock, std::vector<Tile>& tiles) {
  static const std::vector<std::vector<int>> partitions = {
      {3, 3, 4, 4}, {3, 3, 3, 5}, {4, 5, 5}, {3, 11}, {3, 4, 7}, {4, 4, 6}, {3, 3, 8}};
  const auto& part = partitions[rng.below(static_cast<std::uint32_t>(partitions.size()))];
  tiles.clear();
  for (int size : part)
    if (!random_group(rng, size, stock, tiles)) return false;
  int jokers = static_cast<int>(rng.below(static_cast<std::uint32_t>(max_jokers + 1)));
  for (int j = 0; j < jokers && stock.left[kOkey] > 0; ++j) {
    std::size_t idx = rng.below(static_cast<std::uint32_t>(tiles.size()));
    if (tiles[idx] == kOkey) continue;
    ++stock.left[tiles[idx]];
    --stock.left[kOkey];
    tiles[idx] = kOkey;
  }
  return true;
}

// Stokta kalan rastgele bir fiziksel taş (yoksa false).
inline bool random_stock_tile(Rng& rng, const Stock& stock, Tile& out) {
  for (int tries = 0; tries < 200; ++tries) {
    Tile t = static_cast<Tile>(rng.below(kNumTileTypes));
    if (stock.left[t] > 0) {
      out = t;
      return true;
    }
  }
  return false;
}

}  // namespace okey::test
