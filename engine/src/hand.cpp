#include "okey/hand.hpp"

namespace okey {

TileCounts counts_of(std::initializer_list<Tile> tiles) {
  TileCounts c{};
  for (Tile t : tiles) ++c[t];
  return c;
}

TileCounts counts_of(const std::vector<Tile>& tiles) {
  TileCounts c{};
  for (Tile t : tiles) ++c[t];
  return c;
}

std::vector<Tile> tiles_of(const TileCounts& counts) {
  std::vector<Tile> out;
  for (int t = 0; t < kNumTileTypes; ++t)
    for (int k = 0; k < counts[t]; ++k) out.push_back(static_cast<Tile>(t));
  return out;
}

int tile_count(const TileCounts& counts) {
  int n = 0;
  for (auto c : counts) n += c;
  return n;
}

MeldView meld_view(const TileCounts& counts, Tile okey) {
  MeldView v;
  for (int t = 0; t < kNumNormalTypes; ++t) v.counts[t] = counts[t];
  v.jokers = counts[okey];
  v.counts[okey] = counts[kFakeOkey];
  return v;
}

}  // namespace okey
