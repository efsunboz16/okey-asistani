#pragma once
// Katman 1: kesin el çözücü (proje planı Faz 2, docs/kararlar/0003-faz2-el-cozucu.md).
//
// Eksik sayısı (deficiency): elin bitmiş bir 14'lük ele (W) uzaklığı, yani en az
// kaç taş değişimi (bir taş al + bir taş at) gerektiği:
//
//     d(El) = 14 - max |El ∩ W|
//
// W fiziksel olarak mümkün bir bitmiş eldir: her taş tipinden en çok 2, en çok 2
// okey (sahte okey okeyin değerindedir). W ya geçerli per/serilere ayrılır (normal
// yol) ya da cift_sayisi çiftten oluşur (çift yolu); d iki yolun en küçüğüdür.
// Görünmeyen taşlar burada hesaba katılmaz (Faz 3).
//
//  - 14'lük elde d = 0: el hazır (çekilen taşı atarak biter); d = 1: tek taşla biter.
//  - 15'lik elde d = 0: bitiren bir atış var (finish_options boş değildir).

#include <cstdint>
#include <vector>

#include "okey/hand.hpp"
#include "okey/rules.hpp"

namespace okey {

enum class GroupKind : std::uint8_t { Per, Seri, Cift };

struct GroupSlot {
  Tile value = 0;           // slotun etkin değeri (0..51); jokerle doluysa temsil ettiği değer
  int tile = -1;            // slotu dolduran eldeki fiziksel taş (joker = okey taşı); eksikse -1
  bool joker_only = false;  // eksik ve değerin iki kopyası da W'de başka yerde: yalnızca okey doldurur
};

struct SolvedGroup {
  GroupKind kind = GroupKind::Per;
  std::vector<GroupSlot> slots;  // seride konum sırası (12-13-1 dahil), perde renk sırası
  int missing() const;
  bool complete() const { return missing() == 0; }
};

// Çift yolu kapalıysa (ya da cift_sayisi*2 != 14) deficiency_pairs bu değeri alır.
constexpr int kNoPairsPath = 99;

struct HandSolution {
  int deficiency = 0;         // min(normal, çift)
  int deficiency_normal = 0;  // per/seri yolu
  int deficiency_pairs = kNoPairsPath;
  bool pairs_path = false;    // hedef el çift yolundan mı (eşitlikte normal yol seçilir)
  // Hedef el W'nin grupları (toplam 14 slot): önce tamamlanmışlar, sonra eksik
  // sayısına göre eksikliler; eldeki hiçbir taşı içermeyen dolgu grupları en sonda.
  std::vector<SolvedGroup> groups;
  // Elde olup W'de yer almayan taşlar (14'lük elde d, 15'likte d+1 tane).
  std::vector<Tile> leftovers;
};

// hand: 14 ya da 15 taş. Aksi halde std::invalid_argument.
HandSolution solve_hand(const TileCounts& hand, Tile okey, const RulesProfile& rules);
int deficiency(const TileCounts& hand, Tile okey, const RulesProfile& rules);
// deficiency(hand) < d mi? Bilinen eşikle arama; tam çözümden çok daha hızlıdır.
// Örneğin 15'lik elde has_deficiency_below(el, 1) <=> bitiren atış var.
bool has_deficiency_below(const TileCounts& hand, Tile okey, const RulesProfile& rules, int d);

// 14'lük el için ilerleten taşlar: eldeki kopya sayısı 2'den az olan ve gelirse
// (en iyi atışla) eksik sayısını düşüren fiziksel taş tipleri, artan sırada.
std::vector<Tile> improving_tiles(const TileCounts& hand14, Tile okey, const RulesProfile& rules);

// İlerleten taşların ağırlıklı toplamı: Σ weights[u] (u ilerletiyorsa). weights[u] = 0 olan
// tipler denenmez; ağırlık olarak görünmeyen kopya sayısı verilirse sonuç "ilerleten görünmeyen
// taş" sayısıdır. Her aday için tam çözüm yerine "eksik sayısı düşer mi" sorusu sorulur.
// d_out verilirse elin eksik sayısı yazılır. need > 0 ise: sonuç need'e ulaşamayacağı anlaşılınca
// erken durulur ve need'ten küçük bir değer döner (gerçek değer de need'ten küçüktür); need'e
// ulaşan sonuç her zaman kesindir.
int improving_weight(const TileCounts& hand14, Tile okey, const RulesProfile& rules, const TileCounts& weights,
                     int* d_out = nullptr, int need = 0);

// Birden çok atış adayının ilerleten ağırlığını hızlandırmak için ortak süzgeç. hand15: 15 taş.
// Dönen ağırlıklar weights'in kopyasıdır; yalnızca hand15[u] < 2 olan ve hand15'e eklenince eksik
// sayısını düşüren (16 taştan en iyi 14) tipler korunur, diğerleri 0 olur. Eksik sayısı 15'lik elinkiyle
// aynı olan her x atışı için improving_weight(hand15 - x, süzgeçli) == improving_weight(hand15 - x, weights):
// u, hand15 - x'i ilerletiyorsa d(hand15 + u) <= d(hand15 - x + u) < d(hand15 - x) = d(hand15) olur.
TileCounts improving_superset(const TileCounts& hand15, Tile okey, const RulesProfile& rules,
                              const TileCounts& weights);

// Istaka dizilimi: soldan sağa bloklar (aralarına boşluk konur). Önce tamamlanmış
// gruplar, sonra eksik gruplar (yalnızca eldeki taşları), en sağda artan taşlar.
std::vector<std::vector<Tile>> rack_layout(const HandSolution& solution);

}  // namespace okey
