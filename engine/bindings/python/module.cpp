#include <pybind11/pybind11.h>
#include <pybind11/stl.h>

#include <algorithm>
#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

#include "okey/bots.hpp"
#include "okey/decision.hpp"
#include "okey/engine_spec.hpp"
#include "okey/game.hpp"
#include "okey/hand_solver.hpp"
#include "okey/opponent_features.hpp"
#include "okey/opponent_model.hpp"
#include "okey/opponent_net.hpp"
#include "okey/rules.hpp"
#include "okey/search.hpp"
#include "okey/tile.hpp"
#include "okey/tracker.hpp"
#include "okey/version.hpp"
#include "okey/win.hpp"

namespace py = pybind11;
using namespace okey;

namespace {

// --- Kural profili <-> sözlük (rules/<profil>.yaml ile aynı yapı) ---

py::dict rules_to_dict(const RulesProfile& r) {
  py::dict d;
  d["profil"] = r.profil;
  d["surum"] = r.surum;

  py::dict dagitim;
  dagitim["baslayan_tas_sayisi"] = r.dagitim.baslayan_tas_sayisi;
  dagitim["diger_tas_sayisi"] = r.dagitim.diger_tas_sayisi;
  d["dagitim"] = dagitim;

  py::dict gruplar;
  gruplar["per_en_az"] = r.gruplar.per_en_az;
  gruplar["per_en_cok"] = r.gruplar.per_en_cok;
  gruplar["seri_en_az"] = r.gruplar.seri_en_az;
  gruplar["seri_12_13_1_gecerli"] = r.gruplar.seri_12_13_1_gecerli;
  d["gruplar"] = gruplar;

  py::dict hamle;
  hamle["soldaki_tas_alinabilir"] = r.hamle.soldaki_tas_alinabilir;
  hamle["alinan_tas_ayni_tur_atilabilir"] = r.hamle.alinan_tas_ayni_tur_atilabilir;
  hamle["elden_bitis_gecerli"] = r.hamle.elden_bitis_gecerli;
  d["hamle"] = hamle;

  py::dict cift;
  cift["cift_bitis_gecerli"] = r.cift.cift_bitis_gecerli;
  cift["cift_sayisi"] = r.cift.cift_sayisi;
  cift["okey_cift_tamamlayabilir"] = r.cift.okey_cift_tamamlayabilir;
  d["cift"] = cift;

  py::dict gosterge;
  gosterge["gosterme_gecerli"] = r.gosterge.gosterme_gecerli;
  gosterge["gosterme_zamani"] = "ilk_tur";
  d["gosterge"] = gosterge;

  py::dict puanlama;
  puanlama["baslangic_puani"] = r.puanlama.baslangic_puani;
  puanlama["normal_bitis"] = r.puanlama.normal_bitis;
  puanlama["okey_atarak_bitis"] = r.puanlama.okey_atarak_bitis;
  puanlama["cift_bitis"] = r.puanlama.cift_bitis;
  puanlama["okey_atarak_cift_bitis"] = r.puanlama.okey_atarak_cift_bitis;
  puanlama["gosterge_gosterme"] = r.puanlama.gosterge_gosterme;
  puanlama["oyun_sonu_esigi"] = r.puanlama.oyun_sonu_esigi;
  d["puanlama"] = puanlama;

  d["deste_bitince"] = "berabere";
  return d;
}

template <class T>
T get(const py::dict& d, const char* section, const char* key) {
  return py::cast<py::dict>(d[section])[key].cast<T>();
}

// Şema doğrulaması Python'da (sim/rules.py) yapılır; burada yalnızca okunur.
RulesProfile rules_from_dict(const py::dict& d) {
  RulesProfile r;
  r.profil = d["profil"].cast<std::string>();
  r.surum = d["surum"].cast<int>();
  r.dagitim.baslayan_tas_sayisi = get<int>(d, "dagitim", "baslayan_tas_sayisi");
  r.dagitim.diger_tas_sayisi = get<int>(d, "dagitim", "diger_tas_sayisi");
  r.gruplar.per_en_az = get<int>(d, "gruplar", "per_en_az");
  r.gruplar.per_en_cok = get<int>(d, "gruplar", "per_en_cok");
  r.gruplar.seri_en_az = get<int>(d, "gruplar", "seri_en_az");
  r.gruplar.seri_12_13_1_gecerli = get<bool>(d, "gruplar", "seri_12_13_1_gecerli");
  r.hamle.soldaki_tas_alinabilir = get<bool>(d, "hamle", "soldaki_tas_alinabilir");
  r.hamle.alinan_tas_ayni_tur_atilabilir = get<bool>(d, "hamle", "alinan_tas_ayni_tur_atilabilir");
  r.hamle.elden_bitis_gecerli = get<bool>(d, "hamle", "elden_bitis_gecerli");
  r.cift.cift_bitis_gecerli = get<bool>(d, "cift", "cift_bitis_gecerli");
  r.cift.cift_sayisi = get<int>(d, "cift", "cift_sayisi");
  r.cift.okey_cift_tamamlayabilir = get<bool>(d, "cift", "okey_cift_tamamlayabilir");
  r.gosterge.gosterme_gecerli = get<bool>(d, "gosterge", "gosterme_gecerli");
  if (get<std::string>(d, "gosterge", "gosterme_zamani") != "ilk_tur")
    throw py::value_error("gosterme_zamani yalnızca 'ilk_tur' olabilir");
  r.puanlama.baslangic_puani = get<int>(d, "puanlama", "baslangic_puani");
  r.puanlama.normal_bitis = get<int>(d, "puanlama", "normal_bitis");
  r.puanlama.okey_atarak_bitis = get<int>(d, "puanlama", "okey_atarak_bitis");
  r.puanlama.cift_bitis = get<int>(d, "puanlama", "cift_bitis");
  r.puanlama.okey_atarak_cift_bitis = get<int>(d, "puanlama", "okey_atarak_cift_bitis");
  r.puanlama.gosterge_gosterme = get<int>(d, "puanlama", "gosterge_gosterme");
  r.puanlama.oyun_sonu_esigi = get<int>(d, "puanlama", "oyun_sonu_esigi");
  if (d["deste_bitince"].cast<std::string>() != "berabere")
    throw py::value_error("deste_bitince yalnızca 'berabere' olabilir");
  return r;
}

RulesProfile rules_or_default(const std::optional<RulesProfile>& rules) {
  return rules ? *rules : klasik_profile();
}

std::vector<int> as_list(const TileCounts& c) {
  std::vector<int> out;
  for (Tile t : tiles_of(c)) out.push_back(t);
  return out;
}

std::array<std::unique_ptr<Bot>, kNumSeats> make_lineup(const std::vector<std::string>& specs) {
  if (specs.size() != kNumSeats) throw py::value_error("4 bot tanımı gerekli");
  std::array<std::unique_ptr<Bot>, kNumSeats> bots;
  for (int s = 0; s < kNumSeats; ++s) bots[s] = make_bot(specs[s]);
  return bots;
}

std::array<Bot*, kNumSeats> raw(const std::array<std::unique_ptr<Bot>, kNumSeats>& bots) {
  return {bots[0].get(), bots[1].get(), bots[2].get(), bots[3].get()};
}

// play_game ile aynı türetme: koltuk başına bir Rng.
std::vector<Rng> seat_rngs(std::uint64_t bot_seed) {
  std::uint64_t mix = bot_seed;
  std::vector<Rng> out;
  for (int s = 0; s < kNumSeats; ++s) out.emplace_back(splitmix64(mix));
  return out;
}

// Python'dan gelen taş listesi -> sayaç (doğrulamalı).
TileCounts counts_from_list(const std::vector<int>& tiles) {
  TileCounts c{};
  for (int t : tiles) {
    if (!is_valid_tile(t)) throw py::value_error("taş 0..52 olmalı");
    if (++c[t] > 2) throw py::value_error("bir taş tipinden en çok 2 olabilir");
  }
  return c;
}

Tile okey_arg(int okey) {
  if (okey < 0 || okey >= kNumNormalTypes) throw py::value_error("okey normal bir taş (0..51) olmalı");
  return static_cast<Tile>(okey);
}

const char* group_kind_name(GroupKind k) {
  switch (k) {
    case GroupKind::Per:
      return "per";
    case GroupKind::Seri:
      return "seri";
    case GroupKind::Cift:
      return "cift";
  }
  return "?";
}

py::dict solution_to_dict(const HandSolution& s) {
  py::list groups;
  for (const auto& g : s.groups) {
    py::list slots;
    for (const auto& sl : g.slots) {
      py::dict d;
      d["value"] = static_cast<int>(sl.value);
      d["tile"] = sl.tile >= 0 ? py::object(py::int_(sl.tile)) : py::object(py::none());
      d["joker_only"] = sl.joker_only;
      slots.append(d);
    }
    py::dict gd;
    gd["kind"] = group_kind_name(g.kind);
    gd["slots"] = slots;
    gd["missing"] = g.missing();
    groups.append(gd);
  }
  py::list layout;
  for (const auto& block : rack_layout(s)) {
    py::list b;
    for (Tile t : block) b.append(static_cast<int>(t));
    layout.append(b);
  }
  py::list leftovers;
  for (Tile t : s.leftovers) leftovers.append(static_cast<int>(t));
  py::dict d;
  d["deficiency"] = s.deficiency;
  d["deficiency_normal"] = s.deficiency_normal;
  d["deficiency_pairs"] =
      s.deficiency_pairs == kNoPairsPath ? py::object(py::none()) : py::object(py::int_(s.deficiency_pairs));
  d["pairs_path"] = s.pairs_path;
  d["groups"] = groups;
  d["leftovers"] = leftovers;
  d["rack_layout"] = layout;
  return d;
}

py::list tiles_list(const std::vector<Tile>& v) {
  py::list out;
  for (Tile t : v) out.append(static_cast<int>(t));
  return out;
}

std::vector<int> counts_list(const TileCounts& c) { return std::vector<int>(c.begin(), c.end()); }

EngineParams params_from(double w1, double w2, double w3, int margin) {
  EngineParams p;
  p.w_deficiency = w1;
  p.w_ukeire = w2;
  p.w_danger = w3;
  p.take_margin = margin;
  return p;
}

py::list search_to_list(const std::vector<CandidateValue>& values) {
  py::list search;
  for (const auto& v : values) {
    py::dict x;
    x["action"] = v.action;
    x["mean"] = v.mean;
    x["se"] = v.se;
    x["n"] = v.n;
    search.append(x);
  }
  return search;
}

py::dict decision_to_dict(const Decision& d) {
  py::list discards;
  for (const auto& e : d.discards) {
    py::dict x;
    x["tile"] = static_cast<int>(e.tile);
    x["deficiency"] = e.deficiency;
    x["ukeire"] = e.ukeire >= 0 ? py::object(py::int_(e.ukeire)) : py::object(py::none());
    x["danger"] = e.danger;
    x["score"] = e.score;
    discards.append(x);
  }
  py::dict out;
  out["action"] = d.action;
  out["explanation_key"] = d.explanation_key;
  out["deficiency"] = d.deficiency >= 0 ? py::object(py::int_(d.deficiency)) : py::object(py::none());
  out["ukeire"] = d.ukeire >= 0 ? py::object(py::int_(d.ukeire)) : py::object(py::none());
  out["discards"] = discards;
  out["value_kind"] = d.value_kind;
  out["value"] = d.value;
  py::list alts;
  for (const auto& a : d.alternatives) {
    py::dict x;
    x["action"] = a.action;
    x["value"] = a.value;
    x["delta"] = a.delta;
    x["se"] = a.se;
    x["deficiency"] = a.deficiency >= 0 ? py::object(py::int_(a.deficiency)) : py::object(py::none());
    x["ukeire"] = a.ukeire >= 0 ? py::object(py::int_(a.ukeire)) : py::object(py::none());
    alts.append(x);
  }
  out["alternatives"] = alts;
  return out;
}

}  // namespace

