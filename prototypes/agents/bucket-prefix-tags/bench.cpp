// Baseline harness on an AVX-512 host: in-place ascending sort of uint32/uint64 keys.
// Contract: caller-owned mutable array, already resident (copied from pristine before timing),
// any scratch allocated and freed inside the timed region. One thread unless noted.
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <vector>
#include "hwy/contrib/sort/vqsort.h"
#include "x86simdsort-static-incl.h"
#include "ips4o.hpp"
#include "ips2ra.hpp"
#include <immintrin.h>

static inline uint64_t splitmix(uint64_t& s) {
  uint64_t z = (s += 0x9E3779B97F4A7C15ull);
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
  return z ^ (z >> 31);
}
static double now() {
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// Plain LSD radix (reference-style, scratch timed) for uint32: 3 passes of 11 bits.
template <class T>
void lsd_radix(T* a, size_t n) {
  constexpr int KB = sizeof(T) * 8;
  constexpr int B = 11, R = 1 << B;
  constexpr int P = (KB + B - 1) / B;
  T* tmp = (T*)aligned_alloc(64, ((n * sizeof(T) + 63) / 64) * 64);
  std::vector<size_t> cnt((size_t)P * R, 0);
  for (size_t i = 0; i < n; i++) {
    T k = a[i];
    for (int p = 0; p < P; p++) cnt[p * R + ((k >> (p * B)) & (R - 1))]++;
  }
  T* src = a; T* dst = tmp;
  for (int p = 0; p < P; p++) {
    size_t* c = &cnt[p * R];
    size_t s = 0;
    for (int b = 0; b < R; b++) { size_t t = c[b]; c[b] = s; s += t; }
    for (size_t i = 0; i < n; i++) { T k = src[i]; dst[c[(k >> (p * B)) & (R - 1)]++] = k; }
    std::swap(src, dst);
  }
  if (src != a) memcpy(a, src, n * sizeof(T));
  free(tmp);
}

template <class T>
struct Method { std::string name; std::function<void(T*, size_t)> f; };

template <class T>
std::vector<Method<T>> methods(const std::string& sel) {
  std::vector<Method<T>> m;
  m.push_back({"std_sort", [](T* a, size_t n) { std::sort(a, a + n); }});
  m.push_back({"vqsort", [](T* a, size_t n) { hwy::VQSort(a, n, hwy::SortAscending()); }});
  m.push_back({"xss_avx512", [](T* a, size_t n) { avx512_qsort<T>(a, n); }});
  m.push_back({"ips4o_seq", [](T* a, size_t n) { ips4o::sort(a, a + n); }});
  m.push_back({"ips2ra_seq", [](T* a, size_t n) { ips2ra::sort(a, a + n); }});
  m.push_back({"lsd11", [](T* a, size_t n) { lsd_radix<T>(a, n); }});
  m.push_back({"memcpy_rw", [](T* a, size_t n) {  // bandwidth control: one read+write pass via scratch
    T* t = (T*)aligned_alloc(64, ((n * sizeof(T) + 63) / 64) * 64);
    memcpy(t, a, n * sizeof(T)); memcpy(a, t, n * sizeof(T)); free(t); }});
  if (sel.empty()) return m;
  std::vector<Method<T>> out;
  for (auto& x : m) if (("," + sel + ",").find("," + x.name + ",") != std::string::npos) out.push_back(x);
  return out;
}

template <class T>
void run(size_t n, uint64_t seed, int reps, const std::string& dist, const std::string& sel) {
  std::vector<T> src(n), work(n), ref;
  uint64_t s = seed;
  for (size_t i = 0; i < n; i++) {
    uint64_t r = splitmix(s);
    if (dist == "uniform") src[i] = (T)r;
    else if (dist == "low16") src[i] = (T)(r & 0xFFFF);
    else src[i] = (T)r;
  }
  ref = src; std::sort(ref.begin(), ref.end());
  auto ms = methods<T>(sel);
  for (int rep = -1; rep < reps; rep++) {
    for (size_t j = 0; j < ms.size(); j++) {
      auto& mm = ms[(j + (rep < 0 ? 0 : rep)) % ms.size()];
      memcpy(work.data(), src.data(), n * sizeof(T));
      double t0 = now(); mm.f(work.data(), n); double t1 = now();
      bool ok = mm.name == "memcpy_rw" ? memcmp(work.data(), src.data(), n * sizeof(T)) == 0
                                       : memcmp(work.data(), ref.data(), n * sizeof(T)) == 0;
      if (rep >= 0)
        printf("%s,%d,%zu,%s,%llu,%d,%s,%.6f,%.3f,%d\n", "host", (int)(8 * sizeof(T)), n, dist.c_str(),
               (unsigned long long)seed, rep, mm.name.c_str(), (t1 - t0) * 1e3, (t1 - t0) * 1e9 / n, ok);
      if (!ok) { fprintf(stderr, "VERIFY FAIL %s\n", mm.name.c_str()); }
    }
  }
}

int main(int argc, char** argv) {
  int bits = atoi(argv[1]); size_t n = strtoull(argv[2], 0, 10); uint64_t seed = strtoull(argv[3], 0, 10);
  int reps = atoi(argv[4]); std::string dist = argc > 5 ? argv[5] : "uniform"; std::string sel = argc > 6 ? argv[6] : "";
  if (bits == 32) run<uint32_t>(n, seed, reps, dist, sel); else run<uint64_t>(n, seed, reps, dist, sel);
}
