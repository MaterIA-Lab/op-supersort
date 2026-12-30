// Large uint32 array sort: references vs MSD radix with per-bucket or batched lane base case.
// author: agent:claude-opus-5-5
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <vector>
#include <sched.h>
#include <immintrin.h>
#include "radix_lane.h"
#include "x86simdsort-static-incl.h"
#include "hwy/contrib/sort/vqsort.h"
static uint64_t sm(uint64_t& s){uint64_t z=(s+=0x9E3779B97F4A7C15ull);z=(z^(z>>30))*0xBF58476D1CE4E5B9ull;z=(z^(z>>27))*0x94D049BB133111EBull;return z^(z>>31);}
static double now(){return std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();}
static void flush(const void* p, size_t bytes) { const char* c = (const char*)p; for (size_t i = 0; i < bytes; i += 64) _mm_clflushopt((void*)(c + i)); _mm_mfence(); }
using xv = zmm_vector<uint32_t>; using xc = Comparator<xv, false>;
static inline void xss_net_any(uint32_t* a, size_t L) {
  if (L <= 1) return;
  if (L <= 64) sort_n_vec<xv, xc, 4>(a, (int)L); else x86simdsortStatic::qsort(a, L);
}
using yv = avx2_vector<uint32_t>; using yc = Comparator<yv, false>;
static inline void xss_net_mixed(uint32_t* a, size_t L) { if (L <= 1) return; if (L <= 8) sort_n_vec<yv, yc, 1>(a, (int)L); else xss_net_any(a, L); }
int main(int argc, char** argv) {
  size_t N = strtoull(argv[1], 0, 10); uint64_t seed = strtoull(argv[2], 0, 10); int rounds = atoi(argv[3]);
  int dist = argc > 4 ? atoi(argv[4]) : 0;  // 0 uniform32, 1: 24-bit keys, 2: normal-ish (sum of 4 uniform16 << 14)
  cpu_set_t cs; CPU_ZERO(&cs); CPU_SET(2, &cs); sched_setaffinity(0, sizeof cs, &cs);
  uint32_t* m = (uint32_t*)aligned_alloc(64, N * 4); uint32_t* w = (uint32_t*)aligned_alloc(64, N * 4); uint32_t* e = (uint32_t*)aligned_alloc(64, N * 4);
  uint64_t s = seed;
  for (size_t i = 0; i < N; i++) {
    uint64_t r = sm(s);
    m[i] = dist == 0 ? (uint32_t)(r >> 32) : dist == 1 ? (uint32_t)(r >> 40)
         : (uint32_t)((((r & 0xffff) + ((r >> 16) & 0xffff) + ((r >> 32) & 0xffff) + (r >> 48)) << 14));
  }
  memcpy(e, m, N * 4); std::sort(e, e + N);
  struct M { const char* name; std::function<void(uint32_t*)> f; };
  std::vector<M> ms;
  ms.push_back({"xss", [&](uint32_t* a) { x86simdsortStatic::qsort(a, N); }});
  ms.push_back({"vqsort", [&](uint32_t* a) { hwy::VQSort(a, N, hwy::SortAscending()); }});
  auto withbuf = [&](auto f) { return [=](uint32_t* a) { uint32_t* b = (uint32_t*)malloc(N * 4); f(a, b); free(b); }; };
  ms.push_back({"lsd8", withbuf([&](uint32_t* a, uint32_t* b) { lanesort::lsd_radix<8>(a, b, N); })});
  ms.push_back({"lsd11", withbuf([&](uint32_t* a, uint32_t* b) { lanesort::lsd_radix<11>(a, b, N); })});
  ms.push_back({"msd-xssnet", withbuf([&](uint32_t* a, uint32_t* b) { lanesort::msd2(a, b, N, [](uint32_t* d, const uint64_t* o, size_t k) {
                 for (size_t j = 0; j < k; j++) xss_net_mixed(d + o[j], o[j + 1] - o[j]); }); })});
  ms.push_back({"msd-lane", withbuf([&](uint32_t* a, uint32_t* b) { lanesort::msd2(a, b, N, [](uint32_t* d, const uint64_t* o, size_t k) {
                 lanesort::sort_rows_stream8(d, o, k, xss_net_mixed, 16); }); })});
  std::vector<std::vector<double>> t(ms.size());
  for (int r = -1; r < rounds; r++)
    for (size_t k = 0; k < ms.size(); k++) {
      size_t mi = (k + (r < 0 ? 0 : r)) % ms.size();
      memcpy(w, m, N * 4); flush(w, N * 4);
      double t0 = now(); ms[mi].f(w); double t1 = now();
      if (memcmp(w, e, N * 4)) { printf("FAIL %s\n", ms[mi].name); return 1; }
      if (r >= 0) t[mi].push_back(t1 - t0);
    }
  for (size_t mi = 0; mi < ms.size(); mi++) {
    std::sort(t[mi].begin(), t[mi].end());
    printf("N=%zu seed=%llu dist=%d method=%s median_ms=%.3f min_ms=%.3f max_ms=%.3f samples=", N, (unsigned long long)seed, dist, ms[mi].name, t[mi][t[mi].size() / 2], t[mi][0], t[mi].back());
    for (double x : t[mi]) printf("%.3f;", x);
    printf("\n");
  }
}
