// Variable-length CSR row sort benchmark. author: agent:claude-opus-5-5
#ifdef __AVX512F__
#include "lanesort_csr.hpp"
using VT32 = zmm_vector<uint32_t>;
#else
#include "lanesort_avx2.hpp"
using VT32 = avx2_vector<uint32_t>;
#endif
#include "hwy/contrib/sort/vqsort.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <sched.h>
#include <thread>

static uint64_t sm;
static volatile int touch_vv = 0; static int touch_v;
static inline uint64_t rnd() { uint64_t z = (sm += 0x9E3779B97F4A7C15ull); z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull; z = (z ^ (z >> 27)) * 0x94D049BB133111EBull; return z ^ (z >> 31); }
static inline double urand() { return (rnd() >> 11) * (1.0 / 9007199254740992.0); }
static std::vector<uint8_t> evict(1ull << 30);
static void flush_caches() { for (size_t i = 0; i < evict.size(); i += 64) evict[i]++; }
static double now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

// Ablation control: same branch-free length-class queues as the candidate, but each
// queued row is sorted row-wise by x86-simd-sort's in-register network.
template <bool KV>
struct GroupedNet {
  static constexpr int NC = 6, CAP = 64;
  uint32_t *PK[NC][CAP]; uint32_t *PV[NC][CAP]; uint32_t N[NC][CAP]; int cnt[NC] = {0}; uint8_t tbl[33];
  GroupedNet() { for (int n = 0; n <= 32; ++n) tbl[n] = n <= 1 ? 0 : n <= 4 ? 1 : n <= 8 ? 2 : n <= 16 ? 3 : 4; }
  template <int M> void rows(int c) {
    using KT = VT32; using CMP = Comparator<KT, false>;
    for (int i = 0; i < cnt[c]; ++i) { if constexpr (KV) kvsort_n<KT, KT, M>(PK[c][i], PV[c][i], (int)N[c][i]); else sort_n<KT, CMP, M>(PK[c][i], (int)N[c][i]); }
  }
  void run(int c) {
    if (c == 0) return;
    if (c <= 3) rows<16>(c); else if (c == 4) rows<32>(c);
    else for (int i = 0; i < cnt[c]; ++i) { if constexpr (KV) x86simdsortStatic::keyvalue_qsort(PK[c][i], PV[c][i], (size_t)N[c][i]); else x86simdsortStatic::qsort(PK[c][i], (size_t)N[c][i]); }
  }
  inline void push(uint32_t *k, uint32_t *v, size_t n) {
    int c = n <= 32 ? tbl[n] : NC - 1; int i = cnt[c];
    PK[c][i] = k; if constexpr (KV) PV[c][i] = v; N[c][i] = (uint32_t)n;
    if (__builtin_expect(++i == CAP, 0)) { cnt[c] = i; run(c); i = 0; }
    cnt[c] = i;
  }
  void finish() { for (int c = 1; c < NC; ++c) if (cnt[c]) { run(c); cnt[c] = 0; } }
};

