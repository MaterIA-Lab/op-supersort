// Phase timing for idea 25 on 128-byte rows (dev seed). HUGEOUT policy via env.
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <immintrin.h>
#include <sched.h>
#include <sys/mman.h>
#include "hwy/contrib/sort/vqsort.h"
struct alignas(64) Row { uint32_t key, id; uint8_t pad[120]; };
static double now() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
static bool huge;
static void* ta(size_t b) { size_t sz = ((b + (2u << 20) - 1) >> 21) << 21; void* p = aligned_alloc(2u << 20, sz); if (huge) madvise(p, sz, MADV_HUGEPAGE); return p; }
int main() {
  cpu_set_t cs; CPU_ZERO(&cs); CPU_SET(3, &cs); sched_setaffinity(0, sizeof(cs), &cs);
  huge = getenv("HUGEOUT") && atoi(getenv("HUGEOUT"));
  size_t n = 1 << 22; Row* in = (Row*)aligned_alloc(64, n * 128);
  uint64_t s = 271; for (size_t i = 0; i < n; i++) { s = s * 6364136223846793005ull + 1442695040888963407ull; in[i].key = s >> 32; in[i].id = i; memset(in[i].pad, i, 120); }
  std::vector<char> ev(512 << 20, 1);
  for (int rep = 0; rep < 4; rep++) {
    for (size_t i = 0; i < ev.size(); i += 64) ev[i]++;
    double t0 = now();
    uint64_t* tags = (uint64_t*)ta(n * 8);
    for (size_t i = 0; i < n; i++) tags[i] = (uint64_t(in[i].key) << 32) | i;
    double t1 = now();
    hwy::VQSort(tags, n, hwy::SortAscending());
    double t2 = now();
    uint32_t* rank = (uint32_t*)ta(n * 4);
    for (size_t r = 0; r < n; r++) rank[(uint32_t)tags[r]] = r;
    double t3 = now();
    Row* out = (Row*)ta(n * 128);
    double t4 = now();
    for (size_t i = 0; i < n; i += 512) ((volatile char*)out)[i * 128] = 0;  // fault all pages (THP: 2 MiB)
    for (size_t i = 0; i < n; i++) ((char*)&out[i])[0] = 0;
    double t5 = now();
    for (size_t i = 0; i < n; i++) { char* d = (char*)&out[rank[i]]; const char* p = (const char*)&in[i];
      _mm512_stream_si512((__m512i*)d, _mm512_load_si512(p)); _mm512_stream_si512((__m512i*)(d + 64), _mm512_load_si512(p + 64)); }
    _mm_sfence();
    double t6 = now();
    for (size_t i = 0; i < ev.size(); i += 64) ev[i]++;
    double g0 = now();
    Row* out2 = (Row*)ta(n * 128);
    for (size_t i = 0; i < n; i += 512) ((volatile char*)out2)[i * 128] = 0;
    for (size_t i = 0; i < n; i++) ((char*)&out2[i])[0] = 0;
    double g1 = now();
    for (size_t i = 0; i < n; i++) { if (i + 32 < n) { const char* q = (const char*)&in[(uint32_t)tags[i + 32]]; _mm_prefetch(q, _MM_HINT_T0); _mm_prefetch(q + 64, _MM_HINT_T0); }
      const char* p = (const char*)&in[(uint32_t)tags[i]]; char* d = (char*)&out2[i];
      _mm512_store_si512(d, _mm512_load_si512(p)); _mm512_store_si512(d + 64, _mm512_load_si512(p + 64)); }
    double g2 = now();
    printf("huge=%d pack %.1f sort %.1f invert %.1f alloc %.1f fault %.1f scatterNT %.1f | gather(prefaulted) %.1f fault2 %.1f\n", huge, t1 - t0, t2 - t1, t3 - t2, t4 - t3, t5 - t4, t6 - t5, g2 - g1, g1 - g0);
    free(tags); free(rank); free(out); free(out2);
  }
}
