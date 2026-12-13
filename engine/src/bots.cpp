#include "okey/bots.hpp"

#include "okey/decision.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <sstream>
#include <vector>

namespace okey {

namespace {

constexpr double kJokerAffinity = 1e6;

// Fiziksel taşın gruplamadaki değeri: sahte okey -> okeyin değeri. Okey için -1 (joker).
int effective_value(Tile t, Tile okey) {
  if (t == okey) return -1;
  if (t == kFakeOkey) return okey;
  return t;
}

// 12-13-1 izinliyse 1, 13'ün de komşusudur.
int run_distance(int na, int nb, bool wrap) {
  int d = std::abs(na - nb);
  if (wrap) {
    if (na == 1) d = std::min(d, 14 - nb);
    if (nb == 1) d = std::min(d, 14 - na);
  }
  return d;
}

double pair_affinity(int va, int vb, bool wrap) {
  if (va == vb) return 2.0;  // çift adayı
  const int ca = va / kNumNumbers, cb = vb / kNumNumbers;
  const int na = va % kNumNumbers + 1, nb = vb % kNumNumbers + 1;
  if (ca == cb) {
    int d = run_distance(na, nb, wrap);
    if (d == 1) return 3.0;
    if (d == 2) return 1.0;
    return 0.0;
  }
  return na == nb ? 3.0 : 0.0;  // per adayı
}

std::vector<Action> filter(const std::vector<Action>& acts, ActionType type) {
  std::vector<Action> out;
  for (const auto& a : acts)
    if (a.type == type) out.push_back(a);
  return out;
}

bool has(const std::vector<Action>& acts, const Action& a) {
  for (const auto& x : acts)
    if (x == a) return true;
  return false;
}

// En çok puan getiren bitiş; yoksa type=DrawPile ile işaretli boş eylem.
bool best_finish(const Observation& obs, Action& out) {
  int best = -1;
  for (const auto& a : obs.legal_actions) {
    if (a.type != ActionType::Finish) continue;
    int p = win_points(win_type(obs.hand, static_cast<Tile>(a.tile), obs.okey, *obs.rules), *obs.rules);
    if (p > best) {
      best = p;
      out = a;
    }
  }
  return best >= 0;
}

// Elden atılabilecek taşların skorları (okey hariç).
std::vector<std::pair<Action, double>> scored_discards(const Observation& obs) {
  std::vector<std::pair<Action, double>> out;
  for (const auto& a : obs.legal_actions) {
    if (a.type != ActionType::Discard) continue;
    Tile t = static_cast<Tile>(a.tile);
    if (t == obs.okey) continue;
    out.emplace_back(a, tile_affinity(obs.hand, t, obs.okey, *obs.rules));
  }
  // Elde yalnızca okey kaldıysa (pratikte olmaz) onu atmak zorunda.
  if (out.empty())
    for (const auto& a : obs.legal_actions)
      if (a.type == ActionType::Discard) out.emplace_back(a, kJokerAffinity);
  return out;
}

Action greedy_discard(const Observation& obs) {
  auto scored = scored_discards(obs);
  const std::pair<Action, double>* best = &scored.front();
  for (const auto& s : scored) {
    // Eşitlikte büyük kimlikli taşı at (deterministik).
    if (s.second < best->second || (s.second == best->second && s.first.tile > best->first.tile))
      best = &s;
  }
  return best->first;
}

// Taşı alınca hemen bitirilebiliyor mu?
bool enables_finish(const Observation& obs, Tile t) {
  TileCounts h = obs.hand;
  ++h[t];
  return !finish_options(h, obs.okey, *obs.rules).empty();
}

}  // namespace

double tile_affinity(const TileCounts& hand, Tile tile, Tile okey, const RulesProfile& rules) {
  const int v = effective_value(tile, okey);
  if (v < 0) return kJokerAffinity;
  const bool wrap = rules.gruplar.seri_12_13_1_gecerli;
  double score = 0.0;
  bool skipped_self = false;
  for (int t = 0; t < kNumTileTypes; ++t) {
    for (int k = 0; k < hand[t]; ++k) {
      if (t == tile && !skipped_self) {
        skipped_self = true;  // taşın kendisi
        continue;
      }
      const int u = effective_value(static_cast<Tile>(t), okey);
      if (u < 0) continue;  // joker bağ sayılmaz
      score += pair_affinity(v, u, wrap);
    }
  }
  return score;
}

// --- RandomBot ---

Action RandomBot::act(const Observation& obs, Rng& rng) {
  Action finish;
  if (best_finish(obs, finish)) return finish;
  return obs.legal_actions[rng.below(static_cast<std::uint32_t>(obs.legal_actions.size()))];
}

// --- GreedyBot ---

bool GreedyBot::should_take(const Observation& obs) const {
  if (obs.takeable_discard < 0) return false;
  const Tile t = static_cast<Tile>(obs.takeable_discard);
  if (t == obs.okey) return true;
  if (enables_finish(obs, t)) return true;
  TileCounts h = obs.hand;
  ++h[t];
  const double take_score = tile_affinity(h, t, obs.okey, *obs.rules);
  if (take_score < take_threshold_) return false;
  // Alındıktan sonra hemen atılacak taşı alma: aksi halde taş masada döner durur.
  // greedy_discard ile aynı seçim: en düşük skor, eşitlikte büyük kimlik.
  for (int u = 0; u < kNumTileTypes; ++u) {
    if (h[u] == 0 || u == t || u == obs.okey) continue;
    const double s = tile_affinity(h, static_cast<Tile>(u), obs.okey, *obs.rules);
    if (s < take_score || (s == take_score && u > t)) return true;
  }
  return false;
}

Action GreedyBot::act(const Observation& obs, Rng& /*rng*/) {
  const auto& acts = obs.legal_actions;
  if (has(acts, Action::show_gosterge())) return Action::show_gosterge();
  if (obs.phase == Phase::Draw) {
    const bool can_draw = has(acts, Action::draw_pile());
    if (!can_draw || should_take(obs)) return Action::take_discard(static_cast<Tile>(obs.takeable_discard));
    return Action::draw_pile();
  }
  Action finish;
  if (best_finish(obs, finish)) return finish;
  return greedy_discard(obs);
}

// --- HumanLikeBot ---

Action HumanLikeBot::act(const Observation& obs, Rng& rng) {
  const auto& acts = obs.legal_actions;
  if (has(acts, Action::show_gosterge()) && rng.uniform() < 0.9) return Action::show_gosterge();
  if (obs.phase == Phase::Draw) {
    const bool can_draw = has(acts, Action::draw_pile());
    if (!can_draw || obs.takeable_discard < 0) {
      return can_draw ? Action::draw_pile() : Action::take_discard(static_cast<Tile>(obs.takeable_discard));
    }
    bool take = should_take(obs);
    if (rng.uniform() < mistake_rate_) take = !take;
    return take ? Action::take_discard(static_cast<Tile>(obs.takeable_discard)) : Action::draw_pile();
  }
  Action finish;
  if (best_finish(obs, finish)) return finish;

  // softmax(-skor / sıcaklık) ile örnekle.
  auto scored = scored_discards(obs);
  double min_score = std::numeric_limits<double>::infinity();
  for (const auto& s : scored) min_score = std::min(min_score, s.second);
  std::vector<double> w(scored.size());
  double total = 0.0;
  for (std::size_t i = 0; i < scored.size(); ++i) {
    w[i] = std::exp(-(scored[i].second - min_score) / temperature_);
    total += w[i];
  }
  double r = rng.uniform() * total;
  for (std::size_t i = 0; i < scored.size(); ++i) {
    r -= w[i];
    if (r <= 0.0) return scored[i].first;
  }
  return scored.back().first;
}

// --- Fabrika ---

std::unique_ptr<Bot> make_bot(const std::string& spec) {
  std::vector<std::string> parts;
  std::stringstream ss(spec);
  std::string item;
  while (std::getline(ss, item, ':')) parts.push_back(item);
  if (parts.empty()) throw std::invalid_argument("boş bot tanımı");
  const std::string& kind = parts[0];
  try {
    if (kind == "random" && parts.size() == 1) return std::make_unique<RandomBot>();
    if (kind == "greedy" && parts.size() <= 2)
      return std::make_unique<GreedyBot>(parts.size() == 2 ? std::stod(parts[1]) : 5.0);
    if (kind == "humanlike" && parts.size() <= 3) {
      double temp = parts.size() >= 2 ? std::stod(parts[1]) : 1.5;
      double mistake = parts.size() == 3 ? std::stod(parts[2]) : 0.1;
      return std::make_unique<HumanLikeBot>(temp, mistake);
    }
    if (kind == "enginev1" && (parts.size() == 1 || parts.size() == 5)) {
      EngineParams p;
      if (parts.size() == 5) {
        p.w_deficiency = std::stod(parts[1]);
        p.w_ukeire = std::stod(parts[2]);
        p.w_danger = std::stod(parts[3]);
        p.take_margin = std::stoi(parts[4]);
      }
      return std::make_unique<EngineBotV1>(p);
    }
  } catch (const std::logic_error&) {
    throw std::invalid_argument("geçersiz bot parametresi: " + spec);
  }
  throw std::invalid_argument("bilinmeyen bot: " + spec);
}

// --- Oyun oynatma ---

GameResult play_game(const RulesProfile& rules, std::uint64_t deal_seed, int starting_seat,
                     const std::array<Bot*, kNumSeats>& bots, std::uint64_t bot_seed,
                     bool check_invariants, int max_turns) {
  Game game(rules, deal_seed, starting_seat, max_turns);
  std::uint64_t mix = bot_seed;
  std::array<Rng, kNumSeats> rngs = {Rng(splitmix64(mix)), Rng(splitmix64(mix)), Rng(splitmix64(mix)),
                                     Rng(splitmix64(mix))};
  while (!game.finished()) {
    const int seat = game.turn_seat();
    Action a = bots[seat]->act(game.observe(seat, bots[seat]->needs_events()), rngs[seat]);
    game.apply(seat, a);
    if (check_invariants && !game.check_invariants())
      throw std::runtime_error("taş korunumu ihlali, deal_seed=" + std::to_string(deal_seed));
  }
  return game.result();
}

}  // namespace okey
