#include "okey/hand_solver.hpp"

#include <algorithm>
#include <array>
#include <stdexcept>

namespace okey {

namespace {

constexpr int kTarget = 14;    // bitmiş elin taş (slot) sayısı
constexpr int kMaxOverflow = 2;  // W'de en çok 2 okey: değer kopyası aşımı en çok 2 olabilir

using ValueCounts = std::array<std::uint8_t, kNumNormalTypes>;

// Seri konumu (1..14; 14 = 13'ün ardından gelen 1) -> değer.
int value_at(int color, int pos) { return color * kNumNumbers + ((pos == 14 ? 1 : pos) - 1); }

// Değeri temsil eden fiziksel taş: okeyin değeri sahte okeyle temsil edilir.
Tile physical_of(int value, Tile okey) {
  return value == okey ? kFakeOkey : static_cast<Tile>(value);
}

int popcount4(unsigned m) { return static_cast<int>((m & 1) + ((m >> 1) & 1) + ((m >> 2) & 1) + ((m >> 3) & 1)); }

// Arama sırasında bir grup. Tutulan taşlar bit maskesiyle: seride konum biti,
// perde renk biti. Maskede olmayan slotlar eksiktir (çekilecek taş ya da joker).
struct Group {
  GroupKind kind = GroupKind::Per;
  int color = 0;          // seri rengi
  int number = 0;         // per sayısı
  int lo = 0, hi = 0;     // seri konum aralığı [lo, hi]
  unsigned colors = 0;    // per renk kümesi
  unsigned kept = 0;
  int size() const { return kind == GroupKind::Per ? popcount4(colors) : hi - lo + 1; }
};

// Yığın için sabit kapasiteli küçük dizi: aramada bellek ayırmayı önler. 14 slotta en
// fazla 14 / 3 grup olur; kapasite genel profiller için geniş tutuldu.
template <class T, std::size_t N>
class SmallVec {
 public:
  void push_back(const T& x) { data_[n_++] = x; }
  void pop_back() { --n_; }
  void clear() { n_ = 0; }
  std::size_t size() const { return n_; }
  T& operator[](std::size_t i) { return data_[i]; }
  const T& operator[](std::size_t i) const { return data_[i]; }
  const T* begin() const { return data_.data(); }
  const T* end() const { return data_.data() + n_; }

 private:
  std::array<T, N> data_{};
  std::size_t n_ = 0;
};

// Yapı sınıfı: bir grubun tutulan taşları ve slot sayısı. Eksik slotların somut
// değerleri (biçim: perde hangi renk, seride hangi yan) yalnızca yapraklarda seçilir.
struct Cls {
  GroupKind kind = GroupKind::Per;
  unsigned lone_forms = 0;  // tek taşlık grup: 1 = per biçimleri, 2 = seri biçimleri
  int color = 0, number = 0;
  unsigned kept = 0;  // per: renk maskesi; seri: konum maskesi
  int a = 0, b = 0;   // seri: tutulan en küçük/en büyük konum
  int slots = 0;
};

// Normal yol: tutulabilecek en çok taş (jokerler dahil, en çok 14).
//
// Arama, en küçük değerli kullanılmamış taştan başlar; o taş ya atılır (tüm
// kopyalarıyla) ya da onu içeren bir per/serinin en küçük tutulan taşı olur.
// Değiş-tokuş savı sayesinde bir serinin uçları arasındaki eldeki taşlar hep
// tutulur (başka gruptaki kopya yerine o grubun eksik slotu konabilir; değer
// çoklukları değişmez). Gruplar en kısa boylarıyla, yapı sınıfı olarak kurulur.
// İyileştiren bir yaprakta eksik slotların değerleri seçilir: değer çoklukları
// (tutulan + eksik) ikiyi aşarsa aşım jokerle karşılanır (toplam en çok 2), 14'e
// eksik kalan slotlar grupları uzatarak ya da yeni dolgu gruplarıyla tamamlanır.
//
// Sınır: her taşın kökteki elle hesaplanan en düşük "slot / tutulan taş" oranı
// (taş çıktıkça oran yalnızca artar). Kalan taşlar bu oranlarla kalan slotlara
// kesirli sırt çantası gibi yerleştirilir.
class NormalSearch {
 public:
  // floor: bilinen bir alt sınır (tutulan taş). Arama yalnızca ondan iyisini arar; bulamazsa
  // run() floor döner ve best_groups() boş kalır.
  NormalSearch(const MeldView& v, const RulesProfile& r, int floor = -1)
      : best_(floor),
        avail_(v.counts),
        jokers_(v.jokers),
        per_min_(r.gruplar.per_en_az),
        per_max_(std::min(r.gruplar.per_en_cok, kNumColors)),
        run_min_(r.gruplar.seri_en_az),
        max_pos_(r.gruplar.seri_12_13_1_gecerli ? 14 : 13) {
    init_costs();
  }

