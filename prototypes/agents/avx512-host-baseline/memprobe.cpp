// Memory characterization of the host: copy bandwidth and multi-stream scatter cost,
// with 4 KiB pages and with transparent huge pages (MADV_HUGEPAGE). Single thread, CPU 3.
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <sched.h>
#include <sys/mman.h>

static double now_ms() {
  return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
static void* alloc(size_t bytes, bool huge) {
  size_t sz = ((bytes + (2u << 20) - 1) >> 21) << 21;
  void* p = aligned_alloc(size_t(2) << 20, sz);
  madvise(p, sz, huge ? MADV_HUGEPAGE : MADV_NOHUGEPAGE);
  memset(p, 1, sz);
  return p;
}
static std::vector<char> ev(size_t(512) << 20, 1);
static void evict() { for (size_t i = 0; i < ev.size(); i += 64) ev[i]++; }

int main() {
  cpu_set_t cs; CPU_ZERO(&cs); CPU_SET(3, &cs); sched_setaffinity(0, sizeof(cs), &cs);
  const size_t n = size_t(1) << 24;  // 16M uint32 = 64 MiB
  for (int huge = 0; huge < 2; huge++) {
    uint32_t* a = (uint32_t*)alloc(n * 4, huge);
    uint32_t* b = (uint32_t*)alloc(n * 4, huge);
    uint64_t s = 12345;
    for (size_t i = 0; i < n; i++) { s = s * 6364136223846793005ull + 1442695040888963407ull; a[i] = (uint32_t)(s >> 32); }
    for (int rep = 0; rep < 3; rep++) {
      evict(); double t0 = now_ms(); memcpy(b, a, n * 4); double t1 = now_ms();
      printf("huge=%d memcpy64MiB ms=%.2f GBps=%.2f\n", huge, t1 - t0, n * 4 / (t1 - t0) / 1e6);
      evict(); t0 = now_ms(); uint64_t acc = 0; for (size_t i = 0; i < n; i++) acc += a[i]; t1 = now_ms();
      printf("huge=%d read64MiB ms=%.2f GBps=%.2f (%llu)\n", huge, t1 - t0, n * 4 / (t1 - t0) / 1e6, (unsigned long long)(acc & 1));
      for (int bits : {6, 8, 10, 11, 12}) {
        size_t B = size_t(1) << bits;
        std::vector<size_t> pos(B);
        for (size_t k = 0; k < B; k++) pos[k] = k * (n / B);
        evict(); t0 = now_ms();
        for (size_t i = 0; i < n; i++) { uint32_t k = a[i]; size_t d = k >> (32 - bits); b[pos[d]++] = k; }
        t1 = now_ms();
        printf("huge=%d scatter bits=%d ms=%.2f ns/key=%.2f\n", huge, bits, t1 - t0, (t1 - t0) * 1e6 / n);
      }
    }
    free(a); free(b);
  }
}
