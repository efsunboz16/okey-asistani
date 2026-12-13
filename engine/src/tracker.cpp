#include "okey/tracker.hpp"

#include <algorithm>

namespace okey {

Tracker::Tracker(int seat, int initial_pile) : seat_(seat), pile_(initial_pile) {}

Tracker Tracker::from_events(int seat, int initial_pile, const std::vector<Event>& events) {
  Tracker tr(seat, initial_pile);
  for (const Event& e : events) tr.apply(e);
  return tr;
}

Tracker Tracker::from_observation(const Observation& obs) {
  return from_events(obs.seat, initial_pile_count(*obs.rules), obs.events);
}

void Tracker::apply(const Event& e) {
  const bool mine = e.seat == seat_;
  switch (e.type) {
    case EventType::Deal:
      gosterge_ = e.tile;
      see(static_cast<Tile>(e.tile));
      break;
    case EventType::DrawPile:
      --pile_;  // başkasının çektiği taş görünmez; benimki elime gelir
      break;
    case EventType::TakeDiscard: {
      const Tile t = static_cast<Tile>(e.tile);
      auto& pile = table_[left_of(e.seat)];
      if (!pile.empty()) pile.pop_back();
      taken_[e.seat].push_back(t);
      if (mine)
        unsee(t);  // masadan elime geçti
      else
        ++known_[e.seat][t];  // masadan onun eline: görülmüş olmaya devam ediyor
      break;
    }
    case EventType::Discard:
    case EventType::Win: {
      const Tile t = static_cast<Tile>(e.tile);
      table_[e.seat].push_back(t);
      if (!mine && known_[e.seat][t] > 0)
        --known_[e.seat][t];  // bilinen taş elden masaya geçti
      else
        see(t);
      break;
    }
    case EventType::ShowGosterge: {
      // Gösteren, göstergenin ikinci kopyasını elinde tutuyor.
      const Tile t = static_cast<Tile>(e.tile);
      if (!mine && known_[e.seat][t] == 0) {
        ++known_[e.seat][t];
        see(t);
      }
      break;
    }
    case EventType::PileEmpty:
    case EventType::Aborted:
      break;
  }
}

TileCounts Tracker::unseen(const TileCounts& my_hand) const {
  TileCounts out{};
  for (int t = 0; t < kNumTileTypes; ++t) out[t] = static_cast<std::uint8_t>(std::max(0, 2 - my_hand[t] - seen_[t]));
  return out;
}

int initial_pile_count(const RulesProfile& rules) {
  return kTotalTiles - 1 - rules.dagitim.baslayan_tas_sayisi - (kNumSeats - 1) * rules.dagitim.diger_tas_sayisi;
}

}  // namespace okey
