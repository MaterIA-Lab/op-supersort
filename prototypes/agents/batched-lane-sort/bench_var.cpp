// Variable-length row (CSR segment) sort benchmark. author: agent:claude-opus-5-5
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <vector>
#include <cmath>
#include <sched.h>
#include <immintrin.h>
#include "lane_sort_var.h"
#include "x86simdsort-static-incl.h"
#include "hwy/contrib/sort/vqsort.h"

static uint64_t splitmix(uint64_t& s) {
  uint64_t z = (s += 0x9E3779B97F4A7C15ull);
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
  return z ^ (z >> 31);
}
static void flush(const void* p, size_t bytes) {
  const char* c = (const char*)p;
  for (size_t i = 0; i < bytes; i += 64) _mm_clflushopt((void*)(c + i));
  _mm_mfence();
}
static double now_ms() {
  return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
using xv = zmm_vector<uint32_t>;
using xc = Comparator<xv, false>;
// strongest per-row horizontal reference: compile-time network dispatched by length
static inline void xss_net_any(uint32_t* a, size_t L) {
  if (L <= 1) return;
  if (L <= 64) sort_n_vec<xv, xc, 4>(a, (int)L);  // recurses to the smallest fitting size
  else x86simdsortStatic::qsort(a, L);
}
static inline void ins_sort(uint32_t* a, size_t n) {
  for (size_t i = 1; i < n; i++) { uint32_t x = a[i]; size_t j = i; while (j > 0 && a[j - 1] > x) { a[j] = a[j - 1]; j--; } a[j] = x; }
}
// Reference for mixed lengths: insertion sort up to INS_MAX keys, else the xss network / qsort.
static size_t g_ins_max = 8;
static inline void ins_or_net(uint32_t* a, size_t L) { if (L <= g_ins_max) ins_sort(a, L); else xss_net_any(a, L); }
// x86-simd-sort's 8-lane AVX2 network for rows of <= 8 keys, zmm networks above.
using yv = avx2_vector<uint32_t>;
using yc = Comparator<yv, false>;
static inline void xss_net_mixed(uint32_t* a, size_t L) {
  if (L <= 1) return;
  if (L <= 8) sort_n_vec<yv, yc, 1>(a, (int)L);
  else xss_net_any(a, L);
}
static inline void xss_q(uint32_t* a, size_t L) { if (L > 1) x86simdsortStatic::qsort(a, L); }

int main(int argc, char** argv) {
  std::string dist = argc > 1 ? argv[1] : "u64";  // u64: lengths uniform 1..64; geo16: geometric mean 16 capped 256; deg: Pareto-like
  size_t bytes = argc > 2 ? strtoull(argv[2], 0, 10) : (128ull << 20);
  uint64_t seed = argc > 3 ? strtoull(argv[3], 0, 10) : 271;
  int rounds = argc > 4 ? atoi(argv[4]) : 7;
  int cpu = argc > 5 ? atoi(argv[5]) : 2;
  size_t pfrows = getenv("PF_ROWS") ? strtoull(getenv("PF_ROWS"), 0, 10) : 16;
  size_t pfb = getenv("PF_BYTES") ? strtoull(getenv("PF_BYTES"), 0, 10) : 4096;
  if (getenv("INS_MAX")) g_ins_max = strtoull(getenv("INS_MAX"), 0, 10);
  if (getenv("PF_HINT")) lanesort::g_pf_hint = atoi(getenv("PF_HINT"));
  cpu_set_t cs; CPU_ZERO(&cs); CPU_SET(cpu, &cs); sched_setaffinity(0, sizeof cs, &cs);
  size_t N = bytes / 4;
  uint64_t s = seed;
  std::vector<uint64_t> off{0};
  while (true) {
    uint64_t L;
    double u = (splitmix(s) >> 11) * (1.0 / 9007199254740992.0);
    if (dist == "u64") L = 1 + (splitmix(s) % 64);
    else if (dist[0] == 'c') L = strtoull(dist.c_str() + 1, 0, 10);  // constant length (diagnostic)
    else if (dist[0] == 'r') { uint64_t lo = strtoull(dist.c_str() + 1, 0, 10); L = lo + (splitmix(s) % (lo + 1)); }  // uniform [lo, 2lo]
    else if (dist == "geo16") { L = 1 + (uint64_t)std::floor(std::log1p(-u) / std::log1p(-1.0 / 16)); if (L > 256) L = 256; }
    else { L = (uint64_t)std::floor(4.0 / std::pow(1.0 - u, 1.0 / 1.5)); if (L > 4096) L = 4096; }  // Pareto alpha 1.5, xmin 4
    if (off.back() + L > N) break;
    off.push_back(off.back() + L);
  }
  N = off.back(); size_t nrows = off.size() - 1;
  uint32_t* master = (uint32_t*)aligned_alloc(64, (N * 4 + 63) / 64 * 64);
  uint32_t* work = (uint32_t*)aligned_alloc(64, (N * 4 + 63) / 64 * 64);
  uint32_t* expect = (uint32_t*)aligned_alloc(64, (N * 4 + 63) / 64 * 64);
  for (size_t i = 0; i < N; i++) master[i] = (uint32_t)(splitmix(s) >> 32);
  memcpy(expect, master, N * 4);
  for (size_t r = 0; r < nrows; r++) std::sort(expect + off[r], expect + off[r + 1]);
  const uint64_t* O = off.data();
  struct M { const char* name; std::function<void(uint32_t*)> f; };
  std::vector<M> ms;
  ms.push_back({"xss", [&](uint32_t* a) { for (size_t r = 0; r < nrows; r++) xss_q(a + O[r], O[r + 1] - O[r]); }});
  ms.push_back({"vqsort", [&](uint32_t* a) { for (size_t r = 0; r < nrows; r++) hwy::VQSort(a + O[r], O[r + 1] - O[r], hwy::SortAscending()); }});
  ms.push_back({"xss-net", [&](uint32_t* a) { for (size_t r = 0; r < nrows; r++) xss_net_any(a + O[r], O[r + 1] - O[r]); }});
  ms.push_back({"xss-net-pf", [&](uint32_t* a) {
    size_t ahead = pfb / 4;
    for (size_t r = 0; r < nrows; r++) {
      const char* q = (const char*)(a + O[r] + ahead);
      size_t L = O[r + 1] - O[r];
      if (O[r] + ahead + L <= N) for (size_t o = 0; o < L * 4 + 63; o += 64) lanesort::pf(q + o);
      xss_net_any(a + O[r], L);
    } }});
  ms.push_back({"ins+xss-net", [&](uint32_t* a) { for (size_t r = 0; r < nrows; r++) ins_or_net(a + O[r], O[r + 1] - O[r]); }});
  ms.push_back({"xss-net8-pf", [&](uint32_t* a) {
    size_t ahead = pfb / 4;
    for (size_t r = 0; r < nrows; r++) {
      const char* q = (const char*)(a + O[r] + ahead);
      size_t L = O[r + 1] - O[r];
      if (O[r] + ahead + L <= N) for (size_t o = 0; o < L * 4 + 63; o += 64) lanesort::pf(q + o);
      xss_net_mixed(a + O[r], L);
    } }});
  ms.push_back({"std", [&](uint32_t* a) { for (size_t r = 0; r < nrows; r++) std::sort(a + O[r], a + O[r + 1]); }});
  ms.push_back({"lane-bin", [&](uint32_t* a) { lanesort::sort_rows(a, O, nrows, xss_net_any); }});
  ms.push_back({"lane-stream", [&](uint32_t* a) { lanesort::sort_rows_stream(a, O, nrows, xss_net_any, pfrows); }});
  ms.push_back({"lane-stream8", [&](uint32_t* a) { lanesort::sort_rows_stream8(a, O, nrows, xss_net_any, pfrows); }});
  std::vector<std::vector<double>> t(ms.size());
  for (int r = -1; r < rounds; r++)
    for (size_t k = 0; k < ms.size(); k++) {
      size_t m = (k + (r < 0 ? 0 : r)) % ms.size();
      memcpy(work, master, N * 4); flush(work, N * 4);
      double t0 = now_ms(); ms[m].f(work); double t1 = now_ms();
      if (memcmp(work, expect, N * 4) != 0) { printf("FAIL %s\n", ms[m].name); return 1; }
      if (r >= 0) t[m].push_back(t1 - t0);
    }
  for (size_t m = 0; m < ms.size(); m++) {
    std::sort(t[m].begin(), t[m].end());
    printf("hint=%d pfb=%zu pfrows=%zu dist=%s rows=%zu keys=%zu seed=%llu method=%s median_ms=%.4f min_ms=%.4f max_ms=%.4f samples=",
           lanesort::g_pf_hint, pfb, pfrows, dist.c_str(), nrows, N, (unsigned long long)seed, ms[m].name, t[m][t[m].size() / 2], t[m][0], t[m].back());
    for (double x : t[m]) printf("%.4f;", x);
    printf("\n");
  }
}