  int run() {
    dfs(0);
    return best_;
  }

  const std::vector<Group>& best_groups() const { return best_groups_; }
  const ValueCounts& best_usage() const { return best_usage_; }
  int best_fresh_slots() const { return best_fresh_; }

 private:
  // --- Sınır ---

  void init_costs() {
    std::array<double, kNumNormalTypes> cost;
    cost.fill(static_cast<double>(std::min(per_min_, run_min_)));  // tek başına
    for (int n = 1; n <= kNumNumbers; ++n) {
      int k = 0;
      for (int c = 0; c < kNumColors; ++c) k += avail_[value_at(c, n)] > 0;
      const double ratio = k >= per_min_ ? 1.0 : static_cast<double>(per_min_) / k;
      for (int c = 0; c < kNumColors; ++c)
        if (avail_[value_at(c, n)] > 0) cost[value_at(c, n)] = std::min(cost[value_at(c, n)], ratio);
    }
    for (int c = 0; c < kNumColors; ++c) {
      bool present[15] = {};
      for (int q = 1; q <= max_pos_; ++q) present[q] = avail_[value_at(c, q)] > 0;
      for (int lo = 1; lo <= max_pos_; ++lo) {
        int cnt = 0;
        for (int hi = lo; hi <= std::min(max_pos_, lo + kNumNumbers - 1); ++hi) {
          cnt += present[hi];
          const int len = hi - lo + 1;
          if (len < run_min_ || cnt == 0) continue;
          if (!present[hi] && len > run_min_) continue;  // [lo, hi-1] en az onun kadar iyi
          const double ratio = static_cast<double>(len) / cnt;
          for (int q = lo; q <= hi; ++q)
            if (present[q]) cost[value_at(c, q)] = std::min(cost[value_at(c, q)], ratio);
        }
      }
    }
    // Değerleri maliyet kovalarına ayır (artan).
    std::array<double, kNumNormalTypes> distinct;
    int nd = 0;
    for (int v = 0; v < kNumNormalTypes; ++v)
      if (avail_[v] > 0) distinct[nd++] = cost[v];
    std::sort(distinct.begin(), distinct.begin() + nd);
    nd = static_cast<int>(std::unique(distinct.begin(), distinct.begin() + nd) - distinct.begin());
    n_buckets_ = nd;
    for (int i = 0; i < nd; ++i) bucket_cost_[i] = distinct[i];
    for (int v = 0; v < kNumNormalTypes; ++v) {
      if (avail_[v] == 0) continue;
      bucket_of_[v] = static_cast<std::uint8_t>(std::lower_bound(distinct.begin(), distinct.begin() + nd, cost[v]) -
                                                distinct.begin());
      bucket_cnt_[bucket_of_[v]] += avail_[v];
    }
  }

  int bound() const {
    double budget = kTarget - slots_;
    double acc = 0;
    for (int i = 0; i < n_buckets_ && budget > 0; ++i) {
      const int n = bucket_cnt_[i];
      if (n == 0) continue;
      const double c = bucket_cost_[i];
      if (n * c <= budget) {
        acc += n;
        budget -= n * c;
      } else {
        acc += budget / c;
        break;
      }
    }
    return std::min(kTarget, kept_ + static_cast<int>(acc + 1e-9) + jokers_);
  }

  // --- Arama ---

  void take(int v) {
    --avail_[v];
    --bucket_cnt_[bucket_of_[v]];
    ++kusage_[v];
  }
  void untake(int v) {
    ++avail_[v];
    ++bucket_cnt_[bucket_of_[v]];
    --kusage_[v];
  }

