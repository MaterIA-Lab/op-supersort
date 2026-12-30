// Correctness stress for lanesort_csr.hpp: empty/one-element rows, rows of every
// length 0..300, keys across the full uint32 range including 0 and UINT32_MAX.
// author: agent:claude-opus-5-5
#ifdef __AVX512F__
#include "lanesort_csr.hpp"
#else
#include "lanesort_avx2.hpp"
#endif
#include <algorithm>
#include <cstdio>
#include <random>
#include <vector>
int main() {
  std::mt19937_64 g(12345);
  size_t fails = 0, rowsChecked = 0;
  for (int trial = 0; trial < 200; ++trial) {
    size_t nrows = 1 + g() % 3000;
    std::vector<uint64_t> rp(nrows + 1, 0);
    std::vector<uint32_t> k, v;
    for (size_t r = 0; r < nrows; ++r) {
      size_t n = (g() % 4 == 0) ? g() % 301 : g() % 34;
      std::vector<uint32_t> row;
      while (row.size() < n) {
        uint32_t c; int sel = g() % 8;
        c = sel == 0 ? 0u : sel == 1 ? 0xFFFFFFFFu : sel == 2 ? 0xFFFFFFFEu : (uint32_t)g();
        if (std::find(row.begin(), row.end(), c) == row.end()) row.push_back(c);
      }
      for (uint32_t c : row) { k.push_back(c); v.push_back((uint32_t)g()); }
      rp[r + 1] = k.size();
    }
    for (int kv = 0; kv < 2; ++kv) for (int mid = 0; mid < 2; ++mid) {
      auto K = k, V = v;
#ifdef __AVX512F__
      if (kv) { if (mid) lanesort::sort_csr_kv_bf<uint64_t, true>(rp.data(), nrows, K.data(), V.data()); else lanesort::sort_csr_kv_bf<uint64_t, false>(rp.data(), nrows, K.data(), V.data()); }
      else { if (mid) lanesort::sort_csr_keys_bf<uint64_t, true>(rp.data(), nrows, K.data()); else lanesort::sort_csr_keys_bf<uint64_t, false>(rp.data(), nrows, K.data()); }
#else
      (void)mid; if (kv) lanesort2::sort_csr_kv(rp.data(), nrows, K.data(), V.data()); else lanesort2::sort_csr_keys(rp.data(), nrows, K.data());
#endif
      for (size_t r = 0; r < nrows; ++r) {
        std::vector<std::pair<uint32_t, uint32_t>> e, got;
        for (uint64_t i = rp[r]; i < rp[r + 1]; ++i) { e.push_back({k[i], v[i]}); got.push_back({K[i], kv ? V[i] : v[i]}); }
        std::sort(e.begin(), e.end());
        bool ok = true;
        for (size_t i = 0; i < e.size(); ++i) if (e[i].first != got[i].first || (kv && e[i].second != got[i].second)) ok = false;
        if (!kv) { std::vector<uint32_t> a, b; for (auto &x : e) a.push_back(x.first); for (auto &x : got) b.push_back(x.first); ok = (a == b); }
        rowsChecked++; if (!ok) fails++;
      }
    }
  }
  printf("rows checked %zu, failures %zu\n", rowsChecked, fails);
  return fails != 0;
}
