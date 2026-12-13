#pragma once
// Katman 2: görünmeyen taş takibi (proje planı Faz 3, docs/kararlar/0004-faz3-karar-motoru.md).
//
// Bir koltuğun gördüğü olay akışından (Observation::events ya da ileride kamera)
// masadaki bilgiyi artımlı olarak tutar:
//  - gösterge (masada açık duran 1 kopya),
//  - masadaki atık yığınları (alınan taş yığından düşer),
//  - başka oyuncuların elinde olduğu kesin bilinen taşlar: soldan aldıkları ve
//    göstergeyi gösterirken açtıkları; o tipi sonra atarlarsa bilgi düşer.
//
// Sayımlar fiziksel taş tipi üzerindendir (0..52). Sahte okey kendi tipinde (52)
// sayılır; okeyin değerini taşıması el çözücünün işidir (meld_view).
//
//     görünmeyen[t] = 2 - elimde[t] - görülen[t]
//
// Görünmeyen taşlar rakiplerin elinde (bilinmeyen kısım) ya da destededir.

#include <array>
#include <vector>

#include "okey/game.hpp"

namespace okey {

class Tracker {
 public:
  // seat: takip eden koltuk. initial_pile: dağıtımdan sonra destede kalan taş sayısı.
  Tracker(int seat, int initial_pile);

  // Dağıtım dahil tüm olayları sırayla uygular.
  static Tracker from_events(int seat, int initial_pile, const std::vector<Event>& events);
  // Gözlemden kur (obs.events dolu olmalı: observe(seat, true)).
  static Tracker from_observation(const Observation& obs);

  void apply(const Event& e);

  int seat() const { return seat_; }
  int gosterge() const { return gosterge_; }  // Deal olayından önce -1
  int draw_pile_count() const { return pile_; }

  // Elim dışında görülen taşlar: gösterge + masadaki atıklar + başkalarının elinde bilinenler.
  const TileCounts& seen() const { return seen_; }
  // 2 - elim - görülen (en az 0).
  TileCounts unseen(const TileCounts& my_hand) const;

  const std::vector<Tile>& table_discards(int seat) const { return table_[seat]; }
  // seat'in elinde olduğu kesin bilinen taşlar (kendi koltuğum için hep boş).
  const TileCounts& known_in_hand(int seat) const { return known_[seat]; }
  // seat'in oyun boyunca soldan aldığı taşlar (sırayla).
  const std::vector<Tile>& taken_by(int seat) const { return taken_[seat]; }

 private:
  void see(Tile t) { ++seen_[t]; }
  void unsee(Tile t) {
    if (seen_[t] > 0) --seen_[t];
  }

  int seat_;
  int pile_;
  int gosterge_ = -1;
  TileCounts seen_{};
  std::array<std::vector<Tile>, kNumSeats> table_;
  std::array<TileCounts, kNumSeats> known_{};
  std::array<std::vector<Tile>, kNumSeats> taken_;
};

// Kural profiline göre dağıtımdan sonra destede kalan taş sayısı (gösterge dahil değil).
int initial_pile_count(const RulesProfile& rules);

}  // namespace okey
