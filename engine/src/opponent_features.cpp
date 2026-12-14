#include "okey/opponent_features.hpp"

#include <algorithm>
#include <memory>
#include <stdexcept>

#include "okey/bots.hpp"
#include "okey/hand_solver.hpp"

namespace okey {

namespace {

std::uint8_t cap8(int v) { return static_cast<std::uint8_t>(std::clamp(v, 0, 255)); }

}  // namespace

OpponentFeatureBuilder::OpponentFeatureBuilder(const Observation& obs)
    : obs_(obs), tracker_(Tracker::from_observation(obs)) {
  unseen_ = tracker_.unseen(obs.hand);
  int last_discard_seat = -1, last_discard_tile = 0;
  for (const Event& e : obs.events) {
    if (e.seat < 0 || e.seat >= kNumSeats) continue;
    SeatStats& st = stats_[e.seat];
    switch (e.type) {
      case EventType::Discard: {
        const Tile t = static_cast<Tile>(e.tile);
        ++st.discards[t];
        if (st.n_discards < 3) ++st.first[t];
        ++st.n_discards;
        last_discard_seat = e.seat;
        last_discard_tile = t;
        break;
      }
      case EventType::TakeDiscard:
        ++st.takes[e.tile];
        ++st.n_takes;
        break;
      case EventType::DrawPile:
        ++st.n_draws;
        // Solundakinin hemen önce attığı taşı alabilirdi ama desteden çekti.
        if (obs.rules->hamle.soldaki_tas_alinabilir && last_discard_seat == left_of(e.seat))
          ++st.passed[last_discard_tile];
        break;
      case EventType::ShowGosterge:
        st.showed_gosterge = true;
        break;
      default:
        break;
    }
  }
  // Son 3 atış: son = 3, önceki 2, ondan önceki 1.
  for (int s = 0; s < kNumSeats; ++s) {
    int k = 0;
    for (auto it = obs.events.rbegin(); it != obs.events.rend() && k < 3; ++it) {
      if (it->seat != s || it->type != EventType::Discard) continue;
      auto& r = stats_[s].recent[it->tile];
      r = static_cast<std::uint8_t>(std::max<int>(r, 3 - k));
      ++k;
    }
  }
}

bool OpponentFeatureBuilder::uncertain(int opp, int tile) const {
  return tracker_.known_in_hand(opp)[tile] == 0 && unseen_[tile] > 0;
}

OpponentFeatures OpponentFeatureBuilder::features(int opp) const {
  if (opp == obs_.seat || opp < 0 || opp >= kNumSeats) throw std::invalid_argument("özellik: geçersiz rakip");
  OpponentFeatures f{};
  const SeatStats& st = stats_[opp];
  const TileCounts& known = tracker_.known_in_hand(opp);
  auto block = [&](int b, const TileCounts& c) {
    std::copy(c.begin(), c.end(), f.begin() + b * kNumTileTypes);
  };
  block(0, unseen_);
  block(1, obs_.hand);
  block(2, known);
  block(3, st.discards);
  block(4, st.recent);
  block(5, st.first);
  block(6, st.takes);
  block(7, st.passed);
  f[8 * kNumTileTypes + obs_.okey] = 1;

  int n_known = 0;
  for (auto c : known) n_known += c;
  std::uint8_t* sc = f.data() + kOpponentBlockCount * kNumTileTypes;
  const int rel = (opp - obs_.seat + kNumSeats) % kNumSeats;  // 1 sağ, 2 karşı, 3 sol
  sc[rel - 1] = 1;
  sc[3] = cap8(obs_.turn_index);
  sc[4] = cap8(obs_.hand_sizes[opp]);
  sc[5] = cap8(obs_.draw_pile_count);
  sc[6] = cap8(st.n_discards);
  sc[7] = cap8(st.n_takes);
  sc[8] = cap8(st.n_draws);
  sc[9] = st.showed_gosterge ? 1 : 0;
  sc[10] = obs_.starting_seat == opp ? 1 : 0;
  sc[11] = obs_.turn_seat == opp ? 1 : 0;
  sc[12] = cap8(n_known);
  return f;
}

std::vector<std::uint8_t> generate_opponent_dataset(const RulesProfile& rules, const OpponentDatasetOptions& options) {
  if (options.bot_pool.empty()) throw std::invalid_argument("veri üretimi: bot havuzu boş");
  std::vector<std::unique_ptr<Bot>> pool;
  for (const auto& spec : options.bot_pool) pool.push_back(make_bot(spec));
  std::vector<std::uint8_t> out;
  std::uint64_t mix = options.seed;
  Rng rng(splitmix64(mix));
  // Bir oyunda yaklaşık 80 karar anı var (40 tur × çekme + atış).
  const double p_record = std::clamp(options.points_per_game / 80.0, 0.0, 1.0);
  for (int game = 0; game < options.games; ++game) {
    Game g(rules, splitmix64(mix), static_cast<int>(rng.below(kNumSeats)));
    std::array<Bot*, kNumSeats> bots{};
    std::array<Rng, kNumSeats> rngs = {Rng(splitmix64(mix)), Rng(splitmix64(mix)), Rng(splitmix64(mix)),
                                       Rng(splitmix64(mix))};
    for (auto& b : bots) b = pool[rng.below(static_cast<std::uint32_t>(pool.size()))].get();
    while (!g.finished()) {
      if (rng.uniform() < p_record) {
        const int me = static_cast<int>(rng.below(kNumSeats));
        const Observation obs = g.observe(me, true);
        const OpponentFeatureBuilder fb(obs);
        for (int opp = 0; opp < kNumSeats; ++opp) {
          if (opp == me) continue;
          const OpponentFeatures f = fb.features(opp);
          out.insert(out.end(), f.begin(), f.end());
          const TileCounts& h = g.hand(opp);
          for (int t = 0; t < kNumTileTypes; ++t) out.push_back(h[t] > 0 ? 1 : 0);
          for (int t = 0; t < kNumTileTypes; ++t) out.push_back(fb.uncertain(opp, t) ? 1 : 0);
          const int d = deficiency(h, g.okey(), rules);
          out.push_back(static_cast<std::uint8_t>(std::min(6, d)));
          int size = 0;
          for (auto c : h) size += c;
          for (int t = 0; t < kNumTileTypes; ++t) {
            if (size != 14) {
              out.push_back(kOpponentWaitUndefined);
              continue;
            }
            if (d >= 2) {
              out.push_back(0);
              continue;
            }
            TileCounts h15 = h;
            ++h15[t];
            out.push_back(has_deficiency_below(h15, g.okey(), rules, 1) ? 1 : 0);
          }
        }
      }
      const int s = g.turn_seat();
      g.apply(s, bots[s]->act(g.observe(s, bots[s]->needs_events()), rngs[s]));
    }
  }
  return out;
}

}  // namespace okey
