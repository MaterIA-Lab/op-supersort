// Key-value row sort benchmark (separate uint32 key and value arrays). author: agent:claude-opus-5-5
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
static uint64_t splitmix(uint64_t& s) {
  uint64_t z = (s += 0x9E3779B97F4A7C15ull);
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull; z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
  return z ^ (z >> 31);
}
static void flush(const void* p, size_t bytes) { const char* c = (const char*)p; for (size_t i = 0; i < bytes; i += 64) _mm_clflushopt((void*)(c + i)); _mm_mfence(); }
static double now_ms() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
using kv = zmm_vector<uint32_t>;
template <int NV> static void xss_kvnet(uint32_t* k, uint32_t* v, size_t n) { kvsort_n_vec<kv, kv, NV>(k, v, (int)n); }
static void xss_kvq(uint32_t* k, uint32_t* v, size_t n) { x86simdsortStatic::keyvalue_qsort(k, v, n); }
// pack-sort-unpack reference: pack pairs to uint64 per row and use xss's 64-bit network
using xv64 = zmm_vector<uint64_t>; using xc64 = Comparator<xv64, false>;
template <int NV> static void pack_net(uint32_t* k, uint32_t* v, size_t n) {
  alignas(64) uint64_t t[64];
  for (size_t i = 0; i < n; i++) t[i] = ((uint64_t)k[i] << 32) | v[i];
  sort_n_vec<xv64, xc64, NV>(t, (int)n);
  for (size_t i = 0; i < n; i++) { k[i] = (uint32_t)(t[i] >> 32); v[i] = (uint32_t)t[i]; }
}
int main(int argc, char** argv) {
  size_t n = atoi(argv[1]); size_t bytes = strtoull(argv[2], 0, 10); uint64_t seed = strtoull(argv[3], 0, 10);
  int rounds = atoi(argv[4]); int cpu = atoi(argv[5]); int keybits = argc > 6 ? atoi(argv[6]) : 32;
  size_t pfb = getenv("PF_BYTES") ? strtoull(getenv("PF_BYTES"), 0, 10) : 4096;
  if (getenv("PF_HINT")) lanesort::g_pf_hint = atoi(getenv("PF_HINT"));
  cpu_set_t cs; CPU_ZERO(&cs); CPU_SET(cpu, &cs); sched_setaffinity(0, sizeof cs, &cs);
  size_t N = bytes / 8, nr = N / n; N = nr * n;  // bytes = keys + values
  auto al = [&]() { return (uint32_t*)aligned_alloc(64, N * 4); };
  uint32_t *mk = al(), *mv = al(), *wk = al(), *wv = al(), *ek = al();
  uint64_t s = seed; uint32_t mask = keybits >= 32 ? ~0u : ((1u << keybits) - 1);
  for (size_t i = 0; i < N; i++) { mk[i] = (uint32_t)(splitmix(s) >> 32) & mask; mv[i] = (uint32_t)(splitmix(s) >> 32); }
  std::vector<uint64_t> rowpairs(n);
  memcpy(ek, mk, N * 4);
  for (size_t r = 0; r < nr; r++) std::sort(ek + r * n, ek + (r + 1) * n);
  auto verify = [&]() {
    if (memcmp(wk, ek, N * 4)) return false;
    std::vector<uint64_t> a(n), b(n);
    for (size_t r = 0; r < nr; r++) {
      for (size_t j = 0; j < n; j++) { a[j] = ((uint64_t)wk[r * n + j] << 32) | wv[r * n + j]; b[j] = ((uint64_t)mk[r * n + j] << 32) | mv[r * n + j]; }
      std::sort(a.begin(), a.end()); std::sort(b.begin(), b.end());
      if (a != b) return false;
    }
    return true;
  };
  struct M { const char* name; std::function<void()> f; };
  std::vector<M> ms;
  auto per = [&](auto f) { return [=]() { for (size_t r = 0; r < nr; r++) f(wk + r * n, wv + r * n, n); }; };
  auto perpf = [&](auto f) { return [=]() { size_t a = pfb / 4;
      for (size_t r = 0; r < nr; r++) {
        if ((r + 1) * n + a <= N) for (size_t o = 0; o < n * 4; o += 64) { lanesort::pf((const char*)(wk + r * n + a) + o); lanesort::pf((const char*)(wv + r * n + a) + o); }
        f(wk + r * n, wv + r * n, n); } }; };
  auto tail = [](uint32_t* k, uint32_t* v, size_t m) { x86simdsortStatic::keyvalue_qsort(k, v, m); };
  ms.push_back({"xss-kv", per(xss_kvq)});
  if (n == 16) { ms.push_back({"xss-kvnet", per(xss_kvnet<1>)}); ms.push_back({"xss-kvnet-pf", perpf(xss_kvnet<1>)});
                 ms.push_back({"pack-net-pf", perpf(pack_net<2>)}); ms.push_back({"lane-kv", [&]() { lanesort::sort_kv_fixed<16>(wk, wv, nr, tail); }}); }
  if (n == 32) { ms.push_back({"xss-kvnet", per(xss_kvnet<2>)}); ms.push_back({"xss-kvnet-pf", perpf(xss_kvnet<2>)});
                 ms.push_back({"pack-net-pf", perpf(pack_net<4>)}); ms.push_back({"lane-kv", [&]() { lanesort::sort_kv_fixed<32>(wk, wv, nr, tail); }}); }
  std::vector<std::vector<double>> t(ms.size());
  for (int r = -1; r < rounds; r++)
    for (size_t k = 0; k < ms.size(); k++) {
      size_t m = (k + (r < 0 ? 0 : r)) % ms.size();
      memcpy(wk, mk, N * 4); memcpy(wv, mv, N * 4); flush(wk, N * 4); flush(wv, N * 4);
      double t0 = now_ms(); ms[m].f(); double t1 = now_ms();
      if (!verify()) { printf("FAIL %s\n", ms[m].name); return 1; }
      if (r >= 0) t[m].push_back(t1 - t0);
    }
  for (size_t m = 0; m < ms.size(); m++) {
    std::sort(t[m].begin(), t[m].end());
    printf("hint=%d pf=%zu n=%zu bytes=%zu seed=%llu keybits=%d method=%s median_ms=%.4f min_ms=%.4f max_ms=%.4f samples=", lanesort::g_pf_hint, pfb, n, N * 8,
           (unsigned long long)seed, keybits, ms[m].name, t[m][t[m].size() / 2], t[m][0], t[m].back());
    for (double x : t[m]) printf("%.4f;", x);
    printf("\n");
  }
}
