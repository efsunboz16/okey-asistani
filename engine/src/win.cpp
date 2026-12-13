#include "okey/win.hpp"

#include <algorithm>

namespace okey {

namespace {

// Tüm taşları gruplara ayıran kesin arama. En küçük kimlikli taş her zaman
// bir grupta yer almalıdır; onu içeren tüm per ve seri adayları denenir.
// Jokerler bir konumu, gerçek taş mevcut olsa bile doldurabilir (gerçek taş
// başka bir grupta gerekebilir). Sonda artan joker kalmamalıdır (madde 5.3, 7.1).
class GroupSearch {
 public:
  GroupSearch(const MeldView& v, const RulesProfile& r) : c_(v.counts), jokers_(v.jokers), r_(r) {}

  bool solve() {
    int t = -1;
    for (int i = 0; i < kNumNormalTypes; ++i) {
      if (c_[i] > 0) {
        t = i;
        break;
      }
    }
    if (t < 0) return jokers_ == 0;

    const int color = t / kNumNumbers;
    const int number = t % kNumNumbers + 1;
    --c_[t];
    bool ok = try_sets(color, number) || try_runs(color, number);
    ++c_[t];
    return ok;
  }

 private:
  static int id(int color, int position) {
    int number = (position == 14) ? 1 : position;  // 14 = 13'ün ardından gelen 1
    return color * kNumNumbers + (number - 1);
  }

  bool try_sets(int color, int number) {
    int others[3];
    int n_others = 0;
    for (int oc = 0; oc < kNumColors; ++oc) {
      if (oc != color && c_[id(oc, number)] > 0) others[n_others++] = oc;
    }
    for (int mask = 0; mask < (1 << n_others); ++mask) {
      int k = 0;
      for (int i = 0; i < n_others; ++i) k += (mask >> i) & 1;
      for (int j = 0; j <= jokers_ && 1 + k + j <= kNumColors; ++j) {
        int size = 1 + k + j;
        if (size < r_.gruplar.per_en_az || size > r_.gruplar.per_en_cok) continue;
        for (int i = 0; i < n_others; ++i)
          if ((mask >> i) & 1) --c_[id(others[i], number)];
        jokers_ -= j;
        bool ok = solve();
        jokers_ += j;
        for (int i = 0; i < n_others; ++i)
          if ((mask >> i) & 1) ++c_[id(others[i], number)];
        if (ok) return true;
      }
    }
    return false;
  }

  bool try_runs(int color, int number) {
    const bool wrap = r_.gruplar.seri_12_13_1_gecerli;
    const int max_pos = wrap ? 14 : 13;
    int anchors[2] = {number, 0};
    int n_anchors = 1;
    if (number == 1 && wrap) anchors[n_anchors++] = 14;

    for (int a = 0; a < n_anchors; ++a) {
      const int p = anchors[a];
      for (int s = std::max(1, p - (kNumNumbers - 1)); s <= p; ++s) {
        for (int e = p; e <= std::min(max_pos, s + kNumNumbers - 1); ++e) {
          if (e - s + 1 < r_.gruplar.seri_en_az) continue;
          int positions[kNumNumbers];
          int n_pos = 0;
          int missing = 0;
          for (int q = s; q <= e; ++q) {
            if (q == p) continue;
            positions[n_pos++] = id(color, q);
            if (c_[id(color, q)] == 0) ++missing;
          }
          if (missing > jokers_) continue;
          if (assign(positions, 0, n_pos, jokers_)) return true;
        }
      }
    }
    return false;
  }

  // pos[i..n) için gerçek taş ya da joker seç, sonra aramaya devam et.
  bool assign(const int* pos, int i, int n, int jokers_left) {
    if (i == n) {
      int saved = jokers_;
      jokers_ = jokers_left;
      bool ok = solve();
      jokers_ = saved;
      return ok;
    }
    const int tile = pos[i];
    if (c_[tile] > 0) {
      --c_[tile];
      bool ok = assign(pos, i + 1, n, jokers_left);
      ++c_[tile];
      if (ok) return true;
    }
    return jokers_left > 0 && assign(pos, i + 1, n, jokers_left - 1);
  }

