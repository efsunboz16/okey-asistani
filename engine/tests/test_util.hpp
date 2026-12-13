#pragma once
// Testler için ortak yardımcılar.

#include <vector>

#include "okey/game.hpp"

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

}  // namespace okey::test
