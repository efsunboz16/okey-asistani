#pragma once
// Temel botlar (Faz 1). Botlar yalnızca kendi gözlemlerini (Observation) görür.

#include <array>
#include <memory>
#include <string>

#include "okey/game.hpp"

namespace okey {

class Bot {
 public:
  virtual ~Bot() = default;
  virtual std::string name() const = 0;
  // true ise gözleme olay günlüğü eklenir (observe(seat, true)); takip yapan botlar için.
  virtual bool needs_events() const { return false; }
  // obs.legal_actions içinden bir hamle seçer.
  virtual Action act(const Observation& obs, Rng& rng) = 0;
};

// Rastgele geçerli hamle; bitirebiliyorsa bitirir (aksi halde neredeyse hiç
// bitiremez ve adillik ölçümü anlamsızlaşır).
class RandomBot : public Bot {
 public:
  std::string name() const override { return "random"; }
  Action act(const Observation& obs, Rng& rng) override;
};

// Elden bağımsız basit sezgisel: en "yalnız" taşı atar, işe yarayan taşı soldan alır.
// Bitirebiliyorsa en çok puanlı şekilde bitirir; okeyi asla atmaz; göstergeyi gösterir.
class GreedyBot : public Bot {
 public:
  explicit GreedyBot(double take_threshold = 5.0) : take_threshold_(take_threshold) {}
  std::string name() const override { return "greedy"; }
  Action act(const Observation& obs, Rng& rng) override;

 protected:
  bool should_take(const Observation& obs) const;
  double take_threshold_;
};

// Gürültülü açgözlü: atışı softmax(-skor / sıcaklık) ile örnekler, alma kararını
// mistake_rate olasılıkla tersine çevirir. Rakip modeli eğitimi için çeşitlilik sağlar.
class HumanLikeBot : public GreedyBot {
 public:
  HumanLikeBot(double temperature = 1.5, double mistake_rate = 0.1)
      : temperature_(temperature), mistake_rate_(mistake_rate) {}
  std::string name() const override { return "humanlike"; }
  Action act(const Observation& obs, Rng& rng) override;

 private:
  double temperature_;
  double mistake_rate_;
};

// "random", "greedy", "greedy:<eşik>", "humanlike", "humanlike:<sıcaklık>:<hata>",
// "enginev1", "enginev1:<w1>:<w2>:<w3>:<alma_payı>",
// "enginev2", "enginev2:<w3>:<bitiren_ağırlığı>:<savunma_eşiği>:<canlı_ilerleten 0/1>",
// "enginev3", "enginev3:<K>:<dünya>:<z>:<rakip_modeli 0/1>", "fast" (arama rollout politikası);
// motorlar isimli parametrelerle de: "enginev2(w2=1.2,late=0.5)" (engine_spec.hpp)
std::unique_ptr<Bot> make_bot(const std::string& spec);

// Bir taşın eldeki diğer taşlarla bağ skoru (yüksek = gruba yakın).
// Okey (joker) için çok büyük bir değer döner.
double tile_affinity(const TileCounts& hand, Tile tile, Tile okey, const RulesProfile& rules);

// Açgözlü botun alma kuralı (rakip modeli de kullanır). hand14: çekmeden önceki el,
// taken: soldan alınabilecek taş.
bool greedy_should_take(const TileCounts& hand14, Tile taken, Tile okey, const RulesProfile& rules,
                        double take_threshold = 5.0);

// Bir oyunu dört botla sonuna kadar oynar. bot_seed botların rastgeleliğini belirler.
// check_invariants: her hamleden sonra taş korunumunu doğrular (ihlalde runtime_error).
GameResult play_game(const RulesProfile& rules, std::uint64_t deal_seed, int starting_seat,
                     const std::array<Bot*, kNumSeats>& bots, std::uint64_t bot_seed,
                     bool check_invariants = false, int max_turns = 1000);

}  // namespace okey
