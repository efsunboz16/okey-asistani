#pragma once
// Bitiş denetimi (docs/kurallar.md madde 5 ve 7).

#include <cstdint>
#include <vector>

#include "okey/hand.hpp"
#include "okey/rules.hpp"

namespace okey {

enum class WinType : std::uint8_t { None = 0, Normal, OkeyAtarak, Cift, OkeyAtarakCift };

// Tüm taşlar (jokerler dahil) geçerli per/serilere ayrılabiliyor mu?
bool can_form_groups(const MeldView& view, const RulesProfile& rules);

// Taşlar tam olarak cift_sayisi çifte ayrılabiliyor mu?
bool can_form_pairs(const MeldView& view, const RulesProfile& rules);

// 15 taşlık elden `discard` bitiş taşı olarak atılırsa bitiş türü.
// Birden çok tür mümkünse en çok puan getireni döner (madde 7.7). Bitmiyorsa None.
WinType win_type(const TileCounts& hand15, Tile discard, Tile okey, const RulesProfile& rules);

// 15 taşlık elde bitiren tüm atışlar ve her birinin (en yüksek puanlı) bitiş türü.
// Sonuç, her taş tipi için win_type çağırmakla aynıdır ama çok daha hızlıdır:
// ön elemeden geçemeyen iki taş varsa normal bitiş hiç aranmaz.
struct FinishOption {
  Tile discard;
  WinType type;
};
std::vector<FinishOption> finish_options(const TileCounts& hand15, Tile okey, const RulesProfile& rules);

// Bitişte diğer oyuncuların her birinin kaybettiği puan.
int win_points(WinType type, const RulesProfile& rules);

const char* win_type_name(WinType type);

}  // namespace okey
