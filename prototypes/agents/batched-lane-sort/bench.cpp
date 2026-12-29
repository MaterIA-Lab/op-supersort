// Kill-test harness for batched lane sorting of equal-length uint32 segments.
// author: agent:claude-opus-5-5
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <functional>
#include <thread>
#include <sched.h>
#include <immintrin.h>
#include "lane_sort.h"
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
  return std::chrono::duration<double, std::milli>(
             std::chrono::steady_clock::now().time_since_epoch()).count();
}
static void ins_sort(uint32_t* a, size_t n) {
  for (size_t i = 1; i < n; i++) {
    uint32_t x = a[i]; size_t j = i;
    while (j > 0 && a[j - 1] > x) { a[j] = a[j - 1]; j--; }
    a[j] = x;
  }
}
static void xss_sort(uint32_t* a, size_t n) { x86simdsortStatic::qsort(a, n); }
static void vq_sort(uint32_t* a, size_t n) { hwy::VQSort(a, n, hwy::SortAscending()); }
static void std_sort(uint32_t* a, size_t n) { std::sort(a, a + n); }
// Strongest per-segment horizontal reference: x86-simd-sort's internal bitonic
// network sized at compile time for the segment length (no qsort wrapper).
using xv = zmm_vector<uint32_t>;
using xc = Comparator<xv, false>;
template <int NV> static void xssnet_sort(uint32_t* a, size_t n) { sort_n_vec<xv, xc, NV>(a, (int)n); }
// Not a sort: in-place streaming read+write of every vector (memory floor proxy).
static void touch_all(uint32_t* a, size_t N) {
  static volatile int z = 0;
  __m512i one = _mm512_set1_epi32(z);
  for (size_t i = 0; i < N; i += 16) _mm512_store_si512(a + i, _mm512_or_si512(_mm512_load_si512(a + i), one));
}

static size_t g_pf_bytes = 4096;
template <class F>
static void per_seg_pf(uint32_t* a, size_t nseg, size_t n, F f) {
  // same software prefetch distance in bytes as lane-pf (2 groups of 16 segments)
  size_t ahead = g_pf_bytes / 4;
  for (size_t s = 0; s < nseg; s++) {
    const char* q = (const char*)(a + s * n + ahead);
    if (s * n + ahead + n <= nseg * n)
      for (size_t o = 0; o < n * 4; o += 64) lanesort::pf(q + o);
    f(a + s * n, n);
  }
}
template <class F>
static void per_seg(uint32_t* a, size_t nseg, size_t n, F f) {
  for (size_t s = 0; s < nseg; s++) f(a + s * n, n);
}

