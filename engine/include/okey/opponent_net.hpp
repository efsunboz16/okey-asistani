#pragma once
// Faz 4B: rakip modeli sinir ağının C++ çıkarımı (docs/kararlar/0005-faz4-rakip-modeli.md).
//
// İki gizli katmanlı MLP (ReLU). Ağırlıklar engine/src/opponent_net_weights.cpp içinde gömülüdür;
// o dosyayı sim/ml/train_opponent.py üretir. Çıkarım çalışma zamanı kütüphanesi gerektirmez.

#include <array>
#include <cstdint>

#include "okey/opponent_features.hpp"

namespace okey {

struct OpponentPrediction {
  // Kesinlerle birleştirilmiş: bilinen -> 1, görünmeyen kopyası yok -> 0, diğerleri ağın tahmini.
  std::array<double, kNumTileTypes> hold{};
  // Eksik sayısı dağılımı: [0..5] tam, [6] = 6 ve üstü.
  std::array<double, 7> deficiency{};
  // Bitiren taş: rakibin 14'lük eli bu tipteki bir taşla bitebilir mi (alınacak atık için)?
  std::array<double, kNumTileTypes> wait{};
  // "Bitirmeye yakınlık": eksik sayısının en çok 1 olma olasılığı.
  double close() const { return deficiency[0] + deficiency[1]; }
};

// Bir rakip için tahmin. builder: aynı gözlemden kurulmuş özellik oluşturucu.
OpponentPrediction predict_opponent(const OpponentFeatureBuilder& builder, int opp);

// Ağ çıktısı: 53 tutma (sigmoid) + 7 eksik (softmax) + 53 bitiren (sigmoid).
inline constexpr int kOpponentNetOutputs = 2 * kNumTileTypes + 7;

// Ham ağ çıktısı (kesinlik maskesi uygulanmadan), testler için.
void opponent_net_forward(const OpponentFeatures& features, double* hold53, double* deficiency7, double* wait53);

// Gömülü ağın boyutları (kInput, kHidden).
int opponent_net_input_size();
int opponent_net_hidden_size();

namespace opponent_net_data {
extern const int kInput;
extern const int kHidden;
extern const int kOutput;
extern const std::uint32_t kMean[];
extern const std::uint32_t kInvStd[];
extern const std::uint32_t kW0[];
extern const std::uint32_t kB0[];
extern const std::uint32_t kW1[];
extern const std::uint32_t kB1[];
extern const std::uint32_t kW2[];
extern const std::uint32_t kB2[];
// Eğitimden altın örnekler: PyTorch çıktısı (kOpponentNetOutputs), C++ çıkarımı testi için.
extern const int kGoldenCount;
extern const std::uint8_t kGoldenFeatures[];
extern const std::uint32_t kGoldenOutput[];
}  // namespace opponent_net_data

}  // namespace okey