// Reference: rows grouped by exact length (2..16), each sorted by a scalar
// branch-free (cmov) Batcher network of exactly that length.
template <int N, bool KV>
static inline void scalar_net(uint32_t *k, uint32_t *v) {
  uint32_t a[N], b[N];
  for (int i = 0; i < N; ++i) { a[i] = k[i]; if constexpr (KV) b[i] = v[i]; }
#pragma GCC unroll 1024
  for (int c = 0; c < lanesort::Net<N>::C; ++c) {
    const int i = lanesort::Net<N>::pairs[c].first, j = lanesort::Net<N>::pairs[c].second;
    uint32_t x = a[i], y = a[j]; bool sw = x > y;
    a[i] = sw ? y : x; a[j] = sw ? x : y;
    if constexpr (KV) { uint32_t p = b[i], q = b[j]; b[i] = sw ? q : p; b[j] = sw ? p : q; }
  }
  for (int i = 0; i < N; ++i) { k[i] = a[i]; if constexpr (KV) v[i] = b[i]; }
}
template <bool KV, int TS = 16, bool PF = false>
struct ExactScalar {
  static constexpr int CAP = 64;
  uint32_t *PK[34][CAP]; uint32_t *PV[34][CAP]; uint32_t N[34][CAP]; int cnt[34] = {0};
  template <int M> void rows(int c) {
    using KT = VT32; using CMP = Comparator<KT, false>;
    constexpr int W = M <= 16 ? 16 : 32;
    for (int i = 0; i < cnt[c]; ++i) {
      if constexpr (M <= TS) scalar_net<M, KV>(PK[c][i], PV[c][i]);
      else if constexpr (KV) kvsort_n<KT, KT, W>(PK[c][i], PV[c][i], M); else sort_n<KT, CMP, W>(PK[c][i], M);
    }
  }
  void run(int c) {
    if (c > 16 && c <= 32 && TS < 17) {
      using KT = VT32; using CMP = Comparator<KT, false>;
      for (int i = 0; i < cnt[c]; ++i) { if constexpr (KV) kvsort_n<KT, KT, 32>(PK[c][i], PV[c][i], (int)N[c][i]); else sort_n<KT, CMP, 32>(PK[c][i], (int)N[c][i]); }
      return;
    }
    switch (c) {
      case 2: rows<2>(c); break; case 3: rows<3>(c); break; case 4: rows<4>(c); break; case 5: rows<5>(c); break;
      case 6: rows<6>(c); break; case 7: rows<7>(c); break; case 8: rows<8>(c); break; case 9: rows<9>(c); break;
      case 10: rows<10>(c); break; case 11: rows<11>(c); break; case 12: rows<12>(c); break; case 13: rows<13>(c); break;
      case 14: rows<14>(c); break; case 15: rows<15>(c); break; case 16: rows<16>(c); break;
      case 33: for (int i = 0; i < cnt[c]; ++i) { if constexpr (KV) x86simdsortStatic::keyvalue_qsort(PK[c][i], PV[c][i], (size_t)N[c][i]); else x86simdsortStatic::qsort(PK[c][i], (size_t)N[c][i]); } break;
      default: break;
    }
  }
  inline void push(uint32_t *k, uint32_t *v, size_t n) {
    int c = n <= 32 ? (int)n : 33; int i = cnt[c];
    if constexpr (PF) { _mm_prefetch((const char *)k, _MM_HINT_T0); if constexpr (KV) _mm_prefetch((const char *)v, _MM_HINT_T0); }
    PK[c][i] = k; PV[c][i] = v; N[c][i] = (uint32_t)n;
    if (__builtin_expect(++i == CAP, 0)) { cnt[c] = i; run(c); i = 0; }
    cnt[c] = i;
  }
  void finish() { for (int c = 2; c < 34; ++c) if (cnt[c]) { run(c); cnt[c] = 0; } }
};

static size_t NROWS;
static thread_local size_t TB = 0, TE = 0;  // row range of the calling thread
static int NTHREADS = 1; static int CPU_STRIDE = 1; static uint32_t NCOLS = 1u << 20;
static std::vector<uint64_t> RP;

static void ins_sort(uint32_t *a, size_t n) { for (size_t i = 1; i < n; ++i) { uint32_t x = a[i]; size_t j = i; while (j && a[j - 1] > x) { a[j] = a[j - 1]; --j; } a[j] = x; } }
static void ins_sort_kv(uint32_t *a, uint32_t *v, size_t n) { for (size_t i = 1; i < n; ++i) { uint32_t x = a[i], y = v[i]; size_t j = i; while (j && a[j - 1] > x) { a[j] = a[j - 1]; v[j] = v[j - 1]; --j; } a[j] = x; v[j] = y; } }

