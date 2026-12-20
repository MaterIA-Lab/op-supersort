// Benchmark harness for idea 18 (1-bit counting sort with collision list).
// author: agent:claude-opus-5-5
// Contract: immutable input of n uint32, reusable pre-touched output (n+64)
// and scratch (n+64) supplied to every method; result must be in `out`.
// One thread pinned; a 1 GiB eviction sweep before every timed call.
#include <hwy/contrib/sort/vqsort.h>
#include <sched.h>
#include <sys/mman.h>

#include <chrono>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

#include "bitmap_sort.hpp"
#include "msd_wc.hpp"
#include "x86simdsort-static-incl.h"

static uint64_t sm_state;
static inline uint64_t splitmix() {
  uint64_t z = (sm_state += 0x9E3779B97F4A7C15ull);
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
  return z ^ (z >> 31);
}

static void* big_alloc(size_t bytes) {
  bytes = (bytes + (2u << 20) - 1) / (2u << 20) * (2u << 20);
  void* p = std::aligned_alloc(2u << 20, bytes);
  madvise(p, bytes, MADV_HUGEPAGE);
  std::memset(p, 1, bytes);
  return p;
}

static void lsd11(const uint32_t* in, uint32_t* out, size_t n, uint32_t* tmp) {
  static uint32_t h[3][2048];
  std::memset(h, 0, sizeof(h));
  for (size_t i = 0; i < n; ++i) {
    uint32_t x = in[i];
    h[0][x & 2047]++;
    h[1][(x >> 11) & 2047]++;
    h[2][x >> 22]++;
  }
  for (int d = 0; d < 3; ++d) {
    uint32_t s = 0;
    for (int b = 0; b < 2048; ++b) {
      uint32_t c = h[d][b];
      h[d][b] = s;
      s += c;
    }
  }
  for (size_t i = 0; i < n; ++i) { uint32_t x = in[i]; out[h[0][x & 2047]++] = x; }
  for (size_t i = 0; i < n; ++i) { uint32_t x = out[i]; tmp[h[1][(x >> 11) & 2047]++] = x; }
  for (size_t i = 0; i < n; ++i) { uint32_t x = tmp[i]; out[h[2][x >> 22]++] = x; }
}

