// AVX-512 reference matrix and DRAM-traffic roofline for random keys.
// author: agent:claude-opus-5-5
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <sys/mman.h>
#include <immintrin.h>
#include "hwy/contrib/sort/vqsort.h"
#include "x86simdsort-static-incl.h"
#include "ips4o.hpp"
#include "ips2ra.hpp"

static uint64_t splitmix(uint64_t &s) {
  uint64_t z = (s += 0x9e3779b97f4a7c15ULL);
  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
  z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
  return z ^ (z >> 31);
}
static double now() {
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
static void flush(const void *p, size_t bytes) {
  const char *c = (const char *)p;
  for (size_t i = 0; i < bytes; i += 64) _mm_clflushopt((void *)(c + i));
  _mm_mfence();
}
static void *big_alloc(size_t bytes) {
  void *p = mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  if (p == MAP_FAILED) { perror("mmap"); exit(1); }
  return p;
}
static void big_free(void *p, size_t bytes) { munmap(p, bytes); }

// LSD radix with one histogram pass, scratch mapped inside the timed call.
template <typename T, int BITS>
static void lsd_radix(T *a, size_t n) {
  constexpr int W = sizeof(T) * 8;
  constexpr int P = (W + BITS - 1) / BITS;
  constexpr size_t R = size_t(1) << BITS;
  constexpr T M = T(R - 1);
  std::vector<size_t> h(P * R, 0);
  for (size_t i = 0; i < n; i++) {
    T v = a[i];
    for (int p = 0; p < P; p++) h[p * R + ((v >> (p * BITS)) & M)]++;
  }
  T *b = (T *)big_alloc(n * sizeof(T));
  T *src = a, *dst = b;
  int done = 0;
  for (int p = 0; p < P; p++) {
    size_t *hp = &h[p * R];
    bool trivial = false;
    for (size_t d = 0; d < R; d++) if (hp[d] == n) trivial = true;
    if (trivial) continue;
    size_t s = 0;
    for (size_t d = 0; d < R; d++) { size_t c = hp[d]; hp[d] = s; s += c; }
    const int sh = p * BITS;
    for (size_t i = 0; i < n; i++) { T v = src[i]; dst[hp[(v >> sh) & M]++] = v; }
    std::swap(src, dst);
    done++;
  }
  if (src != a) memcpy(a, src, n * sizeof(T));
  big_free(b, n * sizeof(T));
}

// Roofline probes over the same byte count.
static volatile uint64_t sink;
static void probe_read(const uint8_t *p, size_t bytes) {
  __m512i acc = _mm512_setzero_si512();
  for (size_t i = 0; i < bytes; i += 64) acc = _mm512_xor_si512(acc, _mm512_load_si512(p + i));
  sink = _mm512_reduce_add_epi64(acc);
}
static void probe_nt_copy(uint8_t *d, const uint8_t *s, size_t bytes) {
  for (size_t i = 0; i < bytes; i += 64) _mm512_stream_si512((__m512i *)(d + i), _mm512_load_si512(s + i));
  _mm_sfence();
}

template <typename T>
static bool sorted_equal(const T *a, const T *ref, size_t n) { return memcmp(a, ref, n * sizeof(T)) == 0; }

template <typename T>
static void run(const char *tname, size_t n, uint64_t seed, int reps, const std::vector<std::string> &methods) {
  size_t bytes = n * sizeof(T);
  T *src = (T *)big_alloc(bytes), *work = (T *)big_alloc(bytes), *ref = (T *)big_alloc(bytes);
  uint8_t *aux = (uint8_t *)big_alloc(bytes);
  uint64_t s = seed;
  for (size_t i = 0; i < n; i++) src[i] = (T)splitmix(s);
  memcpy(ref, src, bytes);
  hwy::VQSort(ref, n, hwy::SortAscending());
  if (!std::is_sorted(ref, ref + n)) { fprintf(stderr, "ref unsorted\n"); exit(1); }
  memset(aux, 1, bytes);
  // Reusable sorter objects, created and warmed outside the timer (a separate contract from one-shot calls).
  auto s4 = ips4o::make_sorter<T *>();
  auto s2 = ips2ra::make_sorter<T *>();
  for (int r = -1; r < reps; r++) {
    for (size_t mi = 0; mi < methods.size(); mi++) {
      const std::string &m = methods[(mi + (r + 1)) % methods.size()];
      memcpy(work, src, bytes);
      flush(work, bytes); flush(aux, bytes); flush(src, bytes); flush(ref, bytes);
      double t0 = now();
      bool sorter = true;
      if (m == "std_sort") std::sort(work, work + n);
      else if (m == "vqsort") hwy::VQSort(work, n, hwy::SortAscending());
      else if (m == "xss") x86simdsortStatic::qsort(work, n);
      else if (m == "ips4o") ips4o::sort(work, work + n);
      else if (m == "ips2ra") ips2ra::sort(work, work + n);
      else if (m == "ips4o_reuse") s4(work, work + n);
      else if (m == "ips2ra_reuse") s2(work, work + n);
      else if (m == "lsd8") lsd_radix<T, 8>(work, n);
      else if (m == "lsd11") lsd_radix<T, 11>(work, n);
      else if (m == "lsd16") lsd_radix<T, 16>(work, n);
      else if (m == "read") { probe_read((uint8_t *)work, bytes); sorter = false; }
      else if (m == "memcpy") { memcpy(aux, work, bytes); sorter = false; }
      else if (m == "ntcopy") { probe_nt_copy(aux, (uint8_t *)work, bytes); sorter = false; }
      else { fprintf(stderr, "unknown %s\n", m.c_str()); exit(1); }
      double t1 = now();
      bool ok = sorter ? sorted_equal(work, ref, n) : (memcmp(m == "read" ? (void*)work : (void*)aux, src, bytes) == 0);
      if (!ok) { fprintf(stderr, "VERIFY FAIL %s %s n=%zu\n", m.c_str(), tname, n); exit(2); }
      if (r >= 0) printf("%s,%zu,%llu,%d,%s,%.6f,%.4f\n", tname, n, (unsigned long long)seed, r, m.c_str(), (t1 - t0) * 1e3, (t1 - t0) * 1e9 / n);
      fflush(stdout);
    }
  }
  big_free(src, bytes); big_free(work, bytes); big_free(ref, bytes); big_free(aux, bytes);
}

int main(int argc, char **argv) {
  if (argc < 6) { fprintf(stderr, "usage: bench u32|u64 n seed reps m1,m2,...\n"); return 1; }
  std::string t = argv[1];
  size_t n = strtoull(argv[2], 0, 10);
  uint64_t seed = strtoull(argv[3], 0, 10);
  int reps = atoi(argv[4]);
  std::vector<std::string> ms; std::string cur;
  for (char *c = argv[5];; c++) { if (*c == ',' || !*c) { if (!cur.empty()) ms.push_back(cur); cur.clear(); if (!*c) break; } else cur += *c; }
  if (t == "u32") run<uint32_t>("u32", n, seed, reps, ms);
  else run<uint64_t>("u64", n, seed, reps, ms);
}
