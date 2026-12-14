#include "okey/opponent_model.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <stdexcept>
#include <unordered_map>

#include "okey/bots.hpp"
#include "okey/hand_solver.hpp"

namespace okey {

namespace {

struct CountsHash {
  std::size_t operator()(const TileCounts& c) const {
    std::uint64_t h = 1469598103934665603ull;
    for (auto x : c) {
      h ^= x;
      h *= 1099511628211ull;
    }
    return static_cast<std::size_t>(h);
  }
};

// Bir olay içinde aynı ele sahip parçacıklar (yeniden örneklemeden sonra çok olur) için
// politika olabilirliği bir kez hesaplanır.
using LikelihoodCache = std::unordered_map<TileCounts, double, CountsHash>;

template <class F>
double cached(LikelihoodCache& cache, const TileCounts& hand, F&& f) {
  auto it = cache.find(hand);
  if (it != cache.end()) return it->second;
  const double v = f();
  cache.emplace(hand, v);
  return v;
}

}  // namespace

OpponentModel::OpponentModel(const RulesProfile& rules, int seat, int starting_seat,
                             const TileCounts& my_initial_hand, OpponentModelParams params)
    : rules_(rules),
      seat_(seat),
      starting_seat_(starting_seat),
      my_hand_(my_initial_hand),
      params_(params),
      tracker_(seat, initial_pile_count(rules)),
      rng_(params.seed) {
  if (params_.particles < 1) throw std::invalid_argument("rakip modeli: en az bir parçacık gerekir");
  for (int s = 0; s < kNumSeats; ++s)
    hand_sizes_[s] = s == starting_seat ? rules.dagitim.baslayan_tas_sayisi : rules.dagitim.diger_tas_sayisi;
  if (tile_count(my_hand_) != hand_sizes_[seat]) throw std::invalid_argument("rakip modeli: elimin taş sayısı tutmuyor");
}

OpponentModel OpponentModel::from_observation(const Observation& obs, OpponentModelParams params) {
  TileCounts initial = obs.hand;
  for (const Event& e : obs.events) {
    if (e.seat != obs.seat || e.tile < 0) continue;
    switch (e.type) {
      case EventType::DrawPile:
      case EventType::TakeDiscard:
        --initial[e.tile];
        break;
      case EventType::Discard:
      case EventType::Win:
        ++initial[e.tile];
        break;
      default:
        break;
    }
  }
  OpponentModel m(*obs.rules, obs.seat, obs.starting_seat, initial, params);
  for (const Event& e : obs.events) m.apply(e);
  return m;
}

void OpponentModel::deal(Tile gosterge) {
  okey_ = okey_from_gosterge(gosterge);
  const TileCounts unseen = tracker_.unseen(my_hand_);
  std::vector<Tile> pool;
  for (int t = 0; t < kNumTileTypes; ++t)
    for (int k = 0; k < unseen[t]; ++k) pool.push_back(static_cast<Tile>(t));
  int need = tracker_.draw_pile_count();
  for (int s = 0; s < kNumSeats; ++s)
    if (s != seat_) need += hand_sizes_[s];
  if (need != static_cast<int>(pool.size())) throw std::logic_error("rakip modeli: görünmeyen taş sayısı tutmuyor");

  particles_.assign(static_cast<std::size_t>(params_.particles), Particle{});
  const double w = 1.0 / params_.particles;
  for (auto& p : particles_) {
    rng_.shuffle(pool);
    std::size_t i = 0;
    for (int s = 0; s < kNumSeats; ++s) {
      if (s == seat_) continue;
      for (int k = 0; k < hand_sizes_[s]; ++k) ++p.hands[s][pool[i++]];
    }
    for (; i < pool.size(); ++i) ++p.pile[pool[i]];
    p.weight = w;
  }
  dealt_ = true;
}

int OpponentModel::hidden(const Particle& p, int loc, int t) const {
  if (loc == kPile) return p.pile[t];
  return p.hands[loc][t] - tracker_.known_in_hand(loc)[t];
}

void OpponentModel::ensure(Particle& p, int loc, Tile tile) {
  if (hidden(p, loc, tile) > 0) return;
  // Kaynak: taşın gizli kopyasını tutan başka bir yer (rakip eli ya da deste).
  std::array<int, kNumSeats + 1> src_w{};  // [0..3] koltuk, [4] deste
  int total = 0;
  for (int s = 0; s < kNumSeats; ++s) {
    if (s == seat_ || s == loc) continue;
    src_w[s] = std::max(0, hidden(p, s, tile));
    total += src_w[s];
  }
  if (loc != kPile) {
    src_w[kNumSeats] = p.pile[tile];
    total += src_w[kNumSeats];
  }
  if (total == 0) throw std::logic_error("rakip modeli: gözlenen taş hiçbir gizli yerde yok");
  int r = static_cast<int>(rng_.below(static_cast<std::uint32_t>(total)));
  int src = 0;
  while (r >= src_w[src]) r -= src_w[src++];
  TileCounts& from = src == kNumSeats ? p.pile : p.hands[src];
  TileCounts& to = loc == kPile ? p.pile : p.hands[loc];

  // Hedefteki rastgele bir gizli taş karşılığında takas.
  int hidden_total = 0;
  for (int t = 0; t < kNumTileTypes; ++t) hidden_total += hidden(p, loc, t);
  if (hidden_total == 0) throw std::logic_error("rakip modeli: hedefte takas edilecek gizli taş yok");
  int q = static_cast<int>(rng_.below(static_cast<std::uint32_t>(hidden_total)));
  int u = 0;
  while (q >= hidden(p, loc, u)) q -= hidden(p, loc, u++);
  --from[tile];
  ++to[tile];
  --to[u];
  ++from[u];
  ++repairs_;
}

void OpponentModel::condition(int loc, Tile tile) {
  for (auto& p : particles_) ensure(p, loc, tile);
}

double OpponentModel::discard_likelihood(const TileCounts& hand15, Tile tile, bool forbid_taken, int taken) const {
  double scores[kNumTileTypes];
  int n = 0;
  double min_score = 1e300;
  int tile_index = -1;
  for (int u = 0; u < kNumTileTypes; ++u) {
    if (hand15[u] == 0) continue;
    if (forbid_taken && u == taken && hand15[u] == 1) continue;
    const double s = tile_affinity(hand15, static_cast<Tile>(u), okey_, rules_);
    if (u == tile) tile_index = n;
    scores[n++] = s;
    min_score = std::min(min_score, s);
  }
  if (tile_index < 0) return 0.0;
  double z = 0.0;
  for (int i = 0; i < n; ++i) z += std::exp(-(scores[i] - min_score) / params_.discard_temperature);
  const double soft = std::exp(-(scores[tile_index] - min_score) / params_.discard_temperature) / z;
  return params_.discard_noise / n + (1.0 - params_.discard_noise) * soft;
}

double OpponentModel::like(double x) const {
  return params_.likelihood_power == 1.0 ? x : std::pow(x, params_.likelihood_power);
}

void OpponentModel::apply(const Event& e) {
  const bool mine = e.seat == seat_;
  switch (e.type) {
    case EventType::Deal:
      tracker_.apply(e);
      deal(static_cast<Tile>(e.tile));
      return;
    case EventType::DrawPile: {
      if (!dealt_) throw std::logic_error("rakip modeli: dağıtımdan önce olay");
      const int s = e.seat;
      if (mine) {
        const Tile t = static_cast<Tile>(e.tile);
        condition(kPile, t);
        for (auto& p : particles_) --p.pile[t];
        ++my_hand_[t];
      } else {
        // Alabileceği taşı almadı: alma kuralı "al" diyorsa bu bir sapmadır.
        const int left = left_of(s);
        const auto& table = tracker_.table_discards(left);
        const bool could_take = params_.use_behavior && rules_.hamle.soldaki_tas_alinabilir &&
                                last_discard_seat_ == left && !table.empty();
        const int pile_n = tracker_.draw_pile_count();
        LikelihoodCache cache;
        for (auto& p : particles_) {
          if (could_take) {
            p.weight *= cached(cache, p.hands[s], [&] {
              const bool take = greedy_should_take(p.hands[s], table.back(), okey_, rules_, params_.take_threshold);
              return like(take ? params_.take_mistake : 1.0 - params_.take_mistake);
            });
          }
          int r = static_cast<int>(rng_.below(static_cast<std::uint32_t>(pile_n)));
          int u = 0;
          while (r >= p.pile[u]) r -= p.pile[u++];
          --p.pile[u];
          ++p.hands[s][u];
        }
      }
      ++hand_sizes_[s];
      tracker_.apply(e);
      break;
    }
    case EventType::TakeDiscard: {
      const int s = e.seat;
      const Tile t = static_cast<Tile>(e.tile);
      if (mine) {
        ++my_hand_[t];
      } else {
        // Deste bittiyse almak zorunda.
        const bool forced = !params_.use_behavior || tracker_.draw_pile_count() == 0;
        LikelihoodCache cache;
        for (auto& p : particles_) {
          if (!forced) {
            p.weight *= cached(cache, p.hands[s], [&] {
              const bool take = greedy_should_take(p.hands[s], t, okey_, rules_, params_.take_threshold);
              return like(take ? 1.0 - params_.take_mistake : params_.take_mistake);
            });
          }
          ++p.hands[s][t];
        }
      }
      taken_this_turn_[s] = t;
      ++hand_sizes_[s];
      tracker_.apply(e);
      break;
    }
    case EventType::Discard: {
      const int s = e.seat;
      const Tile t = static_cast<Tile>(e.tile);
      if (mine) {
        --my_hand_[t];
      } else {
        const bool known = tracker_.known_in_hand(s)[t] > 0;
        const bool forbid = !rules_.hamle.alinan_tas_ayni_tur_atilabilir;
        const bool could_show = rules_.gosterge.gosterme_gecerli && !gosterge_shown_ && first_turn_[s];
        const Tile g = static_cast<Tile>(tracker_.gosterge());
        if (!known) condition(s, t);
        LikelihoodCache cache;
        for (auto& p : particles_) {
          if (!params_.use_behavior) {
            --p.hands[s][t];
            continue;
          }
          const TileCounts& h = p.hands[s];
          double w = cached(cache, h, [&] {
            double v = discard_likelihood(h, t, forbid, taken_this_turn_[s]);
            if (params_.missed_finish < 1.0 && has_deficiency_below(h, okey_, rules_, 1)) v *= params_.missed_finish;
            return v;
          });
          if (could_show && hidden(p, s, g) > 0) w *= params_.missed_show;
          p.weight *= like(w);
          --p.hands[s][t];
        }
      }
      first_turn_[s] = false;
      taken_this_turn_[s] = -1;
      last_discard_seat_ = s;
      --hand_sizes_[s];
      tracker_.apply(e);
      break;
    }
    case EventType::ShowGosterge: {
      const int s = e.seat;
      const Tile g = static_cast<Tile>(e.tile);
      if (!mine && tracker_.known_in_hand(s)[g] == 0) condition(s, g);
      gosterge_shown_ = true;
      tracker_.apply(e);
      break;
    }
    case EventType::Win:
    case EventType::PileEmpty:
    case EventType::Aborted:
      tracker_.apply(e);
      return;  // oyun bitti
  }
  normalize_and_maybe_resample();
}

void OpponentModel::normalize_and_maybe_resample() {
  double total = 0.0;
  for (const auto& p : particles_) total += p.weight;
  if (!(total > 0.0)) {
    // Bütün parçacıklar sıfır olabilirlikte: modelin dışında bir davranış. Eşit ağırlığa dön.
    for (auto& p : particles_) p.weight = 1.0 / particles_.size();
    return;
  }
  for (auto& p : particles_) p.weight /= total;
  if (effective_sample_size() >= 0.5 * particles_.size()) return;

  // Sistematik yeniden örnekleme.
  const std::size_t n = particles_.size();
  std::vector<Particle> next;
  next.reserve(n);
  const double step = 1.0 / n;
  double u = rng_.uniform() * step;
  double cum = particles_[0].weight;
  std::size_t i = 0;
  for (std::size_t k = 0; k < n; ++k) {
    while (u > cum && i + 1 < n) cum += particles_[++i].weight;
    next.push_back(particles_[i]);
    next.back().weight = step;
    u += step;
  }
  particles_ = std::move(next);
  ++resamples_;
}

double OpponentModel::effective_sample_size() const {
  double sq = 0.0;
  for (const auto& p : particles_) sq += p.weight * p.weight;
  return sq > 0.0 ? 1.0 / sq : 0.0;
}

SeatTileProbs OpponentModel::hold_probabilities() const {
  SeatTileProbs out{};
  for (const auto& p : particles_)
    for (int s = 0; s < kNumSeats; ++s) {
      if (s == seat_) continue;
      for (int t = 0; t < kNumTileTypes; ++t)
        if (p.hands[s][t] > 0) out[s][t] += p.weight;
    }
  if (params_.uniform_mix > 0.0) {
    const SeatTileProbs u = uniform_hold_probabilities(tracker_, my_hand_, hand_sizes_);
    const double m = params_.uniform_mix;
    for (int s = 0; s < kNumSeats; ++s)
      for (int t = 0; t < kNumTileTypes; ++t) out[s][t] = (1.0 - m) * out[s][t] + m * u[s][t];
  }
  return out;
}

SeatTileProbs OpponentModel::expected_counts() const {
  SeatTileProbs out{};
  for (const auto& p : particles_)
    for (int s = 0; s < kNumSeats; ++s) {
      if (s == seat_) continue;
      for (int t = 0; t < kNumTileTypes; ++t) out[s][t] += p.weight * p.hands[s][t];
    }
  return out;
}

double OpponentModel::deficiency_at_most(int s, int k, int max_particles) const {
  if (s == seat_ || s < 0 || s >= kNumSeats) throw std::invalid_argument("rakip modeli: geçersiz koltuk");
  std::vector<std::size_t> idx(particles_.size());
  std::iota(idx.begin(), idx.end(), 0);
  const std::size_t m = std::min(idx.size(), static_cast<std::size_t>(std::max(1, max_particles)));
  std::partial_sort(idx.begin(), idx.begin() + static_cast<std::ptrdiff_t>(m), idx.end(),
                    [&](std::size_t a, std::size_t b) { return particles_[a].weight > particles_[b].weight; });
  double hit = 0.0, total = 0.0;
  for (std::size_t i = 0; i < m; ++i) {
    const Particle& p = particles_[idx[i]];
    total += p.weight;
    if (deficiency(p.hands[s], okey_, rules_) <= k) hit += p.weight;
  }
  return total > 0.0 ? hit / total : 0.0;
}

SeatTileProbs uniform_hold_probabilities(const Tracker& tracker, const TileCounts& my_hand,
                                         const std::array<int, kNumSeats>& hand_sizes) {
  SeatTileProbs out{};
  const TileCounts unseen = tracker.unseen(my_hand);
  std::array<int, kNumSeats> slots{};
  int total = tracker.draw_pile_count();
  for (int s = 0; s < kNumSeats; ++s) {
    if (s == tracker.seat()) continue;
    int known = 0;
    for (auto c : tracker.known_in_hand(s)) known += c;
    slots[s] = hand_sizes[s] - known;
    total += slots[s];
  }
  for (int s = 0; s < kNumSeats; ++s) {
    if (s == tracker.seat()) continue;
    for (int t = 0; t < kNumTileTypes; ++t) {
      if (tracker.known_in_hand(s)[t] > 0) {
        out[s][t] = 1.0;
        continue;
      }
      // Hiçbir gizli kopyanın s'nin yuvalarına düşmemesi (hipergeometrik).
      double none = 1.0;
      for (int i = 0; i < unseen[t]; ++i)
        none *= static_cast<double>(total - slots[s] - i) / static_cast<double>(total - i);
      out[s][t] = 1.0 - none;
    }
  }
  return out;
}

}  // namespace okey
