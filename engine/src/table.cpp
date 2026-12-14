#include "okey/table.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <optional>

#include "okey/engine_spec.hpp"
#include "okey/hand_solver.hpp"

namespace okey {

namespace {

// "Sıra bende / sağda / karşıda / solda"
const char* seat_at(int s) {
  static const char* names[kNumSeats] = {"bende", "sağda", "karşıda", "solda"};
  return names[s];
}

[[noreturn]] void fail(const std::string& msg) { throw TableError(msg); }

}  // namespace

Table::Table(const TableSetup& setup, const RulesProfile& rules)
    : rules_(rules), tracker_(kMe, initial_pile_count(rules)) {
  if (setup.starting_seat < 0 || setup.starting_seat >= kNumSeats) fail("Başlayan koltuk 0..3 olmalı.");
  if (!is_valid_tile(setup.gosterge) || !is_valid_gosterge(setup.gosterge))
    fail("Gösterge normal bir taş olmalı (sahte okey olamaz).");
  const int expected =
      setup.starting_seat == kMe ? rules_.dagitim.baslayan_tas_sayisi : rules_.dagitim.diger_tas_sayisi;
  if (static_cast<int>(setup.hand.size()) != expected)
    fail("Istakada " + std::to_string(expected) + " taş olmalı, " + std::to_string(setup.hand.size()) +
         " girildi.");
  for (Tile t : setup.hand) {
    if (!is_valid_tile(t)) fail("Geçersiz taş.");
    if (++hand_[t] > kCopiesPerType) fail("Bir taştan en çok 2 tane olabilir (" + tile_name(t) + ").");
  }
  if (hand_[setup.gosterge] + 1 > kCopiesPerType)
    fail("Göstergenin bir kopyası masada: elde en çok 1 tane olabilir (" + tile_name(setup.gosterge) + ").");

  gosterge_ = setup.gosterge;
  okey_ = okey_from_gosterge(gosterge_);
  starting_seat_ = setup.starting_seat;
  turn_seat_ = starting_seat_;
  pile_ = initial_pile_count(rules_);
  for (int s = 0; s < kNumSeats; ++s)
    hand_sizes_[s] = s == starting_seat_ ? rules_.dagitim.baslayan_tas_sayisi : rules_.dagitim.diger_tas_sayisi;
  push(EventType::Deal, -1, gosterge_);
}

Table::Table(const Table& o) = default;
Table& Table::operator=(const Table& o) = default;

void Table::push(EventType type, int seat, int tile) {
  const Event e{type, seat, tile, turn_index_};
  log_.push_back(e);
  tracker_.apply(e);
}

int Table::takeable_tile() const {
  const int left = left_of(turn_seat_);
  if (!rules_.hamle.soldaki_tas_alinabilir || last_discard_seat_ != left || discards_[left].empty()) return -1;
  return discards_[left].back();
}

bool Table::finish_allowed() const {
  // Madde 7.5: başlayan oyuncunun ilk turunda çekmeden bitirmesi.
  const bool elden = turn_index_ == 0 && turn_seat_ == starting_seat_;
  return !elden || rules_.hamle.elden_bitis_gecerli;
}

bool Table::my_discard_allowed(Tile t) const {
  if (hand_[t] == 0) return false;
  // Madde 6.4: alınan taş aynı turda atılamıyorsa (elde ikinci kopyası yoksa) yasak.
  if (!rules_.hamle.alinan_tas_ayni_tur_atilabilir && taken_this_turn_ == t && hand_[t] == 1) return false;
  return true;
}

bool Table::opponent_may_hold(int seat, Tile t) const {
  return tracker_.known_in_hand(seat)[t] > 0 || unseen()[t] > 0;
}

std::vector<Action> Table::legal_actions() const {
  std::vector<Action> acts;
  if (finished() || turn_seat_ != kMe) return acts;
  if (phase_ == Phase::Draw) {
    if (pile_ > 0) acts.push_back(Action::draw_pile());
    const int t = takeable_tile();
    if (t >= 0) acts.push_back(Action::take_discard(static_cast<Tile>(t)));
  } else {
    std::array<bool, kNumTileTypes> finishes{};
    if (finish_allowed())
      for (const auto& o : finish_options(hand_, okey_, rules_)) finishes[o.discard] = true;
    for (int t = 0; t < kNumTileTypes; ++t) {
      const Tile tile = static_cast<Tile>(t);
      if (!my_discard_allowed(tile)) continue;
      acts.push_back(Action::discard(tile));
      if (finishes[t]) acts.push_back(Action::finish(tile));
    }
  }
  if (rules_.gosterge.gosterme_gecerli && !gosterge_shown_ && first_turn_[kMe] && hand_[gosterge_] > 0)
    acts.push_back(Action::show_gosterge());
  return acts;
}

void Table::check(const TableInput& in) const {
  if (finished()) fail("Oyun bitti.");
  if (in.seat < 0 || in.seat >= kNumSeats) fail("Koltuk 0..3 olmalı.");
  if (in.seat != turn_seat_) fail(std::string("Sıra ") + seat_at(turn_seat_) + ".");
  const bool me = in.seat == kMe;
  const bool tile_given = in.tile != -1;
  if (tile_given && !is_valid_tile(in.tile)) fail("Geçersiz taş.");
  const Tile t = static_cast<Tile>(tile_given ? in.tile : 0);

  switch (in.type) {
    case EventType::DrawPile:
      if (phase_ != Phase::Draw) fail("Çekme zamanı değil: önce taş atılmalı.");
      if (pile_ == 0) fail("Deste bitti.");
      if (!me) {
        if (tile_given) fail("Başkasının çektiği taş görünmez.");
        return;
      }
      if (!tile_given) fail("Çekilen taş seçilmeli.");
      if (unseen()[t] == 0) fail("Çekilemez: bu taşın iki kopyası da görüldü (" + tile_name(t) + ").");
      return;

    case EventType::TakeDiscard: {
      if (phase_ != Phase::Draw) fail("Alma zamanı değil: önce taş atılmalı.");
      if (!rules_.hamle.soldaki_tas_alinabilir) fail("Bu kuralda yerden taş alınmaz.");
      const int top = takeable_tile();
      if (top < 0) fail("Alınacak taş yok.");
      if (tile_given && in.tile != top) fail("Yerdeki taş " + tile_name(static_cast<Tile>(top)) + ".");
      return;
    }

    case EventType::Discard:
    case EventType::Win: {
      const bool win = in.type == EventType::Win;
      if (phase_ != Phase::Discard) fail(win ? "Bitiş zamanı değil: önce taş çekilmeli ya da alınmalı."
                                             : "Atış zamanı değil: önce taş çekilmeli ya da alınmalı.");
      if (!tile_given) fail(win ? "Bitiş taşı seçilmeli." : "Atılan taş seçilmeli.");
      if (win && !finish_allowed()) fail("Elden bitiş bu kuralda geçersiz.");
      if (!me) {
        if (!opponent_may_hold(in.seat, t))
          fail("Atılamaz: bu taşın iki kopyası da görüldü (" + tile_name(t) + ").");
        return;
      }
      if (hand_[t] == 0) fail("Elinde yok: " + tile_name(t) + ".");
      if (!my_discard_allowed(t)) fail("Alınan taş aynı turda atılamaz.");
      if (win && win_type(hand_, t, okey_, rules_) == WinType::None)
        fail("Bu taş atılınca el bitmiyor: " + tile_name(t) + ".");
      return;
    }

    case EventType::ShowGosterge:
      if (!rules_.gosterge.gosterme_gecerli) fail("Bu kuralda gösterge gösterilmez.");
      if (gosterge_shown_) fail("Gösterge zaten gösterildi.");
      if (!first_turn_[in.seat]) fail("Gösterge yalnız ilk turda gösterilir.");
      if (me ? hand_[gosterge_] == 0 : !opponent_may_hold(in.seat, gosterge_))
        fail(me ? "Göstergenin ikinci kopyası elinde değil." : "Göstergenin ikinci kopyası başka yerde görüldü.");
      return;

    default:
      fail("Bu olay girilemez.");
  }
}

void Table::apply(const TableInput& in) {
  check(in);
  const int s = in.seat;
  const bool me = s == kMe;
  switch (in.type) {
    case EventType::DrawPile: {
      --pile_;
      ++hand_sizes_[s];
      if (me) ++hand_[in.tile];
      taken_this_turn_ = -1;
      phase_ = Phase::Discard;
      push(EventType::DrawPile, s, me ? in.tile : -1);
      break;
    }
    case EventType::TakeDiscard: {
      auto& pile = discards_[left_of(s)];
      const Tile t = pile.back();
      pile.pop_back();
      ++hand_sizes_[s];
      if (me) ++hand_[t];
      taken_this_turn_ = t;
      phase_ = Phase::Discard;
      push(EventType::TakeDiscard, s, t);
      break;
    }
    case EventType::ShowGosterge: {
      gosterge_shown_ = true;
      gosterge_shown_by_ = s;
      push(EventType::ShowGosterge, s, gosterge_);
      break;
    }
    case EventType::Discard: {
      const Tile t = static_cast<Tile>(in.tile);
      if (me) --hand_[t];
      --hand_sizes_[s];
      discards_[s].push_back(t);
      first_turn_[s] = false;
      last_discard_seat_ = s;
      push(EventType::Discard, s, t);
      ++turn_index_;
      if (pile_ == 0) {
        // Madde 10.2: son taşı çeken bitirmeden attı -> berabere.
        push(EventType::PileEmpty, -1, -1);
        phase_ = Phase::Finished;
        outcome_ = Outcome::Berabere;
      } else {
        turn_seat_ = right_of(s);
        phase_ = Phase::Draw;
        taken_this_turn_ = -1;
      }
      break;
    }
    case EventType::Win: {
      const Tile t = static_cast<Tile>(in.tile);
      if (me) --hand_[t];
      --hand_sizes_[s];
      push(EventType::Win, s, t);
      ++turn_index_;
      winner_ = s;
      outcome_ = Outcome::Win;
      phase_ = Phase::Finished;
      break;
    }
    default:
      break;
  }
}

Observation Table::observe() const {
  Observation o;
  o.rules = &rules_;
  o.seat = kMe;
  o.turn_seat = turn_seat_;
  o.starting_seat = starting_seat_;
  o.phase = phase_;
  o.gosterge = gosterge_;
  o.okey = okey_;
  o.hand = hand_;
  o.discards = discards_;
  o.hand_sizes = hand_sizes_;
  o.draw_pile_count = pile_;
  o.turn_index = turn_index_;
  o.gosterge_shown = gosterge_shown_;
  o.first_turn = first_turn_[kMe];
  if (turn_seat_ == kMe && !finished()) {
    if (phase_ == Phase::Draw) o.takeable_discard = takeable_tile();
    o.legal_actions = legal_actions();
  }
  o.events = log_;
  return o;
}

// --- JSON ---

namespace {

class JsonOut {
 public:
  std::string s;
  void raw(const char* x) { s += x; }
  void raw(const std::string& x) { s += x; }
  void str(const std::string& x) {
    s += '"';
    for (char c : x) {
      switch (c) {
        case '"':
          s += "\\\"";
          break;
        case '\\':
          s += "\\\\";
          break;
        case '\n':
          s += "\\n";
          break;
        default:
          if (static_cast<unsigned char>(c) < 0x20) {
            char buf[8];
            std::snprintf(buf, sizeof buf, "\\u%04x", static_cast<unsigned>(static_cast<unsigned char>(c)));
            s += buf;
          } else {
            s += c;
          }
      }
    }
    s += '"';
  }
  void num(double v) {
    if (!std::isfinite(v)) {
      s += "null";
      return;
    }
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.6g", v);
    s += buf;
  }
  void num(int v) { s += std::to_string(v); }
  void boolean(bool v) { s += v ? "true" : "false"; }
  template <class T, class F>
  void list(const T& items, F f) {
    s += '[';
    bool first = true;
    for (const auto& x : items) {
      if (!first) s += ',';
      first = false;
      f(x);
    }
    s += ']';
  }
  void key(const char* k) {
    if (!s.empty() && s.back() != '{') s += ',';
    s += '"';
    s += k;
    s += "\":";
  }
};

const char* action_json_type(ActionType t) {
  switch (t) {
    case ActionType::DrawPile:
      return "draw";
    case ActionType::TakeDiscard:
      return "take";
    case ActionType::Discard:
      return "discard";
    case ActionType::Finish:
      return "finish";
    case ActionType::ShowGosterge:
      return "gosterge";
  }
  return "?";
}

const char* phase_json(Phase p) {
  switch (p) {
    case Phase::Draw:
      return "draw";
    case Phase::Discard:
      return "discard";
    case Phase::Finished:
      return "finished";
  }
  return "?";
}

void action_json(JsonOut& j, const Action& a) {
  j.raw("{\"type\":");
  j.str(action_json_type(a.type));
  j.raw(",\"tile\":");
  j.num(a.tile);
  j.raw("}");
}

void tiles_json(JsonOut& j, const std::vector<Tile>& tiles) {
  j.list(tiles, [&](Tile t) { j.num(static_cast<int>(t)); });
}

std::string error_json(const std::string& msg, int index) {
  JsonOut j;
  j.raw("{\"ok\":false,\"error\":");
  j.str(msg);
  j.raw(",\"index\":");
  j.num(index);
  j.raw("}");
  return j.s;
}

void state_json(JsonOut& j, const Table& t) {
  j.raw("{");
  j.key("turnSeat");
  j.num(t.turn_seat());
  j.key("phase");
  j.str(phase_json(t.phase()));
  j.key("startingSeat");
  j.num(t.starting_seat());
  j.key("gosterge");
  j.num(static_cast<int>(t.gosterge()));
  j.key("okey");
  j.num(static_cast<int>(t.okey()));
  j.key("turnIndex");
  j.num(t.turn_index());
  j.key("pile");
  j.num(t.draw_pile_count());
  j.key("gostergeShown");
  j.boolean(t.gosterge_shown());
  j.key("gostergeShownBy");
  j.num(t.gosterge_shown_by());
  j.key("firstTurn");
  j.list(std::array<int, kNumSeats>{0, 1, 2, 3}, [&](int s) { j.boolean(t.first_turn(s)); });
  j.key("handSizes");
  j.list(t.hand_sizes(), [&](int n) { j.num(n); });
  j.key("hand");
  tiles_json(j, tiles_of(t.hand()));
  j.key("discards");
  j.list(t.discards(), [&](const std::vector<Tile>& d) { tiles_json(j, d); });
  j.key("known");
  j.list(std::array<int, kNumSeats>{0, 1, 2, 3},
         [&](int s) { tiles_json(j, tiles_of(t.tracker().known_in_hand(s))); });
  j.key("unseen");
  j.list(t.unseen(), [&](std::uint8_t n) { j.num(static_cast<int>(n)); });
  j.key("takeable");  // sırası gelenin (ben ya da rakip) soldan alabileceği taş
  j.num(t.phase() == Phase::Draw ? t.takeable_tile() : -1);
  j.key("outcome");
  j.str(outcome_name(t.outcome()));
  j.key("winner");
  j.num(t.winner());
  j.key("legal");
  j.list(t.legal_actions(), [&](const Action& a) { action_json(j, a); });
  j.raw("}");
}

void decision_json(JsonOut& j, const Decision& d, const std::string& engine, double ms) {
  j.raw("{\"action\":");
  action_json(j, d.action);
  j.key("key");
  j.str(d.explanation_key);
  j.key("valueKind");
  j.str(d.value_kind);
  j.key("value");
  j.num(d.value);
  j.key("deficiency");
  j.num(d.deficiency);
  j.key("ukeire");
  j.num(d.ukeire);
  j.key("alternatives");
  j.list(d.alternatives, [&](const Alternative& a) {
    j.raw("{\"action\":");
    action_json(j, a.action);
    j.key("value");
    j.num(a.value);
    j.key("delta");
    j.num(a.delta);
    j.key("se");
    j.num(a.se);
    j.key("deficiency");
    j.num(a.deficiency);
    j.key("ukeire");
    j.num(a.ukeire);
    j.raw("}");
  });
  j.key("engine");
  j.str(engine);
  j.key("ms");
  j.num(ms);
  j.raw("}");
}

}  // namespace

std::string analyze_table_json(const TableSetup& setup, const std::vector<TableInput>& inputs,
                               const std::string& engine, double budget_ms, int threads) {
  std::optional<EngineSpec> spec;
  if (!engine.empty()) {
    try {
      spec = parse_engine_spec(engine);
    } catch (const std::invalid_argument& e) {
      return error_json(e.what(), -2);
    }
    if (spec->version == 3) {
      spec->v3.mc.time_budget_ms = budget_ms;
      spec->v3.mc.threads = std::max(1, threads);
    }
  }
  std::optional<Table> table;
  try {
    table.emplace(setup);
  } catch (const TableError& e) {
    return error_json(e.what(), -1);
  }
  for (std::size_t i = 0; i < inputs.size(); ++i) {
    try {
      table->apply(inputs[i]);
    } catch (const TableError& e) {
      return error_json(e.what(), static_cast<int>(i));
    }
  }

  std::optional<Decision> decision;
  double ms = 0.0;
  std::string canonical;
  if (spec && !table->finished() && table->turn_seat() == kMe) {
    const Observation obs = table->observe();
    const auto t0 = std::chrono::steady_clock::now();
    decision = decide(obs, *spec);
    ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    canonical = spec->version == 1   ? to_spec(spec->v1)
                : spec->version == 2 ? to_spec(spec->v2)
                                     : to_spec(spec->v3);
  }

  // Istaka dizilimi: 15 taşta karar bir atışsa o taş atıldıktan sonraki 14'lük el.
  TileCounts rack = table->hand();
  int after = -1;
  if (decision && tile_count(rack) == 15 &&
      (decision->action.type == ActionType::Discard || decision->action.type == ActionType::Finish)) {
    after = decision->action.tile;
    --rack[after];
  }
  const int n = tile_count(rack);
  std::optional<HandSolution> sol;
  if (n == 14 || n == 15) sol = solve_hand(rack, table->okey(), table->rules());

  JsonOut j;
  j.raw("{\"ok\":true");
  j.key("state");
  state_json(j, *table);
  j.key("deficiency");
  j.num(sol ? sol->deficiency : -1);
  j.key("layout");
  if (sol)
    j.list(rack_layout(*sol), [&](const std::vector<Tile>& g) { tiles_json(j, g); });
  else
    j.raw("[]");
  j.key("layoutAfter");
  j.num(after);
  j.key("decision");
  if (decision)
    decision_json(j, *decision, canonical, ms);
  else
    j.raw("null");
  j.raw("}");
  return j.s;
}

}  // namespace okey
