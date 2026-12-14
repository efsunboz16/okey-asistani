#include "okey/decision.hpp"

#include <algorithm>
#include <array>
#include <stdexcept>
#include <cmath>
#include <cstdlib>
#include <limits>

#include "okey/hand_solver.hpp"
#include "okey/opponent_net.hpp"

namespace okey {

namespace {

// Gruplamadaki değer: okey -> -1 (joker), sahte okey -> okeyin değeri.
int effective_value(Tile t, Tile okey) {
  if (t == okey) return -1;
  if (t == kFakeOkey) return okey;
  return t;
}

// İki değer arasındaki bağ (tehlike için): aynı değer, aynı renkte komşu (12-13-1 dahil),
// aynı renkte bir boşluklu, aynı sayı başka renk.
double relation(int va, int vb, bool wrap) {
  if (va == vb) return 1.0;
  const int ca = va / kNumNumbers, cb = vb / kNumNumbers;
  const int na = va % kNumNumbers + 1, nb = vb % kNumNumbers + 1;
  if (ca != cb) return na == nb ? 1.0 : 0.0;
  int d = std::abs(na - nb);
  if (wrap) {
    if (na == 1) d = std::min(d, 14 - nb);
    if (nb == 1) d = std::min(d, 14 - na);
  }
  if (d == 1) return 1.0;
  if (d == 2) return 0.5;
  return 0.0;
}

bool has(const std::vector<Action>& acts, const Action& a) {
  return std::find(acts.begin(), acts.end(), a) != acts.end();
}

std::string finish_key(WinType w) { return std::string("bitir_") + win_type_name(w); }

// 15'lik elden atış adaylarının ilerleten ağırlığı (v1: görünmeyen kopya sayısı). Eksik sayısı 15'lik elinkine
// eşit olan ikinci adaydan itibaren ortak süzgeç (improving_superset) kullanılır: sonuç aynıdır,
// denenecek taş tipi azalır.
class UkeireCalc {
 public:
  UkeireCalc(const TileCounts& hand15, Tile okey, const RulesProfile& rules, const TileCounts& unseen)
      : hand15_(hand15), okey_(okey), rules_(rules), unseen_(unseen), d15_(deficiency(hand15, okey, rules)) {}

  int d15() const { return d15_; }

  // x atılınca kalan 14'lük elin değeri; need > 0 ise need'e ulaşamayacağı anlaşılınca erken durur.
  int operator()(Tile x, int dx, int need) {
    TileCounts h14 = hand15_;
    --h14[x];
    const TileCounts* w = &unseen_;
    if (dx == d15_ && ++best_calls_ >= 2) {
      if (!has_mask_) {
        mask_ = improving_superset(hand15_, okey_, rules_, unseen_);
        has_mask_ = true;
      }
      w = &mask_;
    }
    return improving_weight(h14, okey_, rules_, *w, nullptr, need);
  }

