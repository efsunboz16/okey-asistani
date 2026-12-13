#pragma once
// Platformdan bağımsız, deterministik rastgele sayı üreteci (xoshiro256**,
// SplitMix64 ile tohumlanır). std::shuffle / std::uniform_int_distribution
// derleyiciye göre farklı sonuç verdiği için kullanılmaz: aynı seed her
// platformda aynı dağıtımı üretmelidir.

#include <array>
#include <cstdint>
#include <utility>
#include <vector>

namespace okey {

std::uint64_t splitmix64(std::uint64_t& state);

class Rng {
 public:
  explicit Rng(std::uint64_t seed);

  std::uint64_t next();
  // [0, n) aralığında yansız tam sayı; n > 0.
  std::uint32_t below(std::uint32_t n);
  // [0, 1) aralığında double.
  double uniform();

  template <class T>
  void shuffle(std::vector<T>& v) {
    for (std::size_t i = v.size(); i > 1; --i) {
      std::size_t j = below(static_cast<std::uint32_t>(i));
      std::swap(v[i - 1], v[j]);
    }
  }

 private:
  std::array<std::uint64_t, 4> s_{};
};

}  // namespace okey