int main(int argc, char** argv) {
  size_t n = argc > 1 ? atoi(argv[1]) : 32;
  size_t bytes = argc > 2 ? strtoull(argv[2], 0, 10) : (128ull << 20);
  uint64_t seed = argc > 3 ? strtoull(argv[3], 0, 10) : 271;
  int rounds = argc > 4 ? atoi(argv[4]) : 7;
  int cpu = argc > 5 ? atoi(argv[5]) : 2;
  int keybits = argc > 6 ? atoi(argv[6]) : 32;
  if (getenv("PF_BYTES")) g_pf_bytes = strtoull(getenv("PF_BYTES"), 0, 10);
  if (getenv("PF_HINT")) lanesort::g_pf_hint = atoi(getenv("PF_HINT"));
  cpu_set_t cs; CPU_ZERO(&cs); CPU_SET(cpu, &cs); sched_setaffinity(0, sizeof cs, &cs);
  size_t N = bytes / 4, nseg = N / n; N = nseg * n;
  uint32_t* master = (uint32_t*)aligned_alloc(64, N * 4);
  uint32_t* work = (uint32_t*)aligned_alloc(64, N * 4);
  uint32_t* expect = (uint32_t*)aligned_alloc(64, N * 4);
  uint64_t s = seed;
  uint32_t mask = keybits >= 32 ? 0xffffffffu : ((1u << keybits) - 1);
  for (size_t i = 0; i < N; i++) master[i] = (uint32_t)(splitmix(s) >> 32) & mask;
  memcpy(expect, master, N * 4);
  per_seg(expect, nseg, n, std_sort);
  bool large = N * 4 > (8u << 20);

  struct M { const char* name; std::function<void(uint32_t*)> f; };
  std::vector<M> ms;
  ms.push_back({"xss", [&](uint32_t* a) { per_seg(a, nseg, n, xss_sort); }});
  ms.push_back({"vqsort", [&](uint32_t* a) { per_seg(a, nseg, n, vq_sort); }});
  if (n == 16) ms.push_back({"xss-net", [&](uint32_t* a) { per_seg(a, nseg, n, xssnet_sort<1>); }});
  if (n == 16) ms.push_back({"xss-net-pf", [&](uint32_t* a) { per_seg_pf(a, nseg, n, xssnet_sort<1>); }});
  if (n == 32) ms.push_back({"xss-net", [&](uint32_t* a) { per_seg(a, nseg, n, xssnet_sort<2>); }});
  if (n == 32) ms.push_back({"xss-net-pf", [&](uint32_t* a) { per_seg_pf(a, nseg, n, xssnet_sort<2>); }});
  if (n == 64) ms.push_back({"xss-net", [&](uint32_t* a) { per_seg(a, nseg, n, xssnet_sort<4>); }});
  if (n == 64) ms.push_back({"xss-net-pf", [&](uint32_t* a) { per_seg_pf(a, nseg, n, xssnet_sort<4>); }});
  ms.push_back({"std", [&](uint32_t* a) { per_seg(a, nseg, n, std_sort); }});
  if (n <= 32) ms.push_back({"insertion", [&](uint32_t* a) { per_seg(a, nseg, n, ins_sort); }});
  auto tail = [](uint32_t* a, size_t m) { x86simdsortStatic::qsort(a, m); };
  if (n == 16) ms.push_back({"lane", [&](uint32_t* a) { lanesort::sort_fixed<16>(a, nseg, tail); }});
  if (n == 32) ms.push_back({"lane", [&](uint32_t* a) { lanesort::sort_fixed<32>(a, nseg, tail); }});
  if (n == 64) ms.push_back({"lane", [&](uint32_t* a) { lanesort::sort_fixed<64>(a, nseg, tail); }});

  if (n == 16) ms.push_back({"lane-pf", [&](uint32_t* a) { lanesort::sort_fixed_pf<16>(a, nseg, tail, g_pf_bytes); }});
  if (n == 32) ms.push_back({"lane-pf", [&](uint32_t* a) { lanesort::sort_fixed_pf<32>(a, nseg, tail, g_pf_bytes); }});
  if (n == 64) ms.push_back({"lane-pf", [&](uint32_t* a) { lanesort::sort_fixed_pf<64>(a, nseg, tail, g_pf_bytes); }});
  if (n == 16) ms.push_back({"lane-ipf", [&](uint32_t* a) { lanesort::sort_fixed_ipf<16>(a, nseg, tail, g_pf_bytes); }});
  if (n == 32) ms.push_back({"lane-ipf", [&](uint32_t* a) { lanesort::sort_fixed_ipf<32>(a, nseg, tail, g_pf_bytes); }});
  if (n == 64) ms.push_back({"lane-ipf", [&](uint32_t* a) { lanesort::sort_fixed_ipf<64>(a, nseg, tail, g_pf_bytes); }});
  if (n == 64) ms.push_back({"lane2-pf", [&](uint32_t* a) { lanesort::sort_fixed64_v2_pf(a, nseg, tail, g_pf_bytes); }});
  size_t floor_idx = ms.size();
  ms.push_back({"floor-touch", [&](uint32_t* a) { touch_all(a, N); }});
  int threads = getenv("THREADS") ? atoi(getenv("THREADS")) : 1;
  if (threads > 1) {
    // Re-express every method on a contiguous slice of whole 16-row groups per thread.
    size_t gper = (nseg / 16 + threads - 1) / threads;
    std::vector<M> mt;
    auto mk = [&](const char* name, std::function<void(uint32_t*, size_t)> f) {
      mt.push_back({name, [=](uint32_t* a) {
        std::vector<std::thread> th;
        for (int k = 0; k < threads; k++) {
          size_t s0 = std::min(nseg, (size_t)k * gper * 16), s1 = std::min(nseg, (size_t)(k + 1) * gper * 16);
          th.emplace_back([=] { cpu_set_t c; CPU_ZERO(&c); CPU_SET(k, &c); sched_setaffinity(0, sizeof c, &c); f(a + s0 * n, s1 - s0); });
        }
        for (auto& x : th) x.join(); }});
    };
    if (n == 16) { mk("xss-net-pf", [=](uint32_t* a, size_t ns) { per_seg_pf(a, ns, n, xssnet_sort<1>); });
                   mk("lane-ipf", [=](uint32_t* a, size_t ns) { lanesort::sort_fixed_ipf<16>(a, ns, tail, 2048); }); }
    if (n == 32) { mk("xss-net-pf", [=](uint32_t* a, size_t ns) { per_seg_pf(a, ns, n, xssnet_sort<2>); });
                   mk("lane-ipf", [=](uint32_t* a, size_t ns) { lanesort::sort_fixed_ipf<32>(a, ns, tail, 2048); }); }
    if (n == 64) { mk("xss-net-pf", [=](uint32_t* a, size_t ns) { per_seg_pf(a, ns, n, xssnet_sort<4>); });
                   mk("lane-ipf", [=](uint32_t* a, size_t ns) { lanesort::sort_fixed_ipf<64>(a, ns, tail, 2048); }); }
    mk("xss", [=](uint32_t* a, size_t ns) { per_seg(a, ns, n, xss_sort); });
    ms = mt; floor_idx = 99;
  }
  std::vector<std::vector<double>> t(ms.size());
  for (int r = -1; r < rounds; r++) {
    for (size_t k = 0; k < ms.size(); k++) {
      size_t m = (k + (r < 0 ? 0 : r)) % ms.size();
      memcpy(work, master, N * 4);
      if (large) flush(work, N * 4);
      else { for (size_t i = 0; i < N; i += 16) (void)*(volatile uint32_t*)(work + i); }
      double t0 = now_ms();
      ms[m].f(work);
      double t1 = now_ms();
      if (m != floor_idx && memcmp(work, expect, N * 4) != 0) { printf("FAIL %s\n", ms[m].name); return 1; }
      if (r >= 0) t[m].push_back(t1 - t0);
    }
  }
  for (size_t m = 0; m < ms.size(); m++) {
    std::sort(t[m].begin(), t[m].end());
    printf("hint=%d pf=%zu n=%zu bytes=%zu seed=%llu keybits=%d method=%s median_ms=%.4f min_ms=%.4f max_ms=%.4f samples=",
           lanesort::g_pf_hint, g_pf_bytes, n, N * 4, (unsigned long long)seed, keybits, ms[m].name, t[m][t[m].size() / 2], t[m][0], t[m].back());
    for (double x : t[m]) printf("%.4f;", x);
    printf("\n");
  }
}