 private:
  const TileCounts& hand15_;
  Tile okey_;
  const RulesProfile& rules_;
  const TileCounts& unseen_;
  int d15_;
  int best_calls_ = 0;
  bool has_mask_ = false;
  TileCounts mask_{};
};

}  // namespace

double simple_danger(Tile tile, const Tracker& tracker, Tile okey, const RulesProfile& rules) {
  const int v = effective_value(tile, okey);
  if (v < 0) return 0.0;
  const bool wrap = rules.gruplar.seri_12_13_1_gecerli;
  const TileCounts& known = tracker.known_in_hand(right_of(tracker.seat()));
  double score = 0.0;
  for (int t = 0; t < kNumTileTypes; ++t) {
    if (known[t] == 0) continue;
    const int u = effective_value(static_cast<Tile>(t), okey);
    if (u >= 0) score += known[t] * relation(v, u, wrap);
  }
  return score;
}

namespace {

// Kararın dışarıdan gelen girdileri: ilerleten ağırlıkları (ölçekli tam sayı) ve tip başına tehlike.
struct DecisionInputs {
  TileCounts weights{};  // ilerleten ağırlığı = Σ weights[u] / scale
  int scale = 1;
  std::array<double, kNumTileTypes> danger{};
};

DecisionInputs v1_inputs(const TileCounts& unseen, const Tracker& tracker, Tile okey, const RulesProfile& rules) {
  DecisionInputs in;
  in.weights = unseen;
  for (int t = 0; t < kNumTileTypes; ++t) in.danger[t] = simple_danger(static_cast<Tile>(t), tracker, okey, rules);
  return in;
}

std::vector<DiscardEval> evaluate_with(UkeireCalc& calc, const TileCounts& hand15, Tile okey,
                                       const RulesProfile& rules, const DecisionInputs& in,
                                       const EngineParams& params, const std::vector<Tile>& candidates) {
  std::vector<Tile> tiles = candidates;
  if (tiles.empty())
    for (int t = 0; t < kNumTileTypes; ++t)
      if (hand15[t] > 0) tiles.push_back(static_cast<Tile>(t));
  // Okey yalnızca başka seçenek yoksa aday.
  if (std::any_of(tiles.begin(), tiles.end(), [&](Tile t) { return t != okey; }))
    tiles.erase(std::remove(tiles.begin(), tiles.end(), okey), tiles.end());

  int total_weight = 0;
  for (auto c : in.weights) total_weight += c;
  const double w2 = params.w_ukeire / in.scale;  // ağırlık birimi başına

  std::vector<DiscardEval> evals;
  for (Tile t : tiles) {
    TileCounts h14 = hand15;
    --h14[t];
    DiscardEval e;
    e.tile = t;
    e.deficiency = deficiency(h14, okey, rules);
    e.danger = in.danger[t];
    e.score = -params.w_deficiency * e.deficiency + w2 * total_weight - params.w_danger * e.danger;
    evals.push_back(e);
  }
  // Umut verici adaylar önce: küçük eksik, az tehlike, büyük kimlik.
  std::sort(evals.begin(), evals.end(), [](const DiscardEval& a, const DiscardEval& b) {
    if (a.deficiency != b.deficiency) return a.deficiency < b.deficiency;
    if (a.danger != b.danger) return a.danger < b.danger;
    return a.tile > b.tile;
  });

  bool have_best = false;
  double best_score = 0.0;
  Tile best_tile = 0;
  for (auto& e : evals) {
    const double base = -params.w_deficiency * e.deficiency - params.w_danger * e.danger;
    if (have_best && (e.score < best_score || (e.score == best_score && e.tile < best_tile))) {
      e.ukeire = -1;  // üst sınırı bile en iyiyi geçemiyor
      continue;
    }
    int need = 0;
    if (have_best && w2 > 0)
      need = std::max(0, static_cast<int>(std::ceil((best_score - base) / w2 - 1e-9)));
    const int uk = calc(e.tile, e.deficiency, need);
    if (uk < need) {
      e.ukeire = -1;
      e.score = base + w2 * (need - 1);  // gerçek skorun üst sınırı (< en iyi)
      continue;
    }
    e.ukeire = (uk + in.scale / 2) / in.scale;
    e.score = base + w2 * uk;
    if (!have_best || e.score > best_score || (e.score == best_score && e.tile > best_tile)) {
      have_best = true;
      best_score = e.score;
      best_tile = e.tile;
    }
  }
  std::sort(evals.begin(), evals.end(), [](const DiscardEval& a, const DiscardEval& b) {
    if (a.score != b.score) return a.score > b.score;
    return a.tile > b.tile;
  });
  return evals;
}

}  // namespace

std::vector<DiscardEval> evaluate_discards(const TileCounts& hand15, Tile okey, const RulesProfile& rules,
                                           const TileCounts& unseen, const Tracker& tracker,
                                           const EngineParams& params, const std::vector<Tile>& candidates) {
  const DecisionInputs in = v1_inputs(unseen, tracker, okey, rules);
  UkeireCalc calc(hand15, okey, rules, in.weights);
  return evaluate_with(calc, hand15, okey, rules, in, params, candidates);
}

namespace {

Decision decide_core(const Observation& obs, const EngineParams& params, const DecisionInputs& in,
                     const char* danger_key) {
  const RulesProfile& rules = *obs.rules;
  const auto& acts = obs.legal_actions;
  Decision out;

  if (has(acts, Action::show_gosterge())) {
    out.action = Action::show_gosterge();
    out.explanation_key = "gosterge_goster";
    return out;
  }

  if (obs.phase == Phase::Draw) {
    const bool can_draw = has(acts, Action::draw_pile());
    const int t = obs.takeable_discard;
    const bool can_take = t >= 0 && has(acts, Action::take_discard(static_cast<Tile>(t)));
    auto take = [&](const char* key) {
      out.action = Action::take_discard(static_cast<Tile>(t));
      out.explanation_key = key;
      return out;
    };
    if (!can_take) {
      out.action = Action::draw_pile();
      out.explanation_key = "cek_desteden";
      return out;
    }
    if (!can_draw) return take("al_zorunlu");
    if (t == obs.okey) return take("al_okey");
    // Açıklama: iki seçeneğin skoru (−w1·eksik + w2·ilerleten). Alınca en iyi atıştan sonraki el,
    // çekince bugünkü el (tehlike çekme kararına girmez).
    auto explain_draw = [&](UkeireCalc& calc, const TileCounts& h15, int d0) {
      if (!params.explain) return;
      const double w2 = params.w_ukeire / in.scale;
      Alternative draw, takeo;
      draw.action = Action::draw_pile();
      draw.deficiency = d0;
      const int uk_draw = calc(static_cast<Tile>(t), d0, 0);
      draw.ukeire = (uk_draw + in.scale / 2) / in.scale;
      draw.value = -params.w_deficiency * d0 + w2 * uk_draw;
      takeo.action = Action::take_discard(static_cast<Tile>(t));
      int best_d = std::numeric_limits<int>::max(), best_uk = -1;
      for (int u = 0; u < kNumTileTypes; ++u) {
        if (h15[u] == 0 || u == t || u == obs.okey) continue;
        TileCounts h = h15;
        --h[u];
        best_d = std::min(best_d, deficiency(h, obs.okey, rules));
      }
      for (int u = 0; u < kNumTileTypes; ++u) {
        if (h15[u] == 0 || u == t || u == obs.okey) continue;
        TileCounts h = h15;
        --h[u];
        if (deficiency(h, obs.okey, rules) != best_d) continue;
        best_uk = std::max(best_uk, calc(static_cast<Tile>(u), best_d, 0));
      }
      takeo.deficiency = best_d;
      takeo.ukeire = (best_uk + in.scale / 2) / in.scale;
      takeo.value = -params.w_deficiency * best_d + w2 * best_uk;
      const bool took = out.action.type == ActionType::TakeDiscard;
      Alternative alt = took ? draw : takeo;
      out.value_kind = "skor";
      out.value = took ? takeo.value : draw.value;
      alt.delta = out.value - alt.value;
      out.alternatives = {alt};
    };
    TileCounts h15 = obs.hand;
    ++h15[t];
    if (!finish_options(h15, obs.okey, rules).empty()) {
      out.deficiency = 0;
      return take("al_bitiriyor");
    }
    // Taş alınınca masadan elime geçer: görünmeyen sayıları değişmez. Alınan taşın kendisi
    // atılamayabilir; atılabilse de onu atmak "almamak" ile aynı eli verir.
    UkeireCalc calc(h15, obs.okey, rules, in.weights);
    const int d0 = deficiency(obs.hand, obs.okey, rules);
    struct Option {
      Tile tile;
      int deficiency;
      double danger;
    };
    std::vector<Option> options;
    int best_d = std::numeric_limits<int>::max();
    for (int u = 0; u < kNumTileTypes; ++u) {
      if (h15[u] == 0 || u == t || u == obs.okey) continue;
      TileCounts h = h15;
      --h[u];
      const Option o{static_cast<Tile>(u), deficiency(h, obs.okey, rules), in.danger[u]};
      best_d = std::min(best_d, o.deficiency);
      options.push_back(o);
    }
    if (best_d < d0) {
      out.deficiency = best_d;
      take("al_eksik_azaliyor");
      explain_draw(calc, h15, d0);
      return out;
    }
    out.deficiency = d0;
    if (best_d == d0) {
      // Eksik aynı kalıyorsa: ilerleten görünmeyen taş en az take_margin artmalı.
      const int uk0 = calc(static_cast<Tile>(t), d0, 0);
      out.ukeire = (uk0 + in.scale / 2) / in.scale;
      std::sort(options.begin(), options.end(), [](const Option& a, const Option& b) {
        if (a.danger != b.danger) return a.danger < b.danger;
        return a.tile > b.tile;
      });
      const int need = uk0 + params.take_margin * in.scale;
      for (const auto& o : options) {
        if (o.deficiency != d0) continue;
        const int uk = calc(o.tile, o.deficiency, need);
        if (uk >= need) {
          out.ukeire = (uk + in.scale / 2) / in.scale;
          take("al_ilerleten_artiyor");
          explain_draw(calc, h15, d0);
          return out;
        }
      }
    }
    out.action = Action::draw_pile();
    out.explanation_key = "cek_desteden";
    explain_draw(calc, h15, d0);
    return out;
  }

  // Atış evresi: önce bitiş (en çok puanlı; okey atarak bitiş daha çok puan getirir).
  int best_points = -1;
  for (const auto& a : acts) {
    if (a.type != ActionType::Finish) continue;
    const WinType w = win_type(obs.hand, static_cast<Tile>(a.tile), obs.okey, rules);
    const int p = win_points(w, rules);
    if (p > best_points) {
      best_points = p;
      out.action = a;
      out.explanation_key = finish_key(w);
      out.deficiency = 0;
    }
  }
  if (best_points >= 0) return out;

  std::vector<Tile> candidates;
  for (const auto& a : acts)
    if (a.type == ActionType::Discard) candidates.push_back(static_cast<Tile>(a.tile));
  UkeireCalc calc(obs.hand, obs.okey, rules, in.weights);
  out.discards = evaluate_with(calc, obs.hand, obs.okey, rules, in, params, candidates);
  const DiscardEval& best = out.discards.front();
  out.action = Action::discard(best.tile);
  out.deficiency = best.deficiency;
  out.ukeire = best.ukeire;

  if (best.tile == obs.okey) {
    out.explanation_key = "at_zorunlu";
    return out;
  }
  // Gerekçe: tehlike terimi olmasa başka bir aday mı seçilirdi?
  const double best_plain = best.score + params.w_danger * best.danger;
  bool danger_changed = false, ukeire_decided = false;
  for (const auto& e : out.discards) {
    if (e.tile == best.tile) continue;
    const bool exact = e.ukeire >= 0 || params.w_ukeire == 0.0;
    if (!exact) continue;
    const double plain = e.score + params.w_danger * e.danger;
    if (plain > best_plain + 1e-9 || (std::abs(plain - best_plain) <= 1e-9 && e.tile > best.tile))
      danger_changed = true;
    if (e.deficiency == best.deficiency && e.ukeire >= 0 && e.ukeire < best.ukeire) ukeire_decided = true;
  }
  out.explanation_key = danger_changed ? danger_key : ukeire_decided ? "at_ilerleten_en_cok" : "at_en_az_eksik";
  if (!params.explain) return out;

  // Açıklama: ilk üç adayın skoru kesinleşene kadar budanmış adayları kesin hesapla. Budanmışların
  // skoru üst sınırdır; kesinleşince yalnız düşer, en iyi aday değişmez.
  const double w2 = params.w_ukeire / in.scale;
  for (bool changed = true; changed;) {
    changed = false;
    const std::size_t top = std::min<std::size_t>(3, out.discards.size());
    for (std::size_t i = 0; i < top; ++i) {
      DiscardEval& e = out.discards[i];
      if (e.ukeire >= 0) continue;
      const int uk = calc(e.tile, e.deficiency, 0);
      e.ukeire = (uk + in.scale / 2) / in.scale;
      e.score = -params.w_deficiency * e.deficiency - params.w_danger * e.danger + w2 * uk;
      changed = true;
    }
    if (changed)
      std::stable_sort(out.discards.begin(), out.discards.end(), [](const DiscardEval& a, const DiscardEval& b) {
        if (a.score != b.score) return a.score > b.score;
        return a.tile > b.tile;
      });
  }
  const DiscardEval& chosen = out.discards.front();
  out.value_kind = "skor";
  out.value = chosen.score;
  for (std::size_t i = 1; i < out.discards.size() && out.alternatives.size() < 2; ++i) {
    const DiscardEval& e = out.discards[i];
    Alternative a;
    a.action = Action::discard(e.tile);
    a.value = e.score;
    a.delta = out.value - e.score;
    a.deficiency = e.deficiency;
    a.ukeire = e.ukeire;
    out.alternatives.push_back(a);
  }
  return out;
}

}  // namespace

Decision decide_v1(const Observation& obs, const Tracker& tracker, const EngineParams& params) {
  const TileCounts unseen = tracker.unseen(obs.hand);
  return decide_core(obs, params, v1_inputs(unseen, tracker, obs.okey, *obs.rules), "at_tehlikeden_kacin");
}

Decision decide_v2(const Observation& obs, const EngineV2Params& params) {
  if (obs.rules == nullptr) throw std::invalid_argument("decide_v2: gözlem kural profili içermeli");
  const RulesProfile& rules = *obs.rules;
  const OpponentFeatureBuilder fb(obs);
  std::array<OpponentPrediction, kNumSeats> pred{};
  for (int s = 0; s < kNumSeats; ++s)
    if (s != obs.seat) pred[s] = predict_opponent(fb, s);

  DecisionInputs in;
  const TileCounts unseen = fb.tracker().unseen(obs.hand);
  if (params.live_ukeire) {
    in.scale = 4;
    for (int u = 0; u < kNumTileTypes; ++u) {
      double held = 0.0;
      for (int s = 0; s < kNumSeats; ++s)
        if (s != obs.seat && fb.uncertain(s, u)) held += pred[s].hold[u];
      const double live = std::max(0.0, unseen[u] - held);
      in.weights[u] = static_cast<std::uint8_t>(std::lround(live * in.scale));
    }
  } else {
    in.weights = unseen;
  }

  const auto& wait = pred[right_of(obs.seat)].wait;
  const double progress =
      std::clamp(1.0 - static_cast<double>(obs.draw_pile_count) / initial_pile_count(rules), 0.0, 1.0);
  const double late = 1.0 + params.danger_late * progress;
  for (int t = 0; t < kNumTileTypes; ++t) {
    in.danger[t] = late * (params.base.w_danger * simple_danger(static_cast<Tile>(t), fb.tracker(), obs.okey, rules) +
                           params.wait_weight * wait[t]);
    if (wait[t] > params.defense_threshold) in.danger[t] += kDefensePenalty;
  }
  EngineParams eff = params.base;
  eff.w_danger = 1.0;  // ağırlıklar tehlikenin içinde
  Decision out = decide_core(obs, eff, in, "at_tehlikeden_kacin");
  // Tehlikesiz en iyi aday savunma eşiğini aşıyorsa kararı savunma verdi.
  if (out.explanation_key == std::string("at_tehlikeden_kacin")) {
    const DiscardEval* plain_best = nullptr;
    for (const auto& e : out.discards) {
      if (e.ukeire < 0 && eff.w_ukeire != 0.0) continue;
      if (plain_best == nullptr || e.score + e.danger > plain_best->score + plain_best->danger + 1e-9)
        plain_best = &e;
    }
    if (plain_best != nullptr && wait[plain_best->tile] > params.defense_threshold)
      out.explanation_key = "at_savunma";
  }
  return out;
}

Action EngineBotV2::act(const Observation& obs, Rng&) {
  EngineV2Params p = params_;
  p.base.explain = false;  // açıklama kararı değiştirmez
  return decide_v2(obs, p).action;
}

Action EngineBotV1::act(const Observation& obs, Rng&) {
  EngineParams p = params_;
  p.explain = false;
  return decide_v1(obs, Tracker::from_observation(obs), p).action;
}

}  // namespace okey
