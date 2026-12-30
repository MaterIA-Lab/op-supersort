// Dev probe (seed 271): rank inversion variants and gather prefetch distances, resident output.
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <immintrin.h>
#include <sched.h>
#include "hwy/contrib/sort/vqsort.h"
struct alignas(64) Row { uint32_t key, id; uint8_t pad[120]; };
static double now() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
static std::vector<char> ev(512 << 20, 1);
static void evict() { for (size_t i = 0; i < ev.size(); i += 64) ev[i]++; }
template <int PF> static void gather(Row* out, const Row* in, const uint64_t* t, size_t n) {
  for (size_t i = 0; i < n; i++) { if (i + PF < n) { const char* q = (const char*)&in[(uint32_t)t[i + PF]]; _mm_prefetch(q, _MM_HINT_T0); _mm_prefetch(q + 64, _MM_HINT_T0); }
    const char* p = (const char*)&in[(uint32_t)t[i]]; char* d = (char*)&out[i];
    _mm512_store_si512(d, _mm512_load_si512(p)); _mm512_store_si512(d + 64, _mm512_load_si512(p + 64)); }
}
// two-pass inversion: partition (idx,rank) by idx >> S into 2^K buckets with WC NT lines, then scatter per bucket
static void invert2(uint32_t* rank, const uint64_t* t, size_t n, uint64_t* pairs) {
  const int K = 10; const size_t B = 1 << K; int S = 0; while ((n >> S) > B) S++;
  std::vector<size_t> cnt(B + 1, 0);
  // bucket b holds idx in [b<<S, (b+1)<<S) -> counts are exactly 1<<S each (idx is a permutation)
  for (size_t b = 0; b <= B; b++) cnt[b] = std::min(n, b << S);
  alignas(64) static uint64_t buf[1 << 10][8]; static uint32_t fill[1 << 10]; static size_t pos[1 << 10];
  for (size_t b = 0; b < B; b++) { fill[b] = 0; pos[b] = cnt[b]; }
  for (size_t r = 0; r < n; r++) { uint32_t idx = (uint32_t)t[r]; size_t b = idx >> S; uint32_t f = fill[b]; buf[b][f] = (uint64_t(idx) << 32) | r; f++;
    if (f == 8) { _mm512_stream_si512((__m512i*)(pairs + pos[b]), _mm512_load_si512(buf[b])); pos[b] += 8; f = 0; } fill[b] = f; }
  for (size_t b = 0; b < B; b++) for (uint32_t j = 0; j < fill[b]; j++) pairs[pos[b] + j] = buf[b][j];
  _mm_sfence();
  for (size_t i = 0; i < n; i++) { uint64_t p = pairs[i]; rank[p >> 32] = (uint32_t)p; }
}
int main() {
  cpu_set_t cs; CPU_ZERO(&cs); CPU_SET(3, &cs); sched_setaffinity(0, sizeof(cs), &cs);
  size_t n = 1 << 22; Row* in = (Row*)aligned_alloc(64, n * 128); Row* out = (Row*)aligned_alloc(64, n * 128);
  uint32_t* key = (uint32_t*)aligned_alloc(64, n * 4);
  uint64_t s = 271; for (size_t i = 0; i < n; i++) { s = s * 6364136223846793005ull + 1442695040888963407ull; in[i].key = key[i] = s >> 32; in[i].id = i; memset(in[i].pad, i, 120); }
  memset(out, 0, n * 128);
  uint64_t* t = (uint64_t*)aligned_alloc(64, n * 8); uint64_t* pairs = (uint64_t*)aligned_alloc(64, n * 8); uint32_t* rank = (uint32_t*)aligned_alloc(64, n * 4);
  memset(pairs, 0, n * 8); memset(rank, 0, n * 4);
  for (int rep = 0; rep < 3; rep++) {
    evict(); double a = now(); for (size_t i = 0; i < n; i++) t[i] = (uint64_t(key[i]) << 32) | i; double b = now();
    hwy::VQSort(t, n, hwy::SortAscending()); double c = now();
    evict(); double d0 = now(); for (size_t r = 0; r < n; r++) rank[(uint32_t)t[r]] = r; double d1 = now();
    evict(); double e0 = now(); invert2(rank, t, n, pairs); double e1 = now();
    double g[4]; int k = 0;
    evict(); double g0 = now(); gather<16>(out, in, t, n); g[k++] = now() - g0;
    evict(); g0 = now(); gather<32>(out, in, t, n); g[k++] = now() - g0;
    evict(); g0 = now(); gather<64>(out, in, t, n); g[k++] = now() - g0;
    evict(); g0 = now(); gather<128>(out, in, t, n); g[k++] = now() - g0;
    evict(); double h0 = now();
    for (size_t i = 0; i < n; i++) { char* dd = (char*)&out[rank[i]]; const char* p = (const char*)&in[i];
      _mm512_stream_si512((__m512i*)dd, _mm512_load_si512(p)); _mm512_stream_si512((__m512i*)(dd + 64), _mm512_load_si512(p + 64)); }
    _mm_sfence(); double h1 = now();
    printf("packcol %.1f sort %.1f invert1 %.1f invert2 %.1f gather16 %.1f g32 %.1f g64 %.1f g128 %.1f scatterNT %.1f\n", b - a, c - b, d1 - d0, e1 - e0, g[0], g[1], g[2], g[3], h1 - h0);
  }
}