PYBIND11_MODULE(okey_engine, m) {
  m.doc() = "Okey Asistanı C++ karar motoru";

  // --- Sürüm ve taşlar ---
  m.def("engine_version", &engine_version);
  m.def("hello", &hello, py::arg("who"));

  m.attr("FAKE_OKEY") = static_cast<int>(kFakeOkey);
  m.attr("NUM_TILE_TYPES") = kNumTileTypes;
  m.attr("TOTAL_TILES") = kTotalTiles;

  m.def(
      "make_tile",
      [](int color, int number) {
        if (color < 0 || color >= kNumColors || number < 1 || number > kNumNumbers)
          throw py::value_error("renk 0..3, sayı 1..13 olmalı");
        return static_cast<int>(make_tile(static_cast<Color>(color), number));
      },
      py::arg("color"), py::arg("number"));

  m.def(
      "okey_from_gosterge",
      [](int gosterge) {
        if (!is_valid_tile(gosterge) || !is_valid_gosterge(static_cast<Tile>(gosterge)))
          throw py::value_error("gösterge normal bir taş (0..51) olmalı");
        return static_cast<int>(okey_from_gosterge(static_cast<Tile>(gosterge)));
      },
      py::arg("gosterge"));

  m.def(
      "tile_name",
      [](int t) {
        if (!is_valid_tile(t)) throw py::value_error("taş 0..52 olmalı");
        return tile_name(static_cast<Tile>(t));
      },
      py::arg("tile"));

  // --- Kural profili ---
  py::class_<RulesProfile>(m, "RulesProfile")
      .def("__repr__", [](const RulesProfile& r) { return "<RulesProfile " + r.profil + ">"; });
  m.def("klasik_profile", [] { return rules_to_dict(klasik_profile()); },
        "rules/klasik.yaml ile aynı sözlük");
  m.def("rules_from_dict", &rules_from_dict, py::arg("data"));
  m.def("rules_to_dict", &rules_to_dict, py::arg("rules"));

  // --- RNG ---
  py::class_<Rng>(m, "Rng")
      .def(py::init<std::uint64_t>(), py::arg("seed"))
      .def("next", &Rng::next)
      .def("below", &Rng::below, py::arg("n"))
      .def("uniform", &Rng::uniform);
  m.def("seat_rngs", &seat_rngs, py::arg("bot_seed"),
        "play_game'in koltuklara verdiği Rng'ler (Python döngüsü için)");

  // --- Enum'lar ---
  py::enum_<Phase>(m, "Phase")
      .value("Draw", Phase::Draw)
      .value("Discard", Phase::Discard)
      .value("Finished", Phase::Finished);
  py::enum_<ActionType>(m, "ActionType")
      .value("DrawPile", ActionType::DrawPile)
      .value("TakeDiscard", ActionType::TakeDiscard)
      .value("Discard", ActionType::Discard)
      .value("Finish", ActionType::Finish)
      .value("ShowGosterge", ActionType::ShowGosterge);
  py::enum_<EventType>(m, "EventType")
      .value("Deal", EventType::Deal)
      .value("DrawPile", EventType::DrawPile)
      .value("TakeDiscard", EventType::TakeDiscard)
      .value("Discard", EventType::Discard)
      .value("ShowGosterge", EventType::ShowGosterge)
      .value("Win", EventType::Win)
      .value("PileEmpty", EventType::PileEmpty)
      .value("Aborted", EventType::Aborted);
  py::enum_<Outcome>(m, "Outcome")
      .value("InProgress", Outcome::InProgress)
      .value("Win", Outcome::Win)
      .value("Berabere", Outcome::Berabere)
      .value("Aborted", Outcome::Aborted);
  py::enum_<WinType>(m, "WinType")
      .value("None_", WinType::None)
      .value("Normal", WinType::Normal)
      .value("OkeyAtarak", WinType::OkeyAtarak)
      .value("Cift", WinType::Cift)
      .value("OkeyAtarakCift", WinType::OkeyAtarakCift);

  // --- Hamle, olay, sonuç, gözlem ---
  py::class_<Action>(m, "Action")
      .def_readonly("type", &Action::type)
      .def_readonly("tile", &Action::tile)
      .def_static("draw_pile", &Action::draw_pile)
      .def_static("take_discard", [](int t) { return Action::take_discard(static_cast<Tile>(t)); })
      .def_static("discard", [](int t) { return Action::discard(static_cast<Tile>(t)); })
      .def_static("finish", [](int t) { return Action::finish(static_cast<Tile>(t)); })
      .def_static("show_gosterge", &Action::show_gosterge)
      .def("__eq__", [](const Action& a, const Action& b) { return a == b; })
      .def("__hash__", [](const Action& a) { return static_cast<int>(a.type) * 100 + a.tile; })
      .def("__repr__", [](const Action& a) {
        return std::string("<Action ") + action_type_name(a.type) +
               (a.tile >= 0 ? " " + tile_name(static_cast<Tile>(a.tile)) : "") + ">";
      });

  py::class_<Event>(m, "Event")
      .def(py::init([](EventType type, int seat, int tile, int turn) { return Event{type, seat, tile, turn}; }),
           py::arg("type"), py::arg("seat"), py::arg("tile"), py::arg("turn") = 0)
      .def_readonly("type", &Event::type)
      .def_readonly("seat", &Event::seat)
      .def_readonly("tile", &Event::tile)
      .def_readonly("turn", &Event::turn)
      .def("__repr__", [](const Event& e) {
        return "<Event " + std::to_string(static_cast<int>(e.type)) + " seat=" + std::to_string(e.seat) +
               " tile=" + std::to_string(e.tile) + " turn=" + std::to_string(e.turn) + ">";
      });

  py::class_<GameResult>(m, "GameResult")
      .def_readonly("outcome", &GameResult::outcome)
      .def_readonly("winner", &GameResult::winner)
      .def_readonly("win_type", &GameResult::win_type)
      .def_readonly("finishing_tile", &GameResult::finishing_tile)
      .def_readonly("score_delta", &GameResult::score_delta)
      .def_readonly("turns", &GameResult::turns)
      .def_readonly("gosterge_shown_by", &GameResult::gosterge_shown_by);

  py::class_<Observation>(m, "Observation")
      .def_readonly("seat", &Observation::seat)
      .def_readonly("turn_seat", &Observation::turn_seat)
      .def_readonly("starting_seat", &Observation::starting_seat)
      .def_readonly("phase", &Observation::phase)
      .def_property_readonly("gosterge", [](const Observation& o) { return static_cast<int>(o.gosterge); })
      .def_property_readonly("okey", [](const Observation& o) { return static_cast<int>(o.okey); })
      .def_property_readonly("hand", [](const Observation& o) { return as_list(o.hand); })
      .def_property_readonly("discards",
                             [](const Observation& o) {
                               std::vector<std::vector<int>> out;
                               for (const auto& d : o.discards) out.emplace_back(d.begin(), d.end());
                               return out;
                             })
      .def_readonly("hand_sizes", &Observation::hand_sizes)
      .def_readonly("draw_pile_count", &Observation::draw_pile_count)
      .def_readonly("turn_index", &Observation::turn_index)
      .def_readonly("takeable_discard", &Observation::takeable_discard)
      .def_readonly("gosterge_shown", &Observation::gosterge_shown)
      .def_readonly("first_turn", &Observation::first_turn)
      .def_readonly("legal_actions", &Observation::legal_actions)
      .def_readonly("events", &Observation::events);

  // --- Oyun ---
  py::register_exception<IllegalAction>(m, "IllegalAction", PyExc_ValueError);

  py::class_<Game>(m, "Game")
      .def(py::init([](std::optional<RulesProfile> rules, std::uint64_t seed, int starting_seat,
                       int max_turns) { return Game(rules_or_default(rules), seed, starting_seat, max_turns); }),
           py::arg("rules"), py::arg("seed"), py::arg("starting_seat") = 0, py::arg("max_turns") = 1000)
      .def_property_readonly("turn_seat", &Game::turn_seat)
      .def_property_readonly("starting_seat", &Game::starting_seat)
      .def_property_readonly("phase", &Game::phase)
      .def_property_readonly("finished", &Game::finished)
      .def_property_readonly("gosterge", [](const Game& g) { return static_cast<int>(g.gosterge()); })
      .def_property_readonly("okey", [](const Game& g) { return static_cast<int>(g.okey()); })
      .def_property_readonly("turn_index", &Game::turn_index)
      .def_property_readonly("draw_pile_count", &Game::draw_pile_count)
      .def_property_readonly("result", &Game::result)
      .def("hand", [](const Game& g, int seat) { return as_list(g.hand(seat)); }, py::arg("seat"))
      .def("discards",
           [](const Game& g, int seat) {
             const auto& d = g.discards(seat);
             return std::vector<int>(d.begin(), d.end());
           },
           py::arg("seat"))
      .def("initial_hands",
           [](const Game& g) {
             std::vector<std::vector<int>> out;
             for (const auto& h : g.initial_hands()) out.push_back(as_list(h));
             return out;
           })
      .def("log", &Game::log, "Tam bilgili olay günlüğü (gizli çekişler dahil)")
      .def("legal_actions", &Game::legal_actions)
      .def("is_legal", &Game::is_legal, py::arg("seat"), py::arg("action"))
      .def("apply", &Game::apply, py::arg("seat"), py::arg("action"))
      .def("observe", &Game::observe, py::arg("seat"), py::arg("include_events") = false)
      .def("check_invariants", &Game::check_invariants);

  // --- Botlar ---
  py::class_<Bot, std::shared_ptr<Bot>>(m, "Bot")
      .def_property_readonly("name", &Bot::name)
      .def_property_readonly("needs_events", &Bot::needs_events)
      .def("act", &Bot::act, py::arg("obs"), py::arg("rng"));
  m.def(
      "make_bot", [](const std::string& spec) { return std::shared_ptr<Bot>(make_bot(spec)); },
      py::arg("spec"));

  m.def(
      "play_game",
      [](const std::vector<std::string>& specs, std::uint64_t deal_seed, int starting_seat,
         std::uint64_t bot_seed, std::optional<RulesProfile> rules, bool check_invariants, int max_turns) {
        auto bots = make_lineup(specs);
        RulesProfile r = rules_or_default(rules);
        py::gil_scoped_release release;
        return play_game(r, deal_seed, starting_seat, raw(bots), bot_seed, check_invariants, max_turns);
      },
      py::arg("bot_specs"), py::arg("deal_seed"), py::arg("starting_seat"), py::arg("bot_seed"),
      py::arg("rules") = py::none(), py::arg("check_invariants") = false, py::arg("max_turns") = 1000);

  m.def(
      "play_games",
      [](const std::vector<std::string>& specs,
         const std::vector<std::tuple<std::uint64_t, int, std::uint64_t>>& deals,
         std::optional<RulesProfile> rules, bool check_invariants, int max_turns) {
        auto bots = make_lineup(specs);
        RulesProfile r = rules_or_default(rules);
        std::vector<GameResult> out;
        out.reserve(deals.size());
        {
          py::gil_scoped_release release;  // arena iş parçacıkları paralel çalışabilsin
          for (const auto& [deal_seed, starting_seat, bot_seed] : deals)
            out.push_back(play_game(r, deal_seed, starting_seat, raw(bots), bot_seed, check_invariants,
                                    max_turns));
        }
        return out;
      },
      py::arg("bot_specs"), py::arg("deals"), py::arg("rules") = py::none(),
      py::arg("check_invariants") = false, py::arg("max_turns") = 1000,
      "deals: (deal_seed, starting_seat, bot_seed) listesi. GIL bırakılır.");

  // --- El çözücü (Katman 1) ---
  m.def(
      "solve_hand",
      [](const std::vector<int>& hand, int okey, std::optional<RulesProfile> rules) {
        return solution_to_dict(solve_hand(counts_from_list(hand), okey_arg(okey), rules_or_default(rules)));
      },
      py::arg("hand"), py::arg("okey"), py::arg("rules") = py::none(),
      "14/15 taşlık elin eksik sayısı, hedef el grupları, artanlar ve ıstaka dizilimi");
  m.def(
      "deficiency",
      [](const std::vector<int>& hand, int okey, std::optional<RulesProfile> rules) {
        return deficiency(counts_from_list(hand), okey_arg(okey), rules_or_default(rules));
      },
      py::arg("hand"), py::arg("okey"), py::arg("rules") = py::none());
  m.def(
      "deficiencies",
      [](const std::vector<std::vector<int>>& hands, const std::vector<int>& okeys,
         std::optional<RulesProfile> rules) {
        if (hands.size() != okeys.size()) throw py::value_error("hands ve okeys aynı uzunlukta olmalı");
        std::vector<TileCounts> counts;
        std::vector<Tile> ok;
        for (std::size_t i = 0; i < hands.size(); ++i) {
          counts.push_back(counts_from_list(hands[i]));
          ok.push_back(okey_arg(okeys[i]));
        }
        RulesProfile r = rules_or_default(rules);
        std::vector<int> out(hands.size());
        {
          py::gil_scoped_release release;
          for (std::size_t i = 0; i < hands.size(); ++i) out[i] = deficiency(counts[i], ok[i], r);
        }
        return out;
      },
      py::arg("hands"), py::arg("okeys"), py::arg("rules") = py::none(),
      "Toplu eksik sayısı (GIL bırakılır)");
  m.def(
      "improving_tiles",
      [](const std::vector<int>& hand, int okey, std::optional<RulesProfile> rules) {
        std::vector<int> out;
        for (Tile t : improving_tiles(counts_from_list(hand), okey_arg(okey), rules_or_default(rules)))
          out.push_back(t);
        return out;
      },
      py::arg("hand"), py::arg("okey"), py::arg("rules") = py::none());

  // --- Görünmeyen taş takibi ve karar motoru (Katman 2) ---
  py::class_<Tracker>(m, "Tracker")
      .def(py::init<int, int>(), py::arg("seat"), py::arg("initial_pile"))
      .def_static("from_observation", &Tracker::from_observation, py::arg("obs"),
                  "obs olaylarla alınmış olmalı: observe(seat, True)")
      .def("apply", &Tracker::apply, py::arg("event"))
      .def_property_readonly("seat", &Tracker::seat)
      .def_property_readonly("gosterge", &Tracker::gosterge)
      .def_property_readonly("draw_pile_count", &Tracker::draw_pile_count)
      .def_property_readonly("seen", [](const Tracker& t) { return counts_list(t.seen()); })
      .def(
          "unseen", [](const Tracker& t, const std::vector<int>& hand) { return counts_list(t.unseen(counts_from_list(hand))); },
          py::arg("hand"), "Taş tipi başına görünmeyen kopya sayısı (53 eleman)")
      .def("table_discards", [](const Tracker& t, int seat) { return tiles_list(t.table_discards(seat)); },
           py::arg("seat"))
      .def("known_in_hand", [](const Tracker& t, int seat) { return counts_list(t.known_in_hand(seat)); },
           py::arg("seat"))
      .def("taken_by", [](const Tracker& t, int seat) { return tiles_list(t.taken_by(seat)); }, py::arg("seat"));
  m.def("initial_pile_count", [](std::optional<RulesProfile> rules) { return initial_pile_count(rules_or_default(rules)); },
        py::arg("rules") = py::none());

  // --- Faz 4: rakip modeli ---
  m.attr("OPPONENT_FEATURE_COUNT") = kOpponentFeatureCount;
  m.attr("OPPONENT_RECORD_SIZE") = kOpponentRecordSize;
  m.def(
      "generate_opponent_dataset",
      [](const std::vector<std::string>& bot_pool, int games, std::uint64_t seed, double points_per_game,
         std::optional<RulesProfile> rules) {
        OpponentDatasetOptions o;
        o.bot_pool = bot_pool;
        o.games = games;
        o.seed = seed;
        o.points_per_game = points_per_game;
        const RulesProfile r = rules_or_default(rules);
        std::vector<std::uint8_t> data;
        {
          py::gil_scoped_release release;  // işçi süreçleri/iş parçacıkları paralel çalışabilsin
          data = generate_opponent_dataset(r, o);
        }
        return py::bytes(reinterpret_cast<const char*>(data.data()), data.size());
      },
      py::arg("bot_pool"), py::arg("games"), py::arg("seed"), py::arg("points_per_game") = 3.0,
      py::arg("rules") = py::none(),
      "Rakip modeli eğitim verisi: OPPONENT_RECORD_SIZE baytlık kayıtlar "
      "(özellikler, tutma hedefi, maske, eksik sayısı, bitiren taşlar).");

  py::class_<OpponentModel>(m, "OpponentModel")
      .def_static(
          "from_observation",
          [](const Observation& obs, int particles, std::uint64_t seed, bool use_behavior) {
            if (obs.rules == nullptr) throw py::value_error("gözlem bir oyundan alınmalı");
            OpponentModelParams p;
            p.particles = particles;
            p.seed = seed;
            p.use_behavior = use_behavior;
            return OpponentModel::from_observation(obs, p);
          },
          py::arg("obs"), py::arg("particles") = OpponentModelParams{}.particles, py::arg("seed") = 1,
          py::arg("use_behavior") = true)
      .def("apply", &OpponentModel::apply, py::arg("event"))
      .def("hold_probabilities",
           [](const OpponentModel& m) {
             const SeatTileProbs p = m.hold_probabilities();
             std::vector<std::vector<double>> out;
             for (const auto& row : p) out.emplace_back(row.begin(), row.end());
             return out;
           })
      .def("deficiency_at_most", &OpponentModel::deficiency_at_most, py::arg("seat"), py::arg("k"),
           py::arg("max_particles") = 64)
      .def_property_readonly("effective_sample_size", &OpponentModel::effective_sample_size)
      .def_property_readonly("particle_count", &OpponentModel::particle_count);

  m.def(
      "decide_v1",
      [](const Observation& obs, double w1, double w2, double w3, int margin) {
        if (obs.rules == nullptr) throw py::value_error("gözlem bir oyundan alınmalı");
        return decision_to_dict(decide_v1(obs, Tracker::from_observation(obs), params_from(w1, w2, w3, margin)));
      },
      py::arg("obs"), py::arg("w_deficiency") = EngineParams{}.w_deficiency,
      py::arg("w_ukeire") = EngineParams{}.w_ukeire, py::arg("w_danger") = EngineParams{}.w_danger,
      py::arg("take_margin") = EngineParams{}.take_margin,
      "Engine v1 kararı: hamle, gerekçe anahtarı, eksik/ilerleten ve atış adayları. obs olaylarla alınmalı.");

  m.def(
      "decide_v2",
      [](const Observation& obs, double w_danger, double wait_weight, double defense_threshold, bool live_ukeire) {
        if (obs.rules == nullptr) throw py::value_error("gözlem bir oyundan alınmalı");
        EngineV2Params p;
        p.base.w_danger = w_danger;
        p.wait_weight = wait_weight;
        p.defense_threshold = defense_threshold;
        p.live_ukeire = live_ukeire;
        return decision_to_dict(decide_v2(obs, p));
      },
      py::arg("obs"), py::arg("w_danger") = EngineV2Params{}.base.w_danger,
      py::arg("wait_weight") = EngineV2Params{}.wait_weight,
      py::arg("defense_threshold") = EngineV2Params{}.defense_threshold,
      py::arg("live_ukeire") = EngineV2Params{}.live_ukeire,
      "Engine v2 kararı (rakip modeli sinir ağıyla). obs olaylarla alınmalı.");

  m.def(
      "decide_v3",
      [](const Observation& obs, int candidates, int worlds, double z, bool use_model, double time_budget_ms,
         int threads, std::uint64_t seed) {
        if (obs.rules == nullptr) throw py::value_error("gözlem bir oyundan alınmalı");
        if (candidates < 1 || worlds < 1 || threads < 1) throw py::value_error("candidates, worlds, threads >= 1 olmalı");
        EngineV3Params p;
        p.candidates = candidates;
        p.z = z;
        p.use_model = use_model;
        p.mc.worlds = worlds;
        p.mc.time_budget_ms = time_budget_ms;
        p.mc.threads = threads;
        p.mc.seed = seed;
        std::vector<CandidateValue> values;
        Decision d;
        {
          py::gil_scoped_release release;
          d = decide_v3(obs, p, &values);
        }
        py::dict out = decision_to_dict(d);
        out["search"] = search_to_list(values);
        return out;
      },
      py::arg("obs"), py::arg("candidates") = EngineV3Params{}.candidates,
      py::arg("worlds") = EngineV3Params{}.mc.worlds, py::arg("z") = EngineV3Params{}.z,
      py::arg("use_model") = EngineV3Params{}.use_model, py::arg("time_budget_ms") = 0.0, py::arg("threads") = 1,
      py::arg("seed") = EngineV3Params{}.mc.seed,
      "Engine v3 kararı (v2 + düz Monte Carlo arama). 'search': aday değerleri (en iyiden kötüye; "
      "arama yapılmadıysa boş). time_budget_ms > 0 ise bütçe dolunca durur (en az 16 dünya).");

  m.def(
      "canonical_spec",
      [](const std::string& spec) {
        const EngineSpec e = parse_engine_spec(spec);
        return e.version == 1 ? to_spec(e.v1) : e.version == 2 ? to_spec(e.v2) : to_spec(e.v3);
      },
      py::arg("spec"),
      "Motor tanımının kanonik isimli biçimi (tüm anahtarlar). Örn. 'enginev2(w2=1.5)' → "
      "'enginev2(w1=100,w2=1.5,...)'. Geçersiz tanımda ValueError.");

  m.def(
      "decide",
      [](const Observation& obs, const std::string& spec) {
        if (obs.rules == nullptr) throw py::value_error("gözlem bir oyundan alınmalı");
        const EngineSpec e = parse_engine_spec(spec);
        std::vector<CandidateValue> values;
        Decision d;
        {
          py::gil_scoped_release release;
          d = decide(obs, e, &values);
        }
        py::dict out = decision_to_dict(d);
        out["search"] = search_to_list(values);
        return out;
      },
      py::arg("obs"), py::arg("spec") = "enginev2",
      "Motor tanımıyla karar (enginev1/2/3, isimli ya da eski biçim). 'search' yalnız v3'te dolu. "
      "obs olaylarla alınmalı.");

  m.def(
      "evaluate_actions",
      [](const Game& game, const std::vector<Action>& actions, const std::string& mode, int worlds, int threads,
         std::uint64_t seed) {
        if (worlds < 1 || threads < 1) throw py::value_error("worlds, threads >= 1 olmalı");
        EvalMode m;
        if (mode == "oracle") m = EvalMode::Oracle;
        else if (mode == "model") m = EvalMode::Model;
        else if (mode == "uniform") m = EvalMode::Uniform;
        else throw py::value_error("mode: oracle, model ya da uniform");
        MonteCarloParams mc;
        mc.worlds = worlds;
        mc.threads = threads;
        mc.seed = seed;
        std::vector<CandidateValue> values;
        {
          py::gil_scoped_release release;
          values = evaluate_actions(game, actions, m, mc);
        }
        return search_to_list(values);
      },
      py::arg("game"), py::arg("actions"), py::arg("mode") = "oracle", py::arg("worlds") = 1000,
      py::arg("threads") = 1, py::arg("seed") = 1,
      "Sırası gelen oyuncunun adaylarının beklenen puanı (hızlı politika rollout'ları, ortak rastgele "
      "sayılar). mode: 'oracle' (gerçek eller, deste karıştırılır), 'model' ya da 'uniform' (gözlemden "
      "örneklenen dünyalar). Sonuç en iyiden kötüye: [{action, mean, se, n}].");

  m.def(
      "time_decisions",
      [](const std::string& spec, const std::string& opponent, int games, std::uint64_t seed,
         std::optional<RulesProfile> rules) {
        if (games < 1) throw py::value_error("games >= 1 olmalı");
        const RulesProfile r = rules_or_default(rules);
        std::vector<double> ms;
        {
          py::gil_scoped_release release;
          auto me = make_bot(spec);
          std::array<std::unique_ptr<Bot>, kNumSeats> opp;
          for (int s = 1; s < kNumSeats; ++s) opp[s] = make_bot(opponent);
          for (int i = 0; i < games; ++i) {
            Game g(r, seed + static_cast<std::uint64_t>(i), i % kNumSeats);
            Rng rng(seed ^ (0x9E3779B97F4A7C15ULL * static_cast<std::uint64_t>(i + 1)));
            while (!g.finished()) {
              const int s = g.turn_seat();
              Bot& b = s == 0 ? *me : *opp[s];
              const Observation obs = g.observe(s, b.needs_events());
              Action a;
              if (s == 0) {
                const auto t0 = std::chrono::steady_clock::now();
                a = b.act(obs, rng);
                ms.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
              } else {
                a = b.act(obs, rng);
              }
              g.apply(s, a);
            }
          }
        }
        std::sort(ms.begin(), ms.end());
        double sum = 0.0;
        for (double x : ms) sum += x;
        auto q = [&](double p) { return ms[std::min(ms.size() - 1, static_cast<std::size_t>(p * ms.size()))]; };
        py::dict out;
        out["n"] = ms.size();
        out["mean_ms"] = sum / ms.size();
        out["p50_ms"] = q(0.5);
        out["p99_ms"] = q(0.99);
        out["max_ms"] = ms.back();
        return out;
      },
      py::arg("spec"), py::arg("opponent") = "enginev1", py::arg("games") = 20, py::arg("seed") = 1,
      py::arg("rules") = py::none(),
      "Botun karar süresi: koltuk 0'da spec, diğerlerinde opponent; her act() çağrısı ölçülür "
      "(tek iş parçacığı). {n, mean_ms, p50_ms, p99_ms, max_ms}.");

  m.def(
      "predict_opponent",
      [](const Observation& obs, int opp) {
        if (obs.rules == nullptr) throw py::value_error("gözlem bir oyundan alınmalı");
        if (opp == obs.seat || opp < 0 || opp >= kNumSeats) throw py::value_error("geçersiz rakip koltuğu");
        const OpponentFeatureBuilder fb(obs);
        const OpponentPrediction pr = predict_opponent(fb, opp);
        py::dict d;
        d["hold"] = std::vector<double>(pr.hold.begin(), pr.hold.end());
        d["deficiency"] = std::vector<double>(pr.deficiency.begin(), pr.deficiency.end());
        d["wait"] = std::vector<double>(pr.wait.begin(), pr.wait.end());
        d["close"] = pr.close();
        return d;
      },
      py::arg("obs"), py::arg("opp"),
      "Rakip modeli tahmini: tutma (53), eksik dağılımı (7), bitiren taş (53), yakınlık.");
}
