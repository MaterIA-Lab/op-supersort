// Fixed-length uint64 row sort benchmark. author: agent:claude-opus-5-5
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <vector>
#include <sched.h>
#include <immintrin.h>
#include "lane_sort64.h"
#include "x86simdsort-static-incl.h"
#include "hwy/contrib/sort/vqsort.h"
static uint64_t splitmix(uint64_t& s) {
  uint64_t z = (s += 0x9E3779B97F4A7C15ull);
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull; z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
  return z ^ (z >> 31);
}
static void flush(const void* p, size_t bytes) {
  const char* c = (const char*)p;
  for (size_t i = 0; i < bytes; i += 64) _mm_clflushopt((void*)(c + i));
  _mm_mfence();
}
static double now_ms() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
using xv = zmm_vector<uint64_t>; using xc = Comparator<xv, false>;
template <int NV> static void xssnet(uint64_t* a, size_t n) { sort_n_vec<xv, xc, NV>(a, (int)n); }
// Scalar branchless Batcher network (cmov) as a strong per-row reference for n = 8.
static inline void scalar_net8(uint64_t* a, size_t) {
  uint64_t v0=a[0],v1=a[1],v2=a[2],v3=a[3],v4=a[4],v5=a[5],v6=a[6],v7=a[7];
  uint64_t* v[8] = {&v0,&v1,&v2,&v3,&v4,&v5,&v6,&v7};
#define SC(i,j) { uint64_t x=*v[i], y=*v[j]; *v[i] = x < y ? x : y; *v[j] = x < y ? y : x; }
  NET_8(SC)
#undef SC
  a[0]=v0;a[1]=v1;a[2]=v2;a[3]=v3;a[4]=v4;a[5]=v5;a[6]=v6;a[7]=v7;
}
int main(int argc, char** argv) {
  size_t n = atoi(argv[1]); size_t bytes = strtoull(argv[2], 0, 10); uint64_t seed = strtoull(argv[3], 0, 10);
  int rounds = atoi(argv[4]); int cpu = atoi(argv[5]);
  size_t pfb = getenv("PF_BYTES") ? strtoull(getenv("PF_BYTES"), 0, 10) : 4096;
  if (getenv("PF_HINT")) lanesort::g_pf_hint = atoi(getenv("PF_HINT"));
  cpu_set_t cs; CPU_ZERO(&cs); CPU_SET(cpu, &cs); sched_setaffinity(0, sizeof cs, &cs);
  size_t N = bytes / 8, nseg = N / n; N = nseg * n;
  uint64_t* master = (uint64_t*)aligned_alloc(64, N * 8); uint64_t* work = (uint64_t*)aligned_alloc(64, N * 8);
  uint64_t* expect = (uint64_t*)aligned_alloc(64, N * 8);
  uint64_t s = seed;
  // packed (key32 << 32 | id within row): distinct ids, random keys
  for (size_t r = 0; r < nseg; r++) for (size_t j = 0; j < n; j++) master[r * n + j] = ((splitmix(s) >> 32) << 32) | j;
  memcpy(expect, master, N * 8);
  for (size_t r = 0; r < nseg; r++) std::sort(expect + r * n, expect + (r + 1) * n);
  struct M { const char* name; std::function<void(uint64_t*)> f; };
  std::vector<M> ms;
  auto tail = [](uint64_t* a, size_t m) { x86simdsortStatic::qsort(a, m); };
  ms.push_back({"xss", [&](uint64_t* a) { for (size_t r = 0; r < nseg; r++) x86simdsortStatic::qsort(a + r * n, n); }});
  ms.push_back({"vqsort", [&](uint64_t* a) { for (size_t r = 0; r < nseg; r++) hwy::VQSort(a + r * n, n, hwy::SortAscending()); }});
  auto netpf = [&](auto f) { return [=](uint64_t* a) {
    size_t ahead = pfb / 8;
    for (size_t r = 0; r < nseg; r++) {
      if ((r + 1) * n + ahead <= N) for (size_t o = 0; o < n * 8; o += 64) lanesort::pf((const char*)(a + r * n + ahead) + o);
      f(a + r * n, n);
    } }; };
  if (n == 8) ms.push_back({"scalar-net", [&](uint64_t* a) { for (size_t r = 0; r < nseg; r++) scalar_net8(a + r * n, n); }});
  if (n == 8) ms.push_back({"scalar-net-pf", netpf(scalar_net8)});
  if (n == 8) ms.push_back({"xss-net", [&](uint64_t* a) { for (size_t r = 0; r < nseg; r++) xssnet<1>(a + r * n, n); }});
  if (n == 16) ms.push_back({"xss-net", [&](uint64_t* a) { for (size_t r = 0; r < nseg; r++) xssnet<2>(a + r * n, n); }});
  if (n == 32) ms.push_back({"xss-net", [&](uint64_t* a) { for (size_t r = 0; r < nseg; r++) xssnet<4>(a + r * n, n); }});
  if (n == 8) { ms.push_back({"xss-net-pf", netpf(xssnet<1>)}); ms.push_back({"lane-ipf", [&](uint64_t* a) { lanesort::sort_fixed64_ipf<8>(a, nseg, tail); }}); }
  if (n == 16) { ms.push_back({"xss-net-pf", netpf(xssnet<2>)}); ms.push_back({"lane-ipf", [&](uint64_t* a) { lanesort::sort_fixed64_ipf<16>(a, nseg, tail); }}); }
  if (n == 32) { ms.push_back({"xss-net-pf", netpf(xssnet<4>)}); ms.push_back({"lane-ipf", [&](uint64_t* a) { lanesort::sort_fixed64_ipf<32>(a, nseg, tail); }}); }
  std::vector<std::vector<double>> t(ms.size());
  for (int r = -1; r < rounds; r++)
    for (size_t k = 0; k < ms.size(); k++) {
      size_t m = (k + (r < 0 ? 0 : r)) % ms.size();
      memcpy(work, master, N * 8); flush(work, N * 8);
      double t0 = now_ms(); ms[m].f(work); double t1 = now_ms();
      if (memcmp(work, expect, N * 8) != 0) { printf("FAIL %s\n", ms[m].name); return 1; }
      if (r >= 0) t[m].push_back(t1 - t0);
    }
  for (size_t m = 0; m < ms.size(); m++) {
    std::sort(t[m].begin(), t[m].end());
    printf("hint=%d pf=%zu n=%zu bytes=%zu seed=%llu method=%s median_ms=%.4f min_ms=%.4f max_ms=%.4f samples=", lanesort::g_pf_hint, pfb, n, N * 8,
           (unsigned long long)seed, ms[m].name, t[m][t[m].size() / 2], t[m][0], t[m].back());
    for (double x : t[m]) printf("%.4f;", x);
    printf("\n");
  }
}
