// Basit mikro kıyaslama: okey_bench [oyun_sayısı]
// Dış bağımlılık yok; std::chrono ile ölçer.

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "okey/bots.hpp"
#include "okey/game.hpp"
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
  bench_win_type(rules);
  bench_win_type_midgame(rules);
  bench_legal_actions(rules);
  bench_play(rules, "random", n_games);
  bench_play(rules, "greedy", n_games);
  bench_play(rules, "humanlike", n_games);
  return 0;
}
