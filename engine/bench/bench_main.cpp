// Basit mikro kıyaslama: okey_bench [oyun_sayısı]
// Dış bağımlılık yok; std::chrono ile ölçer.

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "okey/bots.hpp"
#include "okey/decision.hpp"
#include "okey/game.hpp"
#include "okey/hand_solver.hpp"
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

}  // namespace

int main(int argc, char** argv) {
  int n_games = argc > 1 ? std::atoi(argv[1]) : 5000;
  RulesProfile rules = klasik_profile();
  if (argc > 2 && std::string(argv[2]) == "solver") {
    bench_solver(rules);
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
