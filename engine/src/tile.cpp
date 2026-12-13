#include "okey/tile.hpp"

namespace okey {

namespace {
constexpr const char* kColorNames[kNumColors] = {"sarı", "mavi", "siyah", "kırmızı"};
}

std::string tile_name(Tile t) {
  if (is_fake_okey(t)) return "sahte okey";
  if (!is_valid_tile(t)) return "geçersiz";
  return std::string(kColorNames[static_cast<int>(color_of(t))]) + " " +
         std::to_string(number_of(t));
}

}  // namespace okey
