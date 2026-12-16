// Kill test: fixed-length segments. author: agent:claude-opus-5-5
#include "lanesort.hpp"
#include "x86simdsort-static-incl.h"
#include "hwy/contrib/sort/vqsort.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <string>
#include <sched.h>

static uint64_t sm_state;
static volatile int touch_mask_v = 0; static int touch_mask;
static inline uint64_t splitmix() { uint64_t z = (sm_state += 0x9E3779B97F4A7C15ull); z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull; z = (z ^ (z >> 27)) * 0x94D049BB133111EBull; return z ^ (z >> 31); }

static std::vector<uint8_t> evict(1ull << 30);
static void flush_caches() { for (size_t i = 0; i < evict.size(); i += 64) evict[i]++; }
static double now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

static void ins_sort(uint32_t *a, size_t n) { for (size_t i = 1; i < n; ++i) { uint32_t x = a[i]; size_t j = i; while (j && a[j - 1] > x) { a[j] = a[j - 1]; --j; } a[j] = x; } }
static void ins_sort_kv(uint32_t *a, uint32_t *v, size_t n) { for (size_t i = 1; i < n; ++i) { uint32_t x = a[i], y = v[i]; size_t j = i; while (j && a[j - 1] > x) { a[j] = a[j - 1]; v[j] = v[j - 1]; --j; } a[j] = x; v[j] = y; } }

