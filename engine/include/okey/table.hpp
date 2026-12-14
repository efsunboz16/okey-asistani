#pragma once
// Elle girilen masa (proje planı Faz 7, docs/kararlar/0008-faz7-mobil-mvp.md).
//
// Gerçek masada kullanıcı kendi koltuğundan gördüklerini girer. Table bu olaylardan motorun
// beklediği gözlemi (Observation) Game::observe ile aynı biçimde kurar. Kullanıcı koltuk 0'dır:
// sağ 1 (benim attığımı alır), karşı 2, sol 3 (onun attığını ben alırım).
//
// Denetimler Game'in kurallarıdır (sıra, evre, alınabilecek taş, madde 6.4, bitiş, gösterge). Gizli
// bilgi gerektiren yerlerde olabilirlik denetlenir: bir taşın görünür kopyası (elim, gösterge,
// masadaki atıklar, rakiplerin elinde bilinenler) 2'yi geçemez. Hatalı girişte TableError fırlatılır
// ve durum değişmez.

#include <array>
#include <stdexcept>
#include <string>
#include <vector>

#include "okey/game.hpp"
#include "okey/tracker.hpp"

namespace okey {

inline constexpr int kMe = 0;

class TableError : public std::invalid_argument {
 public:
  using std::invalid_argument::invalid_argument;
};

struct TableSetup {
  Tile gosterge = 0;
  int starting_seat = 0;
  std::vector<Tile> hand;  // dağıtımdaki elim: başlıyorsam 15, değilsem 14 taş
};

// Kullanıcının girdiği olay. Geçerli türler: DrawPile, TakeDiscard, Discard, ShowGosterge, Win.
//   DrawPile: tile yalnız benim için (başkasınınki görünmez, -1 verilmeli).
//   TakeDiscard: tile -1 ya da soldakinin üst taşı (verilirse denetlenir).
//   Discard / Win: atılan (bitişte bitiş) taşı.
//   ShowGosterge: tile yok sayılır (göstergedir).
struct TableInput {
  EventType type = EventType::DrawPile;
  int seat = 0;
  int tile = -1;
};

class Table {
 public:
  explicit Table(const TableSetup& setup, const RulesProfile& rules = klasik_profile());
  // Kopyalanınca gözlemin kural işaretçisi kopyanın kendi kurallarını göstermeli.
  Table(const Table& o);
  Table& operator=(const Table& o);

  void apply(const TableInput& in);

  // Koltuk 0'ın gözlemi, olay günlüğüyle (Game::observe(0, true) ile aynı biçim).
  Observation observe() const;

  const RulesProfile& rules() const { return rules_; }
  Tile gosterge() const { return gosterge_; }
  Tile okey() const { return okey_; }
  int starting_seat() const { return starting_seat_; }
  int turn_seat() const { return turn_seat_; }
  Phase phase() const { return phase_; }
  bool finished() const { return phase_ == Phase::Finished; }
  Outcome outcome() const { return outcome_; }
  int winner() const { return winner_; }
  int turn_index() const { return turn_index_; }
  int draw_pile_count() const { return pile_; }
  bool gosterge_shown() const { return gosterge_shown_; }
  int gosterge_shown_by() const { return gosterge_shown_by_; }
  bool first_turn(int seat) const { return first_turn_[seat]; }
  const TileCounts& hand() const { return hand_; }
  const std::array<int, kNumSeats>& hand_sizes() const { return hand_sizes_; }
  const std::array<std::vector<Tile>, kNumSeats>& discards() const { return discards_; }
  const std::vector<Event>& events() const { return log_; }
  const Tracker& tracker() const { return tracker_; }
  // Benim için görünmeyen kopyalar: 2 − elim − görülen.
  TileCounts unseen() const { return tracker_.unseen(hand_); }
  // Sıra bende değilse ya da oyun bittiyse boş.
  std::vector<Action> legal_actions() const;
  int takeable_tile() const;  // sıradaki oyuncunun soldan alabileceği taş (yoksa -1)

 private:
  void check(const TableInput& in) const;  // geçersizse TableError
  bool finish_allowed() const;
  bool my_discard_allowed(Tile t) const;
  // Rakip t'yi elinden çıkarabilir mi (atış / bitiş)?
  bool opponent_may_hold(int seat, Tile t) const;
  void push(EventType type, int seat, int tile);

  RulesProfile rules_;
  Tile gosterge_ = 0;
  Tile okey_ = 0;
  int starting_seat_ = 0;
  int turn_seat_ = 0;
  Phase phase_ = Phase::Discard;
  Outcome outcome_ = Outcome::InProgress;
  int winner_ = -1;
  int turn_index_ = 0;
  int pile_ = 0;
  int last_discard_seat_ = -1;
  int taken_this_turn_ = -1;
  bool gosterge_shown_ = false;
  int gosterge_shown_by_ = -1;
  std::array<bool, kNumSeats> first_turn_{true, true, true, true};
  TileCounts hand_{};
  std::array<int, kNumSeats> hand_sizes_{};
  std::array<std::vector<Tile>, kNumSeats> discards_;
  std::vector<Event> log_;
  Tracker tracker_;
};

// --- Uygulama arayüzü (JSI) ---
// Kurulum ve olaylardan masayı kurar; engine boş değilse ve sıra bendeyse motorun kararını verir.
// Dönüş JSON metnidir (alanlar: docs/kararlar/0008-faz7-mobil-mvp.md ve app/src/engine/types.ts).
// Hatalı kurulum ya da olayda {"ok":false,"error":"…","index":k} döner (k: hatalı olayın sırası,
// kurulum hatasında -1). Geçersiz motor tanımında index -2.
// budget_ms / threads yalnız V3'te kullanılır (dünya araması zaman bütçesi ve iş parçacığı).
std::string analyze_table_json(const TableSetup& setup, const std::vector<TableInput>& inputs,
                               const std::string& engine, double budget_ms = 0.0, int threads = 1);

}  // namespace okey
