// Single-thread key-only sorting references on an AVX-512 host.
// author: agent:claude-opus-5-5
// In-place ascending sort of n uniform keys (uint32 or uint64). Methods that need scratch get a
// reused, pre-touched n-element buffer (allocation excluded). Before each call the input is
// restored from a pristine copy (untimed) and every array is flushed with CLFLUSHOPT.
// Build (repo root):
//   g++ -O3 -march=native -std=c++20 -Ilab/ext/ips4o/include -Ilab/ext/ips2ra/include \
//     -Ilab/ext/x86-simd-sort/src -Ilab/ext/highway prototypes/agents/avx512-key-references/keysort.cpp \
//     -o keysort -ltbb -latomic
#include <immintrin.h>
#include <sched.h>
#include <sys/mman.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "hwy/contrib/sort/vqsort-inl.h"
#include "ips2ra.hpp"
#include "ips4o.hpp"
#include "x86simdsort-static-incl.h"

static uint64_t splitmix(uint64_t& s) {
  uint64_t z = (s += 0x9E3779B97F4A7C15ull);
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
  return z ^ (z >> 31);
}
static void* big(size_t b) {
  void* p = mmap(nullptr, b, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  if (p == MAP_FAILED) { perror("mmap"); exit(1); }
  memset(p, 0, b);
  return p;
}
static void flush(const void* p, size_t b) {
  for (size_t i = 0; i < b; i += 64) _mm_clflushopt((void*)((const char*)p + i));
  _mm_mfence();
}
static double now_ms() {
  return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// LSD radix with D-bit digits, all histograms in one pre-pass, result back in a.
template <class T, int D>
static void lsd(T* a, T* b, size_t n) {
  constexpr int BITS = sizeof(T) * 8, P = (BITS + D - 1) / D;
  constexpr size_t NB = size_t(1) << D;
  static size_t c[P][NB];
  memset(c, 0, sizeof(c));
  for (size_t i = 0; i < n; ++i) { T k = a[i];
#pragma GCC unroll 8
    for (int d = 0; d < P; ++d) c[d][(k >> (D * d)) & (NB - 1)]++; }
  T* s = a; T* t = b;
  for (int d = 0; d < P; ++d) {
    size_t sum = 0; for (size_t j = 0; j < NB; ++j) { size_t x = c[d][j]; c[d][j] = sum; sum += x; }
    for (size_t i = 0; i < n; ++i) { T k = s[i]; t[c[d][(k >> (D * d)) & (NB - 1)]++] = k; }
    std::swap(s, t);
  }
  if (s != a) memcpy(a, s, n * sizeof(T));
}


// LSD radix with 8-bit digits and software write-combining: each bucket fills a 64-byte L1
// buffer. The first flush of a bucket only fills up to the next 64-byte boundary of its
// destination; later flushes are aligned full-line streaming stores.
template <class T>
static void lsd8_wc(T* a, T* b, size_t n) {
  constexpr int P = sizeof(T), L = 64 / sizeof(T);
  static size_t c[P][256];
  alignas(64) static T buf[256][L];
  static uint32_t f[256], cap[256];
  memset(c, 0, sizeof(c));
  for (size_t i = 0; i < n; ++i) { T k = a[i];
#pragma GCC unroll 8
    for (int d = 0; d < P; ++d) c[d][(k >> (8 * d)) & 255]++; }
  T* s = a; T* t = b;
  for (int d = 0; d < P; ++d) {
    size_t sum = 0;
    for (int j = 0; j < 256; ++j) {
      size_t x = c[d][j]; c[d][j] = sum; sum += x; f[j] = 0;
      size_t mis = ((uintptr_t)(t + c[d][j]) & 63) / sizeof(T);
      cap[j] = mis ? L - (uint32_t)mis : L;
    }
    for (size_t i = 0; i < n; ++i) {
      T k = s[i]; uint32_t g = (k >> (8 * d)) & 255; uint32_t q = f[g];
      buf[g][q] = k;
      if (++q == cap[g]) {
        if (q == L) _mm512_stream_si512((__m512i*)(t + c[d][g]), _mm512_load_si512(buf[g]));
        else memcpy(t + c[d][g], buf[g], q * sizeof(T));
        c[d][g] += q; q = 0; cap[g] = L;
      }
      f[g] = q;
    }
    _mm_sfence();
    for (int j = 0; j < 256; ++j) memcpy(t + c[d][j], buf[j], f[j] * sizeof(T));
    std::swap(s, t);
  }
  if (s != a) memcpy(a, s, n * sizeof(T));
}

// Known hybrid reference: one MSD pass on the top B bits into scratch, then sort each bucket in
// cache with x86-simd-sort while copying it back.
template <class T, int B>
static void msd_xss(T* a, T* b, size_t n) {
  constexpr int SH = sizeof(T) * 8 - B; constexpr size_t NB = size_t(1) << B;
  static size_t c[NB + 1], p[NB];
  memset(c, 0, sizeof(c));
  for (size_t i = 0; i < n; ++i) c[(a[i] >> SH) + 1]++;
  for (size_t j = 0; j < NB; ++j) c[j + 1] += c[j];
  memcpy(p, c, sizeof(p));
  for (size_t i = 0; i < n; ++i) { T k = a[i]; b[p[k >> SH]++] = k; }
  for (size_t j = 0; j < NB; ++j) {
    size_t lo = c[j], m = c[j + 1] - lo;
    x86simdsortStatic::qsort(b + lo, m);
    memcpy(a + lo, b + lo, m * sizeof(T));
  }
}

template <class T>
static int run(size_t n, uint64_t seed, int reps, const char* tag, const std::string& only) {
  T* a = (T*)big(n * sizeof(T)); T* orig = (T*)big(n * sizeof(T)); T* scratch = (T*)big(n * sizeof(T));
  uint64_t s = seed;
  const char* dist = getenv("DIST") ? getenv("DIST") : "uniform";
  std::string d(dist);
  for (size_t i = 0; i < n; ++i) orig[i] = (T)splitmix(s);
  if (d == "sorted" || d == "reverse" || d == "nearly") std::sort(orig, orig + n);
  if (d == "reverse") std::reverse(orig, orig + n);
  if (d == "nearly") for (size_t i = 0; i < n / 100; ++i) std::swap(orig[splitmix(s) % n], orig[splitmix(s) % n]);
  if (d == "few16") for (size_t i = 0; i < n; ++i) orig[i] = (T)(splitmix(s) % 16) * (T)0x01000193u;
  if (d == "few1024") for (size_t i = 0; i < n; ++i) orig[i] = (T)(splitmix(s) % 1024) * (T)0x01000193u;
  if (d == "zipf") for (size_t i = 0; i < n; ++i) { double u = (double)(splitmix(s) >> 11) / 9007199254740992.0; orig[i] = (T)(uint64_t)(1.0 / (u * u + 1e-12)); }
  if (d == "lowbits") for (size_t i = 0; i < n; ++i) orig[i] = (T)(splitmix(s) & 0xFFFFF);
  std::vector<T> ref(orig, orig + n); std::sort(ref.begin(), ref.end());
  std::vector<std::string> names = {"xss_avx512", "vqsort_static", "ips4o", "ips2ra", "lsd8", "lsd11", "msd11_xss", "msd12_xss", "copy", "lsd8_wc"};
  if (sizeof(T) == 8) names[5] = "lsd16";
  std::vector<std::vector<double>> t(names.size());
  for (int rep = 0; rep <= reps; ++rep)
    for (size_t j0 = 0; j0 < names.size(); ++j0) {
      size_t j = (j0 + rep) % names.size();
      if (!only.empty() && only.find(names[j]) == std::string::npos) continue;
      memcpy(a, orig, n * sizeof(T));
      flush(a, n * sizeof(T)); flush(scratch, n * sizeof(T)); flush(orig, n * sizeof(T));
      double t0 = now_ms();
      switch (j) {
        case 0: x86simdsortStatic::qsort(a, n); break;
        case 1: hwy::HWY_NAMESPACE::VQSortStatic(a, n, hwy::SortAscending()); break;
        case 2: ips4o::sort(a, a + n); break;
        case 3: ips2ra::sort(a, a + n); break;
        case 4: lsd<T, 8>(a, scratch, n); break;
        case 5: if constexpr (sizeof(T) == 4) lsd<T, 11>(a, scratch, n); else lsd<T, 16>(a, scratch, n); break;
        case 6: msd_xss<T, 11>(a, scratch, n); break;
        case 7: msd_xss<T, 12>(a, scratch, n); break;
        case 8: memcpy(scratch, a, n * sizeof(T)); break;
        case 9: lsd8_wc<T>(a, scratch, n); break;
      }
      double t1 = now_ms();
      if (j != 8 && memcmp(a, ref.data(), n * sizeof(T))) { fprintf(stderr, "VERIFY FAILED %s\n", names[j].c_str()); return 1; }
      if (rep > 0) { t[j].push_back(t1 - t0); printf("raw,%s-%s,u%zu,%zu,%llu,%d,%s,%.4f\n", tag, dist, sizeof(T) * 8, n, (unsigned long long)seed, rep, names[j].c_str(), t1 - t0); }
    }
  for (size_t j = 0; j < names.size(); ++j) {
    if (t[j].empty()) continue;
    auto v = t[j]; std::sort(v.begin(), v.end());
    printf("median,%s-%s,u%zu,%zu,%llu,%s,%.3f,min,%.3f,ns_per_key,%.3f\n", tag, dist, sizeof(T) * 8, n, (unsigned long long)seed,
           names[j].c_str(), v[v.size() / 2], v[0], v[v.size() / 2] * 1e6 / n);
  }
  fflush(stdout);
  return 0;
}

int main(int argc, char** argv) {
  cpu_set_t cs; CPU_ZERO(&cs); CPU_SET(2, &cs); sched_setaffinity(0, sizeof(cs), &cs);
  int bits = atoi(argv[1]); size_t n = strtoull(argv[2], 0, 10); uint64_t seed = strtoull(argv[3], 0, 10);
  int reps = argc > 4 ? atoi(argv[4]) : 5; const char* tag = argc > 5 ? argv[5] : "dev";
  std::string only = argc > 6 ? argv[6] : "";
  if (bits == 32) return run<uint32_t>(n, seed, reps, tag, only);
  return run<uint64_t>(n, seed, reps, tag, only);
}
