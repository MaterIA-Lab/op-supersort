// Reference matrix and memory-pass floor for mainstream sort classes.
// One binary, one class/size/thread-count per invocation. Linux, GCC.
// Author: agent:claude-opus-5-5 (SuperSort, run 2026-12-21-mainstream-headroom)
#include <algorithm>
#include <cmath>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <thread>
#include <vector>
#include <omp.h>
#include <immintrin.h>
#include <sched.h>
#include <sys/mman.h>

#include "hwy/base.h"
#include "hwy/contrib/sort/vqsort.h"
#include "ips4o.hpp"
#include "ips2ra.hpp"
#include "pdqsort.h"
#define XSS_USE_OPENMP 1
#include "x86simdsort-static-incl.h"

using hwy::K64V64;
static double now() {
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
static uint64_t splitmix(uint64_t& s) {
  uint64_t z = (s += 0x9E3779B97F4A7C15ull);
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
  return z ^ (z >> 31);
}
template <class T> static T* alloc(size_t n) {
  void* p = aligned_alloc(4096, ((n * sizeof(T) + 4095) / 4096) * 4096);
  madvise(p, n * sizeof(T), MADV_HUGEPAGE);
  memset(p, 0, n * sizeof(T));
  return (T*)p;
}
static inline uint64_t mix(uint64_t x) { uint64_t s = x; return splitmix(s); }
static uint64_t keyof(uint32_t x) { return x; }
static uint64_t keyof(uint64_t x) { return x; }
static uint64_t keyof(const K64V64& x) { return x.key; }
static uint64_t fp(uint32_t x) { return mix(x); }
static uint64_t fp(uint64_t x) { return mix(x); }
static uint64_t fp(const K64V64& x) { return mix(x.key ^ mix(x.value)); }

template <class T> static void gen(T* a, size_t n, uint64_t seed, int dist);
template <> void gen<uint32_t>(uint32_t* a, size_t n, uint64_t seed, int dist) {
  uint64_t s = seed;
  for (size_t i = 0; i < n; i++) a[i] = (uint32_t)splitmix(s);
}
template <> void gen<uint64_t>(uint64_t* a, size_t n, uint64_t seed, int dist) {
  uint64_t s = seed;
  for (size_t i = 0; i < n; i++) a[i] = splitmix(s);
}
template <> void gen<K64V64>(K64V64* a, size_t n, uint64_t seed, int dist) {
  uint64_t s = seed;
  const char* d = getenv("KV_DUP");  // correctness check only: keys drawn from a small set
  uint64_t mod = d ? strtoull(d, 0, 10) : 0;
  for (size_t i = 0; i < n; i++) { a[i].key = splitmix(s); if (mod) a[i].key = (a[i].key % mod) * 0x9E3779B97F4A7C15ull; a[i].value = i; }
  const char* g = getenv("KV_GEN");  // Addendum G scope diagnostics
  if (g) {
    std::string gs = g; uint64_t s2 = seed ^ 0xABCDEFull;
    for (size_t i = 0; i < n; i++) {
      uint64_t r = splitmix(s2);
      if (gs == "narrow32") a[i].key = r & 0xFFFFFFFFull;
      else if (gs == "dup1000") a[i].key = (r % 1000) * 0x9E3779B97F4A7C15ull;
      else if (gs == "zipf") { double u = ((r >> 11) + 1) * (1.0 / 9007199254740992.0); uint64_t rank = (uint64_t)(1.0 / std::pow(u, 1.2)); a[i].key = mix(rank); }
      else a[i].key = r;
    }
    if (gs == "sorted") std::sort(a, a + n, [](const K64V64& x, const K64V64& y) { return x.key < y.key; });
  }
}

template <class T> static bool verify(const T* a, size_t n, uint64_t want) {
  uint64_t h = 0;
  for (size_t i = 0; i < n; i++) {
    h += fp(a[i]);
    if (i && keyof(a[i]) < keyof(a[i - 1])) return false;
  }
  return h == want;
}

// Simple LSD radix (11-bit digits for u32, 8 passes of 8 bits for 64-bit keys), out of place, result copied back if needed.
template <class T> static void lsd(T* a, size_t n, T* tmp) {
  constexpr int KB = sizeof(keyof(T{})) == 8 && !std::is_same<T, uint32_t>::value ? 64 : 32;
  constexpr int D = (KB == 32) ? 11 : 8;
  constexpr int P = (KB + D - 1) / D;
  std::vector<size_t> cnt((size_t)P << D);
  for (size_t i = 0; i < n; i++) {
    uint64_t k = keyof(a[i]);
    for (int p = 0; p < P; p++) cnt[((size_t)p << D) + ((k >> (p * D)) & ((1u << D) - 1))]++;
  }
  T *src = a, *dst = tmp;
  for (int p = 0; p < P; p++) {
    size_t* c = &cnt[(size_t)p << D];
    size_t sum = 0;
    for (size_t b = 0; b < (1u << D); b++) { size_t t = c[b]; c[b] = sum; sum += t; }
    for (size_t i = 0; i < n; i++) { T v = src[i]; dst[c[(keyof(v) >> (p * D)) & ((1u << D) - 1)]++] = v; }
    std::swap(src, dst);
  }
  if (src != a) memcpy(a, src, n * sizeof(T));
}

struct Extract32 { uint32_t operator()(uint32_t x) const { return x; } };
struct Extract64 { uint64_t operator()(uint64_t x) const { return x; } };
struct ExtractKV { uint64_t operator()(const K64V64& x) const { return x.key; } };


// ---- kv references added after the first matrix (same protocol) ----
// Prefix-index tags: tag = top (64-s) key bits | row index, SIMD sort of the tags,
// exact repair of rows whose prefixes tie, prefetched gather, copy back.
static void tag_gather_kv(K64V64* a, size_t n, K64V64* tmp, uint64_t* tags, int threads) {
  int s = 0; while (((size_t)1 << s) < n) s++;
  const uint64_t lowmask = ((uint64_t)1 << s) - 1;
  #pragma omp parallel for num_threads(threads) schedule(static)
  for (size_t i = 0; i < n; i++) tags[i] = (a[i].key & ~lowmask) | i;
  if (threads == 1) hwy::VQSort(tags, n, hwy::SortAscending());
  else x86simdsortStatic::qsort(tags, n);
  // Repair: runs that start in each thread's chunk.
  #pragma omp parallel num_threads(threads)
  {
    int t = omp_get_thread_num(), nt = omp_get_num_threads();
    size_t b = n * t / nt, e = n * (t + 1) / nt;
    for (size_t i = b; i < e; i++) {
      if (i > 0 && ((tags[i] ^ tags[i - 1]) & ~lowmask) == 0) continue;  // not a run start
      size_t j = i + 1;
      while (j < n && ((tags[j] ^ tags[i]) & ~lowmask) == 0) j++;
      if (j - i > 1) {
        std::sort(tags + i, tags + j, [&](uint64_t x, uint64_t y) {
          uint64_t kx = a[x & lowmask].key, ky = a[y & lowmask].key; return kx < ky; });
      }
      i = j - 1;
    }
  }
  #pragma omp parallel num_threads(threads)
  {
    int t = omp_get_thread_num(), nt = omp_get_num_threads();
    size_t b = n * t / nt, e = n * (t + 1) / nt;
    for (size_t i = b; i < e; i++) {
      if (i + 16 < e) __builtin_prefetch(&a[tags[i + 16] & lowmask]);
      tmp[i] = a[tags[i] & lowmask];
    }
    #pragma omp barrier
    memcpy(a + b, tmp + b, (e - b) * sizeof(K64V64));
  }
}
// Structure-of-arrays route: split keys and values, AVX-512 key-value quicksort, interleave.
static void xss_soa_kv(K64V64* a, size_t n, uint64_t* keys, uint64_t* vals, int threads) {
  #pragma omp parallel for num_threads(threads) schedule(static)
  for (size_t i = 0; i < n; i++) { keys[i] = a[i].key; vals[i] = a[i].value; }
  x86simdsortStatic::keyvalue_qsort(keys, vals, n);
  #pragma omp parallel for num_threads(threads) schedule(static)
  for (size_t i = 0; i < n; i++) { a[i].key = keys[i]; a[i].value = vals[i]; }
}

// ---- Addendum B control: MSD radix distribution (software write-combining) + VQSort per bucket ----
template <class T> static constexpr int keybits() { return std::is_same<T, uint32_t>::value ? 32 : 64; }
// Local key narrowing (idea 28): sort one bucket blk[0..n) into out[0..n) using rebased uint32 tags.
static void tag64_bucket(const K64V64* blk, size_t n, K64V64* out, std::vector<uint64_t>& tags) {
  if (tags.size() < n) tags.resize(n);
  int b = 0; while (((size_t)1 << b) < n) b++;
  const uint64_t lowm = ((uint64_t)1 << b) - 1;
  uint64_t* t = tags.data();
  for (size_t i = 0; i < n; i++) t[i] = (blk[i].key & ~lowm) | i;
  hwy::VQSort(t, n, hwy::SortAscending());
  for (size_t i = 1; i < n; i++) {
    if ((t[i] ^ t[i - 1]) > lowm) continue;
    size_t s0 = i - 1, j = i + 1;
    while (j < n && (t[j] ^ t[s0]) <= lowm) j++;
    std::sort(t + s0, t + j, [&](uint64_t x, uint64_t y) { return blk[x & lowm].key < blk[y & lowm].key; });
    i = j - 1;
  }
  for (size_t i = 0; i < n; i++) out[i] = blk[t[i] & lowm];
}
static void narrow_bucket(const K64V64* blk, size_t n, K64V64* out, std::vector<uint32_t>& tags) {
  if (tags.size() < n) tags.resize(n);
  uint64_t mn = ~0ull, mx = 0;
  for (size_t i = 0; i < n; i++) { uint64_t k = blk[i].key; mn = k < mn ? k : mn; mx = k > mx ? k : mx; }
  int b = 0; while (((size_t)1 << b) < n) b++;
  if (b > 24) { memcpy(out, blk, n * sizeof(K64V64)); hwy::VQSort(out, n, hwy::SortAscending()); return; }
  uint64_t range = mx - mn;
  int bits = range ? 64 - __builtin_clzll(range) : 0;
  int shift = std::max(0, bits - (32 - b));
  uint32_t* t = tags.data();
  for (size_t i = 0; i < n; i++) t[i] = (uint32_t)(((blk[i].key - mn) >> shift) << b) | (uint32_t)i;
  hwy::VQSort(t, n, hwy::SortAscending());
  const uint32_t lowm = (1u << b) - 1;
  if (shift > 0) {
    for (size_t i = 1; i < n; i++) {
      if ((t[i] ^ t[i - 1]) > lowm) continue;
      size_t s0 = i - 1, j = i + 1;
      while (j < n && (t[j] ^ t[s0]) <= lowm) j++;
      std::sort(t + s0, t + j, [&](uint32_t x, uint32_t y) { return blk[x & lowm].key < blk[y & lowm].key; });
      i = j - 1;
    }
  }
  for (size_t i = 0; i < n; i++) out[i] = blk[t[i] & lowm];
}
template <class T, int NARROW = 0, bool NT = false> static void msd_vqsort(T* a, size_t n, T* tmp, int threads) {
  int lg = 0; while (((size_t)1 << lg) < n) lg++;
  int B = NARROW ? std::min(12, std::max(1, lg - 13)) : std::min(12, std::max(1, lg - 18));
  const size_t nb = (size_t)1 << B;
  const int sh = keybits<T>() - B;
  constexpr int E = 64 / sizeof(T);
  std::vector<size_t> hist((size_t)threads * nb, 0), start(nb + 1, 0);
  static const bool phase = getenv("MSD_PHASE");
  double p0 = now(), p1 = 0, p2 = 0;
  #pragma omp parallel num_threads(threads)
  {
    int t = omp_get_thread_num();
    size_t lo = n * t / threads, hi = n * (t + 1) / threads;
    size_t* h = &hist[(size_t)t * nb];
    for (size_t i = lo; i < hi; i++) h[keyof(a[i]) >> sh]++;
    #pragma omp barrier
    #pragma omp single
    {
      size_t sum = 0;
      for (size_t b = 0; b < nb; b++) {
        start[b] = sum;
        for (int u = 0; u < threads; u++) { size_t c = hist[(size_t)u * nb + b]; hist[(size_t)u * nb + b] = sum; sum += c; }
      }
      start[nb] = sum;
    }
    // Scatter through per-bucket 64-byte buffers.
    alignas(64) static thread_local T buf[4096 * E];
    static thread_local uint8_t cnt[4096];
    static thread_local uint8_t thr[4096];
    memset(cnt, 0, nb);
    size_t* pos = &hist[(size_t)t * nb];
    if constexpr (NT) {
      // First flush of each slice only reaches the next 64-byte boundary; later flushes are aligned streaming stores.
      for (size_t b = 0; b < nb; b++) { size_t r = pos[b] % E; thr[b] = (uint8_t)(r ? E - r : E); }
      for (size_t i = lo; i < hi; i++) {
        T v = a[i]; size_t b = keyof(v) >> sh;
        buf[b * E + cnt[b]] = v;
        if (++cnt[b] == thr[b]) {
          if (thr[b] == E) _mm512_stream_si512((__m512i*)(tmp + pos[b]), _mm512_load_si512((const void*)&buf[b * E]));
          else { memcpy(tmp + pos[b], &buf[b * E], thr[b] * sizeof(T)); thr[b] = E; }
          pos[b] += cnt[b]; cnt[b] = 0;
        }
      }
      _mm_sfence();
    } else {
      for (size_t i = lo; i < hi; i++) {
        T v = a[i]; size_t b = keyof(v) >> sh;
        buf[b * E + cnt[b]] = v;
        if (++cnt[b] == E) { memcpy(tmp + pos[b], &buf[b * E], 64); pos[b] += E; cnt[b] = 0; }
      }
    }
    for (size_t b = 0; b < nb; b++) { memcpy(tmp + pos[b], &buf[b * E], cnt[b] * sizeof(T)); pos[b] += cnt[b]; }
    #pragma omp barrier
    #pragma omp single
    p2 = now();
    #pragma omp for schedule(dynamic, 1)
    for (size_t b = 0; b < nb; b++) {
      size_t s0 = start[b], len = start[b + 1] - s0;
      if constexpr (NARROW == 1 && std::is_same<T, K64V64>::value) {
        static thread_local std::vector<uint32_t> tg;
        narrow_bucket(tmp + s0, len, a + s0, tg);
      } else if constexpr (NARROW == 2 && std::is_same<T, K64V64>::value) {
        static thread_local std::vector<uint64_t> tg64;
        tag64_bucket(tmp + s0, len, a + s0, tg64);
      } else {
        if (len > 1) hwy::VQSort(tmp + s0, len, hwy::SortAscending());
        memcpy(a + s0, tmp + s0, len * sizeof(T));
      }
    }
  }
  if (phase) fprintf(stderr, "msd B=%d scatter+hist %.1f ms, sort+copy %.1f ms\n", B, (p2 - p0) * 1e3, (now() - p2) * 1e3);
}

int main(int argc, char** argv) {
  if (argc < 6) { fprintf(stderr, "usage: bench type(u32|u64|kv) log2n threads reps seed [methods]\n"); return 1; }
  std::string type = argv[1];
  size_t n = (size_t)1 << atoi(argv[2]);
  int threads = atoi(argv[3]), reps = atoi(argv[4]);
  uint64_t seed = strtoull(argv[5], 0, 10);
  std::string only = argc > 6 ? argv[6] : "";
  omp_set_num_threads(threads);

  auto run = [&](auto* tag) {
    using T = std::remove_pointer_t<decltype(tag)>;
    T* in = alloc<T>(n);
    T* a = alloc<T>(n);
    T* tmp = alloc<T>(n);
    gen<T>(in, n, seed, 0);
    uint64_t want = 0;
    for (size_t i = 0; i < n; i++) want += fp(in[i]);
    std::vector<std::pair<std::string, std::function<void()>>> m;
    uint64_t* tags = alloc<uint64_t>(2 * n);
    // Floors: one in-place read+write pass, and a copy into a resident buffer.
    m.push_back({"floor_rw", [&] {
      #pragma omp parallel for num_threads(threads) schedule(static)
      for (size_t i = 0; i < n; i++) { if constexpr (std::is_same<T, K64V64>::value) { a[i].value += 1; a[i].key ^= 1; } else a[i] = a[i] ^ 1; }
    }});
    m.push_back({"floor_copy", [&] {
      #pragma omp parallel num_threads(threads)
      { int t = omp_get_thread_num(), nt = omp_get_num_threads(); size_t b = n * t / nt, e = n * (t + 1) / nt;
        memcpy(tmp + b, a + b, (e - b) * sizeof(T)); }
    }});
    if (threads == 1) {
      m.push_back({"std_sort", [&] { std::sort(a, a + n, [](const T& x, const T& y) { return keyof(x) < keyof(y); }); }});
      m.push_back({"pdqsort_branchless", [&] { pdqsort_branchless(a, a + n, [](const T& x, const T& y) { return keyof(x) < keyof(y); }); }});
      m.push_back({"vqsort", [&] { hwy::VQSort(a, n, hwy::SortAscending()); }});
      m.push_back({"ips4o", [&] { ips4o::sort(a, a + n, [](const T& x, const T& y) { return keyof(x) < keyof(y); }); }});
      if constexpr (std::is_same<T, uint32_t>::value) m.push_back({"ips2ra", [&] { ips2ra::sort(a, a + n, Extract32{}); }});
      if constexpr (std::is_same<T, uint64_t>::value) m.push_back({"ips2ra", [&] { ips2ra::sort(a, a + n, Extract64{}); }});
      if constexpr (std::is_same<T, K64V64>::value) m.push_back({"ips2ra", [&] { ips2ra::sort(a, a + n, ExtractKV{}); }});
      if constexpr (!std::is_same<T, K64V64>::value) m.push_back({"xss_avx512", [&] { x86simdsortStatic::qsort(a, n); }});
      m.push_back({"lsd_radix", [&] { lsd(a, n, tmp); }});
    } else {
      m.push_back({"ips4o_par", [&] { ips4o::parallel::sort(a, a + n, [](const T& x, const T& y) { return keyof(x) < keyof(y); }, threads); }});
      if constexpr (std::is_same<T, uint32_t>::value) m.push_back({"ips2ra_par", [&] { ips2ra::parallel::sort(a, a + n, Extract32{}, threads); }});
      if constexpr (std::is_same<T, uint64_t>::value) m.push_back({"ips2ra_par", [&] { ips2ra::parallel::sort(a, a + n, Extract64{}, threads); }});
      if constexpr (std::is_same<T, K64V64>::value) m.push_back({"ips2ra_par", [&] { ips2ra::parallel::sort(a, a + n, ExtractKV{}, threads); }});
      if constexpr (!std::is_same<T, K64V64>::value) m.push_back({"xss_avx512_omp", [&] { x86simdsortStatic::qsort(a, n); }});
    }
    m.push_back({"msd_vqsort", [&] { msd_vqsort(a, n, tmp, threads); }});
    m.push_back({"msd_vqsort_nt", [&] { msd_vqsort<T, 0, true>(a, n, tmp, threads); }});
    if constexpr (std::is_same<T, K64V64>::value) {
      m.push_back({"tag_gather", [&] { tag_gather_kv(a, n, tmp, tags, threads); }});
      m.push_back({"msd_narrow", [&] { msd_vqsort<T, 1>(a, n, tmp, threads); }});
      m.push_back({"msd_tag64", [&] { msd_vqsort<T, 2>(a, n, tmp, threads); }});
      m.push_back({"msd_narrow_nt", [&] { msd_vqsort<T, 1, true>(a, n, tmp, threads); }});
      m.push_back({"msd_tag64_nt", [&] { msd_vqsort<T, 2, true>(a, n, tmp, threads); }});
      m.push_back({"xss_soa_kv", [&] { xss_soa_kv(a, n, tags, tags + n, threads); }});
    }
    // Warm up every method once, then rotate order across reps.
    std::vector<std::vector<double>> t(m.size());
    for (int r = -1; r < reps; r++) {
      for (size_t j = 0; j < m.size(); j++) {
        size_t k = (j + (r < 0 ? 0 : r)) % m.size();
        if (!only.empty() && only.find(m[k].first) == std::string::npos && m[k].first.rfind("floor", 0) != 0) continue;
        memcpy(a, in, n * sizeof(T));
        double t0 = now(); m[k].second(); double t1 = now();
        if (m[k].first.rfind("floor", 0) != 0 && !verify(a, n, want)) { printf("VERIFY_FAIL %s\n", m[k].first.c_str()); return; }
        if (r >= 0) t[k].push_back(t1 - t0);
      }
    }
    for (size_t k = 0; k < m.size(); k++) {
      if (t[k].empty()) continue;
      std::vector<double> s = t[k]; std::sort(s.begin(), s.end());
      printf("%s,%s,%zu,%d,%llu,%s,%.6f,%.6f,%.6f", type.c_str(), argv[2], n, threads, (unsigned long long)seed, m[k].first.c_str(),
             s[s.size() / 2], s.front(), s.back());
      for (double x : t[k]) printf(",%.6f", x);
      printf("\n");
      fflush(stdout);
    }
  };
  if (type == "u32") run((uint32_t*)nullptr);
  else if (type == "u64") run((uint64_t*)nullptr);
  else if (type == "kv") run((K64V64*)nullptr);
  return 0;
}