  void dfs(int from) {
    if (bound() <= best_) return;
    int t = from;
    while (t < kNumNormalTypes && avail_[t] == 0) ++t;
    if (t == kNumNormalTypes) {
      leaf();
      return;
    }
    const int color = t / kNumNumbers;
    const int number = t % kNumNumbers + 1;

    take(t);
    try_sets(t, color, number);
    if (best_ < kTarget) try_runs(t, color, number);
    if (best_ < kTarget) try_lone(t, color, number);
    untake(t);
    if (best_ >= kTarget) return;

    // t'yi kullanma: kopyalar özdeş olduğundan hepsini birden bırak.
    const int n = avail_[t];
    avail_[t] = 0;
    bucket_cnt_[bucket_of_[t]] -= n;
    dfs(t + 1);
    avail_[t] = static_cast<std::uint8_t>(n);
    bucket_cnt_[bucket_of_[t]] += n;
  }

  void push(int t, const Cls& c, int kept) {
    if (slots_ + c.slots > kTarget) return;
    kept_ += kept;
    slots_ += c.slots;
    stack_.push_back(c);
    dfs(t);
    stack_.pop_back();
    slots_ -= c.slots;
    kept_ -= kept;
  }

  void try_sets(int t, int color, int number) {
    unsigned others = 0;
    for (int oc = 0; oc < kNumColors; ++oc)
      if (oc != color && avail_[value_at(oc, number)] > 0) others |= 1u << oc;
    // others'ın boş olmayan alt kümeleri, büyükten küçüğe.
    for (unsigned sub = others; sub != 0; sub = (sub - 1) & others) {
      const int k = 1 + popcount4(sub);
      if (k > per_max_) continue;
      for (int oc = 0; oc < kNumColors; ++oc)
        if (sub & (1u << oc)) take(value_at(oc, number));
      Cls c;
      c.kind = GroupKind::Per;
      c.color = color;
      c.number = number;
      c.kept = sub | (1u << color);
      c.slots = std::max(per_min_, k);
      push(t, c, k);
      for (int oc = 0; oc < kNumColors; ++oc)
        if (sub & (1u << oc)) untake(value_at(oc, number));
      if (best_ >= kTarget) return;
    }
  }

  // Seri sınıfı: [a, b] tutulan uçlar (p = t'nin konumu ucuyla dahil); aradaki eldeki taşlar tutulur.
  void emit_run(int t, int color, int a, int b, int p) {
    int taken[kNumNumbers];
    int n_taken = 0;
    Cls c;
    c.kind = GroupKind::Seri;
    c.color = color;
    c.a = a;
    c.b = b;
    c.kept = 1u << p;
    for (int q = a; q <= b; ++q) {
      if (q == p) continue;
      const int v = value_at(color, q);
      if (avail_[v] == 0) continue;
      take(v);
      taken[n_taken++] = v;
      c.kept |= 1u << q;
    }
    c.slots = std::max(run_min_, b - a + 1);
    push(t, c, 1 + n_taken);
    for (int i = 0; i < n_taken; ++i) untake(taken[i]);
  }

  void try_runs(int t, int color, int number) {
    // Olağan yön: t serinin en küçük tutulan taşı (konum p); e en büyük tutulan konum.
    const int p = number;
    for (int e = std::min(13, p + kNumNumbers - 1); e > p; --e) {
      if (avail_[value_at(color, e)] == 0) continue;
      emit_run(t, color, p, e, p);
      if (best_ >= kTarget) return;
    }
    // 12-13-1 yönü: t = 1, konum 14'te; s en küçük tutulan konum.
    if (number == 1 && max_pos_ == 14) {
      for (int s = 14 - (kNumNumbers - 1); s <= 13; ++s) {
        if (avail_[value_at(color, s)] == 0) continue;
        emit_run(t, color, s, 14, 14);
        if (best_ >= kTarget) return;
      }
    }
  }

  void try_lone(int t, int color, int number) {
    Cls c;
    c.color = color;
    c.number = number;
    if (per_min_ == run_min_) {
      c.lone_forms = 3;
      c.slots = per_min_;
      push(t, c, 1);
      return;
    }
    c.lone_forms = 1;
    c.slots = per_min_;
    push(t, c, 1);
    if (best_ >= kTarget) return;
    c.lone_forms = 2;
    c.slots = run_min_;
    push(t, c, 1);
  }

