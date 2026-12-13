#pragma once
// Taş kodlama (docs/kurallar.md madde 1.3).
//   Normal taş: id = renk * 13 + (sayı - 1)  -> 0..51
//   Sahte okey: id = 52

#include <cstdint>
#include <string>

namespace okey {

using Tile = std::uint8_t;

enum class Color : std::uint8_t { Sari = 0, Mavi = 1, Siyah = 2, Kirmizi = 3 };

inline constexpr int kNumColors = 4;
inline constexpr int kNumNumbers = 13;
inline constexpr int kNumNormalTypes = kNumColors * kNumNumbers;  // 52
inline constexpr Tile kFakeOkey = 52;
inline constexpr int kNumTileTypes = kNumNormalTypes + 1;  // 53
inline constexpr int kCopiesPerType = 2;
inline constexpr int kTotalTiles = kNumTileTypes * kCopiesPerType;  // 106

constexpr bool is_valid_tile(int id) { return id >= 0 && id < kNumTileTypes; }
constexpr bool is_normal(Tile t) { return t < kNumNormalTypes; }
constexpr bool is_fake_okey(Tile t) { return t == kFakeOkey; }

// number: 1..13
constexpr Tile make_tile(Color c, int number) {
  return static_cast<Tile>(static_cast<int>(c) * kNumNumbers + (number - 1));
}

// Yalnızca normal taşlar için.
constexpr Color color_of(Tile t) { return static_cast<Color>(t / kNumNumbers); }
constexpr int number_of(Tile t) { return t % kNumNumbers + 1; }

// Gösterge normal bir taş olmalıdır (madde 3.2).
constexpr bool is_valid_gosterge(Tile t) { return is_normal(t); }

// Okey = göstergeyle aynı renk, sayısı bir fazla; 13 -> 1 (madde 4.1).
constexpr Tile okey_from_gosterge(Tile gosterge) {
  return static_cast<Tile>((gosterge / kNumNumbers) * kNumNumbers +
                           (number_of(gosterge) % kNumNumbers));
}

// Sahte okeyin temsil ettiği değer okeyin kendisidir (madde 4.3).
constexpr Tile fake_okey_value(Tile okey) { return okey; }

// "sarı 5", "kırmızı 13", "sahte okey"
std::string tile_name(Tile t);

}  // namespace okey
