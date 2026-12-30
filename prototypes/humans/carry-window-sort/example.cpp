// Build: see README.md. author: agent:claude-opus-5-5
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <random>
#include <vector>
#include "carry_window_sort.hpp"
int main() {
  // Event times that arrive slightly out of order: each is within about 16 places of its sorted position.
  const std::size_t n = 1 << 24;
  std::mt19937_64 rng(42);
  std::vector<std::uint32_t> t(n);
  for (std::size_t i = 0; i < n; i++) t[i] = static_cast<std::uint32_t>(4 * i + rng() % 64);
  std::vector<std::uint32_t> ref = t;
  std::sort(ref.begin(), ref.end());
  auto t0 = std::chrono::steady_clock::now();
  auto st = supersort::carry_window_sort(t.data(), n);
  double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
  std::printf("sorted %zu keys in %.1f ms (window %zu, repairs %zu, fallback %d): %s\n", n, ms, st.window, st.repairs,
              (int)st.fallback, t == ref ? "correct" : "WRONG");
  return t == ref ? 0 : 1;
}