  // --- Yaprak: biçim seçimi, kopya aşımı ve dolgu ---

  void use(int v) {
    if (++usage_[v] > 2) ++overflow_;
  }
  void unuse(int v) {
    if (usage_[v]-- > 2) --overflow_;
  }

  void leaf() {
    const int total = std::min(kTarget, kept_ + jokers_);
    if (total <= best_) return;
    usage_ = kusage_;
    overflow_ = 0;
    concrete_.clear();
    if (assign(0, kTarget - slots_)) best_ = total;
  }

  // Bir sınıfın somut biçimleri (eksik slotlarıyla birlikte).
  int forms_of(const Cls& c, Group* out) const {
    int n = 0;
    auto add_set = [&](unsigned kept) {
      const int k = popcount4(kept);
      if (k >= per_min_) {
        Group g;
        g.kind = GroupKind::Per;
        g.number = c.number;
        g.colors = kept;
        g.kept = kept;
        out[n++] = g;
        return;
      }
      for (unsigned mask = 0; mask < 16; ++mask) {
        if ((mask & kept) != kept || popcount4(mask) != per_min_) continue;
        Group g;
        g.kind = GroupKind::Per;
        g.number = c.number;
        g.colors = mask;
        g.kept = kept;
        out[n++] = g;
      }
    };
    auto add_runs = [&](int a, int b, unsigned kept) {
      const int len = std::max(run_min_, b - a + 1);
      for (int lo = b - len + 1; lo <= a; ++lo) {
        const int hi = lo + len - 1;
        if (lo < 1 || hi > max_pos_) continue;
        Group g;
        g.kind = GroupKind::Seri;
        g.color = c.color;
        g.lo = lo;
        g.hi = hi;
        g.kept = kept;
        out[n++] = g;
      }
    };
    if (c.lone_forms == 0) {
      if (c.kind == GroupKind::Per)
        add_set(c.kept);
      else
        add_runs(c.a, c.b, c.kept);
      return n;
    }
    if (c.lone_forms & 1) add_set(1u << c.color);
    if (c.lone_forms & 2) {
      add_runs(c.number, c.number, 1u << c.number);
      if (c.number == 1 && max_pos_ == 14) add_runs(14, 14, 1u << 14);
    }
    return n;
  }

  int missing_values(const Group& g, int* out) const {
    int n = 0;
    if (g.kind == GroupKind::Per) {
      for (int oc = 0; oc < kNumColors; ++oc)
        if ((g.colors & (1u << oc)) && !(g.kept & (1u << oc))) out[n++] = value_at(oc, g.number);
    } else {
      for (int q = g.lo; q <= g.hi; ++q)
        if (!(g.kept & (1u << q))) out[n++] = value_at(g.color, q);
    }
    return n;
  }

  bool assign(std::size_t i, int r) {
    if (i == stack_.size()) return pad(r, 0);
    Group forms[32];
    const int nf = forms_of(stack_[i], forms);
    for (int f = 0; f < nf; ++f) {
      int miss[kNumNumbers];
      const int m = missing_values(forms[f], miss);
      for (int j = 0; j < m; ++j) use(miss[j]);
      bool ok = false;
      if (overflow_ <= kMaxOverflow) {
        concrete_.push_back(forms[f]);
        ok = assign(i + 1, r);
        concrete_.pop_back();
      }
      for (int j = 0; j < m; ++j) unuse(miss[j]);
      if (ok) return true;
    }
    return false;
  }

  // r slotu doldur: r >= en kısa seri ise yeni seri(ler), per boyundaysa yeni per
  // (kullanılmamış değerler her zaman bulunur); değilse mevcut grupları uzat.
  bool pad(int r, std::size_t from) {
    if (r == 0 || r >= run_min_ || (r >= per_min_ && r <= per_max_)) {
      best_groups_.assign(concrete_.begin(), concrete_.end());
      best_usage_ = usage_;
      best_fresh_ = r;
      return true;
    }
    for (std::size_t gi = from; gi < concrete_.size(); ++gi) {
      Group& g = concrete_[gi];
      if (g.kind == GroupKind::Per) {
        if (g.size() >= per_max_) continue;
        for (int oc = 0; oc < kNumColors; ++oc) {
          if (g.colors & (1u << oc)) continue;
          if (try_extend(r, gi, value_at(oc, g.number), [&] { g.colors |= 1u << oc; },
                         [&] { g.colors &= ~(1u << oc); }))
            return true;
        }
      } else {
        if (g.size() >= kNumNumbers) continue;
        if (g.lo > 1 && try_extend(r, gi, value_at(g.color, g.lo - 1), [&] { --g.lo; }, [&] { ++g.lo; }))
          return true;
        if (g.hi < max_pos_ && try_extend(r, gi, value_at(g.color, g.hi + 1), [&] { ++g.hi; }, [&] { --g.hi; }))
          return true;
      }
    }
    return false;
  }

