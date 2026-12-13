#include <pybind11/pybind11.h>
#include <pybind11/stl.h>

#include "okey/rules.hpp"
#include "okey/tile.hpp"
#include "okey/version.hpp"

namespace py = pybind11;

namespace {

// RulesProfile'ı rules/<profil>.yaml ile aynı iç içe sözlük yapısına çevirir.
py::dict rules_to_dict(const okey::RulesProfile& r) {
  py::dict d;
  d["profil"] = r.profil;
  d["surum"] = r.surum;

  py::dict dagitim;
  dagitim["baslayan_tas_sayisi"] = r.dagitim.baslayan_tas_sayisi;
  dagitim["diger_tas_sayisi"] = r.dagitim.diger_tas_sayisi;
  d["dagitim"] = dagitim;

  py::dict gruplar;
  gruplar["per_en_az"] = r.gruplar.per_en_az;
  gruplar["per_en_cok"] = r.gruplar.per_en_cok;
  gruplar["seri_en_az"] = r.gruplar.seri_en_az;
  gruplar["seri_12_13_1_gecerli"] = r.gruplar.seri_12_13_1_gecerli;
  d["gruplar"] = gruplar;

  py::dict hamle;
  hamle["soldaki_tas_alinabilir"] = r.hamle.soldaki_tas_alinabilir;
  hamle["alinan_tas_ayni_tur_atilabilir"] = r.hamle.alinan_tas_ayni_tur_atilabilir;
  hamle["elden_bitis_gecerli"] = r.hamle.elden_bitis_gecerli;
  d["hamle"] = hamle;

  py::dict cift;
  cift["cift_bitis_gecerli"] = r.cift.cift_bitis_gecerli;
  cift["cift_sayisi"] = r.cift.cift_sayisi;
  cift["okey_cift_tamamlayabilir"] = r.cift.okey_cift_tamamlayabilir;
  d["cift"] = cift;

  py::dict gosterge;
  gosterge["gosterme_gecerli"] = r.gosterge.gosterme_gecerli;
  gosterge["gosterme_zamani"] = "ilk_tur";
  d["gosterge"] = gosterge;

  py::dict puanlama;
  puanlama["baslangic_puani"] = r.puanlama.baslangic_puani;
  puanlama["normal_bitis"] = r.puanlama.normal_bitis;
  puanlama["okey_atarak_bitis"] = r.puanlama.okey_atarak_bitis;
  puanlama["cift_bitis"] = r.puanlama.cift_bitis;
  puanlama["okey_atarak_cift_bitis"] = r.puanlama.okey_atarak_cift_bitis;
  puanlama["gosterge_gosterme"] = r.puanlama.gosterge_gosterme;
  puanlama["oyun_sonu_esigi"] = r.puanlama.oyun_sonu_esigi;
  d["puanlama"] = puanlama;

  d["deste_bitince"] = "berabere";
  return d;
}

}  // namespace

PYBIND11_MODULE(okey_engine, m) {
  m.doc() = "Okey Asistanı C++ karar motoru";

  m.def("engine_version", &okey::engine_version);
  m.def("hello", &okey::hello, py::arg("who"));

  m.attr("FAKE_OKEY") = static_cast<int>(okey::kFakeOkey);
  m.attr("NUM_TILE_TYPES") = okey::kNumTileTypes;
  m.attr("TOTAL_TILES") = okey::kTotalTiles;

  m.def(
      "make_tile",
      [](int color, int number) {
        if (color < 0 || color >= okey::kNumColors || number < 1 || number > okey::kNumNumbers)
          throw py::value_error("renk 0..3, sayı 1..13 olmalı");
        return static_cast<int>(okey::make_tile(static_cast<okey::Color>(color), number));
      },
      py::arg("color"), py::arg("number"));

  m.def(
      "okey_from_gosterge",
      [](int gosterge) {
        if (!okey::is_valid_tile(gosterge) ||
            !okey::is_valid_gosterge(static_cast<okey::Tile>(gosterge)))
          throw py::value_error("gösterge normal bir taş (0..51) olmalı");
        return static_cast<int>(okey::okey_from_gosterge(static_cast<okey::Tile>(gosterge)));
      },
      py::arg("gosterge"));

  m.def(
      "tile_name",
      [](int t) {
        if (!okey::is_valid_tile(t)) throw py::value_error("taş 0..52 olmalı");
        return okey::tile_name(static_cast<okey::Tile>(t));
      },
      py::arg("tile"));

  m.def("klasik_profile", [] { return rules_to_dict(okey::klasik_profile()); });
}
