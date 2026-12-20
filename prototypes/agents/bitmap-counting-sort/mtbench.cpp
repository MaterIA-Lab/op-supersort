// 4-thread uint32 sorting: references vs a known-parts parallel partition sort.
// author: agent:claude-opus-5-5
// Contract: immutable input, reusable pre-touched output and scratch; result
// in `out`; 1 GiB eviction sweep before each timed call; every output checked.
#include <omp.h>
#include <sys/mman.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

#include <hwy/contrib/sort/vqsort.h>
#include "ips4o/ips4o.hpp"
#include "ips2ra/ips2ra.hpp"
#include "x86simdsort-static-incl.h"

static uint64_t sm;
static inline uint64_t splitmix() {
  uint64_t z = (sm += 0x9E3779B97F4A7C15ull);
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
  return z ^ (z >> 31);
}
static void* big(size_t bytes) {
  bytes = (bytes + (2u << 20) - 1) / (2u << 20) * (2u << 20);
  void* p = std::aligned_alloc(2u << 20, bytes);
  std::memset(p, 1, bytes);
  return p;
}
static void pcopy(uint32_t* out, const uint32_t* in, size_t n, int T) {
#pragma omp parallel for num_threads(T) schedule(static)
  for (int t = 0; t < T; ++t) {
    size_t a = n * t / T, b = n * (t + 1) / T;
    std::memcpy(out + a, in + a, (b - a) * 4);
  }
}

// Parallel partition by top B bits into fixed-capacity per-(bucket,thread)
// regions with write-combining buffers, then per-bucket gather + in-cache sort.
template <int B>
struct PSort {
  static constexpr size_t NB = size_t(1) << B;
  static constexpr int SH = 32 - B;
  size_t cap = 0;
  std::vector<size_t> fill;  // [t][b]
  bool run(const uint32_t* in, uint32_t* out, size_t n, uint32_t* scr, int T) {
    double mean = double(n) / T / NB;
    cap = (size_t(mean + 8 * std::sqrt(mean) + 64) + 15) & ~size_t(15);
    fill.assign(size_t(T) * NB, 0);
    bool overflow = false;
#pragma omp parallel num_threads(T) reduction(|| : overflow)
    {
      int t = omp_get_thread_num();
      size_t a = n * t / T, e = n * (t + 1) / T;
      alignas(64) static thread_local uint32_t buf[NB][16];
      std::vector<size_t> pos(NB);
      uint32_t* base = scr + size_t(t) * NB * cap;  // region (t,b) at base + b*cap
      for (size_t b = 0; b < NB; ++b) pos[b] = b * cap;
      for (size_t j = a; j < e; ++j) {
        uint32_t x = in[j];
        size_t b = x >> SH;
        size_t p = pos[b]++;
        buf[b][p & 15] = x;
        if ((p & 15) == 15) {
          if (__builtin_expect(p >= (b + 1) * cap, 0)) { overflow = true; break; }
          _mm512_stream_si512((__m512i*)(base + p - 15), _mm512_load_si512(buf[b]));
        }
      }
      for (size_t b = 0; b < NB; ++b) {
        size_t p = pos[b];
        if ((p & 15) != 0) {
          size_t ls = p & ~size_t(15);
          _mm512_mask_storeu_epi32(base + ls, (__mmask16)((1u << (p - ls)) - 1), _mm512_load_si512(buf[b]));
        }
        fill[size_t(t) * NB + b] = p - b * cap;
      }
      _mm_sfence();
    }
    if (overflow) return false;
    std::vector<size_t> off(NB + 1, 0);
    for (size_t b = 0; b < NB; ++b) {
      size_t c = 0;
      for (int t = 0; t < T; ++t) c += fill[size_t(t) * NB + b];
      off[b + 1] = off[b] + c;
    }
#pragma omp parallel num_threads(T)
    {
      int t = omp_get_thread_num();
#pragma omp for schedule(dynamic, 4)
      for (size_t b = 0; b < NB; ++b) {
        uint32_t* dst = out + off[b];
        size_t o = 0;
        for (int s = 0; s < T; ++s) {
          size_t c = fill[size_t(s) * NB + b];
          std::memcpy(dst + o, scr + (size_t(s) * NB + b) * cap, c * 4);
          o += c;
        }
        if (o > 1) x86simdsortStatic::qsort(dst, o);
      }
      (void)t;
    }
    return true;
  }
};