  template <class Do, class Undo>
  bool try_extend(int r, std::size_t gi, int value, Do apply, Undo revert) {
    use(value);
    bool ok = false;
    if (overflow_ <= kMaxOverflow) {
      apply();
      ok = pad(r - 1, gi);
      revert();
    }
    unuse(value);
    return ok;
  }

  int best_;
  ValueCounts avail_;
  ValueCounts kusage_{};  // tutulan taşların değer çokluğu
  ValueCounts usage_{};   // yaprakta: tutulan + eksik slotlar
  int jokers_;
  int per_min_, per_max_, run_min_, max_pos_;
  int kept_ = 0;
  int slots_ = 0;
  int overflow_ = 0;
  std::array<std::uint8_t, kNumNormalTypes> bucket_of_{};
  std::array<int, kNumNormalTypes> bucket_cnt_{};
  std::array<double, kNumNormalTypes> bucket_cost_{};
  int n_buckets_ = 0;
  SmallVec<Cls, 8> stack_;
  SmallVec<Group, 8> concrete_;
  std::vector<Group> best_groups_;
  ValueCounts best_usage_{};
  int best_fresh_ = 0;
};

// --- Sertifika (hedef el) kurulumu ---

struct Built {
  std::vector<SolvedGroup> groups;
  int kept = 0;  // eldeki taşlarla dolu slot sayısı
};

// Eldeki jokerleri eksik slotlara yerleştir: önce kopya aşımı olan değerlere, sonra
// en az eksiği olan gruplara. Joker artarsa (tüm slotlar dolu) gerçek taşın yerine
// geçer; o taş artanlara düşer. Aşımın jokerle karşılanmayan kısmı joker_only olur.
void place_jokers(std::vector<SolvedGroup>& groups, int jokers, Tile okey, const ValueCounts& usage) {
  std::array<int, kNumNormalTypes> over{};
  for (int v = 0; v < kNumNormalTypes; ++v) over[v] = std::max(0, usage[v] - 2);
  for (auto& g : groups)
    for (auto& sl : g.slots)
      if (sl.tile < 0 && over[sl.value] > 0) {
        --over[sl.value];
        if (jokers > 0) {
          sl.tile = okey;
          --jokers;
        } else {
          sl.joker_only = true;
        }
      }
  auto open_slots = [](const SolvedGroup& g) {
    int m = 0;
    for (const auto& sl : g.slots) m += sl.tile < 0 && !sl.joker_only;
    return m;
  };
  while (jokers > 0) {
    SolvedGroup* target = nullptr;
    for (auto& g : groups) {
      const int m = open_slots(g);
      if (m > 0 && (!target || m < open_slots(*target))) target = &g;
    }
    if (!target) break;
    for (auto& sl : target->slots)
      if (sl.tile < 0 && !sl.joker_only) {
        sl.tile = okey;
        --jokers;
        break;
      }
  }
  // Slot kalmadıysa gerçek taşların yerine (sondaki gruptan başlayarak).
  for (auto g = groups.rbegin(); g != groups.rend() && jokers > 0; ++g)
    for (auto& sl : g->slots)
      if (jokers > 0 && sl.tile >= 0 && sl.tile != okey) {
        sl.tile = okey;
        --jokers;
      }
}

// Kullanım çokluğu ikiden az olan değerlerle r slotluk dolgu grupları ekle.
void add_fresh_groups(std::vector<SolvedGroup>& groups, int r, ValueCounts& usage, const RulesProfile& rules) {
  const int run_min = rules.gruplar.seri_en_az;
  const int max_pos = rules.gruplar.seri_12_13_1_gecerli ? 14 : 13;
  while (r > 0) {
    if (r < run_min) {  // per boyunda dolgu
      for (int n = 1; n <= kNumNumbers && r > 0; ++n) {
        int free_colors = 0;
        for (int c = 0; c < kNumColors; ++c) free_colors += usage[value_at(c, n)] < 2;
        if (free_colors < r) continue;
        SolvedGroup g;
        g.kind = GroupKind::Per;
        for (int c = 0; c < kNumColors && static_cast<int>(g.slots.size()) < r; ++c) {
          const int v = value_at(c, n);
          if (usage[v] >= 2) continue;
          ++usage[v];
          g.slots.push_back({static_cast<Tile>(v), -1, false});
        }
        groups.push_back(g);
        r = 0;
      }
      if (r > 0) throw std::logic_error("hand_solver: dolgu peri bulunamadı");
      break;
    }
    const int m = (r <= kNumNumbers) ? r : run_min;
    bool placed = false;
    for (int c = 0; c < kNumColors && !placed; ++c) {
      for (int lo = 1; lo + m - 1 <= max_pos && !placed; ++lo) {
        bool ok = true;
        for (int q = lo; q < lo + m && ok; ++q) ok = usage[value_at(c, q)] < 2;
        if (!ok) continue;
        SolvedGroup g;
        g.kind = GroupKind::Seri;
        for (int q = lo; q < lo + m; ++q) {
          const int v = value_at(c, q);
          ++usage[v];
          g.slots.push_back({static_cast<Tile>(v), -1, false});
        }
        groups.push_back(g);
        placed = true;
      }
    }
    if (!placed) throw std::logic_error("hand_solver: dolgu serisi bulunamadı");
    r -= m;
  }
}

Built build_normal(const NormalSearch& ns, int jokers, Tile okey, const RulesProfile& rules) {
  Built out;
  ValueCounts usage = ns.best_usage();
  for (const Group& g : ns.best_groups()) {
    SolvedGroup sg;
    sg.kind = g.kind;
    if (g.kind == GroupKind::Per) {
      for (int c = 0; c < kNumColors; ++c) {
        if (!(g.colors & (1u << c))) continue;
        const int v = value_at(c, g.number);
        const bool kept = (g.kept & (1u << c)) != 0;
        sg.slots.push_back({static_cast<Tile>(v), kept ? physical_of(v, okey) : -1, false});
      }
    } else {
      for (int q = g.lo; q <= g.hi; ++q) {
        const int v = value_at(g.color, q);
        const bool kept = (g.kept & (1u << q)) != 0;
        sg.slots.push_back({static_cast<Tile>(v), kept ? physical_of(v, okey) : -1, false});
      }
    }
    out.groups.push_back(std::move(sg));
  }
  add_fresh_groups(out.groups, ns.best_fresh_slots(), usage, rules);
  place_jokers(out.groups, jokers, okey, usage);
  return out;
}

// Çift yolu: tam çiftler, sonra teklerin çiftleri (ikinci taş eksik), sonra dolgu.
Built build_pairs(const MeldView& v, Tile okey, const RulesProfile& rules, bool joker_pair) {
  Built out;
  const int n_pairs = rules.cift.cift_sayisi - (joker_pair ? 1 : 0);
  const bool okey_completes = rules.cift.okey_cift_tamamlayabilir;
  ValueCounts used{};
  auto add_pair = [&](int value, int kept) {
    SolvedGroup g;
    g.kind = GroupKind::Cift;
    for (int i = 0; i < 2; ++i)
      g.slots.push_back({static_cast<Tile>(value), i < kept ? physical_of(value, okey) : -1, false});
    used[value] = 2;
    out.groups.push_back(std::move(g));
  };
  for (int k = 2; k >= 1; --k)
    for (int value = 0; value < kNumNormalTypes && static_cast<int>(out.groups.size()) < n_pairs; ++value)
      if (v.counts[value] == k) add_pair(value, k);
  for (int value = 0; value < kNumNormalTypes && static_cast<int>(out.groups.size()) < n_pairs; ++value)
    if (v.counts[value] == 0) add_pair(value, 0);

  int jokers = v.jokers;
  if (joker_pair) {
    SolvedGroup g;
    g.kind = GroupKind::Cift;
    for (int i = 0; i < 2; ++i) {
      GroupSlot sl{okey, -1, true};
      if (jokers > 0) {
        sl.tile = okey;
        sl.joker_only = false;
        --jokers;
      }
      g.slots.push_back(sl);
    }
    out.groups.push_back(std::move(g));
  }
  if (okey_completes) {
    // used[v] = 2 her çift için: aşım yok; jokerler eksik slotlara.
    place_jokers(out.groups, jokers, okey, used);
  }
  for (const auto& g : out.groups)
    for (const auto& sl : g.slots) out.kept += sl.tile >= 0;
  return out;
}

Built best_pairs(const MeldView& v, Tile okey, const RulesProfile& rules) {
  Built best = build_pairs(v, okey, rules, false);
  if (!rules.cift.okey_cift_tamamlayabilir && v.jokers > 0) {
    Built alt = build_pairs(v, okey, rules, true);
    if (alt.kept >= best.kept) best = std::move(alt);
  }
  return best;
}

// best_pairs(...).kept ile aynı sayı, hedef el kurmadan (sıcak yol için).
int pairs_kept(const MeldView& v, const RulesProfile& rules) {
  int full = 0, single = 0;
  for (auto c : v.counts) {
    full += c == 2;
    single += c == 1;
  }
  auto real = [&](int pairs) {
    const int f = std::min(full, pairs);
    return 2 * f + std::min(single, pairs - f);
  };
  const int n = rules.cift.cift_sayisi;
  if (rules.cift.okey_cift_tamamlayabilir) return std::min(kTarget, real(n) + v.jokers);
  int best = real(n);
  if (v.jokers > 0) best = std::max(best, real(n - 1) + std::min(v.jokers, 2));
  return best;
}

bool pairs_path_enabled(const RulesProfile& rules) {
  return rules.cift.cift_bitis_gecerli && rules.cift.cift_sayisi * 2 == kTarget;
}

}  // namespace

int SolvedGroup::missing() const {
  int m = 0;
  for (const auto& sl : slots) m += sl.tile < 0;
  return m;
}

HandSolution solve_hand(const TileCounts& hand, Tile okey, const RulesProfile& rules) {
  const int n = tile_count(hand);
  if (n != kTarget && n != kTarget + 1) throw std::invalid_argument("solve_hand: el 14 ya da 15 taş olmalı");
  for (auto c : hand)
    if (c > 2) throw std::invalid_argument("solve_hand: bir taş tipinden en çok 2 olabilir");

  const MeldView view = meld_view(hand, okey);
  NormalSearch ns(view, rules);
  const int kept_normal = ns.run();

  HandSolution sol;
  sol.deficiency_normal = kTarget - kept_normal;
  Built pairs;
  if (pairs_path_enabled(rules)) {
    pairs = best_pairs(view, okey, rules);
    if (pairs.kept != pairs_kept(view, rules)) throw std::logic_error("hand_solver: çift yolu sayımı tutarsız");
    sol.deficiency_pairs = kTarget - pairs.kept;
  }
  sol.pairs_path = sol.deficiency_pairs < sol.deficiency_normal;
  sol.deficiency = std::min(sol.deficiency_normal, sol.deficiency_pairs);

  Built chosen = sol.pairs_path ? std::move(pairs) : build_normal(ns, view.jokers, okey, rules);
  sol.groups = std::move(chosen.groups);
  std::stable_sort(sol.groups.begin(), sol.groups.end(), [](const SolvedGroup& a, const SolvedGroup& b) {
    auto rank = [](const SolvedGroup& g) {
      const int m = g.missing();
      return m == static_cast<int>(g.slots.size()) ? 1000 : m;  // dolgu grupları en sonda
    };
    return rank(a) < rank(b);
  });

  TileCounts rest = hand;
  for (const auto& g : sol.groups)
    for (const auto& sl : g.slots)
      if (sl.tile >= 0) --rest[sl.tile];
  sol.leftovers = tiles_of(rest);
  return sol;
}

int deficiency(const TileCounts& hand, Tile okey, const RulesProfile& rules) {
  const int n = tile_count(hand);
  if (n != kTarget && n != kTarget + 1) throw std::invalid_argument("deficiency: el 14 ya da 15 taş olmalı");
  const MeldView view = meld_view(hand, okey);
  NormalSearch ns(view, rules);
  int d = kTarget - ns.run();
  if (pairs_path_enabled(rules)) d = std::min(d, kTarget - pairs_kept(view, rules));
  return d;
}

namespace {

// deficiency(hand) < d mi? Bilinen alt sınırla arama: yalnızca daha iyisi aranır.
bool deficiency_below(const TileCounts& hand, Tile okey, const RulesProfile& rules, int d) {
  const MeldView view = meld_view(hand, okey);
  if (pairs_path_enabled(rules) && kTarget - pairs_kept(view, rules) < d) return true;
  NormalSearch ns(view, rules, kTarget - d);
  return ns.run() > kTarget - d;
}

// Ağırlığı sıfırdan büyük, eldeki kopyası 2'den az olan ve gelince eksiği düşüren tipler için f(u).
template <class F>
int for_each_improving(const TileCounts& hand14, Tile okey, const RulesProfile& rules, const TileCounts* weights,
                       F&& f) {
  if (tile_count(hand14) != kTarget) throw std::invalid_argument("ilerleten taşlar: el 14 taş olmalı");
  const int d0 = deficiency(hand14, okey, rules);
  if (d0 == 0) return d0;
  for (int u = 0; u < kNumTileTypes; ++u) {
    if (hand14[u] >= 2 || (weights && (*weights)[u] == 0)) continue;
    TileCounts h15 = hand14;
    ++h15[u];
    if (deficiency_below(h15, okey, rules, d0)) f(static_cast<Tile>(u));
  }
  return d0;
}

}  // namespace

bool has_deficiency_below(const TileCounts& hand, Tile okey, const RulesProfile& rules, int d) {
  const int n = tile_count(hand);
  if (n != kTarget && n != kTarget + 1) throw std::invalid_argument("deficiency: el 14 ya da 15 taş olmalı");
  if (d <= 0) return false;
  return deficiency_below(hand, okey, rules, d);
}

std::vector<Tile> improving_tiles(const TileCounts& hand14, Tile okey, const RulesProfile& rules) {
  std::vector<Tile> out;
  for_each_improving(hand14, okey, rules, nullptr, [&](Tile u) { out.push_back(u); });
  return out;
}

int improving_weight(const TileCounts& hand14, Tile okey, const RulesProfile& rules, const TileCounts& weights,
                     int* d_out, int need) {
  if (tile_count(hand14) != kTarget) throw std::invalid_argument("ilerleten taşlar: el 14 taş olmalı");
  const int d0 = deficiency(hand14, okey, rules);
  if (d_out) *d_out = d0;
  if (d0 == 0) return 0;
  int remaining = 0;
  for (int u = 0; u < kNumTileTypes; ++u)
    if (hand14[u] < 2) remaining += weights[u];
  int total = 0;
  for (int u = 0; u < kNumTileTypes; ++u) {
    if (hand14[u] >= 2 || weights[u] == 0) continue;
    if (total + remaining < need) return total;  // need'e ulaşılamaz
    remaining -= weights[u];
    TileCounts h15 = hand14;
    ++h15[u];
    if (deficiency_below(h15, okey, rules, d0)) total += weights[u];
  }
  return total;
}

TileCounts improving_superset(const TileCounts& hand15, Tile okey, const RulesProfile& rules,
                              const TileCounts& weights) {
  if (tile_count(hand15) != kTarget + 1) throw std::invalid_argument("ilerleten süzgeci: el 15 taş olmalı");
  const int d = deficiency(hand15, okey, rules);
  TileCounts out{};
  if (d == 0) return out;
  for (int u = 0; u < kNumTileTypes; ++u) {
    if (hand15[u] >= 2 || weights[u] == 0) continue;
    TileCounts h16 = hand15;
    ++h16[u];
    if (deficiency_below(h16, okey, rules, d)) out[u] = weights[u];
  }
  return out;
}

std::vector<std::vector<Tile>> rack_layout(const HandSolution& solution) {
  std::vector<std::vector<Tile>> blocks;
  for (const auto& g : solution.groups) {
    std::vector<Tile> block;
    for (const auto& sl : g.slots)
      if (sl.tile >= 0) block.push_back(static_cast<Tile>(sl.tile));
    if (!block.empty()) blocks.push_back(std::move(block));
  }
  if (!solution.leftovers.empty()) blocks.push_back(solution.leftovers);
  return blocks;
}

}  // namespace okey
