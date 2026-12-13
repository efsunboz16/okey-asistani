#pragma once
// El gösterimi: taş tipi başına sayaç (docs/kurallar.md madde 1.3).

#include <array>
#include <cstdint>
#include <initializer_list>
#include <vector>

#include "okey/tile.hpp"

namespace okey {

// counts[t]: elde t tipinden kaç taş var (0..2). İndeks 52 = sahte okey.
using TileCounts = std::array<std::uint8_t, kNumTileTypes>;

TileCounts counts_of(std::initializer_list<Tile> tiles);
TileCounts counts_of(const std::vector<Tile>& tiles);
std::vector<Tile> tiles_of(const TileCounts& counts);
int tile_count(const TileCounts& counts);

// Gruplama için "etkin" görünüm (madde 4.2–4.3):
//  - okey taşları joker sayılır,
//  - sahte okeyler okeyin değerinde normal taş sayılır.
struct MeldView {
  std::array<std::uint8_t, kNumNormalTypes> counts{};
  int jokers = 0;
};

MeldView meld_view(const TileCounts& counts, Tile okey);

}  // namespace okey
