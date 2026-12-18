// Benchmark harness for idea 18 (bucket bitmap finishing). agent:claude-opus-5-5, 2026-12-18.
// Usage: bench <log2n> <dist> <seed> <rounds> [methods,comma,separated]
//   dist: u32 (uniform 32-bit), d20 (uniform in [0,2^20)), s28 (uniform 28-bit values << 4)
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <sched.h>
#include <string>
#include <vector>

#include "hwy/contrib/sort/vqsort.h"
#include "x86simdsort-static-incl.h"
#include "ips2ra.hpp"
#include "ips4o.hpp"
#include "bitmap_sort.hpp"
#include "msd_swwc.hpp"

static uint64_t splitmix(uint64_t& s) {
  uint64_t z = (s += 0x9e3779b97f4a7c15ull);
  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
  z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
  return z ^ (z >> 31);
}

static void lsd_3x11(uint32_t* a, size_t n) {
  uint32_t* t = static_cast<uint32_t*>(std::aligned_alloc(64, ((n * 4 + 63) / 64) * 64));
  std::vector<size_t> h(3 * 2048, 0);
  for (size_t i = 0; i < n; ++i) {
    uint32_t k = a[i];
    h[k & 2047]++; h[2048 + ((k >> 11) & 2047)]++; h[4096 + (k >> 22)]++;
  }
  for (int d = 0; d < 3; ++d) {
    size_t s = 0;
    for (int b = 0; b < 2048; ++b) { size_t c = h[d * 2048 + b]; h[d * 2048 + b] = s; s += c; }
  }
  uint32_t* src = a; uint32_t* dst = t;
  for (int d = 0; d < 3; ++d) {
    size_t* p = &h[d * 2048]; int sh = 11 * d;
    for (size_t i = 0; i < n; ++i) { uint32_t k = src[i]; dst[p[(k >> sh) & 2047]++] = k; }
    std::swap(src, dst);
  }
  std::memcpy(a, src, n * 4);  // result is in t after 3 passes
  std::free(t);
}

static void lsd_4x8(uint32_t* a, size_t n) {
  uint32_t* t = static_cast<uint32_t*>(std::aligned_alloc(64, ((n * 4 + 63) / 64) * 64));
  std::vector<size_t> h(4 * 256, 0);
  for (size_t i = 0; i < n; ++i) {
    uint32_t k = a[i];
    h[k & 255]++; h[256 + ((k >> 8) & 255)]++; h[512 + ((k >> 16) & 255)]++; h[768 + (k >> 24)]++;
  }
  for (int d = 0; d < 4; ++d) {
    size_t s = 0;
    for (int b = 0; b < 256; ++b) { size_t c = h[d * 256 + b]; h[d * 256 + b] = s; s += c; }
  }
  uint32_t* src = a; uint32_t* dst = t;
  for (int d = 0; d < 4; ++d) {
    size_t* p = &h[d * 256]; int sh = 8 * d;
    for (size_t i = 0; i < n; ++i) { uint32_t k = src[i]; dst[p[(k >> sh) & 255]++] = k; }
    std::swap(src, dst);
  }
  std::free(t);
}

int main(int argc, char** argv) {
  if (argc < 5) { std::fprintf(stderr, "usage\n"); return 2; }
  int lg = std::atoi(argv[1]);
  std::string dist = argv[2];
  uint64_t seed = std::strtoull(argv[3], nullptr, 10);
  int rounds = std::atoi(argv[4]);
  std::string only = argc > 5 ? argv[5] : "";
  size_t n = size_t(1) << lg;
  cpu_set_t cs; CPU_ZERO(&cs); CPU_SET(2, &cs); sched_setaffinity(0, sizeof(cs), &cs);

  std::vector<uint32_t> orig(n), ref, work(n);
  uint64_t s = seed;
  for (size_t i = 0; i < n; ++i) {
    uint64_t r = splitmix(s);
    if (dist == "u32") orig[i] = uint32_t(r >> 32);
    else if (dist == "d20") orig[i] = uint32_t(r >> 44);
    else if (dist == "s28") orig[i] = uint32_t(r >> 36) << 4;
    else { std::fprintf(stderr, "bad dist\n"); return 2; }
  }
  ref = orig; std::sort(ref.begin(), ref.end());

  struct M { std::string name; std::function<void(uint32_t*, size_t)> f; };
  std::vector<M> ms = {
    {"bitmap", [](uint32_t* a, size_t n) { bbf::bitmap_sort<12>(a, n); }},
    {"msdswwc", [](uint32_t* a, size_t n) { bbf::msd_swwc_vqsort<12>(a, n); }},
    {"msdws_diag", [](uint32_t* a, size_t n) { static uint32_t* ws = nullptr; static size_t wn = 0; if (wn < n + 65536 * 16) { std::free(ws); wn = n + 65536 * 16; ws = static_cast<uint32_t*>(std::aligned_alloc(64, wn * 4)); std::memset(ws, 1, wn * 4); } bbf::msd_swwc_vqsort<12>(a, n, ws); }},
    {"vqsort", [](uint32_t* a, size_t n) { hwy::VQSort(a, n, hwy::SortAscending()); }},
    {"xss512", [](uint32_t* a, size_t n) { x86simdsortStatic::qsort(a, n); }},
    {"ips2ra", [](uint32_t* a, size_t n) { ips2ra::sort(a, a + n); }},
    {"ips4o", [](uint32_t* a, size_t n) { ips4o::sort(a, a + n); }},
    {"stdsort", [](uint32_t* a, size_t n) { std::sort(a, a + n); }},
    {"lsd3x11", [](uint32_t* a, size_t n) { lsd_3x11(a, n); }},
    {"lsd4x8", [](uint32_t* a, size_t n) { lsd_4x8(a, n); }},
  };
  if (!only.empty()) {
    std::vector<M> k;
    for (auto& m : ms) if (("," + only + ",").find("," + m.name + ",") != std::string::npos) k.push_back(m);
    ms = k;
  }
  // eviction buffer
  size_t evn = (256u << 20) / 8;
  std::vector<uint64_t> ev(evn, 1);
  volatile uint64_t sink = 0;
  std::vector<std::vector<double>> t(ms.size());
  for (int r = -1; r < rounds; ++r) {
    for (size_t j = 0; j < ms.size(); ++j) {
      size_t mi = (j + size_t(r + 1)) % ms.size();
      std::memcpy(work.data(), orig.data(), n * 4);
      uint64_t acc = 0;
      for (size_t i = 0; i < evn; ++i) { ev[i] += i; acc += ev[i]; }
      sink = sink + acc;
      auto t0 = std::chrono::steady_clock::now();
      ms[mi].f(work.data(), n);
      auto t1 = std::chrono::steady_clock::now();
      if (std::memcmp(work.data(), ref.data(), n * 4) != 0) {
        std::printf("VERIFY_FAIL %s\n", ms[mi].name.c_str()); return 1;
      }
      if (r >= 0) t[mi].push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
    }
  }
  for (size_t j = 0; j < ms.size(); ++j) {
    auto v = t[j]; std::sort(v.begin(), v.end());
    std::printf("lg=%d dist=%s seed=%llu method=%s median_ms=%.3f min=%.3f max=%.3f raw=", lg, dist.c_str(),
                (unsigned long long)seed, ms[j].name.c_str(), v[v.size() / 2], v.front(), v.back());
    for (size_t i = 0; i < t[j].size(); ++i) std::printf("%s%.3f", i ? ";" : "", t[j][i]);
    std::printf("\n");
  }
  return 0;
}
