// Batcher odd-even merge sort network generated at compile time.
// author: agent:claude-opus-5-5
#pragma once
#include <array>
#include <utility>

namespace lanesort {

// ---- Batcher odd-even merge sort network, generated at compile time ----
template <int N> struct Net {
  static constexpr int count() {
    int c = 0;
    for (int p = 1; p < N; p <<= 1)
      for (int k = p; k >= 1; k >>= 1)
        for (int j = k % p; j <= N - 1 - k; j += 2 * k)
          for (int i = 0; i <= k - 1 && i <= N - j - k - 1; ++i)
            if ((i + j) / (2 * p) == (i + j + k) / (2 * p)) ++c;
    return c;
  }
  static constexpr int C = count();
  static constexpr std::array<std::pair<int, int>, C> make() {
    std::array<std::pair<int, int>, C> a{};
    int c = 0;
    for (int p = 1; p < N; p <<= 1)
      for (int k = p; k >= 1; k >>= 1)
        for (int j = k % p; j <= N - 1 - k; j += 2 * k)
          for (int i = 0; i <= k - 1 && i <= N - j - k - 1; ++i)
            if ((i + j) / (2 * p) == (i + j + k) / (2 * p))
              a[c++] = {i + j, i + j + k};
    return a;
  }
  static constexpr auto pairs = make();
};

}  // namespace lanesort