static void gen(const std::string &w, uint64_t seed, std::vector<uint32_t> &cols) {
  sm = seed * 0x1234567ull + 99;
  std::vector<std::vector<uint32_t>> rows;
  auto fill_uniform = [&](size_t nr, auto lenf) {
    RP.assign(nr + 1, 0); cols.clear();
    std::vector<uint32_t> tmp;
    for (size_t r = 0; r < nr; ++r) {
      size_t n = lenf(); tmp.clear();
      while (tmp.size() < n) { uint32_t c = rnd() % NCOLS; bool dup = false; for (uint32_t t : tmp) if (t == c) { dup = true; break; } if (!dup) tmp.push_back(c); }
      cols.insert(cols.end(), tmp.begin(), tmp.end()); RP[r + 1] = cols.size();
    }
    NROWS = nr;
  };
  std::string order = "";
  if (w.size() > 3 && (w.back() == 'S' || w.back() == 'R') && w.rfind("U16", 0) == 0) { order = w.substr(3); }
  if (w == "U32") fill_uniform(1u << 20, [] { return 1 + rnd() % 32; });
  else if (w.rfind("U16", 0) == 0) {
    fill_uniform((1u << 21) / (getenv("ROWS_DIV") ? atoi(getenv("ROWS_DIV")) : 1), [] { return 1 + rnd() % 16; });
    for (size_t r = 0; r < NROWS; ++r) { if (order == "S") std::sort(&cols[RP[r]], &cols[RP[r + 1]]); else if (order == "R") std::sort(&cols[RP[r]], &cols[RP[r + 1]], std::greater<uint32_t>()); }
  }
  else if (w == "F8") fill_uniform(1u << 21, [] { return (size_t)8; });
  else if (w == "F13") fill_uniform((1u << 20) + (1u << 19), [] { return (size_t)13; });
  else if (w == "F16") fill_uniform(1u << 20, [] { return (size_t)16; });
  else if (w == "F24") fill_uniform((1u << 19) + (1u << 18), [] { return (size_t)24; });
  else if (w == "P") fill_uniform(1u << 20, [] { double u = urand(); if (u < 1e-12) u = 1e-12; double x = std::ceil(2.0 / std::pow(u, 1.0 / 1.5)); return (size_t)std::min(x, 512.0); });
  else if (w == "RMAT") {
    const int scale = 20; const size_t nv = 1u << scale, ne = 16 * nv;
    std::vector<std::pair<uint32_t, uint32_t>> e(ne);
    for (size_t i = 0; i < ne; ++i) {
      uint32_t s = 0, t = 0;
      for (int b = 0; b < scale; ++b) { double u = urand(); int sb, tb; if (u < 0.57) sb = 0, tb = 0; else if (u < 0.76) sb = 0, tb = 1; else if (u < 0.95) sb = 1, tb = 0; else sb = 1, tb = 1; s |= sb << b; t |= tb << b; }
      e[i] = {s, t};
    }
    // permute vertex ids (Graph500 style) so high-degree vertices are scattered
    std::vector<uint32_t> perm(nv); for (size_t i = 0; i < nv; ++i) perm[i] = i;
    for (size_t i = nv - 1; i > 0; --i) std::swap(perm[i], perm[rnd() % (i + 1)]);
    std::vector<uint64_t> cnt(nv + 1, 0);
    for (auto &x : e) { x.first = perm[x.first]; x.second = perm[x.second]; cnt[x.first + 1]++; }
    for (size_t i = 0; i < nv; ++i) cnt[i + 1] += cnt[i];
    std::vector<uint32_t> adj(ne); std::vector<uint64_t> pos(cnt.begin(), cnt.end() - 1);
    for (auto &x : e) adj[pos[x.first]++] = x.second;  // edge (generation) order inside each row
    // remove duplicates per row, keep first occurrence order
    RP.assign(nv + 1, 0); cols.clear();
    std::vector<uint32_t> seen(nv, UINT32_MAX);
    for (size_t r = 0; r < nv; ++r) {
      for (uint64_t i = cnt[r]; i < cnt[r + 1]; ++i) { uint32_t c = adj[i]; if (seen[c] != r) { seen[c] = r; cols.push_back(c); } }
      RP[r + 1] = cols.size();
    }
    NROWS = nv;
  } else if (w.rfind("L2D", 0) == 0 || w.rfind("L3D", 0) == 0) {
    bool d3 = w[1] == '3', hash = w.find("HASH") != std::string::npos, nine = w == "L2D9";
    const int nx = d3 ? 128 : 1024, ny = d3 ? 128 : 1024, nz = d3 ? 64 : 1;
    const size_t n = (size_t)nx * ny * nz;
    // A: Laplacian stencil, rows sorted ascending
    std::vector<uint64_t> ap(n + 1, 0); std::vector<uint32_t> aj;
    for (int z = 0; z < nz; ++z) for (int y = 0; y < ny; ++y) for (int x = 0; x < nx; ++x) {
      size_t i = ((size_t)z * ny + y) * nx + x;
      if (nine) {
        for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx) { int xx = x + dx, yy = y + dy; if (xx >= 0 && xx < nx && yy >= 0 && yy < ny) aj.push_back((size_t)yy * nx + xx); }
        ap[i + 1] = aj.size(); continue;
      }
      if (d3 && z > 0) aj.push_back(i - (size_t)nx * ny);
      if (y > 0) aj.push_back(i - nx);
      if (x > 0) aj.push_back(i - 1);
      aj.push_back(i);
      if (x < nx - 1) aj.push_back(i + 1);
      if (y < ny - 1) aj.push_back(i + nx);
      if (d3 && z < nz - 1) aj.push_back(i + (size_t)nx * ny);
      ap[i + 1] = aj.size();
    }
    RP.assign(n + 1, 0); cols.clear();
    std::vector<uint32_t> mark(n, UINT32_MAX), row;
    const int bound = d3 ? 49 : 25; int hs = 1; while (hs < 2 * bound) hs <<= 1; int shift = 32 - __builtin_ctz(hs);
    std::vector<uint32_t> table(hs);
    for (size_t i = 0; i < n; ++i) {
      row.clear();
      if (!hash) {
        for (uint64_t a = ap[i]; a < ap[i + 1]; ++a) for (uint64_t b = ap[aj[a]]; b < ap[aj[a] + 1]; ++b) { uint32_t j = aj[b]; if (mark[j] != i) { mark[j] = i; row.push_back(j); } }
      } else {
        std::fill(table.begin(), table.end(), UINT32_MAX);
        for (uint64_t a = ap[i]; a < ap[i + 1]; ++a) for (uint64_t b = ap[aj[a]]; b < ap[aj[a] + 1]; ++b) {
          uint32_t j = aj[b]; uint32_t h = (uint32_t)(j * 0x9E3779B1u) >> shift;
          while (table[h] != UINT32_MAX && table[h] != j) h = (h + 1) & (hs - 1);
          table[h] = j;
        }
        for (int h = 0; h < hs; ++h) if (table[h] != UINT32_MAX) row.push_back(table[h]);
      }
      cols.insert(cols.end(), row.begin(), row.end()); RP[i + 1] = cols.size();
    }
    NROWS = n;
  } else { fprintf(stderr, "bad workload\n"); exit(1); }
}

