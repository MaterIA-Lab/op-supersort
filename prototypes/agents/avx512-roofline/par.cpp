// Four-thread reference landscape for large random uint32 on an AVX-512 VM.
// psvq = the obvious strong combination (sample sort, 64 buckets, vqsort leaves); it is a reference, not a candidate.
// author: agent:claude-opus-5-5
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <execution>
#include <string>
#include <thread>
#include <vector>
#include <parallel/algorithm>
#include <sched.h>
#include <sys/mman.h>
#include <immintrin.h>
#include "hwy/contrib/sort/vqsort.h"
#include "ips4o.hpp"
#include "ips2ra.hpp"
#define XSS_USE_OPENMP 1
#include "x86simdsort-static-incl.h"  // x86-simd-sort f752fdf with its OpenMP task-parallel quicksort

static uint64_t sm(uint64_t &s) { uint64_t z = (s += 0x9e3779b97f4a7c15ULL); z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL; z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL; return z ^ (z >> 31); }
static double now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
static void flush(const void *p, size_t b) { const char *c = (const char *)p; for (size_t i = 0; i < b; i += 64) _mm_clflushopt((void *)(c + i)); _mm_mfence(); }
static void pin(int c) { cpu_set_t s; CPU_ZERO(&s); CPU_SET(c, &s); sched_setaffinity(0, sizeof s, &s); }
template <class F> static void run_threads(int T, F f) { std::vector<std::thread> th; for (int t = 0; t < T; t++) th.emplace_back([&, t] { pin(t); f(t); }); for (auto &x : th) x.join(); }

double g_ph[4];
static void psvq(uint32_t *a, uint32_t *scr, uint8_t *ids, size_t n, int T) {
  constexpr int B = 64;
  alignas(64) uint32_t spl[B + 16] = {0};
  { size_t S = B * 32; std::vector<uint32_t> smp(S); uint64_t s = 0x5eed ^ n; for (auto &x : smp) x = a[sm(s) % n];
    hwy::VQSort(smp.data(), S, hwy::SortAscending()); for (int k = 1; k < B; k++) spl[k] = smp[k * 32]; spl[0] = 0; }
  double q0 = now();
  std::vector<size_t> cnt(T * B, 0), off(T * B);
  auto part = [&](int t, size_t &lo, size_t &hi) { lo = n * t / T; hi = n * (t + 1) / T; };
  run_threads(T, [&](int t) {
    size_t lo, hi; part(t, lo, hi); size_t c[B] = {0};
    // AVX-512 lane-wise binary search over 64 splitters held in four registers.
    const __m512i S0 = _mm512_loadu_si512(spl), S1 = _mm512_loadu_si512(spl + 16), S2 = _mm512_loadu_si512(spl + 32), S3 = _mm512_loadu_si512(spl + 48);
    size_t i = lo;
    for (; i + 16 <= hi; i += 16) {
      __m512i k = _mm512_loadu_si512(a + i), b = _mm512_setzero_si512();
      for (unsigned step = B / 2; step; step >>= 1) {
        __m512i idx = _mm512_add_epi32(b, _mm512_set1_epi32((int)step));
        __m512i plo = _mm512_permutex2var_epi32(S0, idx, S1), phi = _mm512_permutex2var_epi32(S2, idx, S3);
        __m512i p = _mm512_mask_blend_epi32(_mm512_test_epi32_mask(idx, _mm512_set1_epi32(32)), plo, phi);
        b = _mm512_mask_mov_epi32(b, _mm512_cmpge_epu32_mask(k, p), idx);
      }
      _mm_storeu_si128((__m128i *)(ids + i), _mm512_cvtepi32_epi8(b));
    }
    for (; i < hi; i++) { uint32_t k = a[i]; unsigned b = 0; for (unsigned step = B / 2; step; step >>= 1) if (k >= spl[b + step]) b += step; ids[i] = (uint8_t)b; }
    for (i = lo; i < hi; i++) c[ids[i]]++;
    memcpy(&cnt[t * B], c, sizeof c);
  });
  double q1 = now();
  std::vector<size_t> bstart(B + 1); size_t acc = 0;
  for (int b = 0; b < B; b++) { bstart[b] = acc; for (int t = 0; t < T; t++) { off[t * B + b] = acc; acc += cnt[t * B + b]; } }
  bstart[B] = acc;
  run_threads(T, [&](int t) {
    size_t lo, hi; part(t, lo, hi); size_t pos[B]; memcpy(pos, &off[t * B], sizeof pos);
    // L1 write-combining buffers flushed as aligned 64-byte non-temporal lines (head elements up to alignment are stored directly).
    alignas(64) uint32_t buf[B][16]; unsigned fill[B], need[B];
    for (int b = 0; b < B; b++) { fill[b] = 0; need[b] = 16 - (unsigned)(pos[b] & 15); }
    for (size_t i = lo; i < hi; i++) {
      unsigned b = ids[i]; buf[b][fill[b]++] = a[i];
      if (fill[b] == need[b]) {
        if (need[b] == 16) _mm512_stream_si512((__m512i *)(scr + pos[b]), _mm512_load_si512(buf[b]));
        else for (unsigned j = 0; j < need[b]; j++) scr[pos[b] + j] = buf[b][j];
        pos[b] += need[b]; fill[b] = 0; need[b] = 16;
      }
    }
    for (int b = 0; b < B; b++) for (unsigned j = 0; j < fill[b]; j++) scr[pos[b] + j] = buf[b][j];
    _mm_sfence();
  });
  double q2 = now();
  // Assign buckets to threads greedily by size (largest first).
  std::vector<int> order(B); for (int b = 0; b < B; b++) order[b] = b;
  std::sort(order.begin(), order.end(), [&](int x, int y) { return bstart[x + 1] - bstart[x] > bstart[y + 1] - bstart[y]; });
  std::vector<std::vector<int>> mine(T); std::vector<size_t> load(T, 0);
  for (int b : order) { int t = int(std::min_element(load.begin(), load.end()) - load.begin()); mine[t].push_back(b); load[t] += bstart[b + 1] - bstart[b]; }
  run_threads(T, [&](int t) {
    for (int b : mine[t]) { size_t s0 = bstart[b], len = bstart[b + 1] - s0;
      hwy::VQSort(scr + s0, len, hwy::SortAscending()); memcpy(a + s0, scr + s0, len * 4); }
  });
  double q3 = now(); g_ph[0] = q1 - q0; g_ph[1] = q2 - q1; g_ph[2] = q3 - q2;
}

