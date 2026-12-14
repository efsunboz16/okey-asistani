#include "okey/search.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <thread>

#include "okey/hand_solver.hpp"
#include "okey/opponent_net.hpp"
#include "okey/win.hpp"

namespace okey {

// --- World ---

int World::takeable(const RulesProfile& rules) const {
  if (!rules.hamle.soldaki_tas_alinabilir || last_discard < 0 || last_discard_seat != left_of(turn_seat)) return -1;
  return last_discard;
}

void World::apply(const Action& a, const RulesProfile& rules, int* winner, WinType* type) {
  const int s = turn_seat;
  switch (a.type) {
    case ActionType::DrawPile: {
      const Tile t = pile.back();
      pile.pop_back();
      ++hands[s][t];
      taken_this_turn = -1;
      phase = Phase::Discard;
      break;
    }
    case ActionType::TakeDiscard: {
      ++hands[s][last_discard];
      taken_this_turn = last_discard;
      last_discard = -1;
      phase = Phase::Discard;
      break;
    }
    case ActionType::ShowGosterge:
      break;
    case ActionType::Discard: {
      const Tile t = static_cast<Tile>(a.tile);
      --hands[s][t];
      last_discard_seat = s;
      last_discard = t;
      ++turn_index;
      if (pile.empty()) {
        phase = Phase::Finished;
      } else {
        turn_seat = right_of(s);
        phase = Phase::Draw;
        taken_this_turn = -1;
        }
      break;
    }
    case ActionType::Finish: {
      const Tile t = static_cast<Tile>(a.tile);
      const WinType w = win_type(hands[s], t, okey, rules);
      --hands[s][t];
      ++turn_index;
      phase = Phase::Finished;
      if (winner) *winner = s;
      if (type) *type = w;
      break;
    }
  }
}

World world_from_game(const Game& game) {
  World w;
  w.okey = game.okey();
  w.starting_seat = game.starting_seat();
  for (int s = 0; s < kNumSeats; ++s) w.hands[s] = game.hand(s);
  w.turn_seat = game.turn_seat();
  w.phase = game.phase();
  w.turn_index = game.turn_index();
  w.pile = game.pile();
  // Son atış / alma: günlüğün sonundan.
  const auto& log = game.log();
  for (auto it = log.rbegin(); it != log.rend(); ++it) {
    if (it->type == EventType::Discard) {
      w.last_discard_seat = it->seat;
      w.last_discard = it->tile;
      break;
    }
    if (it->type == EventType::TakeDiscard) {
      if (it->seat == w.turn_seat && w.phase == Phase::Discard) w.taken_this_turn = it->tile;
      // Alınan taşın atanı: alanın solu.
      w.last_discard_seat = left_of(it->seat);
      w.last_discard = -1;
      break;
    }
  }
  return w;
}

World observed_world(const Observation& obs) {
  World w;
  w.okey = obs.okey;
  w.starting_seat = obs.starting_seat;
  w.hands[obs.seat] = obs.hand;
  w.turn_seat = obs.turn_seat;
  w.phase = obs.phase;
  w.turn_index = obs.turn_index;
  w.pile.assign(static_cast<std::size_t>(std::max(0, obs.draw_pile_count)), 0);
  w.last_discard_seat = left_of(obs.seat);
  w.last_discard = obs.phase == Phase::Draw ? obs.takeable_discard : -1;
  // Bu turda alınan ve elde tek kopyası olan taş atılamıyorsa yasal atışlarda görünmez.
  if (obs.phase == Phase::Discard && !obs.legal_actions.empty()) {
    for (int t = 0; t < kNumTileTypes; ++t) {
      if (obs.hand[t] != 1) continue;
      bool legal = false;
      for (const auto& a : obs.legal_actions)
        if (a.type == ActionType::Discard && a.tile == t) legal = true;
      if (!legal) w.taken_this_turn = t;
    }
  }
  return w;
}

World sample_world(const Observation& obs, const Tracker& tracker, const SeatTileProbs* hold, Rng& rng) {
  World w = observed_world(obs);
  TileCounts pool = tracker.unseen(obs.hand);
  int pool_size = 0;
  for (auto c : pool) pool_size += c;

  std::array<int, kNumSeats> slots{};
  std::vector<int> order;
  for (int s = 0; s < kNumSeats; ++s) {
    if (s == obs.seat) continue;
    w.hands[s] = tracker.known_in_hand(s);
    int known = 0;
    for (auto c : w.hands[s]) known += c;
    slots[s] = std::max(0, obs.hand_sizes[s] - known);
    order.push_back(s);
  }
  rng.shuffle(order);

  std::array<std::array<double, kNumTileTypes>, kNumSeats> weight{};
  if (hold != nullptr) {
    const SeatTileProbs u = uniform_hold_probabilities(tracker, obs.hand, obs.hand_sizes);
    for (int s : order)
      for (int t = 0; t < kNumTileTypes; ++t) {
        const double p0 = u[s][t];
        double r = (p0 > 0.0 && p0 < 1.0) ? (*hold)[s][t] / p0 : 1.0;
        weight[s][t] = std::clamp(r, 0.05, 20.0);
      }
  } else {
    for (auto& row : weight) row.fill(1.0);
  }

  for (int s : order) {
    for (int k = 0; k < slots[s] && pool_size > 0; ++k) {
      double total = 0.0;
      for (int t = 0; t < kNumTileTypes; ++t) total += pool[t] * weight[s][t];
      double r = rng.uniform() * total;
      int pick = -1;
      for (int t = 0; t < kNumTileTypes; ++t) {
        if (pool[t] == 0) continue;
        pick = t;
        r -= pool[t] * weight[s][t];
        if (r <= 0.0) break;
      }
      --pool[pick];
      --pool_size;
      ++w.hands[s][pick];
    }
  }
  w.pile.clear();
  for (int t = 0; t < kNumTileTypes; ++t)
    for (int k = 0; k < pool[t]; ++k) w.pile.push_back(static_cast<Tile>(t));
  rng.shuffle(w.pile);
  return w;
}

// --- Hızlı politika ---

namespace {

constexpr double kInf = std::numeric_limits<double>::infinity();

bool finish_allowed(const World& w, const RulesProfile& rules) {
  const bool elden = w.turn_index == 0 && w.turn_seat == w.starting_seat;
  return !elden || rules.hamle.elden_bitis_gecerli;
}

bool discard_allowed(const World& w, const RulesProfile& rules, Tile t) {
  const auto& h = w.hands[w.turn_seat];
  if (h[t] == 0) return false;
  if (!rules.hamle.alinan_tas_ayni_tur_atilabilir && w.taken_this_turn == t && h[t] == 1) return false;
  return true;
}

}  // namespace

Action fast_policy(const World& w, const RulesProfile& rules, FastPolicyCache& cache) {
  const int s = w.turn_seat;
  const TileCounts& h = w.hands[s];
  if (w.phase == Phase::Draw) {
    const int t = w.takeable(rules);
    if (t < 0) return Action::draw_pile();
    if (w.pile.empty() || t == w.okey) return Action::take_discard(static_cast<Tile>(t));
    if (cache.d14[s] < 0) cache.d14[s] = deficiency(h, w.okey, rules);
    TileCounts h15 = h;
    ++h15[t];
    if (cache.d14[s] > 0 && has_deficiency_below(h15, w.okey, rules, cache.d14[s]))
      return Action::take_discard(static_cast<Tile>(t));
    return Action::draw_pile();
  }

  const HandSolution sol = solve_hand(h, w.okey, rules);
  if (sol.deficiency == 0 && finish_allowed(w, rules)) {
    int best = -1;
    Action out;
    for (const auto& o : finish_options(h, w.okey, rules)) {
      if (!discard_allowed(w, rules, o.discard)) continue;
      const int p = win_points(o.type, rules);
      if (p > best) {
        best = p;
        out = Action::finish(o.discard);
      }
    }
    if (best >= 0) {
      cache.d14[s] = -1;
      return out;
    }
  }
  // Çözümde artan taşlardan (okey hariç) en yalnızı; yoksa elin herhangi bir taşı.
  auto pick = [&](bool leftovers_only) {
    double best = kInf;
    int best_t = -1;
    auto consider = [&](Tile t) {
      if (t == w.okey || !discard_allowed(w, rules, t)) return;
      const double a = tile_affinity(h, t, w.okey, rules);
      if (a < best || (a == best && t > best_t)) {
        best = a;
        best_t = t;
      }
    };
    if (leftovers_only) {
      for (Tile t : sol.leftovers) consider(t);
    } else {
      for (int t = 0; t < kNumTileTypes; ++t)
        if (h[t] > 0) consider(static_cast<Tile>(t));
    }
    return best_t;
  };
  int t = pick(true);
  if (t >= 0) {
    cache.d14[s] = sol.deficiency;
  } else {
    t = pick(false);
    cache.d14[s] = -1;
    if (t < 0) t = w.okey;  // elde yalnız okey (pratikte olmaz)
  }
  return Action::discard(static_cast<Tile>(t));
}

RolloutResult rollout(World& w, const RulesProfile& rules, int max_turns) {
  RolloutResult r;
  FastPolicyCache cache;
  const int start_turn = w.turn_index;
  while (w.phase != Phase::Finished) {
    if (w.turn_index - start_turn >= max_turns) break;
    if (w.phase == Phase::Draw && w.pile.empty() && w.takeable(rules) < 0) break;  // olmamalı
    const Action a = fast_policy(w, rules, cache);
    w.apply(a, rules, &r.winner, &r.type);
  }
  r.turns = w.turn_index - start_turn;
  return r;
}

double rollout_value(const RolloutResult& r, int seat, const RulesProfile& rules) {
  if (r.winner < 0) return 0.0;
  const double p = win_points(r.type, rules);
  return r.winner == seat ? p : -p;
}

// --- FastBot ---

Action FastBot::act(const Observation& obs, Rng&) {
  for (const auto& a : obs.legal_actions)
    if (a.type == ActionType::ShowGosterge) return a;
  const World w = observed_world(obs);
  FastPolicyCache cache;
  Action a = fast_policy(w, *obs.rules, cache);
  // Yasal değilse (ör. çekilecek taş yok) ilk yasal hamle.
  if (std::find(obs.legal_actions.begin(), obs.legal_actions.end(), a) == obs.legal_actions.end())
    return obs.legal_actions.front();
  return a;
}

// --- Düz Monte Carlo ---

std::vector<CandidateValue> monte_carlo(int seat, const std::vector<Action>& candidates, const Determinizer& determinize,
                                        const RulesProfile& rules, const MonteCarloParams& params) {
  using Clock = std::chrono::steady_clock;
  const int nc = static_cast<int>(candidates.size());
  const int max_w = std::max(1, params.worlds);
  std::vector<double> values(static_cast<std::size_t>(nc) * max_w, 0.0);
  std::vector<char> done(max_w, 0);
  std::atomic<int> next{0};
  const auto t0 = Clock::now();
  auto over_budget = [&] {
    return params.time_budget_ms > 0.0 &&
           std::chrono::duration<double, std::milli>(Clock::now() - t0).count() >= params.time_budget_ms;
  };
  auto worker = [&] {
    for (;;) {
      const int i = next.fetch_add(1);
      if (i >= max_w || (i >= params.min_worlds && over_budget())) break;
      // Dünya i'nin rastgeleliği yalnız (seed, i)'den gelir: sonuç iş parçacığı sayısından bağımsızdır.
      std::uint64_t mix = params.seed ^ (0x9E3779B97F4A7C15ULL * static_cast<std::uint64_t>(i + 1));
      Rng rng(splitmix64(mix));
      const World base = determinize(i, rng);
      for (int c = 0; c < nc; ++c) {
        World w = base;
        RolloutResult r;
        w.apply(candidates[c], rules, &r.winner, &r.type);
        if (w.phase != Phase::Finished) r = rollout(w, rules);
        values[static_cast<std::size_t>(c) * max_w + i] = rollout_value(r, seat, rules);
      }
      done[i] = 1;
    }
  };
  const int nt = std::max(1, std::min(params.threads, max_w));
  if (nt == 1) {
    worker();
  } else {
    std::vector<std::thread> pool;
    for (int k = 0; k < nt; ++k) pool.emplace_back(worker);
    for (auto& t : pool) t.join();
  }

  std::vector<int> idx;
  for (int i = 0; i < max_w; ++i)
    if (done[i]) idx.push_back(i);
  auto v = [&](int c, int i) { return values[static_cast<std::size_t>(c) * max_w + i]; };
  const int n = static_cast<int>(idx.size());
  std::vector<CandidateValue> out(nc);
  int best = 0;
  for (int c = 0; c < nc; ++c) {
    out[c].action = candidates[c];
    out[c].n = n;
    double sum = 0.0;
    for (int i : idx) sum += v(c, i);
    out[c].mean = n ? sum / n : 0.0;
    if (out[c].mean > out[best].mean) best = c;
  }
  for (int c = 0; c < nc; ++c) {
    if (c == best || n < 2) continue;
    double m = 0.0, m2 = 0.0;
    for (int i : idx) {
      const double d = v(c, i) - v(best, i);
      m += d;
      m2 += d * d;
    }
    m /= n;
    const double var = std::max(0.0, m2 / n - m * m) * n / (n - 1);
    out[c].se = std::sqrt(var / n);
  }
  std::stable_sort(out.begin(), out.end(),
                   [](const CandidateValue& a, const CandidateValue& b) { return a.mean > b.mean; });
  return out;
}

// --- Engine v3 ---

namespace {

// Gözlemden karar tohumu: aynı gözlem aynı aramayı verir.
std::uint64_t observation_seed(const Observation& obs, std::uint64_t seed) {
  std::uint64_t h = seed ^ (static_cast<std::uint64_t>(obs.turn_index) << 32) ^
                    (static_cast<std::uint64_t>(obs.seat) << 8) ^ static_cast<std::uint64_t>(obs.phase);
  for (int t = 0; t < kNumTileTypes; ++t) h = h * 1099511628211ULL + obs.hand[t];
  return splitmix64(h);
}

bool contains(const std::vector<Action>& v, const Action& a) { return std::find(v.begin(), v.end(), a) != v.end(); }

}  // namespace

Decision decide_v3(const Observation& obs, const EngineV3Params& params, std::vector<CandidateValue>* values) {
  if (obs.rules == nullptr) throw std::invalid_argument("decide_v3: gözlem kural profili içermeli");
  const RulesProfile& rules = *obs.rules;
  if (values) values->clear();
  Decision base = decide_v2(obs, params.base);
  const Action& a0 = base.action;
  if (a0.type == ActionType::ShowGosterge) return base;

  std::vector<Action> cands;
  if (obs.phase == Phase::Draw) {
    for (const auto& la : obs.legal_actions)
      if (la.type == ActionType::DrawPile || la.type == ActionType::TakeDiscard) cands.push_back(la);
  } else if (a0.type == ActionType::Finish) {
    // Okey eldeyken ve bitiş okey atarak değilse: bitirmek ile en iyi atış (beklemek) karşılaştırılır.
    if (params.search_finish && obs.hand[obs.okey] > 0 &&
        win_type(obs.hand, static_cast<Tile>(a0.tile), obs.okey, rules) != WinType::OkeyAtarak &&
        win_type(obs.hand, static_cast<Tile>(a0.tile), obs.okey, rules) != WinType::OkeyAtarakCift) {
      cands.push_back(a0);
      std::vector<Tile> discardable;
      for (const auto& la : obs.legal_actions)
        if (la.type == ActionType::Discard) discardable.push_back(static_cast<Tile>(la.tile));
      const Tracker tr = Tracker::from_observation(obs);
      const auto evals = evaluate_discards(obs.hand, obs.okey, rules, tr.unseen(obs.hand), tr, params.base.base,
                                           discardable);
      if (!evals.empty()) cands.push_back(Action::discard(evals.front().tile));
    }
  } else {
    for (const auto& e : base.discards) {
      if (static_cast<int>(cands.size()) >= params.candidates) break;
      cands.push_back(Action::discard(e.tile));
    }
  }
  if (cands.size() < 2 || !contains(cands, a0)) return base;

  const OpponentFeatureBuilder fb(obs);
  const Tracker& tracker = fb.tracker();
  SeatTileProbs hold{};
  if (params.use_model)
    for (int s = 0; s < kNumSeats; ++s)
      if (s != obs.seat) hold[s] = predict_opponent(fb, s).hold;
  const SeatTileProbs* hp = params.use_model ? &hold : nullptr;
  Determinizer det = [&](int, Rng& rng) { return sample_world(obs, tracker, hp, rng); };
  MonteCarloParams mc = params.mc;
  mc.seed = observation_seed(obs, params.mc.seed);
  std::vector<CandidateValue> res = monte_carlo(obs.seat, cands, det, rules, mc);

  const CandidateValue* mine = nullptr;
  for (const auto& cv : res)
    if (cv.action == a0) mine = &cv;
  const CandidateValue& best = res.front();
  const bool change = !(best.action == a0) && best.mean - mine->mean > params.z * mine->se;
  if (values) *values = res;

  // Açıklama: arama yapıldıysa değerler beklenen puandır (seçilen ve en iyi 2 alternatif).
  auto explain_ev = [&](Decision& d) {
    d.value_kind = "ev";
    d.alternatives.clear();
    for (const auto& cv : res)
      if (cv.action == d.action) d.value = cv.mean;
    for (const auto& cv : res) {
      if (cv.action == d.action || d.alternatives.size() >= 2) continue;
      Alternative a;
      a.action = cv.action;
      a.value = cv.mean;
      a.delta = d.value - cv.mean;
      a.se = cv.se;
      for (const auto& e : base.discards)
        if (cv.action.type == ActionType::Discard && e.tile == cv.action.tile) {
          a.deficiency = e.deficiency;
          a.ukeire = e.ukeire;
        }
      d.alternatives.push_back(a);
    }
  };
  if (!change) {
    explain_ev(base);
    return base;
  }

  Decision out = base;
  out.action = best.action;
  switch (best.action.type) {
    case ActionType::TakeDiscard:
      out.explanation_key = "arama_al";
      break;
    case ActionType::DrawPile:
      out.explanation_key = "arama_cek";
      break;
    default:
      out.explanation_key = a0.type == ActionType::Finish ? "arama_bekle" : "arama_atis";
      break;
  }
  out.deficiency = -1;
  out.ukeire = -1;
  for (const auto& e : base.discards)
    if (best.action.type == ActionType::Discard && e.tile == best.action.tile) {
      out.deficiency = e.deficiency;
      out.ukeire = e.ukeire;
    }
  explain_ev(out);
  return out;
}

Action EngineBotV3::act(const Observation& obs, Rng&) { return decide_v3(obs, params_).action; }

std::vector<CandidateValue> evaluate_actions(const Game& game, const std::vector<Action>& candidates, EvalMode mode,
                                             const MonteCarloParams& mc) {
  if (game.finished()) throw std::invalid_argument("evaluate_actions: oyun bitmiş");
  const int seat = game.turn_seat();
  for (const auto& a : candidates)
    if (!game.is_legal(seat, a)) throw std::invalid_argument("evaluate_actions: yasal olmayan aday");
  const RulesProfile& rules = game.rules();
  if (mode == EvalMode::Oracle) {
    const World base = world_from_game(game);
    Determinizer det = [&](int, Rng& rng) {
      World w = base;
      rng.shuffle(w.pile);
      return w;
    };
    return monte_carlo(seat, candidates, det, rules, mc);
  }
  const Observation obs = game.observe(seat, true);
  const OpponentFeatureBuilder fb(obs);
  const Tracker& tracker = fb.tracker();
  SeatTileProbs hold{};
  if (mode == EvalMode::Model)
    for (int s = 0; s < kNumSeats; ++s)
      if (s != seat) hold[s] = predict_opponent(fb, s).hold;
  const SeatTileProbs* hp = mode == EvalMode::Model ? &hold : nullptr;
  Determinizer det = [&](int, Rng& rng) { return sample_world(obs, tracker, hp, rng); };
  return monte_carlo(seat, candidates, det, rules, mc);
}

}  // namespace okey
