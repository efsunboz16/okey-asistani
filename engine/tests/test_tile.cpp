#include <gtest/gtest.h>

#include "okey/tile.hpp"
#include "okey/version.hpp"

using namespace okey;

TEST(Tile, EncodingMatchesSpec) {
  EXPECT_EQ(make_tile(Color::Sari, 1), 0);
  EXPECT_EQ(make_tile(Color::Sari, 13), 12);
  EXPECT_EQ(make_tile(Color::Mavi, 1), 13);
  EXPECT_EQ(make_tile(Color::Kirmizi, 13), 51);
  EXPECT_EQ(kFakeOkey, 52);
  EXPECT_EQ(kTotalTiles, 106);
}

TEST(Tile, RoundTripAllNormalTiles) {
  for (int c = 0; c < kNumColors; ++c) {
    for (int n = 1; n <= kNumNumbers; ++n) {
      Tile t = make_tile(static_cast<Color>(c), n);
      EXPECT_TRUE(is_normal(t));
      EXPECT_EQ(static_cast<int>(color_of(t)), c);
      EXPECT_EQ(number_of(t), n);
    }
  }
  EXPECT_FALSE(is_normal(kFakeOkey));
  EXPECT_TRUE(is_fake_okey(kFakeOkey));
}

TEST(Okey, IsNextNumberSameColor) {
  EXPECT_EQ(okey_from_gosterge(make_tile(Color::Kirmizi, 5)), make_tile(Color::Kirmizi, 6));
  EXPECT_EQ(okey_from_gosterge(make_tile(Color::Mavi, 12)), make_tile(Color::Mavi, 13));
}

TEST(Okey, ThirteenWrapsToOne) {
  for (int c = 0; c < kNumColors; ++c) {
    Color col = static_cast<Color>(c);
    EXPECT_EQ(okey_from_gosterge(make_tile(col, 13)), make_tile(col, 1));
  }
}

TEST(Okey, FakeOkeyRepresentsOkeyValue) {
  Tile okey = okey_from_gosterge(make_tile(Color::Kirmizi, 5));
  EXPECT_EQ(fake_okey_value(okey), make_tile(Color::Kirmizi, 6));
}

TEST(Okey, GostergeCannotBeFakeOkey) {
  EXPECT_FALSE(is_valid_gosterge(kFakeOkey));
  EXPECT_TRUE(is_valid_gosterge(make_tile(Color::Siyah, 7)));
}

TEST(Tile, Names) {
  EXPECT_EQ(tile_name(make_tile(Color::Sari, 5)), "sarı 5");
  EXPECT_EQ(tile_name(make_tile(Color::Kirmizi, 13)), "kırmızı 13");
  EXPECT_EQ(tile_name(kFakeOkey), "sahte okey");
}

TEST(Version, HelloMentionsVersion) {
  EXPECT_EQ(hello("dünya"), std::string("Merhaba dünya, ben Okey motoru v") + engine_version());
}
