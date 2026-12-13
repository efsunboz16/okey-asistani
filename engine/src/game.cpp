#include "okey/game.hpp"

#include <string>

namespace okey {

Game::Game(NoDeal, const RulesProfile& rules, int starting_seat, int max_turns)
    : rules_(rules), starting_seat_(starting_seat), turn_seat_(starting_seat), max_turns_(max_turns) {
  if (starting_seat < 0 || starting_seat >= kNumSeats)
    throw std::invalid_argument("starting_seat 0..3 olmalı");
}

Game::Game(const RulesProfile& rules, std::uint64_t seed, int starting_seat, int max_turns)
    : Game(NoDeal{}, rules, starting_seat, max_turns) {
  std::vector<Tile> deck;
  deck.reserve(kTotalTiles);
  for (int t = 0; t < kNumTileTypes; ++t)
    for (int k = 0; k < kCopiesPerType; ++k) deck.push_back(static_cast<Tile>(t));
  Rng rng(seed);
  rng.shuffle(deck);

  // Dağıtım: başlayan oyuncudan başlayarak sağa doğru (madde 3.1).
  std::size_t pos = 0;
  for (int i = 0; i < kNumSeats; ++i) {
    int seat = (starting_seat + i) % kNumSeats;
    int n = (i == 0) ? rules_.dagitim.baslayan_tas_sayisi : rules_.dagitim.diger_tas_sayisi;
    for (int k = 0; k < n; ++k) ++hands_[seat][deck[pos++]];
  }
  // Gösterge: kalanlardan sahte okey olmayan ilk taş (madde 3.2).
  std::size_t g = pos;
  while (g < deck.size() && !is_normal(deck[g])) ++g;
  gosterge_ = deck[g];
  okey_ = okey_from_gosterge(gosterge_);
  for (std::size_t i = pos; i < deck.size(); ++i)
    if (i != g) pile_.push_back(deck[i]);

  initial_hands_ = hands_;
  log_.push_back({EventType::Deal, -1, gosterge_, 0});
}

Game Game::from_deal(const RulesProfile& rules, const std::array<std::vector<Tile>, kNumSeats>& hands,
                     Tile gosterge, const std::vector<Tile>& pile, int starting_seat, int max_turns) {
  Game game(NoDeal{}, rules, starting_seat, max_turns);
  if (!is_valid_tile(gosterge) || !is_valid_gosterge(gosterge))
    throw std::invalid_argument("gösterge normal bir taş olmalı");
  for (int s = 0; s < kNumSeats; ++s) {
    int expected = (s == starting_seat) ? rules.dagitim.baslayan_tas_sayisi
                                        : rules.dagitim.diger_tas_sayisi;
    if (static_cast<int>(hands[s].size()) != expected)
      throw std::invalid_argument("koltuk " + std::to_string(s) + " el boyutu hatalı");
    game.hands_[s] = counts_of(hands[s]);
  }
  game.gosterge_ = gosterge;
  game.okey_ = okey_from_gosterge(gosterge);
  game.pile_ = pile;
  if (!game.check_invariants()) throw std::invalid_argument("taş korunumu sağlanmıyor");
  game.initial_hands_ = game.hands_;
  game.log_.push_back({EventType::Deal, -1, gosterge, 0});
  return game;
}

// --- Kurallar ---

bool Game::can_show_gosterge(int seat) const {
  return rules_.gosterge.gosterme_gecerli && !gosterge_shown_ && first_turn_[seat] &&
         hands_[seat][gosterge_] > 0;
}

int Game::takeable_tile() const {
  const int left = left_of(turn_seat_);
  if (!rules_.hamle.soldaki_tas_alinabilir || last_discard_seat_ != left || discards_[left].empty())
    return -1;
  return discards_[left].back();
}

bool Game::discard_allowed(Tile t) const {
  const auto& h = hands_[turn_seat_];
  if (h[t] == 0) return false;
  // Madde 6.4: alınan taş aynı turda atılamıyorsa (elde ikinci kopyası yoksa) yasak.
  if (!rules_.hamle.alinan_tas_ayni_tur_atilabilir && taken_this_turn_ == t && h[t] == 1) return false;
  return true;
}

bool Game::finish_allowed() const {
  // Madde 7.5: başlayan oyuncunun ilk turunda çekmeden bitirmesi.
  const bool elden = turn_index_ == 0 && turn_seat_ == starting_seat_;
  return !elden || rules_.hamle.elden_bitis_gecerli;
}

std::vector<Action> Game::legal_actions() const {
  std::vector<Action> acts;
  if (phase_ == Phase::Finished) return acts;
  const int seat = turn_seat_;
  if (phase_ == Phase::Draw) {
    if (!pile_.empty()) acts.push_back(Action::draw_pile());
    int t = takeable_tile();
    if (t >= 0) acts.push_back(Action::take_discard(static_cast<Tile>(t)));
  } else {
    std::array<bool, kNumTileTypes> finishes{};
    if (finish_allowed())
      for (const auto& o : finish_options(hands_[seat], okey_, rules_)) finishes[o.discard] = true;
    for (int t = 0; t < kNumTileTypes; ++t) {
      Tile tile = static_cast<Tile>(t);
      if (!discard_allowed(tile)) continue;
      acts.push_back(Action::discard(tile));
      if (finishes[t]) acts.push_back(Action::finish(tile));
    }
  }
  if (can_show_gosterge(seat)) acts.push_back(Action::show_gosterge());
  return acts;
}

bool Game::is_legal(int seat, const Action& a) const {
  if (phase_ == Phase::Finished || seat != turn_seat_) return false;
  switch (a.type) {
    case ActionType::DrawPile:
      return phase_ == Phase::Draw && !pile_.empty();
    case ActionType::TakeDiscard:
      return phase_ == Phase::Draw && a.tile >= 0 && a.tile == takeable_tile();
    case ActionType::Discard:
      return phase_ == Phase::Discard && is_valid_tile(a.tile) &&
             discard_allowed(static_cast<Tile>(a.tile));
    case ActionType::Finish:
      return phase_ == Phase::Discard && is_valid_tile(a.tile) &&
             discard_allowed(static_cast<Tile>(a.tile)) && finish_allowed() &&
             win_type(hands_[seat], static_cast<Tile>(a.tile), okey_, rules_) != WinType::None;
    case ActionType::ShowGosterge:
      return can_show_gosterge(seat);
  }
  return false;
}

// --- Durum geçişleri ---

void Game::apply(int seat, const Action& a) {
  if (!is_legal(seat, a)) {
    throw IllegalAction(std::string("kural dışı hamle: koltuk ") + std::to_string(seat) + ", " +
                        action_type_name(a.type) + " " + std::to_string(a.tile));
  }
  switch (a.type) {
    case ActionType::DrawPile: {
      Tile t = pile_.back();
      pile_.pop_back();
      ++hands_[seat][t];
      taken_this_turn_ = -1;
      phase_ = Phase::Discard;
      log_.push_back({EventType::DrawPile, seat, t, turn_index_});
      break;
    }
    case ActionType::TakeDiscard: {
      const int left = left_of(seat);
      Tile t = discards_[left].back();
      discards_[left].pop_back();
      ++hands_[seat][t];
      taken_this_turn_ = t;
      phase_ = Phase::Discard;
      log_.push_back({EventType::TakeDiscard, seat, t, turn_index_});
      break;
    }
    case ActionType::ShowGosterge: {
      gosterge_shown_ = true;
      result_.gosterge_shown_by = seat;
      log_.push_back({EventType::ShowGosterge, seat, gosterge_, turn_index_});
      break;
    }
    case ActionType::Discard: {
      Tile t = static_cast<Tile>(a.tile);
      --hands_[seat][t];
      discards_[seat].push_back(t);
      first_turn_[seat] = false;
      last_discard_seat_ = seat;
      log_.push_back({EventType::Discard, seat, t, turn_index_});
      ++turn_index_;
      if (pile_.empty()) {
        // Madde 10.2: son taşı çeken bitirmeden attı -> berabere.
        log_.push_back({EventType::PileEmpty, -1, -1, turn_index_});
        end_game(Outcome::Berabere);
      } else if (turn_index_ >= max_turns_) {
        log_.push_back({EventType::Aborted, -1, -1, turn_index_});
        end_game(Outcome::Aborted);
      } else {
        turn_seat_ = right_of(seat);
        phase_ = Phase::Draw;
        taken_this_turn_ = -1;
      }
      break;
    }
    case ActionType::Finish: {
      Tile t = static_cast<Tile>(a.tile);
      WinType w = win_type(hands_[seat], t, okey_, rules_);
      --hands_[seat][t];
      finishing_tile_ = t;
      log_.push_back({EventType::Win, seat, t, turn_index_});
      ++turn_index_;
      result_.winner = seat;
      result_.win_type = w;
      result_.finishing_tile = t;
      end_game(Outcome::Win);
      break;
    }
  }
}

void Game::end_game(Outcome outcome) {
  phase_ = Phase::Finished;
  result_.outcome = outcome;
  result_.turns = turn_index_;
  result_.score_delta = {};
  if (outcome == Outcome::Win) {
    const int loss = win_points(result_.win_type, rules_);
    for (int s = 0; s < kNumSeats; ++s)
      if (s != result_.winner) result_.score_delta[s] -= loss;
  }
  // Gösterge puanı el sonucundan bağımsız geçerlidir (madde 8.3, 10.2).
  if (result_.gosterge_shown_by >= 0) {
    for (int s = 0; s < kNumSeats; ++s)
      if (s != result_.gosterge_shown_by) result_.score_delta[s] -= rules_.puanlama.gosterge_gosterme;
  }
}

// --- Gözlem ---

Observation Game::observe(int seat, bool include_events) const {
  Observation o;
  o.rules = &rules_;
  o.seat = seat;
  o.turn_seat = turn_seat_;
  o.starting_seat = starting_seat_;
  o.phase = phase_;
  o.gosterge = gosterge_;
  o.okey = okey_;
  o.hand = hands_[seat];
  o.discards = discards_;
  for (int s = 0; s < kNumSeats; ++s) o.hand_sizes[s] = tile_count(hands_[s]);
  o.draw_pile_count = static_cast<int>(pile_.size());
  o.turn_index = turn_index_;
  o.gosterge_shown = gosterge_shown_;
  o.first_turn = first_turn_[seat];
  if (seat == turn_seat_ && phase_ != Phase::Finished) {
    if (phase_ == Phase::Draw) o.takeable_discard = takeable_tile();
    o.legal_actions = legal_actions();
  }
  if (include_events) {
    o.events = log_;
    for (auto& e : o.events)
      if (e.type == EventType::DrawPile && e.seat != seat) e.tile = -1;
  }
  return o;
}

bool Game::check_invariants() const {
  std::array<int, kNumTileTypes> total{};
  for (const auto& h : hands_)
    for (int t = 0; t < kNumTileTypes; ++t) total[t] += h[t];
  for (const auto& d : discards_)
    for (Tile t : d) ++total[t];
  for (Tile t : pile_) ++total[t];
  if (!is_valid_tile(gosterge_)) return false;
  ++total[gosterge_];
  if (finishing_tile_ >= 0) ++total[finishing_tile_];
  for (int c : total)
    if (c != kCopiesPerType) return false;
  return true;
}

const char* outcome_name(Outcome o) {
  switch (o) {
    case Outcome::InProgress:
      return "devam";
    case Outcome::Win:
      return "bitis";
    case Outcome::Berabere:
      return "berabere";
    case Outcome::Aborted:
      return "iptal";
  }
  return "?";
}

const char* action_type_name(ActionType t) {
  switch (t) {
    case ActionType::DrawPile:
      return "DRAW_PILE";
    case ActionType::TakeDiscard:
      return "TAKE_DISCARD";
    case ActionType::Discard:
      return "DISCARD";
    case ActionType::Finish:
      return "FINISH";
    case ActionType::ShowGosterge:
      return "SHOW_GOSTERGE";
  }
  return "?";
}

}  // namespace okey