// General version: parallel histogram, exact (thread,bucket) regions in `out`,
// write-combined scatter, then in-place in-cache sort of each bucket.
template <int B>
void psort_counted(const uint32_t* in, uint32_t* out, size_t n, int T) {
  constexpr size_t NB = size_t(1) << B;
  constexpr int SH = 32 - B;
  std::vector<size_t> cnt(size_t(T) * NB, 0), start(size_t(T) * NB), boff(NB + 1);
#pragma omp parallel num_threads(T)
  {
    int t = omp_get_thread_num();
    size_t a = n * t / T, e = n * (t + 1) / T;
    size_t* c = cnt.data() + size_t(t) * NB;
    for (size_t j = a; j < e; ++j) c[in[j] >> SH]++;
#pragma omp barrier
#pragma omp single
    {
      size_t s = 0;
      for (size_t b = 0; b < NB; ++b) {
        boff[b] = s;
        for (int u = 0; u < T; ++u) { start[size_t(u) * NB + b] = s; s += cnt[size_t(u) * NB + b]; }
      }
      boff[NB] = s;
    }
    alignas(64) static thread_local uint32_t buf[NB][16];
    std::vector<size_t> pos(start.begin() + size_t(t) * NB, start.begin() + size_t(t + 1) * NB);
    const size_t* beg = start.data() + size_t(t) * NB;
    for (size_t j = a; j < e; ++j) {
      uint32_t x = in[j];
      size_t b = x >> SH;
      size_t p = pos[b]++;
      buf[b][p & 15] = x;
      if ((p & 15) == 15) {
        size_t ls = p - 15;
        if (ls >= beg[b]) _mm512_stream_si512((__m512i*)(out + ls), _mm512_load_si512(buf[b]));
        else _mm512_mask_storeu_epi32(out + ls, (__mmask16)(0xFFFFu << (beg[b] - ls)), _mm512_load_si512(buf[b]));
      }
    }
    for (size_t b = 0; b < NB; ++b) {
      size_t p = pos[b];
      if (p > beg[b] && (p & 15) != 0) {
        size_t ls = p & ~size_t(15);
        uint32_t lo = beg[b] > ls ? uint32_t(beg[b] - ls) : 0;
        __mmask16 m = (__mmask16)(((1u << (p - ls)) - 1) & (0xFFFFu << lo));
        _mm512_mask_storeu_epi32(out + ls, m, _mm512_load_si512(buf[b]));
      }
    }
    _mm_sfence();
#pragma omp barrier
#pragma omp for schedule(dynamic, 4)
    for (size_t b = 0; b < NB; ++b) {
      size_t c = boff[b + 1] - boff[b];
      if (c > 1) x86simdsortStatic::qsort(out + boff[b], c);
    }
  }
}

int main(int argc, char** argv) {
  std::string dist = argv[1];
  size_t n = std::stoull(argv[2]);
  sm = std::stoull(argv[3]);
  int rounds = std::atoi(argv[4]);
  std::string only = argc > 5 ? argv[5] : "";
  const int T = 4;
  uint32_t* in = (uint32_t*)big((n + 64) * 4);
  uint32_t* out = (uint32_t*)big((n + 64) * 4);
  uint32_t* scr = (uint32_t*)big((n + n / 4 + (size_t(1) << 20)) * 4);
  size_t evn = (size_t(1) << 30) / 8;
  uint64_t* ev = (uint64_t*)big(evn * 8);
  for (size_t i = 0; i < n; ++i) {
    uint64_t r = splitmix();
    in[i] = dist == "uniform" ? (uint32_t)r : dist == "low28" ? (uint32_t)r & ((1u << 28) - 1)
                                                              : (uint32_t)(splitmix() % 1024) * 4194301u;
  }
  std::vector<uint32_t> ref(in, in + n);
  hwy::VQSort(ref.data(), n, hwy::SortAscending());
  uint64_t h1 = 0, h2 = 0;
  for (size_t i = 0; i < n; ++i) { h1 += in[i] * 0x9E3779B1ull + (in[i] ^ 0x5bd1e995u); h2 += ref[i] * 0x9E3779B1ull + (ref[i] ^ 0x5bd1e995u); }
  if (h1 != h2 || !std::is_sorted(ref.begin(), ref.end())) { std::puts("bad reference"); return 2; }
  PSort<10> ps10;
  PSort<12> ps12;
  struct M { std::string name; std::function<void()> f; };
  std::vector<M> ms = {
      {"vqsort_1t", [&] { std::memcpy(out, in, n * 4); hwy::VQSort(out, n, hwy::SortAscending()); }},
      {"xss_omp4", [&] { pcopy(out, in, n, T); x86simdsortStatic::qsort(out, n); }},
      {"ips4o_4", [&] { pcopy(out, in, n, T); ips4o::parallel::sort(out, out + n, std::less<>(), T); }},
      {"ips2ra_4", [&] { pcopy(out, in, n, T); ips2ra::parallel::sort(out, out + n, [](uint32_t v) { return v; }, T); }},
      {"pcount10_4", [&] { psort_counted<10>(in, out, n, T); }},
      {"pcount12_4", [&] { psort_counted<12>(in, out, n, T); }},
      {"psort10_4", [&] { if (!ps10.run(in, out, n, scr, T)) { pcopy(out, in, n, T); ips4o::parallel::sort(out, out + n, std::less<>(), T); } }},
      {"psort12_4", [&] { if (!ps12.run(in, out, n, scr, T)) { pcopy(out, in, n, T); ips4o::parallel::sort(out, out + n, std::less<>(), T); } }},
  };
  if (!only.empty()) {
    std::vector<M> k;
    for (auto& m : ms) if (("," + only + ",").find("," + m.name + ",") != std::string::npos) k.push_back(m);
    ms = k;
  }
  volatile uint64_t sink = 0;
  for (int r = -1; r < rounds; ++r)
    for (size_t k = 0; k < ms.size(); ++k) {
      auto& m = ms[(k + r + 1) % ms.size()];
      std::memset(out, 0, n * 4);
      for (size_t i = 0; i < evn; i += 8) ev[i] += 1;
      sink += ev[r & 7];
      auto t0 = std::chrono::steady_clock::now();
      m.f();
      auto t1 = std::chrono::steady_clock::now();
      bool ok = std::memcmp(out, ref.data(), n * 4) == 0;
      if (r >= 0 || !ok)
        std::printf("%s,%zu,%s,%d,%.3f,%s\n", dist.c_str(), n, m.name.c_str(), r,
                    std::chrono::duration<double, std::milli>(t1 - t0).count(), ok ? "ok" : "WRONG");
      std::fflush(stdout);
    }
}
