// Records contract (runs/2026-11-12-record-permutation): 64- or 128-byte rows aligned to 64 bytes,
// uint32 key, unique uint32 origin id, immutable input, fresh contiguous output allocated and
// returned inside the timer, unstable ascending order by key. One thread pinned to CPU 3.
// Fills the brief's open gap: IPS4o (and IPS2Ra) sorting whole rows, against vqsort /
// x86-simd-sort argsort + software-prefetched gather, on an AVX-512 host.
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <vector>
#include <immintrin.h>
#include <sched.h>
#include <sys/mman.h>

#include "hwy/contrib/sort/vqsort.h"
#include "x86simdsort-static-incl.h"
#include "ips4o.hpp"
#include "ips2ra.hpp"

template <int W> struct alignas(64) Row { uint32_t key; uint32_t id; uint8_t pad[W - 8]; };

static uint64_t sm_state;
static inline uint64_t splitmix() {
  uint64_t z = (sm_state += 0x9E3779B97F4A7C15ull);
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
  return z ^ (z >> 31);
}
static double now_ms() {
  return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
static std::vector<char> ev(size_t(512) << 20, 1);
static void evict() { for (size_t i = 0; i < ev.size(); i += 64) ev[i]++; }

// HUGEOUT=1: every allocation made inside the timer (output rows and tag arrays) is 2 MiB
// aligned and advised MADV_HUGEPAGE. Applied to all methods alike.
static bool g_hugeout = false;
static void* talloc(size_t bytes) {
  if (!g_hugeout) return aligned_alloc(64, ((bytes + 63) / 64) * 64);
  size_t sz = ((bytes + (2u << 20) - 1) >> 21) << 21;
  void* p = aligned_alloc(size_t(2) << 20, sz);
  madvise(p, sz, MADV_HUGEPAGE);
  return p;
}
template <int W> static Row<W>* alloc_rows(size_t n) { return (Row<W>*)talloc(n * sizeof(Row<W>)); }

template <int W, bool NT>
static void gather(Row<W>* out, const Row<W>* in, const uint64_t* tags, size_t n) {
  constexpr size_t PF = 32;
  for (size_t i = 0; i < n; i++) {
    if (i + PF < n) {
      const char* p = (const char*)&in[(uint32_t)tags[i + PF]];
      _mm_prefetch(p, _MM_HINT_T0);
      if (W == 128) _mm_prefetch(p + 64, _MM_HINT_T0);
    }
    const Row<W>* s = &in[(uint32_t)tags[i]];
    if constexpr (NT) {
      for (int l = 0; l < W / 64; l++)
        _mm512_stream_si512((__m512i*)((char*)&out[i] + 64 * l), _mm512_load_si512((const char*)s + 64 * l));
    } else {
      for (int l = 0; l < W / 64; l++)
        _mm512_store_si512((char*)&out[i] + 64 * l, _mm512_load_si512((const char*)s + 64 * l));
    }
  }
  if (NT) _mm_sfence();
}

template <int W> struct Method { std::string name; std::function<Row<W>*(const Row<W>*, size_t)> f; };

template <int W, int SORTER, bool NT>
static Row<W>* argsort_gather(const Row<W>* in, size_t n) {
  uint64_t* tags = (uint64_t*)talloc(n * 8);
  for (size_t i = 0; i < n; i++) tags[i] = (uint64_t(in[i].key) << 32) | i;
  if (SORTER == 0) hwy::VQSort(tags, n, hwy::SortAscending());
  else x86simdsortStatic::qsort(tags, n);
  Row<W>* out = alloc_rows<W>(n);
  gather<W, NT>(out, in, tags, n);
  free(tags);
  return out;
}

// Idea 25: invert the sorted tags into ranks, then read rows sequentially and write each to
// its rank. NT=true uses full-line non-temporal stores (no read for ownership).
template <int W, int SORTER, bool NT>
static Row<W>* argsort_scatter(const Row<W>* in, size_t n) {
  uint64_t* tags = (uint64_t*)talloc(n * 8);
  for (size_t i = 0; i < n; i++) tags[i] = (uint64_t(in[i].key) << 32) | i;
  if (SORTER == 0) hwy::VQSort(tags, n, hwy::SortAscending());
  else x86simdsortStatic::qsort(tags, n);
  uint32_t* rank = (uint32_t*)talloc(n * 4);
  for (size_t r = 0; r < n; r++) rank[(uint32_t)tags[r]] = (uint32_t)r;
  free(tags);
  Row<W>* out = alloc_rows<W>(n);
  for (size_t i = 0; i < n; i++) {
    char* d = (char*)&out[rank[i]];
    const char* s = (const char*)&in[i];
    for (int l = 0; l < W / 64; l++) {
      __m512i v = _mm512_load_si512(s + 64 * l);
      if constexpr (NT) _mm512_stream_si512((__m512i*)(d + 64 * l), v); else _mm512_store_si512(d + 64 * l, v);
    }
  }
  if (NT) _mm_sfence();
  free(rank);
  return out;
}

template <int W> static std::vector<Method<W>> methods() {
  std::vector<Method<W>> m;
  m.push_back({"vq_gather_pf", argsort_gather<W, 0, false>});
  m.push_back({"vq_gather_pf_nt", argsort_gather<W, 0, true>});
  m.push_back({"xss_gather_pf", argsort_gather<W, 1, false>});
  m.push_back({"xss_gather_pf_nt", argsort_gather<W, 1, true>});
  m.push_back({"vq_scatter_nt", argsort_scatter<W, 0, true>});
  m.push_back({"xss_scatter_nt", argsort_scatter<W, 1, true>});
  m.push_back({"xss_scatter", argsort_scatter<W, 1, false>});
  m.push_back({"ips4o_rows", [](const Row<W>* in, size_t n) {
    Row<W>* out = alloc_rows<W>(n); memcpy(out, in, n * sizeof(Row<W>));
    ips4o::sort(out, out + n, [](const Row<W>& a, const Row<W>& b) { return a.key < b.key; });
    return out; }});
  m.push_back({"ips2ra_rows", [](const Row<W>* in, size_t n) {
    Row<W>* out = alloc_rows<W>(n); memcpy(out, in, n * sizeof(Row<W>));
    ips2ra::sort(out, out + n, [](const Row<W>& a) { return a.key; });
    return out; }});
  m.push_back({"copy_diag", [](const Row<W>* in, size_t n) {
    Row<W>* out = alloc_rows<W>(n); memcpy(out, in, n * sizeof(Row<W>)); return out; }});
  if (const char* only = getenv("ONLY")) {
    std::string o = std::string(",") + only + ",";
    std::vector<Method<W>> f;
    for (auto& x : m) if (o.find("," + x.name + ",") != std::string::npos) f.push_back(x);
    m = f;
  }
  return m;
}

template <int W>
static bool verify(const Row<W>* out, const Row<W>* in, size_t n, std::vector<uint8_t>& seen) {
  seen.assign(n, 0);
  for (size_t i = 0; i < n; i++) {
    if (i && out[i - 1].key > out[i].key) return false;
    uint32_t id = out[i].id;
    if (id >= n || seen[id]) return false;
    seen[id] = 1;
    if (memcmp(&out[i], &in[id], W) != 0) return false;
  }
  return true;
}

template <int W>
static void run(const std::string& dist, size_t n, uint64_t seed, int reps) {
  Row<W>* in = alloc_rows<W>(n);
  sm_state = seed;
  for (size_t i = 0; i < n; i++) {
    uint64_t r = splitmix();
    in[i].key = dist == "low12" ? (uint32_t)(r & 0xFFF) : (uint32_t)r;
    in[i].id = (uint32_t)i;
    for (int b = 0; b < W - 8; b++) in[i].pad[b] = (uint8_t)(i * 131 + b * 7);
  }
  auto ms = methods<W>();
  std::vector<uint8_t> seen;
  for (int r = -1; r < reps; r++) {
    for (size_t j = 0; j < ms.size(); j++) {
      auto& m = ms[(j + (size_t)(r + 1)) % ms.size()];
      evict();
      double t0 = now_ms();
      Row<W>* out = m.f(in, n);
      double t1 = now_ms();
      bool ok = m.name == "copy_diag" ? memcmp(out, in, n * W) == 0 : verify<W>(out, in, n, seen);
      free(out);
      if (!ok) { fprintf(stderr, "VERIFY FAIL %s\n", m.name.c_str()); exit(2); }
      if (r >= 0) printf("%d,%s,%zu,%llu,%s,%d,%.4f,1,%d\n", W, dist.c_str(), n, (unsigned long long)seed, m.name.c_str(), r, t1 - t0, g_hugeout ? 1 : 0);
    }
    fflush(stdout);
  }
  free(in);
}

int main(int argc, char** argv) {
  // usage: records <64|128> <uniform|low12> <log2n> <seed> <reps>
  if (argc < 6) return 1;
  g_hugeout = getenv("HUGEOUT") && atoi(getenv("HUGEOUT")) == 1;
  cpu_set_t cs; CPU_ZERO(&cs); CPU_SET(3, &cs); sched_setaffinity(0, sizeof(cs), &cs);
  int w = atoi(argv[1]); std::string dist = argv[2]; size_t n = size_t(1) << atoi(argv[3]);
  uint64_t seed = strtoull(argv[4], 0, 10); int reps = atoi(argv[5]);
  if (w == 64) run<64>(dist, n, seed, reps); else run<128>(dist, n, seed, reps);
}
