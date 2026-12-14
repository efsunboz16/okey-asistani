// Basit mikro kıyaslama: okey_bench [oyun_sayısı]
//   okey_bench N opponent [anahtar=değer ...]  rakip modeli log-loss ve güncelleme süresi
//   okey_bench N oracle MOD [rakip_botu]        kahin üst sınırları (bench_oracle)
//   okey_bench N fast [rakip_botu]              hızlı (rollout) politikanın gücü ve hızı
//   okey_bench N mc MOD K DÜNYA [Z] [rakip]     düz Monte Carlo (bench_mc)
//   okey_bench N mcq MOD K DÜNYA Z [taban]      arama değişikliklerinin kahin değeri (bench_mcq)
// Dış bağımlılık yok; std::chrono ile ölçer.

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "okey/bots.hpp"
#include "okey/decision.hpp"
#include "okey/game.hpp"
#include "okey/hand_solver.hpp"
#include "okey/opponent_model.hpp"
#include "okey/opponent_net.hpp"
#include "okey/search.hpp"
#include "okey/win.hpp"

using namespace okey;
using Clock = std::chrono::steady_clock;

namespace {

double seconds_since(Clock::time_point t0) {
  return std::chrono::duration<double>(Clock::now() - t0).count();
}

// Gerçek oyun akışından toplanmış 15'lik eller üzerinde win_type maliyeti.
void bench_win_type(const RulesProfile& rules) {
  std::vector<std::pair<TileCounts, Tile>> hands;
  for (std::uint64_t seed = 0; hands.size() < 20000; ++seed) {
    Game g(rules, seed, 0);
    hands.emplace_back(g.hand(0), g.okey());
  }
  long calls = 0;
  int wins = 0;
  auto t0 = Clock::now();
  for (const auto& [h, okey] : hands) {
    for (int t = 0; t < kNumTileTypes; ++t) {
      if (h[t] == 0) continue;
      ++calls;
      wins += win_type(h, static_cast<Tile>(t), okey, rules) != WinType::None;
    }
  }
  double s = seconds_since(t0);
  std::printf("win_type: %ld çağrı, %.3f µs/çağrı (bitiş: %d)\n", calls, s * 1e6 / calls, wins);
}

// Açgözlü oyunların ortasından (atış evresi) toplanmış ellerde win_type maliyeti.
void bench_win_type_midgame(const RulesProfile& rules) {
  auto bot = make_bot("greedy");
  std::vector<std::pair<TileCounts, Tile>> hands;
  for (std::uint64_t seed = 0; hands.size() < 20000; ++seed) {
    Game g(rules, seed, 0);
    Rng rng(seed);
    while (!g.finished()) {
      int s = g.turn_seat();
      if (g.phase() == Phase::Discard && g.turn_index() > 8) hands.emplace_back(g.hand(s), g.okey());
      g.apply(s, bot->act(g.observe(s), rng));
    }
  }
  long calls = 0;
  int wins = 0;
  auto t0 = Clock::now();
  for (const auto& [h, okey] : hands) {
    for (int t = 0; t < kNumTileTypes; ++t) {
      if (h[t] == 0) continue;
      ++calls;
      wins += win_type(h, static_cast<Tile>(t), okey, rules) != WinType::None;
    }
  }
  double s = seconds_since(t0);
  std::printf("win_type (oyun ortası): %ld çağrı, %.3f µs/çağrı (bitiş: %d)\n", calls, s * 1e6 / calls,
              wins);
}

void bench_legal_actions(const RulesProfile& rules) {
  std::vector<Game> games;
  for (std::uint64_t seed = 0; seed < 20000; ++seed) games.emplace_back(rules, seed, 0);
  std::size_t n = 0;
  auto t0 = Clock::now();
  for (const auto& g : games) n += g.legal_actions().size();
  double s = seconds_since(t0);
  std::printf("legal_actions (15 taş): %.3f µs/çağrı (%zu hamle)\n", s * 1e6 / games.size(), n);
}

// El çözücü: çağrı başına süre dağılımı (ortalama, p50, p99, en kötü).
void report_latency(const char* label, std::vector<double>& us) {
  std::sort(us.begin(), us.end());
  double sum = 0;
  for (double x : us) sum += x;
  auto pct = [&](double p) { return us[static_cast<std::size_t>(p * static_cast<double>(us.size() - 1))]; };
  std::printf("%-34s n=%zu  ort %.1f µs  p50 %.1f  p99 %.1f  p99.9 %.1f  en kötü %.1f\n", label, us.size(),
              sum / static_cast<double>(us.size()), pct(0.5), pct(0.99), pct(0.999), us.back());
}

template <class F>
std::vector<double> time_each(const std::vector<std::pair<TileCounts, Tile>>& hands, F&& f) {
  std::vector<double> us;
  us.reserve(hands.size());
  for (const auto& [h, okey] : hands) {
    auto t0 = Clock::now();
    f(h, okey);
    us.push_back(seconds_since(t0) * 1e6);
  }
  return us;
}

std::vector<std::pair<TileCounts, Tile>> greedy_hands(const RulesProfile& rules, std::size_t n) {
  auto bot = make_bot("greedy");
  std::vector<std::pair<TileCounts, Tile>> hands;
  for (std::uint64_t seed = 0; hands.size() < n; ++seed) {
    Game g(rules, seed, 0);
    Rng rng(seed);
    while (!g.finished() && hands.size() < n) {
      int s = g.turn_seat();
      if (g.phase() == Phase::Discard && g.turn_index() > 8) hands.emplace_back(g.hand(s), g.okey());
      g.apply(s, bot->act(g.observe(s), rng));
    }
  }
  return hands;
}

void bench_solver(const RulesProfile& rules) {
  std::vector<std::pair<TileCounts, Tile>> deal15, deal14;
  for (std::uint64_t seed = 0; deal15.size() < 20000; ++seed) {
    Game g(rules, seed, 0);
    deal15.emplace_back(g.hand(0), g.okey());
    deal14.emplace_back(g.hand(1), g.okey());
  }
  auto mid15 = greedy_hands(rules, 20000);
  volatile int sink = 0;
  auto solve = [&](const TileCounts& h, Tile okey) { sink = sink + solve_hand(h, okey, rules).deficiency; };
  auto v = time_each(deal15, solve);
  report_latency("solve_hand (dağıtım, 15 taş)", v);
  v = time_each(deal14, solve);
  report_latency("solve_hand (dağıtım, 14 taş)", v);
  v = time_each(mid15, solve);
  report_latency("solve_hand (oyun ortası, 15 taş)", v);
  std::vector<std::pair<TileCounts, Tile>> mid14;
  for (const auto& [h, okey] : mid15) {
    TileCounts h14 = h;
    HandSolution s = solve_hand(h, okey, rules);
    --h14[s.leftovers.front()];
    mid14.emplace_back(h14, okey);
    if (mid14.size() >= 2000) break;
  }
  v = time_each(mid14, [&](const TileCounts& h, Tile okey) {
    sink = sink + static_cast<int>(improving_tiles(h, okey, rules).size());
  });
  report_latency("improving_tiles (oyun ortası, 14)", v);
}

// Engine v1: gerçek oyunlarda (motor + 3 açgözlü) her kararın süresi, tracker kurulumu dahil.
void bench_decision(const RulesProfile& rules, int n_games) {
  auto engine = make_bot("enginev1");
  auto greedy = make_bot("greedy");
  std::vector<double> draw_us, discard_us;
  for (int i = 0; i < n_games; ++i) {
    Game g(rules, static_cast<std::uint64_t>(i) + 100000, i % 4);
    Rng rng(static_cast<std::uint64_t>(i));
    while (!g.finished()) {
      const int s = g.turn_seat();
      Action a;
      if (s == 0) {
        const Observation obs = g.observe(s, true);
        auto t0 = Clock::now();
        a = engine->act(obs, rng);
        (obs.phase == Phase::Draw ? draw_us : discard_us).push_back(seconds_since(t0) * 1e6);
      } else {
        a = greedy->act(g.observe(s), rng);
      }
      g.apply(s, a);
    }
  }
  report_latency("enginev1 karar (çekme evresi)", draw_us);
  report_latency("enginev1 karar (atış evresi)", discard_us);
  std::vector<double> all = draw_us;
  all.insert(all.end(), discard_us.begin(), discard_us.end());
  report_latency("enginev1 karar (tümü)", all);
}

void bench_play(const RulesProfile& rules, const char* spec, int n_games) {
  auto b0 = make_bot(spec), b1 = make_bot(spec), b2 = make_bot(spec), b3 = make_bot(spec);
  std::array<Bot*, 4> bots = {b0.get(), b1.get(), b2.get(), b3.get()};
  long turns = 0;
  auto t0 = Clock::now();
  for (int i = 0; i < n_games; ++i)
    turns += play_game(rules, static_cast<std::uint64_t>(i), i % 4, bots, static_cast<std::uint64_t>(i) * 31).turns;
  double s = seconds_since(t0);
  std::printf("play_game 4x%-9s: %.0f oyun/dk (tek çekirdek), %.1f µs/tur\n", spec, n_games / s * 60,
              s * 1e6 / turns);
}


// Rakip modeli: gerçek oyunlarda (gözlemci koltuk 0) olay başına güncelleme süresi ve
// gözlemcinin her çekme anında rakip ellerine göre ikili çapraz entropi (düzgün tabanla).
// Ayarlar: anahtar=değer (particles, temp, noise, mistake, power, mix, behavior, opp, obs).
void bench_opponent(const RulesProfile& rules, int n_games, int argc, char** argv) {
  OpponentModelParams params;
  std::string opp_spec = "greedy", obs_spec = "greedy";
  for (int i = 3; i < argc; ++i) {
    const std::string arg = argv[i];
    const auto eq = arg.find('=');
    const std::string k = arg.substr(0, eq), v = eq == std::string::npos ? "" : arg.substr(eq + 1);
    if (k == "particles") params.particles = std::atoi(v.c_str());
    else if (k == "temp") params.discard_temperature = std::atof(v.c_str());
    else if (k == "noise") params.discard_noise = std::atof(v.c_str());
    else if (k == "mistake") params.take_mistake = std::atof(v.c_str());
    else if (k == "power") params.likelihood_power = std::atof(v.c_str());
    else if (k == "mix") params.uniform_mix = std::atof(v.c_str());
    else if (k == "finish") params.missed_finish = std::atof(v.c_str());
    else if (k == "behavior") params.use_behavior = v != "0";
    else if (k == "opp") opp_spec = v;
    else if (k == "obs") obs_spec = v;
    else {
      std::fprintf(stderr, "bilinmeyen ayar: %s\n", arg.c_str());
      std::exit(2);
    }
  }
  auto observer = make_bot(obs_spec);
  std::array<std::unique_ptr<Bot>, kNumSeats> opps;
  for (auto& b : opps) b = make_bot(opp_spec);
  auto bce = [](double p, bool y) {
    p = std::min(std::max(p, 1e-6), 1.0 - 1e-6);
    return y ? -std::log(p) : -std::log(1.0 - p);
  };
  double loss_m = 0.0, loss_u = 0.0, loss_n = 0.0;
  std::vector<double> net_us;
  long n = 0;
  std::vector<double> apply_us;
  std::array<std::vector<double>, 8> by_type;
  long resamples = 0, repairs = 0;
  for (int i = 0; i < n_games; ++i) {
    Game g(rules, static_cast<std::uint64_t>(i) + 200000, i % 4);
    params.seed = static_cast<std::uint64_t>(i) + 1;
    OpponentModel m(rules, 0, g.starting_seat(), g.initial_hands()[0], params);
    std::size_t seen = 0;
    Rng rng(static_cast<std::uint64_t>(i));
    while (!g.finished()) {
      const int s = g.turn_seat();
      if (s == 0) {
        const Observation obs = g.observe(0, true);
        for (; seen < obs.events.size(); ++seen) {
          auto t0 = Clock::now();
          m.apply(obs.events[seen]);
          apply_us.push_back(seconds_since(t0) * 1e6);
          by_type[static_cast<int>(obs.events[seen].type)].push_back(apply_us.back());
        }
        if (obs.phase == Phase::Draw) {
          const SeatTileProbs p = m.hold_probabilities();
          const SeatTileProbs u = uniform_hold_probabilities(m.tracker(), g.hand(0), m.hand_sizes());
          auto t1 = Clock::now();
          const OpponentFeatureBuilder fb(obs);
          std::array<OpponentPrediction, kNumSeats> nn{};
          for (int o = 1; o < kNumSeats; ++o) nn[o] = predict_opponent(fb, o);
          net_us.push_back(seconds_since(t1) * 1e6);
          for (int o = 1; o < kNumSeats; ++o)
            for (int t = 0; t < kNumTileTypes; ++t) {
              if (u[o][t] <= 0.0 || u[o][t] >= 1.0) continue;
              const bool y = g.hand(o)[t] > 0;
              loss_m += bce(p[o][t], y);
              loss_u += bce(u[o][t], y);
              loss_n += bce(nn[o].hold[t], y);
              ++n;
            }
        }
        g.apply(s, observer->act(obs, rng));
      } else {
        g.apply(s, opps[s]->act(g.observe(s), rng));
      }
    }
    resamples += m.resample_count();
    repairs += m.repair_count();
  }
  std::printf("rakip modeli (%s rakipler, %d parçacık): log-loss model %.4f, düzgün %.4f, oran %.3f (n=%ld)\n",
              opp_spec.c_str(), params.particles, loss_m / n, loss_u / n, loss_m / loss_u, n);
  std::printf("  sinir ağı: log-loss %.4f, oran %.3f\n", loss_n / n, loss_n / loss_u);
  std::printf("  oyun başına yeniden örnekleme %.1f, onarım %.0f\n", double(resamples) / n_games,
              double(repairs) / n_games);
  report_latency("rakip modeli güncelleme (olay başına)", apply_us);
  report_latency("sinir ağı (3 rakip, özellikler dahil)", net_us);
  const char* names[] = {"dağıtım", "desteden çekme", "soldan alma", "atış", "gösterge", "bitiş", "deste bitti", "iptal"};
  for (int k = 0; k < 8; ++k)
    if (by_type[k].size() > 1) report_latency((std::string("  ") + names[k]).c_str(), by_type[k]);
}

// Kahin (tam bilgi) üst sınırları: koltuk 0 v1 gibi oynar ama rakiplerin gerçek ellerini görür.
// Rakip modelinin karara katkısının en fazla ne olabileceğini ölçer (ADR 0005).
//   0: düz v1 (karşılaştırma)
//   1: sağdakini bitirecek taşı atma (en iyi adayla aynı eksikli adaylar arasında)
//   2: sağdakini bitirecek taşı hiç atma (eksik artsa da)
//   3: sağdakinin eksiğini azaltacak taşı atma (aynı eksikli adaylar arasında)
//   4: ilerleten taşları gerçek deste içeriğiyle say (kusursuz "canlı" sayım)
void bench_oracle(const RulesProfile& rules, int n_games, int mode, const char* opp) {
  auto b1 = make_bot(opp), b2 = make_bot(opp), b3 = make_bot(opp);
  auto v1 = make_bot("enginev1");
  std::array<Bot*, 4> bots = {v1.get(), b1.get(), b2.get(), b3.get()};
  int wins = 0, fed = 0, changed = 0;
  for (int i = 0; i < n_games; ++i) {
    Game g(rules, 777000 + i, i % 4);
    std::array<Rng, 4> rngs{Rng(i * 4 + 0), Rng(i * 4 + 1), Rng(i * 4 + 2), Rng(i * 4 + 3)};
    int last_discarder = -1;
    while (!g.finished()) {
      const int s = g.turn_seat();
      const Observation obs = g.observe(s, bots[s]->needs_events());
      Action a = bots[s]->act(obs, rngs[s]);
      if (s == 0 && mode > 0 && a.type == ActionType::Discard) {
        const Tracker tr = Tracker::from_observation(obs);
        const Action before = a;
        if (mode == 4) {
          TileCounts pile = tr.unseen(obs.hand);
          for (int q = 1; q < kNumSeats; ++q)
            for (int u = 0; u < kNumTileTypes; ++u) pile[u] = static_cast<std::uint8_t>(std::max(0, pile[u] - g.hand(q)[u]));
          std::vector<Tile> cands;
          for (const auto& la : obs.legal_actions)
            if (la.type == ActionType::Discard) cands.push_back(static_cast<Tile>(la.tile));
          a = Action::discard(evaluate_discards(obs.hand, obs.okey, rules, pile, tr, EngineParams{}, cands).front().tile);
        } else {
          const TileCounts& rh = g.hand(right_of(0));
          const int rd = deficiency(rh, obs.okey, rules);
          auto bad = [&](Tile t) {
            TileCounts h = rh;
            ++h[t];
            return has_deficiency_below(h, obs.okey, rules, mode == 3 ? rd : 1);
          };
          if (bad(static_cast<Tile>(a.tile))) {
            const Decision d = decide_v1(obs, tr, EngineParams{});
            for (const auto& e : d.discards) {
              if (mode != 2 && e.deficiency != d.discards.front().deficiency) continue;
              if (e.tile != obs.okey && !bad(e.tile)) {
                a = Action::discard(e.tile);
                break;
              }
            }
          }
        }
        changed += !(a == before);
      }
      if (a.type == ActionType::Discard) last_discarder = s;
      if (a.type == ActionType::TakeDiscard && s == right_of(0) && last_discarder == 0) {
        TileCounts h = g.hand(s);
        ++h[a.tile];
        fed += has_deficiency_below(h, obs.okey, rules, 1);
      }
      g.apply(s, a);
    }
    wins += g.result().outcome == Outcome::Win && g.result().winner == 0;
  }
  std::printf("kahin mod %d, rakipler %s, %d oyun: kazanma %.4f, sağdakini bitiren atık %.4f/oyun, "
              "değişen atış %.2f/oyun\n",
              mode, opp, n_games, double(wins) / n_games, double(fed) / n_games, double(changed) / n_games);
}


// Oyunları iş parçacıklarına böler: f(i) i'nci oyunu oynar.
template <class F>
void parallel_games(int n, F&& f) {
  const int nt = std::max(1u, std::thread::hardware_concurrency());
  std::atomic<int> next{0};
  std::vector<std::thread> pool;
  for (int k = 0; k < nt; ++k)
    pool.emplace_back([&] {
      for (int i = next++; i < n; i = next++) f(i);
    });
  for (auto& t : pool) t.join();
}

// Hızlı (rollout) politika: koltuk 0'da FastBot, rakipler opp; ayrıca rollout hızı.
void bench_fast(const RulesProfile& rules, int n_games, const char* opp) {
  std::atomic<int> wins{0}, draws{0};
  parallel_games(n_games, [&](int i) {
    auto b0 = make_bot("fast"), b1 = make_bot(opp), b2 = make_bot(opp), b3 = make_bot(opp);
    std::array<Bot*, 4> bots = {b0.get(), b1.get(), b2.get(), b3.get()};
    const GameResult r = play_game(rules, 777000 + i, i % 4, bots, static_cast<std::uint64_t>(i) * 31);
    wins += r.outcome == Outcome::Win && r.winner == 0;
    draws += r.outcome != Outcome::Win;
  });
  std::printf("fast vs 3x%s, %d oyun: kazanma %.4f, berabere %.4f\n", opp, n_games, double(wins) / n_games,
              double(draws) / n_games);
  // Rollout hızı: dağıtımdan sonuna.
  {
    long turns = 0;
    int finished = 0;
    const int n = 4000;
    auto t0 = Clock::now();
    for (int i = 0; i < n; ++i) {
      Game g(rules, 5000 + i, i % 4);
      World w = world_from_game(g);
      const RolloutResult r = rollout(w, rules);
      turns += r.turns;
      finished += r.winner >= 0;
    }
    const double s = seconds_since(t0);
    std::printf("rollout (dağıtımdan): %.1f µs/oyun, %.2f µs/tur, ort %.1f tur, bitiş %.3f\n",
                s * 1e6 / n, s * 1e6 / turns, double(turns) / n, double(finished) / n);
  }
}

// Düz Monte Carlo: koltuk 0 aramayla oynar, rakipler opp.
//   MOD 0: düz v1 (karşılaştırma)
//   MOD 1: kahin determinizasyon (rakiplerin gerçek elleri; deste sırası karıştırılır)
//   MOD 2: gözlemden düzgün örnekleme
//   MOD 3: gözlemden rakip modeli (sinir ağı) ile örnekleme
// Adaylar: atışta v1'in en iyi K atışı, çekme evresinde çek / al. Bitiş ve gösterge v1'den.
// z > 0: aramanın en iyisi v1'in seçimini eşli farkın z standart hatasından fazla geçmiyorsa v1 kalır.
void bench_mc(const RulesProfile& rules, int n_games, int mode, int k, int worlds, double z, const char* opp) {
  std::atomic<int> wins{0}, draws{0}, searched{0}, changed{0};
  std::atomic<long> score{0};
  std::mutex mu;
  std::vector<double> us;
  parallel_games(n_games, [&](int i) {
    auto b1 = make_bot(opp), b2 = make_bot(opp), b3 = make_bot(opp);
    std::array<Bot*, 4> bots = {nullptr, b1.get(), b2.get(), b3.get()};
    EngineBotV1 v1;
    Game g(rules, 777000 + i, i % 4);
    std::array<Rng, 4> rngs{Rng(i * 4 + 0), Rng(i * 4 + 1), Rng(i * 4 + 2), Rng(i * 4 + 3)};
    std::vector<double> local_us;
    while (!g.finished()) {
      const int s = g.turn_seat();
      if (s != 0) {
        g.apply(s, bots[s]->act(g.observe(s, bots[s]->needs_events()), rngs[s]));
        continue;
      }
      const Observation obs = g.observe(0, true);
      Action a = v1.act(obs, rngs[0]);
      if (mode > 0 && a.type != ActionType::Finish && a.type != ActionType::ShowGosterge) {
        std::vector<Action> cands;
        if (obs.phase == Phase::Draw) {
          for (const auto& la : obs.legal_actions)
            if (la.type == ActionType::DrawPile || la.type == ActionType::TakeDiscard) cands.push_back(la);
        } else {
          const Decision d = decide_v1(obs, Tracker::from_observation(obs));
          for (const auto& e : d.discards) {
            if (static_cast<int>(cands.size()) >= k) break;
            cands.push_back(Action::discard(e.tile));
          }
        }
        if (cands.size() > 1) {
          const World base = world_from_game(g);
          const Tracker tracker = Tracker::from_observation(obs);
          SeatTileProbs hold{};
          if (mode == 3) {
            const OpponentFeatureBuilder fb(obs);
            for (int q = 1; q < kNumSeats; ++q) hold[q] = predict_opponent(fb, q).hold;
          }
          Determinizer det = [&](int, Rng& rng) {
            if (mode == 2) return sample_world(obs, tracker, nullptr, rng);
            if (mode == 3) return sample_world(obs, tracker, &hold, rng);
            World w = base;
            rng.shuffle(w.pile);
            return w;
          };
          MonteCarloParams mp;
          mp.worlds = worlds;
          mp.seed = static_cast<std::uint64_t>(i) * 1000 + g.turn_index() * 2 + (obs.phase == Phase::Draw);
          auto t0 = Clock::now();
          const auto res = monte_carlo(0, cands, det, rules, mp);
          local_us.push_back(seconds_since(t0) * 1e6);
          const Action before = a;
          const CandidateValue* mine = nullptr;
          for (const auto& cv : res)
            if (cv.action == before) mine = &cv;
          if (mine == nullptr || res.front().mean - mine->mean > z * mine->se) a = res.front().action;
          ++searched;
          changed += !(a == before);
        }
      }
      g.apply(0, a);
    }
    const GameResult& r = g.result();
    wins += r.outcome == Outcome::Win && r.winner == 0;
    draws += r.outcome != Outcome::Win;
    score += r.score_delta[0];
    std::lock_guard<std::mutex> lock(mu);
    us.insert(us.end(), local_us.begin(), local_us.end());
  });
  std::printf("mc mod %d, K=%d, dünya=%d, z=%.1f, rakipler %s, %d oyun: kazanma %.4f, berabere %.4f, puan %.4f, "
              "arama %.1f/oyun, değişen %.2f/oyun\n",
              mode, k, worlds, z, opp, n_games, double(wins) / n_games, double(draws) / n_games,
              double(score) / n_games, double(searched) / n_games, double(changed) / n_games);
  if (!us.empty()) report_latency("arama süresi (karar başına)", us);
}

// Arama değişikliklerinin kalitesi (düşük varyanslı ölçüm): koltuk 0'da taban motor (enginev1 ya
// da enginev2) oynar, rakipler enginev1; oyun akışı aramadan etkilenmez. Her kararda gerçekçi arama
// (MOD 2 düzgün, 3 sinir ağı) çalıştırılır; tabanın seçimini değiştirmek isteyince iki hamle kahin
// Monte Carlo ile (rakiplerin gerçek elleri, 1000 dünya, ortak rastgele sayılar) puanlanır.
// Çıktı: oyun başına değişiklik, değişiklik başına kahin değer farkı (puan) ve oyun başına toplam.
void bench_mcq(const RulesProfile& rules, int n_games, int mode, int k, int worlds, double z, const char* base) {
  const bool v2 = std::string(base) == "enginev2";
  std::atomic<int> searched{0};
  std::mutex mu;
  std::vector<double> diffs;
  std::vector<int> kinds;  // 0 atış, 1 çekme evresi
  parallel_games(n_games, [&](int i) {
    auto b0 = make_bot(base), b1 = make_bot("enginev1"), b2 = make_bot("enginev1"), b3 = make_bot("enginev1");
    std::array<Bot*, 4> bots = {b0.get(), b1.get(), b2.get(), b3.get()};
    Game g(rules, 777000 + i, i % 4);
    std::array<Rng, 4> rngs{Rng(i * 4 + 0), Rng(i * 4 + 1), Rng(i * 4 + 2), Rng(i * 4 + 3)};
    std::vector<double> local;
    std::vector<int> local_kinds;
    while (!g.finished()) {
      const int s = g.turn_seat();
      const Observation obs = g.observe(s, bots[s]->needs_events());
      const Action a = bots[s]->act(obs, rngs[s]);
      if (s == 0 && a.type != ActionType::Finish && a.type != ActionType::ShowGosterge) {
        EngineV3Params p;
        p.candidates = k;
        p.z = z;
        p.use_model = mode == 3;
        p.mc.worlds = worlds;
        p.mc.seed = static_cast<std::uint64_t>(i) * 7919 + 1;
        std::vector<CandidateValue> values;
        Action chosen = a;
        if (v2) {
          chosen = decide_v3(obs, p, &values).action;
        } else {
          // v1 tabanı: v2 parametreleri model terimleri kapalı (v2 = v1, test_decision).
          p.base.wait_weight = 0.0;
          p.base.defense_threshold = 2.0;
          chosen = decide_v3(obs, p, &values).action;
        }
        if (!values.empty()) ++searched;
        if (!(chosen == a)) {
          const World truth = world_from_game(g);
          Determinizer det = [&](int, Rng& rng) {
            World w = truth;
            rng.shuffle(w.pile);
            return w;
          };
          MonteCarloParams op;
          op.worlds = 1000;
          op.seed = static_cast<std::uint64_t>(i) * 104729 + g.turn_index();
          const auto res = monte_carlo(0, {a, chosen}, det, rules, op);
          double va = 0, vc = 0;
          for (const auto& cv : res) (cv.action == a ? va : vc) = cv.mean;
          local.push_back(vc - va);
          local_kinds.push_back(obs.phase == Phase::Draw);
        }
      }
      g.apply(s, a);
    }
    std::lock_guard<std::mutex> lock(mu);
    diffs.insert(diffs.end(), local.begin(), local.end());
    kinds.insert(kinds.end(), local_kinds.begin(), local_kinds.end());
  });
  for (int kind = -1; kind <= 1; ++kind) {
    double m = 0, m2 = 0;
    int n = 0, pos = 0;
    for (std::size_t j = 0; j < diffs.size(); ++j) {
      if (kind >= 0 && kinds[j] != kind) continue;
      m += diffs[j];
      m2 += diffs[j] * diffs[j];
      pos += diffs[j] > 0;
      ++n;
    }
    const double mean = n ? m / n : 0.0;
    const double se = n > 1 ? std::sqrt(std::max(0.0, m2 / n - mean * mean) / (n - 1)) : 0.0;
    const char* label = kind < 0 ? "tümü" : kind == 0 ? "atış" : "çekme";
    std::printf("mcq mod %d, K=%d, dünya=%d, z=%.1f, taban %s, %d oyun [%s]: değişiklik %.3f/oyun, "
                "kahin farkı %.4f ± %.4f puan/değişiklik (iyileşen %.0f%%), oyun başına %+.4f puan\n",
                mode, k, worlds, z, base, n_games, label, double(n) / n_games, mean, se,
                n ? 100.0 * pos / n : 0.0, m / n_games);
  }
  std::printf("  arama %.1f/oyun\n", double(searched) / n_games);
}

}  // namespace