  std::array<std::uint8_t, kNumNormalTypes> c_;
  int jokers_;
  const RulesProfile& r_;
};

// Hızlı ön eleme (gerekli koşul): hiçbir per ya da en kısa seri penceresine
// giremeyen ("yalnız") bir taş varsa el gruplara ayrılamaz. Taş çıkarmak ortakları
// yalnızca azaltır; bu yüzden büyük elde yalnız olan taş, her alt kümede de yalnızdır.
// Yalnız taş tiplerini sayar (stop_after'a ulaşınca durur); ilkini *first'e yazar.
int count_isolated(const MeldView& v, const RulesProfile& r, int stop_after, int* first) {
  int found = 0;
  const int j = v.jokers;
  const bool wrap = r.gruplar.seri_12_13_1_gecerli;
  const int max_pos = wrap ? 14 : 13;
  const int set_need = r.gruplar.per_en_az - 1;  // taşın kendisi dışında gereken
  const int run_len = r.gruplar.seri_en_az;
  auto count_at = [&](int color, int pos) -> int {
    if (pos < 1 || pos > max_pos) return -1;  // konum yok
    int number = (pos == 14) ? 1 : pos;
    return v.counts[color * kNumNumbers + (number - 1)];
  };
  for (int t = 0; t < kNumNormalTypes; ++t) {
    if (v.counts[t] == 0) continue;
    const int color = t / kNumNumbers;
    const int number = t % kNumNumbers + 1;

    int other_colors = 0;
    for (int oc = 0; oc < kNumColors; ++oc)
      if (oc != color && v.counts[oc * kNumNumbers + (number - 1)] > 0) ++other_colors;
    if (other_colors + j >= set_need) continue;

    bool run_ok = false;
    int anchors[2] = {number, 0};
    int n_anchors = (number == 1 && wrap) ? 2 : 1;
    if (n_anchors == 2) anchors[1] = 14;
    for (int a = 0; a < n_anchors && !run_ok; ++a) {
      const int p = anchors[a];
      for (int s = p - run_len + 1; s <= p && !run_ok; ++s) {
        int missing = 0;
        bool valid = true;
        for (int q = s; q < s + run_len; ++q) {
          if (q == p) continue;
          int c = count_at(color, q);
          if (c < 0) {
            valid = false;
            break;
          }
          if (c == 0) ++missing;
        }
        run_ok = valid && missing <= j;
      }
    }
    if (!run_ok) {
      if (found == 0 && first) *first = t;
      if (++found >= stop_after) return found;
    }
  }
  return found;
}

// Fiziksel taşın gruplamadaki değeri: okey -> -1 (joker), sahte okey -> okeyin değeri.
int effective_value(Tile t, Tile okey) {
  if (t == okey) return -1;
  if (t == kFakeOkey) return okey;
  return t;
}

}  // namespace

bool can_form_groups(const MeldView& view, const RulesProfile& rules) {
  if (count_isolated(view, rules, 1, nullptr) > 0) return false;
  GroupSearch search(view, rules);
  return search.solve();
}

std::vector<FinishOption> finish_options(const TileCounts& hand15, Tile okey, const RulesProfile& rules) {
  std::vector<FinishOption> out;
  // Normal bitiş için 15'lik elin yalnız taşları: ikiden fazlaysa hiçbir atış bitiremez;
  // tek yalnız taş (tek kopya) varsa yalnızca onu atmak bitirebilir.
  int isolated_type = -1;
  const int isolated = count_isolated(meld_view(hand15, okey), rules, 2, &isolated_type);
  for (int t = 0; t < kNumTileTypes; ++t) {
    if (hand15[t] == 0) continue;
    const Tile tile = static_cast<Tile>(t);
    TileCounts rest = hand15;
    --rest[t];
    const MeldView view = meld_view(rest, okey);
    const bool okey_discard = (tile == okey);

    WinType best = WinType::None;
    if (rules.cift.cift_bitis_gecerli && can_form_pairs(view, rules))
      best = okey_discard ? WinType::OkeyAtarakCift : WinType::Cift;
    const bool groups_possible =
        isolated == 0 || (isolated == 1 && effective_value(tile, okey) == isolated_type);
    if (groups_possible && can_form_groups(view, rules)) {
      WinType w = okey_discard ? WinType::OkeyAtarak : WinType::Normal;
      if (win_points(w, rules) > win_points(best, rules)) best = w;
    }
    if (best != WinType::None) out.push_back({tile, best});
  }
  return out;
}

bool can_form_pairs(const MeldView& view, const RulesProfile& rules) {
  int total = view.jokers;
  int singles = 0;
  for (auto c : view.counts) {
    total += c;
    singles += c % 2;
  }
  if (total != 2 * rules.cift.cift_sayisi) return false;
  if (rules.cift.okey_cift_tamamlayabilir)
    return singles <= view.jokers && (view.jokers - singles) % 2 == 0;
  // Okey yalnızca diğer okeyle çift olur.
  return singles == 0 && view.jokers % 2 == 0;
}

WinType win_type(const TileCounts& hand15, Tile discard, Tile okey, const RulesProfile& rules) {
  if (!is_valid_tile(discard) || hand15[discard] == 0) return WinType::None;
  TileCounts rest = hand15;
  --rest[discard];
  const MeldView view = meld_view(rest, okey);
  const bool okey_discard = (discard == okey);

  WinType best = WinType::None;
  auto consider = [&](WinType w) {
    if (win_points(w, rules) > win_points(best, rules)) best = w;
  };
  if (rules.cift.cift_bitis_gecerli && can_form_pairs(view, rules))
    consider(okey_discard ? WinType::OkeyAtarakCift : WinType::Cift);
  if (can_form_groups(view, rules)) consider(okey_discard ? WinType::OkeyAtarak : WinType::Normal);
  return best;
}

int win_points(WinType type, const RulesProfile& rules) {
  switch (type) {
    case WinType::Normal:
      return rules.puanlama.normal_bitis;
    case WinType::OkeyAtarak:
      return rules.puanlama.okey_atarak_bitis;
    case WinType::Cift:
      return rules.puanlama.cift_bitis;
    case WinType::OkeyAtarakCift:
      return rules.puanlama.okey_atarak_cift_bitis;
    case WinType::None:
      break;
  }
  return 0;
}

const char* win_type_name(WinType type) {
  switch (type) {
    case WinType::Normal:
      return "normal";
    case WinType::OkeyAtarak:
      return "okey_atarak";
    case WinType::Cift:
      return "cift";
    case WinType::OkeyAtarakCift:
      return "okey_atarak_cift";
    case WinType::None:
      break;
  }
  return "yok";
}

}  // namespace okey
