#include <gtest/gtest.h>

#include "okey/rules.hpp"

using namespace okey;

TEST(Rules, KlasikDealAccountsForAllTiles) {
  RulesProfile r = klasik_profile();
  int dealt = r.dagitim.baslayan_tas_sayisi + 3 * r.dagitim.diger_tas_sayisi;
  int gosterge = 1;
  EXPECT_EQ(106 - dealt - gosterge, 48);  // madde 3.3
}

TEST(Rules, KlasikScoring) {
  RulesProfile r = klasik_profile();
  EXPECT_EQ(r.puanlama.baslangic_puani, 20);
  EXPECT_EQ(r.puanlama.normal_bitis, 2);
  EXPECT_EQ(r.puanlama.okey_atarak_bitis, 4);
  EXPECT_EQ(r.puanlama.cift_bitis, 4);
  EXPECT_EQ(r.puanlama.okey_atarak_cift_bitis, 8);
  EXPECT_EQ(r.puanlama.gosterge_gosterme, 1);
}

TEST(Rules, KlasikGroups) {
  RulesProfile r = klasik_profile();
  EXPECT_TRUE(r.gruplar.seri_12_13_1_gecerli);
  EXPECT_EQ(r.gruplar.per_en_cok, 4);
}