int main(int argc, char **argv) {
  int L = atoi(argv[1]); size_t nnz = strtoull(argv[2], 0, 10); uint64_t seed = strtoull(argv[3], 0, 10);
  int kv = atoi(argv[4]); int reps = argc > 5 ? atoi(argv[5]) : 5; uint32_t ncols = 1u << 20;
  cpu_set_t cs; CPU_ZERO(&cs); CPU_SET(2, &cs); sched_setaffinity(0, sizeof cs, &cs);
  touch_mask = touch_mask_v;
  size_t nrows = nnz / L; nnz = nrows * L;
  std::vector<uint32_t> K0(nnz), V0(nnz), K(nnz), V(nnz), Ks(nnz), Vs(nnz);
  sm_state = seed;
  for (size_t r = 0; r < nrows; ++r) {
    uint32_t *row = &K0[r * L];
    for (int j = 0; j < L; ++j) { again: uint32_t c = splitmix() % ncols; for (int t = 0; t < j; ++t) if (row[t] == c) goto again; row[j] = c; }
  }
  for (size_t i = 0; i < nnz; ++i) V0[i] = (uint32_t)(i * 2654435761u);  // payload identifies origin
  // expected
  Ks = K0; Vs = V0;
  for (size_t r = 0; r < nrows; ++r) ins_sort_kv(&Ks[r * L], &Vs[r * L], L);
  struct M { const char *name; void (*f)(uint32_t *, uint32_t *, size_t, int); };
  std::vector<M> ms;
#define ROWLOOP(body) for (size_t r = 0; r < nrows; ++r) { uint32_t *k = keys + r * L; uint32_t *v = vals + r * L; (void)v; body; }
  ms.push_back({"xss_per_row", [](uint32_t *keys, uint32_t *vals, size_t nrows, int kv) { size_t L = 0; (void)L; }});
  ms.clear();
  static int gL; static size_t gR; gL = L; gR = nrows;
  ms.push_back({"xss_per_row", [](uint32_t *keys, uint32_t *vals, size_t, int kv) { size_t L = gL, nrows = gR; if (kv) { ROWLOOP(x86simdsortStatic::keyvalue_qsort(k, v, L)) } else { ROWLOOP(x86simdsortStatic::qsort(k, L)) } }});
  ms.push_back({"xss_net_exact", [](uint32_t *keys, uint32_t *vals, size_t, int kv) { size_t L = gL, nrows = gR;
    using KT = zmm_vector<uint32_t>; using CMP = Comparator<KT, false>;
    if (kv) {
      switch (L) {
#define KVC(X, M) case X: ROWLOOP((kvsort_n<KT, KT, M>(k, v, X))) break;
        KVC(4, 16) KVC(8, 16) KVC(16, 16) KVC(32, 32) KVC(64, 64)
      }
    } else {
      switch (L) {
#define KC(X, M) case X: ROWLOOP((sort_n<KT, CMP, M>(k, X))) break;
        KC(4, 16) KC(8, 16) KC(16, 16) KC(32, 32) KC(64, 64)
      }
    } }});
  ms.push_back({"vqsort_per_row", [](uint32_t *keys, uint32_t *vals, size_t, int kv) { size_t L = gL, nrows = gR; if (kv) { /* vqsort kv64: pack (key<<32|val) per row */ ROWLOOP({ uint64_t t[64]; for (size_t j = 0; j < L; ++j) t[j] = (uint64_t)k[j] << 32 | v[j]; hwy::VQSort(t, L, hwy::SortAscending()); for (size_t j = 0; j < L; ++j) { k[j] = t[j] >> 32; v[j] = (uint32_t)t[j]; } }) } else { ROWLOOP(hwy::VQSort(k, L, hwy::SortAscending())) } }});
  ms.push_back({"std_sort_per_row", [](uint32_t *keys, uint32_t *vals, size_t, int kv) { size_t L = gL, nrows = gR; if (kv) { ROWLOOP({ uint64_t t[64]; for (size_t j = 0; j < L; ++j) t[j] = (uint64_t)k[j] << 32 | v[j]; std::sort(t, t + L); for (size_t j = 0; j < L; ++j) { k[j] = t[j] >> 32; v[j] = (uint32_t)t[j]; } }) } else { ROWLOOP(std::sort(k, k + L)) } }});
  ms.push_back({"insertion_per_row", [](uint32_t *keys, uint32_t *vals, size_t, int kv) { size_t L = gL, nrows = gR; if (kv) { ROWLOOP(ins_sort_kv(k, v, L)) } else { ROWLOOP(ins_sort(k, L)) } }});
  ms.push_back({"touch_inplace", [](uint32_t *keys, uint32_t *vals, size_t nrows, int kv) { size_t n = nrows * gL; for (size_t i = 0; i + 16 <= n; i += 16) { _mm512_storeu_si512(keys + i, _mm512_xor_si512(_mm512_loadu_si512(keys + i), _mm512_set1_epi32(touch_mask))); if (kv) _mm512_storeu_si512(vals + i, _mm512_loadu_si512(vals + i)); } }});
  ms.push_back({"lane_batched", [](uint32_t *keys, uint32_t *vals, size_t nrows, int kv) {
    switch (gL) {
#define C(X) case X: if (kv) lanesort::sort_fixed_kv<X>(keys, vals, nrows); else lanesort::sort_fixed_keys<X>(keys, nrows); break;
      C(4) C(8) C(16) C(32) C(64)
      default: abort();
    } }});
  if (kv) ms.push_back({"lane_batched_kv64", [](uint32_t *keys, uint32_t *vals, size_t nrows, int kv) {
    switch (gL) {
#define C2(X) case X: lanesort::sort_fixed_kv64<X>(keys, vals, nrows); break;
      C2(4) C2(8) C2(16) C2(32) C2(64)
      default: abort();
    } }});
  // warm-up + reps with rotated order
  std::vector<std::vector<double>> t(ms.size());
  for (int rep = -1; rep < reps; ++rep) {
    for (size_t q = 0; q < ms.size(); ++q) {
      size_t mi = (q + (rep < 0 ? 0 : rep)) % ms.size();
      K = K0; V = V0; flush_caches();
      double t0 = now(); ms[mi].f(K.data(), V.data(), nrows, kv); double t1 = now();
      bool ok = std::string(ms[mi].name) == "touch_inplace" || K == Ks && (!kv || V == Vs);
      if (!ok) { printf("VERIFY FAIL %s\n", ms[mi].name); return 1; }
      if (rep >= 0) t[mi].push_back(t1 - t0);
    }
  }
  for (size_t m = 0; m < ms.size(); ++m) {
    auto s = t[m]; std::sort(s.begin(), s.end());
    printf("L=%d kv=%d seed=%llu nnz=%zu %-18s median_ms=%.3f min_ms=%.3f ns_per_row=%.2f raw=", L, kv, (unsigned long long)seed, nnz, ms[m].name, s[s.size() / 2] * 1e3, s[0] * 1e3, s[s.size() / 2] * 1e9 / nrows);
    for (double x : t[m]) printf("%.3f;", x * 1e3); printf("\n");
  }
}
