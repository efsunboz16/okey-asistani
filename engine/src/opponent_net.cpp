#include "okey/opponent_net.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <vector>

namespace okey {

namespace {

using namespace opponent_net_data;

// Gömülü float32 bit desenlerini bir kez çözer.
struct Net {
  std::vector<float> mean, inv_std, w0, b0, w1, b1, w2, b2;

  static std::vector<float> decode(const std::uint32_t* bits, std::size_t n) {
    std::vector<float> out(n);
    std::memcpy(out.data(), bits, n * sizeof(float));
    return out;
  }

  Net() {
    if (kInput != kOpponentFeatureCount || kOutput != kOpponentNetOutputs)
      throw std::logic_error("rakip ağı: gömülü ağırlıklar özellik sayısıyla uyuşmuyor; yeniden eğitin");
    const auto in = static_cast<std::size_t>(kInput), hid = static_cast<std::size_t>(kHidden),
               out = static_cast<std::size_t>(kOutput);
    mean = decode(kMean, in);
    inv_std = decode(kInvStd, in);
    w0 = decode(kW0, hid * in);
    b0 = decode(kB0, hid);
    w1 = decode(kW1, hid * hid);
    b1 = decode(kB1, hid);
    w2 = decode(kW2, out * hid);
    b2 = decode(kB2, out);
  }
};

const Net& net() {
  static const Net n;
  return n;
}

// y = W·x + b, W [out × in] satır düzeninde.
void dense(const std::vector<float>& w, const std::vector<float>& b, const float* x, int in, int out, float* y,
           bool relu) {
  for (int o = 0; o < out; ++o) {
    const float* row = w.data() + static_cast<std::size_t>(o) * in;
    float acc = b[o];
    for (int i = 0; i < in; ++i) acc += row[i] * x[i];
    y[o] = relu ? std::max(acc, 0.0f) : acc;
  }
}

}  // namespace

int opponent_net_input_size() { return kInput; }
int opponent_net_hidden_size() { return kHidden; }

void opponent_net_forward(const OpponentFeatures& features, double* hold53, double* deficiency7, double* wait53) {
  const Net& n = net();
  std::vector<float> x(kInput), h0(kHidden), h1(kHidden), out(kOutput);
  for (int i = 0; i < kInput; ++i) x[i] = (static_cast<float>(features[i]) - n.mean[i]) * n.inv_std[i];
  dense(n.w0, n.b0, x.data(), kInput, kHidden, h0.data(), true);
  dense(n.w1, n.b1, h0.data(), kHidden, kHidden, h1.data(), true);
  dense(n.w2, n.b2, h1.data(), kHidden, kOutput, out.data(), false);
  for (int t = 0; t < kNumTileTypes; ++t) hold53[t] = 1.0 / (1.0 + std::exp(-static_cast<double>(out[t])));
  double mx = -1e300;
  for (int k = 0; k < 7; ++k) mx = std::max(mx, static_cast<double>(out[kNumTileTypes + k]));
  double z = 0.0;
  for (int k = 0; k < 7; ++k) z += deficiency7[k] = std::exp(out[kNumTileTypes + k] - mx);
  for (int k = 0; k < 7; ++k) deficiency7[k] /= z;
  for (int t = 0; t < kNumTileTypes; ++t)
    wait53[t] = 1.0 / (1.0 + std::exp(-static_cast<double>(out[kNumTileTypes + 7 + t])));
}

OpponentPrediction predict_opponent(const OpponentFeatureBuilder& builder, int opp) {
  OpponentPrediction p;
  opponent_net_forward(builder.features(opp), p.hold.data(), p.deficiency.data(), p.wait.data());
  const TileCounts& known = builder.tracker().known_in_hand(opp);
  for (int t = 0; t < kNumTileTypes; ++t)
    if (!builder.uncertain(opp, t)) p.hold[t] = known[t] > 0 ? 1.0 : 0.0;
  return p;
}

}  // namespace okey