// ---- double transpose (stable counting CSR->CSC->CSR), scratch charged ----
static void double_transpose(uint32_t *cols, uint32_t *vals, int kv) {
  size_t nnz = RP[NROWS];
  std::vector<uint64_t> cptr(NCOLS + 1, 0);
  std::vector<uint32_t> crow(nnz), cval(kv ? nnz : 0);
  for (size_t i = 0; i < nnz; ++i) cptr[cols[i] + 1]++;
  for (size_t c = 0; c < NCOLS; ++c) cptr[c + 1] += cptr[c];
  for (size_t r = 0; r < NROWS; ++r)
    for (uint64_t i = RP[r]; i < RP[r + 1]; ++i) { uint64_t d = cptr[cols[i]]++; crow[d] = r; if (kv) cval[d] = vals[i]; }
  // cptr[c] now = end of column c = start of c+1
  std::vector<uint64_t> wp(RP.begin(), RP.end() - 1);
  uint64_t start = 0;
  for (size_t c = 0; c < NCOLS; ++c) {
    uint64_t end = cptr[c];
    for (uint64_t i = start; i < end; ++i) { uint64_t d = wp[crow[i]]++; cols[d] = c; if (kv) vals[d] = cval[i]; }
    start = end;
  }
}

int main(int argc, char **argv) {
  std::string w = argv[1]; uint64_t seed = strtoull(argv[2], 0, 10); int kv = atoi(argv[3]); int reps = argc > 4 ? atoi(argv[4]) : 7;
  std::string only = argc > 5 ? argv[5] : "";
  cpu_set_t cs; CPU_ZERO(&cs); CPU_SET(2, &cs); sched_setaffinity(0, sizeof cs, &cs);
  touch_v = touch_vv;
  if (getenv("THREADS")) NTHREADS = atoi(getenv("THREADS"));
  if (getenv("CPU_STRIDE")) CPU_STRIDE = atoi(getenv("CPU_STRIDE"));
  std::vector<uint32_t> K0; gen(w, seed, K0);
  size_t nnz = K0.size();
  std::vector<uint32_t> V0(nnz), K(nnz), V(nnz), Ks(K0), Vs(nnz);
  for (size_t i = 0; i < nnz; ++i) V0[i] = (uint32_t)(i * 2654435761u + 12345);
  Vs = V0;
  size_t maxlen = 0, le32 = 0;
  for (size_t r = 0; r < NROWS; ++r) { size_t n = RP[r + 1] - RP[r]; maxlen = std::max(maxlen, n); if (n <= 32) le32 += n; ins_sort_kv(&Ks[RP[r]], &Vs[RP[r]], n); }
  fprintf(stderr, "# %s seed=%llu rows=%zu nnz=%zu mean_len=%.2f max_len=%zu nnz_in_rows_le32=%.3f\n", w.c_str(), (unsigned long long)seed, NROWS, nnz, (double)nnz / NROWS, maxlen, (double)le32 / nnz);
  struct M { const char *name; void (*f)(uint32_t *, uint32_t *, int); };
  std::vector<M> ms;
#define ROWLOOP(...) for (size_t r = TB; r < TE; ++r) { uint32_t *k = keys + RP[r]; uint32_t *v = vals + RP[r]; size_t L = RP[r + 1] - RP[r]; (void)v; if (L > 1) { __VA_ARGS__; } }
  ms.push_back({"xss_per_row", [](uint32_t *keys, uint32_t *vals, int kv) { if (kv) { ROWLOOP(x86simdsortStatic::keyvalue_qsort(k, v, L)) } else { ROWLOOP(x86simdsortStatic::qsort(k, L)) } }});
  ms.push_back({"xss_net_direct", [](uint32_t *keys, uint32_t *vals, int kv) {
    using KT = VT32; using CMP = Comparator<KT, false>;
    if (kv) { ROWLOOP({ if (L <= 16) kvsort_n<KT, KT, 16>(k, v, (int)L); else if (L <= 32) kvsort_n<KT, KT, 32>(k, v, (int)L); else if (L <= 64) kvsort_n<KT, KT, 64>(k, v, (int)L); else x86simdsortStatic::keyvalue_qsort(k, v, L); }) }
    else { ROWLOOP({ if (L <= 16) sort_n<KT, CMP, 16>(k, (int)L); else if (L <= 32) sort_n<KT, CMP, 32>(k, (int)L); else if (L <= 64) sort_n<KT, CMP, 64>(k, (int)L); else x86simdsortStatic::qsort(k, L); }) } }});
#ifdef __AVX512F__
  ms.push_back({"xss_net_ymm8", [](uint32_t *keys, uint32_t *vals, int kv) {
    using KT = VT32; using CMP = Comparator<KT, false>; using HT = ymm_vector<uint32_t>; using HCMP = Comparator<HT, false>;
    if (kv) { ROWLOOP({ if (L <= 8) kvsort_n<HT, HT, 8>(k, v, (int)L); else if (L <= 16) kvsort_n<KT, KT, 16>(k, v, (int)L); else if (L <= 32) kvsort_n<KT, KT, 32>(k, v, (int)L); else x86simdsortStatic::keyvalue_qsort(k, v, L); }) }
    else { ROWLOOP({ if (L <= 8) sort_n<HT, HCMP, 8>(k, (int)L); else if (L <= 16) sort_n<KT, CMP, 16>(k, (int)L); else if (L <= 32) sort_n<KT, CMP, 32>(k, (int)L); else x86simdsortStatic::qsort(k, L); }) } }});
#endif
  ms.push_back({"hybrid_ins8_net", [](uint32_t *keys, uint32_t *vals, int kv) {
    using KT = VT32; using CMP = Comparator<KT, false>;
    if (kv) { ROWLOOP({ if (L <= 8) ins_sort_kv(k, v, L); else if (L <= 16) kvsort_n<KT, KT, 16>(k, v, (int)L); else if (L <= 32) kvsort_n<KT, KT, 32>(k, v, (int)L); else x86simdsortStatic::keyvalue_qsort(k, v, L); }) }
    else { ROWLOOP({ if (L <= 8) ins_sort(k, L); else if (L <= 16) sort_n<KT, CMP, 16>(k, (int)L); else if (L <= 32) sort_n<KT, CMP, 32>(k, (int)L); else x86simdsortStatic::qsort(k, L); }) } }});
  ms.push_back({"global_vqsort", [](uint32_t *keys, uint32_t *vals, int kv) {
    size_t n = RP[NROWS];
    if (!kv) { std::vector<uint64_t> t(n); for (size_t r = 0; r < NROWS; ++r) for (uint64_t i = RP[r]; i < RP[r + 1]; ++i) t[i] = (uint64_t)r << 32 | keys[i];
      hwy::VQSort(t.data(), n, hwy::SortAscending()); for (size_t i = 0; i < n; ++i) keys[i] = (uint32_t)t[i]; }
    else { std::vector<hwy::K64V64> t(n); for (size_t r = 0; r < NROWS; ++r) for (uint64_t i = RP[r]; i < RP[r + 1]; ++i) { t[i].key = (uint64_t)r << 32 | keys[i]; t[i].value = vals[i]; }
      hwy::VQSort(t.data(), n, hwy::SortAscending()); for (size_t i = 0; i < n; ++i) { keys[i] = (uint32_t)t[i].key; vals[i] = (uint32_t)t[i].value; } } }});
  ms.push_back({"grouped_net_ctrl", [](uint32_t *keys, uint32_t *vals, int kv) {
    if (kv) { static thread_local GroupedNet<true> g; for (size_t r = TB; r < TE; ++r) g.push(keys + RP[r], vals + RP[r], RP[r + 1] - RP[r]); g.finish(); }
    else { static thread_local GroupedNet<false> g; for (size_t r = TB; r < TE; ++r) g.push(keys + RP[r], nullptr, RP[r + 1] - RP[r]); g.finish(); } }});
  ms.push_back({"scalar_net_exact_grouped", [](uint32_t *keys, uint32_t *vals, int kv) {
    if (kv) { static thread_local ExactScalar<true> g; for (size_t r = TB; r < TE; ++r) g.push(keys + RP[r], vals + RP[r], RP[r + 1] - RP[r]); g.finish(); }
    else { static thread_local ExactScalar<false> g; for (size_t r = TB; r < TE; ++r) g.push(keys + RP[r], vals + RP[r], RP[r + 1] - RP[r]); g.finish(); } }});
#define EXACTREF(NAME, TSV) ms.push_back({NAME, [](uint32_t *keys, uint32_t *vals, int kv) { \
    if (kv) { static thread_local ExactScalar<true, TSV> g; for (size_t r = TB; r < TE; ++r) g.push(keys + RP[r], vals + RP[r], RP[r + 1] - RP[r]); g.finish(); } \
    else { static thread_local ExactScalar<false, TSV> g; for (size_t r = TB; r < TE; ++r) g.push(keys + RP[r], vals + RP[r], RP[r + 1] - RP[r]); g.finish(); } }});
