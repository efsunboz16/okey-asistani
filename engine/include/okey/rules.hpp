#pragma once
// Kural profili. Alanlar rules/<profil>.yaml ile birebir aynıdır
// (docs/kurallar.md madde 12). C++ çekirdek YAML okumaz: profil Python'da
// veya uygulamada okunup bu yapıya doldurulur.

#include <string>

namespace okey {

enum class GostergeZamani { IlkTur };
enum class DesteBitince { Berabere };

struct RulesProfile {
  std::string profil = "klasik";
  int surum = 1;

  struct Dagitim {
    int baslayan_tas_sayisi = 15;
    int diger_tas_sayisi = 14;
  } dagitim;

  struct Gruplar {
    int per_en_az = 3;
    int per_en_cok = 4;
    int seri_en_az = 3;
    bool seri_12_13_1_gecerli = true;
  } gruplar;

  struct Hamle {
    bool soldaki_tas_alinabilir = true;
    bool alinan_tas_ayni_tur_atilabilir = true;
    bool elden_bitis_gecerli = true;
  } hamle;

  struct Cift {
    bool cift_bitis_gecerli = true;
    int cift_sayisi = 7;
    bool okey_cift_tamamlayabilir = true;
  } cift;

  struct Gosterge {
    bool gosterme_gecerli = true;
    GostergeZamani gosterme_zamani = GostergeZamani::IlkTur;
  } gosterge;

  struct Puanlama {
    int baslangic_puani = 20;
    int normal_bitis = 2;
    int okey_atarak_bitis = 4;
    int cift_bitis = 4;
    int okey_atarak_cift_bitis = 8;
    int gosterge_gosterme = 1;
    int oyun_sonu_esigi = 0;
  } puanlama;

  DesteBitince deste_bitince = DesteBitince::Berabere;
};

// rules/klasik.yaml ile aynı değerler.
inline RulesProfile klasik_profile() { return RulesProfile{}; }

}  // namespace okey
