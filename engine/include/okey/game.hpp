#pragma once
// Oyun durum makinesi (docs/kurallar.md madde 2, 3, 6–11).
// Koltuklar 0..3; sıra sağa ilerler: s'den sonra (s+1)%4 oynar,
// s'nin alabileceği taş solundakinin, yani (s+3)%4'ün attığı en son taştır.

#include <array>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

#include "okey/hand.hpp"
#include "okey/rng.hpp"
#include "okey/rules.hpp"
#include "okey/win.hpp"

namespace okey {

inline constexpr int kNumSeats = 4;
inline int right_of(int seat) { return (seat + 1) % kNumSeats; }
inline int left_of(int seat) { return (seat + kNumSeats - 1) % kNumSeats; }

enum class Phase : std::uint8_t { Draw, Discard, Finished };

enum class ActionType : std::uint8_t { DrawPile, TakeDiscard, Discard, Finish, ShowGosterge };

struct Action {
  ActionType type = ActionType::DrawPile;
  int tile = -1;  // TakeDiscard / Discard / Finish için taş

  static Action draw_pile() { return {ActionType::DrawPile, -1}; }
  static Action take_discard(Tile t) { return {ActionType::TakeDiscard, t}; }
  static Action discard(Tile t) { return {ActionType::Discard, t}; }
  static Action finish(Tile t) { return {ActionType::Finish, t}; }
  static Action show_gosterge() { return {ActionType::ShowGosterge, -1}; }

  bool operator==(const Action& o) const { return type == o.type && tile == o.tile; }
  bool operator!=(const Action& o) const { return !(*this == o); }
};

enum class EventType : std::uint8_t {
  Deal,          // seat=-1, tile=gösterge
  DrawPile,      // tile: çekilen taş (gözlemde başkası için -1)
  TakeDiscard,   // tile: soldan alınan taş
  Discard,       // tile: atılan taş
  ShowGosterge,  // tile: gösterge
  Win,           // tile: bitiş taşı
  PileEmpty,     // deste bitti, el berabere
  Aborted        // güvenlik sınırı (max_turns) aşıldı
};

struct Event {
  EventType type;
  int seat;
  int tile;
  int turn;
};

enum class Outcome : std::uint8_t { InProgress, Win, Berabere, Aborted };

struct GameResult {
  Outcome outcome = Outcome::InProgress;
  int winner = -1;
  WinType win_type = WinType::None;
  int finishing_tile = -1;
  std::array<int, kNumSeats> score_delta{};
  int turns = 0;  // tamamlanan tur (atış veya bitiş) sayısı
  int gosterge_shown_by = -1;
};

// Bir koltuğun görebildiği bilgi. Başka oyuncuların eli yer almaz.
struct Observation {
  const RulesProfile* rules = nullptr;  // oyunun kural profili (oyun yaşadıkça geçerli)
  int seat = 0;
  int turn_seat = 0;
  int starting_seat = 0;
  Phase phase = Phase::Draw;
  Tile gosterge = 0;
  Tile okey = 0;
  TileCounts hand{};
  std::array<std::vector<Tile>, kNumSeats> discards;  // masadaki atıklar, sonuncusu üstte
  std::array<int, kNumSeats> hand_sizes{};
  int draw_pile_count = 0;
  int turn_index = 0;
  int takeable_discard = -1;  // sıra bendeyse ve alınabiliyorsa soldakinin üst taşı
  bool gosterge_shown = false;
  bool first_turn = false;              // bu koltuk henüz taş atmadı
  std::vector<Action> legal_actions;    // sıra bende değilse boş
  std::vector<Event> events;            // include_events ise; başkasının çektiği taş -1
};

class IllegalAction : public std::logic_error {
 public:
  using std::logic_error::logic_error;
};

class Game {
 public:
  // Seed'li karıştırma ve dağıtım (madde 3).
  Game(const RulesProfile& rules, std::uint64_t seed, int starting_seat = 0, int max_turns = 1000);

  // Belirli bir dağıtımla başlatır (testler ve konum kurulumu için).
  // pile: sonuncusu destenin üstü. Taş korunumu sağlanmazsa std::invalid_argument.
  static Game from_deal(const RulesProfile& rules, const std::array<std::vector<Tile>, kNumSeats>& hands,
                        Tile gosterge, const std::vector<Tile>& pile, int starting_seat,
                        int max_turns = 1000);

  int turn_seat() const { return turn_seat_; }
  int starting_seat() const { return starting_seat_; }
  Phase phase() const { return phase_; }
  bool finished() const { return phase_ == Phase::Finished; }
  Tile gosterge() const { return gosterge_; }
  Tile okey() const { return okey_; }
  int turn_index() const { return turn_index_; }
  int draw_pile_count() const { return static_cast<int>(pile_.size()); }
  const RulesProfile& rules() const { return rules_; }

  // Tam bilgi (simülatör, günlük ve testler için; botlara verilmez).
  const TileCounts& hand(int seat) const { return hands_[seat]; }
  const std::vector<Tile>& discards(int seat) const { return discards_[seat]; }
  const std::vector<Tile>& pile() const { return pile_; }  // sonuncusu destenin üstü
  const std::array<TileCounts, kNumSeats>& initial_hands() const { return initial_hands_; }
  const std::vector<Event>& log() const { return log_; }
  const GameResult& result() const { return result_; }

  std::vector<Action> legal_actions() const;
  bool is_legal(int seat, const Action& action) const;
  // Kural dışı hamlede IllegalAction fırlatır; durum değişmez.
  void apply(int seat, const Action& action);

  Observation observe(int seat, bool include_events = false) const;

  // Taş korunumu: eller + atıklar + deste + gösterge + bitiş taşı = her tipten 2.
  bool check_invariants() const;

 private:
  struct NoDeal {};
  Game(NoDeal, const RulesProfile& rules, int starting_seat, int max_turns);
  bool can_show_gosterge(int seat) const;
  bool discard_allowed(Tile t) const;
  bool finish_allowed() const;
  int takeable_tile() const;
  void end_game(Outcome outcome);

  RulesProfile rules_;
  std::array<TileCounts, kNumSeats> hands_{};
  std::array<TileCounts, kNumSeats> initial_hands_{};
  std::array<std::vector<Tile>, kNumSeats> discards_;
  std::vector<Tile> pile_;
  Tile gosterge_ = 0;
  Tile okey_ = 0;
  int starting_seat_ = 0;
  int turn_seat_ = 0;
  Phase phase_ = Phase::Discard;
  int turn_index_ = 0;
  int max_turns_ = 1000;
  int last_discard_seat_ = -1;
  int taken_this_turn_ = -1;
  int finishing_tile_ = -1;
  bool gosterge_shown_ = false;
  std::array<bool, kNumSeats> first_turn_{true, true, true, true};
  std::vector<Event> log_;
  GameResult result_;
};

const char* outcome_name(Outcome o);
const char* action_type_name(ActionType t);

}  // namespace okey