#define EXACTREFPF(NAME, TSV) ms.push_back({NAME, [](uint32_t *keys, uint32_t *vals, int kv) { \
    if (kv) { static thread_local ExactScalar<true, TSV, true> g; for (size_t r = TB; r < TE; ++r) g.push(keys + RP[r], vals + RP[r], RP[r + 1] - RP[r]); g.finish(); } \
    else { static thread_local ExactScalar<false, TSV, true> g; for (size_t r = TB; r < TE; ++r) g.push(keys + RP[r], vals + RP[r], RP[r + 1] - RP[r]); g.finish(); } }});
  EXACTREFPF("exact_scalar6_net_pf", 6)
  ms.push_back({"vqsort_per_row_pf", [](uint32_t *keys, uint32_t *vals, int kv) { if (kv) { std::vector<uint64_t> t(1024); ROWLOOP({ _mm_prefetch((const char *)(keys + RP[r + (r + 16 < TE ? 16 : 0)]), _MM_HINT_T0); _mm_prefetch((const char *)(vals + RP[r + (r + 16 < TE ? 16 : 0)]), _MM_HINT_T0); if (L > t.size()) t.resize(L); for (size_t j = 0; j < L; ++j) t[j] = (uint64_t)k[j] << 32 | v[j]; hwy::VQSort(t.data(), L, hwy::SortAscending()); for (size_t j = 0; j < L; ++j) { k[j] = t[j] >> 32; v[j] = (uint32_t)t[j]; } }) } else { ROWLOOP({ _mm_prefetch((const char *)(keys + RP[r + (r + 16 < TE ? 16 : 0)]), _MM_HINT_T0); hwy::VQSort(k, L, hwy::SortAscending()); }) } }});
  EXACTREF("exact_scalar4_net", 4) EXACTREF("exact_scalar6_net", 6) EXACTREF("exact_scalar8_net", 8) EXACTREF("exact_scalar12_net", 12)
  ms.push_back({"vqsort_per_row", [](uint32_t *keys, uint32_t *vals, int kv) { if (kv) { std::vector<uint64_t> t(1024); ROWLOOP({ if (L > t.size()) t.resize(L); for (size_t j = 0; j < L; ++j) t[j] = (uint64_t)k[j] << 32 | v[j]; hwy::VQSort(t.data(), L, hwy::SortAscending()); for (size_t j = 0; j < L; ++j) { k[j] = t[j] >> 32; v[j] = (uint32_t)t[j]; } }) } else { ROWLOOP(hwy::VQSort(k, L, hwy::SortAscending())) } }});
  ms.push_back({"std_sort_per_row", [](uint32_t *keys, uint32_t *vals, int kv) { if (kv) { std::vector<uint64_t> t(1024); ROWLOOP({ if (L > t.size()) t.resize(L); for (size_t j = 0; j < L; ++j) t[j] = (uint64_t)k[j] << 32 | v[j]; std::sort(t.data(), t.data() + L); for (size_t j = 0; j < L; ++j) { k[j] = t[j] >> 32; v[j] = (uint32_t)t[j]; } }) } else { ROWLOOP(std::sort(k, k + L)) } }});
  ms.push_back({"insertion_per_row", [](uint32_t *keys, uint32_t *vals, int kv) { if (kv) { ROWLOOP(ins_sort_kv(k, v, L)) } else { ROWLOOP(ins_sort(k, L)) } }});
  ms.push_back({"double_transpose", [](uint32_t *keys, uint32_t *vals, int kv) { double_transpose(keys, vals, kv); }});