int main(int argc, char** argv) {
  if (argc < 5) {
    std::fprintf(stderr, "usage: bench <dist> <n> <seed> <rounds> [methods,comma]\n");
    return 1;
  }
  std::string dist = argv[1];
  size_t n = std::stoull(argv[2]);
  uint64_t seed = std::stoull(argv[3]);
  int rounds = std::atoi(argv[4]);
  std::string only = argc > 5 ? argv[5] : "";
  cpu_set_t cs;
  CPU_ZERO(&cs);
  CPU_SET(2, &cs);
  sched_setaffinity(0, sizeof(cs), &cs);

  uint32_t* in = (uint32_t*)big_alloc((n + 64) * 4);
  uint32_t* out = (uint32_t*)big_alloc((n + 64) * 4);
  uint32_t* scr = (uint32_t*)big_alloc((n + n / 8 + 65536) * 4);
  size_t evn = (size_t(1) << 30) / 8;
  uint64_t* ev = (uint64_t*)big_alloc(evn * 8);

  sm_state = seed;
  for (size_t i = 0; i < n; ++i) {
    uint64_t r = splitmix();
    uint32_t x;
    if (dist == "uniform") x = (uint32_t)r;
    else if (dist == "low28") x = (uint32_t)r & ((1u << 28) - 1);
    else if (dist == "few1024") x = (uint32_t)(splitmix() % 1024) * 4194301u;
    else if (dist == "sorted") x = (uint32_t)((uint64_t)i * 0xFFFFFFFFull / n);
    else if (dist == "normal") {  // sum of 4 uniforms, centred
      uint64_t a = r & 0xFFFF, b = (r >> 16) & 0xFFFF, c = (r >> 32) & 0xFFFF, d = r >> 48;
      x = (uint32_t)((a + b + c + d) << 14);
    } else { std::fprintf(stderr, "bad dist\n"); return 1; }
    in[i] = x;
  }
  // reference result + independent check
  std::vector<uint32_t> ref(in, in + n);
  hwy::VQSort(ref.data(), n, hwy::SortAscending());
  uint64_t hin = 0, hre = 0;
  for (size_t i = 0; i < n; ++i) { hin += in[i] * 0x9E3779B1ull + (in[i] ^ 0x5bd1e995u); }
  for (size_t i = 0; i < n; ++i) { hre += ref[i] * 0x9E3779B1ull + (ref[i] ^ 0x5bd1e995u); }
  for (size_t i = 1; i < n; ++i) if (ref[i - 1] > ref[i]) { std::puts("REF UNSORTED"); return 2; }
  if (hin != hre) { std::puts("REF HASH MISMATCH"); return 2; }

  bcs::Workspace ws;
  struct M { std::string name; std::function<void()> f; };
  std::vector<M> ms = {
      {"vqsort", [&] { std::memcpy(out, in, n * 4); hwy::VQSort(out, n, hwy::SortAscending()); }},
      {"xss_avx512", [&] { std::memcpy(out, in, n * 4); x86simdsortStatic::qsort(out, n); }},
      {"lsd11", [&] { lsd11(in, out, n, scr); }},
      {"bcs9", [&] { bcs::sort_u32<9>(in, out, n, scr, ws); }},
      {"bcs10", [&] { bcs::sort_u32<10>(in, out, n, scr, ws); }},
      {"bcs11", [&] { bcs::sort_u32<11>(in, out, n, scr, ws); }},
      {"msdwc8", [&] { msdwc::sort_u32<8>(in, out, n); }},
      {"msdwc10", [&] { msdwc::sort_u32<10>(in, out, n); }},
      {"msdwc12", [&] { msdwc::sort_u32<12>(in, out, n); }},
      {"msd2_10_8", [&] { msdwc::sort2_u32<10, 8>(in, out, n); }},
      {"msd2_10_7", [&] { msdwc::sort2_u32<10, 7>(in, out, n); }},
      {"msd2_8_8", [&] { msdwc::sort2_u32<8, 8>(in, out, n); }},
      {"nohist10", [&] { msdwc::sort_nohist_u32<10>(in, out, n, scr); }},
      {"nohist12", [&] { msdwc::sort_nohist_u32<12>(in, out, n, scr); }},
      {"phase_hist10", [&] { msdwc::sort_u32<10, 1>(in, out, n); }},
      {"phase_scatter10", [&] { msdwc::sort_u32<10, 2>(in, out, n); }},
  };
  if (!only.empty()) {
    std::vector<M> keep;
    for (auto& m : ms) if (("," + only + ",").find("," + m.name + ",") != std::string::npos) keep.push_back(m);
    ms = keep;
  }
  volatile uint64_t sink = 0;
  for (int r = -1; r < rounds; ++r) {
    for (size_t k = 0; k < ms.size(); ++k) {
      auto& m = ms[(k + (r + 1)) % ms.size()];
      std::memset(out, 0, n * 4);
      for (size_t i = 0; i < evn; i += 8) ev[i] += 1;  // evict caches
      sink += ev[r & 7];
      auto t0 = std::chrono::steady_clock::now();
      m.f();
      auto t1 = std::chrono::steady_clock::now();
      double ms_ = std::chrono::duration<double, std::milli>(t1 - t0).count();
      bool ok = m.name.rfind("phase_", 0) == 0 || std::memcmp(out, ref.data(), n * 4) == 0;
      if (r >= 0 || !ok)
        std::printf("%s,%zu,%llu,%s,%d,%.3f,%s\n", dist.c_str(), n, (unsigned long long)seed,
                    m.name.c_str(), r, ms_, ok ? "ok" : "WRONG");
      std::fflush(stdout);
    }
  }
  return 0;
}