int main(int argc, char **argv) {
  size_t n = strtoull(argv[1], 0, 10); uint64_t seed = strtoull(argv[2], 0, 10); int reps = atoi(argv[3]); int T = 4;
  std::vector<std::string> ms = {"vqsort_1t", "psvq", "xss_omp", "ips4o_par", "ips2ra_par", "gnu_par", "std_par"};
  size_t bytes = n * 4;
  auto mapr = [](size_t b) { void *p = mmap(0, b, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_POPULATE, -1, 0); return p; };
  uint32_t *src = (uint32_t *)mapr(bytes), *w = (uint32_t *)mapr(bytes), *ref = (uint32_t *)mapr(bytes), *scr = (uint32_t *)mapr(bytes);
  uint8_t *ids = (uint8_t *)mapr(n);
  uint64_t s = seed; for (size_t i = 0; i < n; i++) src[i] = (uint32_t)sm(s);
  memcpy(ref, src, bytes); hwy::VQSort(ref, n, hwy::SortAscending());
  auto s4 = ips4o::make_sorter<uint32_t *>(); (void)s4;
  for (int r = -1; r < reps; r++) for (size_t mi = 0; mi < ms.size(); mi++) {
    const std::string &m = ms[(mi + r + 1) % ms.size()];
    memcpy(w, src, bytes); flush(w, bytes); flush(scr, bytes); flush(ids, n); flush(src, bytes); flush(ref, bytes);
    double t0 = now();
    if (m == "vqsort_1t") { pin(3); hwy::VQSort(w, n, hwy::SortAscending()); }
    else if (m == "psvq") psvq(w, scr, ids, n, T);
    else if (m == "xss_omp") x86simdsortStatic::qsort(w, n);
    else if (m == "ips4o_par") ips4o::parallel::sort(w, w + n, std::less<>(), T);
    else if (m == "ips2ra_par") ips2ra::parallel::sort(w, w + n, ips2ra::Config<>::identity{}, T);
    else if (m == "gnu_par") __gnu_parallel::sort(w, w + n, __gnu_parallel::multiway_mergesort_tag(T));
    else if (m == "std_par") std::sort(std::execution::par, w, w + n);
    double t1 = now();
    cpu_set_t all; CPU_ZERO(&all); for (int c = 0; c < 4; c++) CPU_SET(c, &all); sched_setaffinity(0, sizeof all, &all);
    if (memcmp(w, ref, bytes)) { fprintf(stderr, "VERIFY FAIL %s\n", m.c_str()); return 2; }
    if (r >= 0 && m == "psvq" && getenv("PHASES")) fprintf(stderr, "psvq phases ns/key: classify %.3f scatter %.3f sort+copy %.3f\n", g_ph[0]*1e9/n, g_ph[1]*1e9/n, g_ph[2]*1e9/n);
    if (r >= 0) printf("%zu,%llu,%d,%s,%.4f,%.4f\n", n, (unsigned long long)seed, r, m.c_str(), (t1 - t0) * 1e3, (t1 - t0) * 1e9 / n);
    fflush(stdout);
  }
}