#ifdef __AVX512F__
  ms.push_back({"lane_batched", [](uint32_t *keys, uint32_t *vals, int kv) { if (kv) lanesort::sort_csr_kv(RP.data() + TB, TE - TB, keys, vals); else lanesort::sort_csr_keys(RP.data() + TB, TE - TB, keys); }});
  ms.push_back({"lane_batched_pow2", [](uint32_t *keys, uint32_t *vals, int kv) { if (kv) lanesort::sort_csr_kv<uint64_t, false>(RP.data() + TB, TE - TB, keys, vals); else lanesort::sort_csr_keys<uint64_t, false>(RP.data() + TB, TE - TB, keys); }});
  ms.push_back({"lane_bf_pow2", [](uint32_t *keys, uint32_t *vals, int kv) { if (kv) lanesort::sort_csr_kv_bf<uint64_t, false>(RP.data() + TB, TE - TB, keys, vals); else lanesort::sort_csr_keys_bf<uint64_t, false>(RP.data() + TB, TE - TB, keys); }});
  ms.push_back({"lane_bf_pow2_pf", [](uint32_t *keys, uint32_t *vals, int kv) { if (kv) lanesort::sort_csr_kv_pf(RP.data() + TB, TE - TB, keys, vals); else lanesort::sort_csr_keys_pf(RP.data() + TB, TE - TB, keys); }});
  ms.push_back({"lane_bf_mid", [](uint32_t *keys, uint32_t *vals, int kv) { if (kv) lanesort::sort_csr_kv_bf<uint64_t, true>(RP.data() + TB, TE - TB, keys, vals); else lanesort::sort_csr_keys_bf<uint64_t, true>(RP.data() + TB, TE - TB, keys); }});
  ms.push_back({"diag_stream_touch", [](uint32_t *keys, uint32_t *vals, int kv) { size_t n = RP[TE]; __m512i z = _mm512_set1_epi32(touch_v); for (size_t i = RP[TB] & ~(size_t)15; i + 16 <= n; i += 16) { _mm512_storeu_si512(keys + i, _mm512_xor_si512(_mm512_loadu_si512(keys + i), z)); if (kv) _mm512_storeu_si512(vals + i, _mm512_xor_si512(_mm512_loadu_si512(vals + i), z)); } }});