int main(int argc, char** argv) {
  int n_games = argc > 1 ? std::atoi(argv[1]) : 5000;
  RulesProfile rules = klasik_profile();
  if (argc > 2 && std::string(argv[2]) == "solver") {
    bench_solver(rules);
    return 0;
  }
  if (argc > 2 && std::string(argv[2]) == "opponent") {
    bench_opponent(rules, n_games > 0 ? n_games : 200, argc, argv);
    return 0;
  }
  if (argc > 3 && std::string(argv[2]) == "oracle") {
    bench_oracle(rules, n_games, std::atoi(argv[3]), argc > 4 ? argv[4] : "enginev1");
    return 0;
  }
  if (argc > 2 && std::string(argv[2]) == "fast") {
    bench_fast(rules, n_games, argc > 3 ? argv[3] : "enginev1");
    return 0;
  }
  if (argc > 5 && std::string(argv[2]) == "mc") {
    bench_mc(rules, n_games, std::atoi(argv[3]), std::atoi(argv[4]), std::atoi(argv[5]),
             argc > 6 ? std::atof(argv[6]) : 0.0, argc > 7 ? argv[7] : "enginev1");
    return 0;
  }
  if (argc > 6 && std::string(argv[2]) == "mcq") {
    bench_mcq(rules, n_games, std::atoi(argv[3]), std::atoi(argv[4]), std::atoi(argv[5]), std::atof(argv[6]),
              argc > 7 ? argv[7] : "enginev1");
    return 0;
  }
  if (argc > 2 && std::string(argv[2]) == "decision") {
    bench_decision(rules, n_games > 0 ? n_games : 300);
    return 0;
  }
  bench_solver(rules);
  bench_decision(rules, 300);
  bench_win_type(rules);
  bench_win_type_midgame(rules);
  bench_legal_actions(rules);
  bench_play(rules, "random", n_games);
  bench_play(rules, "greedy", n_games);
  bench_play(rules, "humanlike", n_games);
  return 0;
}