#else
  ms.push_back({"lane_bf_pow2", [](uint32_t *keys, uint32_t *vals, int kv) { if (kv) lanesort2::sort_csr_kv(RP.data() + TB, TE - TB, keys, vals); else lanesort2::sort_csr_keys(RP.data() + TB, TE - TB, keys); }});
  ms.push_back({"diag_stream_touch", [](uint32_t *keys, uint32_t *vals, int kv) { size_t n = RP[TE]; __m256i z = _mm256_set1_epi32(touch_v); for (size_t i = RP[TB] & ~(size_t)7; i + 8 <= n; i += 8) { _mm256_storeu_si256((__m256i *)(keys + i), _mm256_xor_si256(_mm256_loadu_si256((__m256i *)(keys + i)), z)); if (kv) _mm256_storeu_si256((__m256i *)(vals + i), _mm256_xor_si256(_mm256_loadu_si256((__m256i *)(vals + i)), z)); } }});
#endif
  if (!only.empty()) { std::vector<M> m2; for (auto &m : ms) if (only.find(m.name) != std::string::npos) m2.push_back(m); ms = m2; }
  std::vector<std::vector<double>> t(ms.size());
  for (int rep = -1; rep < reps; ++rep)
    for (size_t q = 0; q < ms.size(); ++q) {
      size_t mi = (q + (rep < 0 ? 0 : rep)) % ms.size();
      K = K0; V = V0; if (!getenv("NOFLUSH")) flush_caches();
      double t0 = now();
      if (NTHREADS == 1) { TB = 0; TE = NROWS; ms[mi].f(K.data(), V.data(), kv); }
      else {
        std::vector<std::thread> th;
        for (int ti = 0; ti < NTHREADS; ++ti) th.emplace_back([&, ti] {
          cpu_set_t c2; CPU_ZERO(&c2); CPU_SET((ti * CPU_STRIDE) % 4, &c2); sched_setaffinity(0, sizeof c2, &c2);
          // split by nnz so threads get equal work
          size_t total = RP[NROWS], lo = total * ti / NTHREADS, hi = total * (ti + 1) / NTHREADS;
          TB = std::lower_bound(RP.begin(), RP.end() - 1, lo) - RP.begin();
          TE = ti == NTHREADS - 1 ? NROWS : (size_t)(std::lower_bound(RP.begin(), RP.end() - 1, hi) - RP.begin());
          ms[mi].f(K.data(), V.data(), kv); });
        for (auto &x : th) x.join();
      }
      double t1 = now();
      if (std::string(ms[mi].name).rfind("diag", 0) == 0) { if (rep >= 0) t[mi].push_back(t1 - t0); continue; }
      if (K != Ks || (kv && V != Vs)) { printf("VERIFY FAIL %s %s seed=%llu kv=%d\n", ms[mi].name, w.c_str(), (unsigned long long)seed, kv); return 1; }
      if (rep >= 0) t[mi].push_back(t1 - t0);
    }
  for (size_t m = 0; m < ms.size(); ++m) {
    auto s = t[m]; std::sort(s.begin(), s.end());
    printf("%s,%llu,%d,%s,%zu,%.4f,%.4f,", w.c_str(), (unsigned long long)seed, kv, ms[m].name, nnz, s[s.size() / 2] * 1e3, s[0] * 1e3);
    for (size_t i = 0; i < t[m].size(); ++i) printf("%s%.4f", i ? ";" : "", t[m][i] * 1e3); printf("\n");
  }
}
