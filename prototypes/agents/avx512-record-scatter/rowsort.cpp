// Full record sort references on one thread: tag sort + gather vs IPS4o / IPS2Ra on rows.
// author: agent:claude-opus-5-5
// Records: R bytes, uint32 key in the first 4 bytes, unique source id in bytes 8..15.
// Immutable input, reused pre-touched output, reused pre-touched uint64 tag scratch.
// Build (from repo root, references cloned into lab/ext):
//   g++ -O3 -march=native -std=c++20 -Ilab/ext/ips4o/include -Ilab/ext/ips2ra/include \
//       -Ilab/ext/x86-simd-sort/src prototypes/agents/avx512-record-scatter/rowsort.cpp -o rowsort
#include <immintrin.h>
#include <sched.h>
#include <sys/mman.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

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
template <int R> struct alignas(64) Row { uint32_t key; uint32_t pad; uint64_t id; uint64_t w[R / 8 - 2]; };

template <int R>
static void gather_nt(const Row<R>* src, const uint64_t* tags, Row<R>* out, size_t n) {
  constexpr size_t D = 16;
  for (size_t k = 0; k < n; ++k) {
    if (k + D < n) {
      const char* a = (const char*)&src[(uint32_t)tags[k + D]];
      _mm_prefetch(a, _MM_HINT_T0);
      if (R > 64) _mm_prefetch(a + 64, _MM_HINT_T0);
    }
    const __m512i* s = (const __m512i*)&src[(uint32_t)tags[k]];
    __m512i* d = (__m512i*)&out[k];
    for (int l = 0; l < R / 64; ++l) _mm512_stream_si512(d + l, _mm512_load_si512(s + l));
  }
  _mm_sfence();
}
template <int R>
static void make_tags(const Row<R>* src, uint64_t* tags, size_t n) {
  for (size_t i = 0; i < n; ++i) tags[i] = ((uint64_t)src[i].key << 32) | i;
}
template <int R>
static void copy_nt(const Row<R>* src, Row<R>* out, size_t n) {
  const __m512i* s = (const __m512i*)src; __m512i* d = (__m512i*)out;
  for (size_t i = 0; i < n * (R / 64); ++i) _mm512_stream_si512(d + i, _mm512_load_si512(s + i));
  _mm_sfence();
}
// LSD radix on 64-bit tags, sorting only the 32 key bits (index bits already ascending -> stable)
static void lsd_tags(uint64_t* a, uint64_t* b, size_t n) {
  size_t c[4][256] = {};
  for (size_t i = 0; i < n; ++i) { uint64_t k = a[i] >> 32; for (int d = 0; d < 4; ++d) c[d][(k >> (8 * d)) & 255]++; }
  for (int d = 0; d < 4; ++d) { size_t s = 0; for (int j = 0; j < 256; ++j) { size_t t = c[d][j]; c[d][j] = s; s += t; } }
  for (int d = 0; d < 4; ++d) {
    for (size_t i = 0; i < n; ++i) { uint64_t v = a[i]; b[c[d][(v >> (32 + 8 * d)) & 255]++] = v; }
    std::swap(a, b);
  }
}


// One stable MSD pass on full rows into 2^B buckets with software write-combining buffers
// (W rows per bucket, flushed with streaming stores), then per bucket: tags, AVX-512 sort,
// gather inside L2 into a small buffer and copy back into the output.
template <int R>
static void msd_rows(const Row<R>* src, Row<R>* out, size_t n, uint64_t* tags, Row<R>* tmp) {
  constexpr int B = 11; constexpr size_t NB = 1u << B; constexpr int W = 4;
  static size_t cnt[NB + 1], pos[NB];
  static Row<R> wc[NB][W];
  static uint8_t fill[NB];
  memset(cnt, 0, sizeof(cnt));
  for (size_t i = 0; i < n; ++i) cnt[(src[i].key >> (32 - B)) + 1]++;
  for (size_t b = 0; b < NB; ++b) cnt[b + 1] += cnt[b];
  for (size_t b = 0; b < NB; ++b) { pos[b] = cnt[b]; fill[b] = 0; }
  for (size_t i = 0; i < n; ++i) {
    size_t b = src[i].key >> (32 - B);
    if (i + 8 < n) _mm_prefetch((const char*)&src[i + 8], _MM_HINT_T0);
    wc[b][fill[b]] = src[i];
    if (++fill[b] == W) {
      size_t d = pos[b];
      if ((d & 0) == 0) {
        for (int r = 0; r < W; ++r) {
          const __m512i* s = (const __m512i*)&wc[b][r]; __m512i* o = (__m512i*)&out[d + r];
          for (int l = 0; l < R / 64; ++l) _mm512_stream_si512(o + l, _mm512_load_si512(s + l));
        }
      }
      pos[b] += W; fill[b] = 0;
    }
  }
  for (size_t b = 0; b < NB; ++b) for (int r = 0; r < fill[b]; ++r) out[pos[b] + r] = wc[b][r];
  _mm_sfence();
  for (size_t b = 0; b < NB; ++b) {
    size_t lo = cnt[b], m = cnt[b + 1] - lo;
    if (m < 2) continue;
    Row<R>* blk = out + lo;
    for (size_t i = 0; i < m; ++i) tags[i] = ((uint64_t)blk[i].key << 32) | i;
    x86simdsortStatic::qsort(tags, m);
    for (size_t i = 0; i < m; ++i) tmp[i] = blk[(uint32_t)tags[i]];
    memcpy(blk, tmp, m * R);
  }
}

// Same split without the counting pass: each bucket fills chained blocks of K rows taken
// from a bump-allocated scratch pool (n*R + NB*K*R bytes, reused), then each bucket is copied
// into an L2 buffer, its tags sorted, and rows written to the output with streaming stores.
template <int R>
static void blk_rows(const Row<R>* src, Row<R>* out, size_t n, uint64_t* tags, Row<R>* tmp, Row<R>* pool) {
  constexpr int B = 11; constexpr size_t NB = 1u << B; constexpr int W = 4; constexpr size_t K = 64;
  static std::vector<uint32_t> chain[NB];
  static size_t cur[NB], used[NB];
  static Row<R> wc[NB][W];
  static uint8_t fill[NB];
  size_t next = 0;
  for (size_t b = 0; b < NB; ++b) { chain[b].clear(); chain[b].push_back((uint32_t)next); cur[b] = next * K; used[b] = 0; fill[b] = 0; ++next; }
  for (size_t i = 0; i < n; ++i) {
    size_t b = src[i].key >> (32 - B);
    if (i + 8 < n) _mm_prefetch((const char*)&src[i + 8], _MM_HINT_T0);
    wc[b][fill[b]] = src[i];
    if (++fill[b] == W) {
      for (int r = 0; r < W; ++r) {
        const __m512i* s = (const __m512i*)&wc[b][r]; __m512i* o = (__m512i*)&pool[cur[b] + used[b] + r];
        for (int l = 0; l < R / 64; ++l) _mm512_stream_si512(o + l, _mm512_load_si512(s + l));
      }
      used[b] += W; fill[b] = 0;
      if (used[b] == K) { chain[b].push_back((uint32_t)next); cur[b] = next * K; used[b] = 0; ++next; }
    }
  }
  _mm_sfence();
  size_t o = 0;
  for (size_t b = 0; b < NB; ++b) {
    size_t m = 0;
    for (size_t c = 0; c + 1 < chain[b].size(); ++c) { memcpy(tmp + m, pool + (size_t)chain[b][c] * K, K * R); m += K; }
    memcpy(tmp + m, pool + cur[b], used[b] * R); m += used[b];
    memcpy(tmp + m, wc[b], fill[b] * R); m += fill[b];
    for (size_t i = 0; i < m; ++i) tags[i] = ((uint64_t)tmp[i].key << 32) | i;
    x86simdsortStatic::qsort(tags, m);
    for (size_t i = 0; i < m; ++i) {
      const __m512i* s = (const __m512i*)&tmp[(uint32_t)tags[i]]; __m512i* d = (__m512i*)&out[o + i];
      for (int l = 0; l < R / 64; ++l) _mm512_stream_si512(d + l, _mm512_load_si512(s + l));
    }
    o += m;
  }
  _mm_sfence();
}

template <int R>
static int run(size_t n, uint64_t seed, int reps, const char* tag) {
  Row<R>* src = (Row<R>*)big(n * R);
  Row<R>* out = (Row<R>*)big(n * R);
  uint64_t* tags = (uint64_t*)big(n * 8);
  uint64_t* tmp = (uint64_t*)big(std::max(n * 8, (size_t)(1 << 22)));
  Row<R>* pool = (Row<R>*)big(n * R + (2048 + 64) * 64 * R);
  uint64_t s = seed;
  for (size_t i = 0; i < n; ++i) {
    src[i].key = (uint32_t)splitmix(s); src[i].pad = 0; src[i].id = i;
    for (int w = 0; w < R / 8 - 2; ++w) src[i].w[w] = splitmix(s);
  }
  // reference order: stable sort by key
  std::vector<uint64_t> ref(n);
  for (size_t i = 0; i < n; ++i) ref[i] = ((uint64_t)src[i].key << 32) | i;
  std::sort(ref.begin(), ref.end());
  const char* names[] = {"xss_tags_gather", "lsd_tags_gather", "ips2ra_tags_gather", "ips4o_rows", "ips2ra_rows", "copy_nt", "xss_tags_only", "msd_rows_l2", "blk_rows_l2"};
  const int M = 9;
  std::vector<std::vector<double>> t(M);
  auto keycmp = [](const Row<R>& a, const Row<R>& b) { return a.key < b.key; };
  for (int rep = 0; rep <= reps; ++rep) {
    for (int j0 = 0; j0 < M; ++j0) {
      int j = (j0 + rep) % M;
      flush(src, n * R); flush(out, n * R); flush(tags, n * 8); flush(tmp, n * 8); flush(pool, n * R + (2048 + 64) * 64 * R);
      double t0 = now_ms();
      switch (j) {
        case 0: make_tags(src, tags, n); x86simdsortStatic::qsort(tags, n); gather_nt(src, tags, out, n); break;
        case 1: make_tags(src, tags, n); lsd_tags(tags, tmp, n); gather_nt(src, tags, out, n); break;
        case 2: make_tags(src, tags, n); ips2ra::sort(tags, tags + n); gather_nt(src, tags, out, n); break;
        case 3: copy_nt(src, out, n); ips4o::sort(out, out + n, keycmp); break;
        case 4: copy_nt(src, out, n); ips2ra::sort(out, out + n, [](const Row<R>& r) { return r.key; }); break;
        case 5: copy_nt(src, out, n); break;
        case 8: blk_rows(src, out, n, tags, (Row<R>*)tmp, pool); break;
        case 7: msd_rows(src, out, n, tags, (Row<R>*)tmp); break;
        case 6: make_tags(src, tags, n); x86simdsortStatic::qsort(tags, n); break;
      }
      double t1 = now_ms();
      bool ok = true;
      bool stable = (j <= 2 || j >= 7);
      for (size_t k = 0; k < n && ok; ++k) {
        if (j == 5) { ok = out[k].id == k; continue; }
        if (j == 6) { ok = tags[k] == ref[k]; continue; }
        if (out[k].key != (uint32_t)(ref[k] >> 32)) ok = false;
        if (stable && out[k].id != (uint32_t)ref[k]) ok = false;
        const Row<R>& o = src[out[k].id];
        if (memcmp(&o, &out[k], R) != 0) ok = false;
      }
      if (!ok) { fprintf(stderr, "VERIFY FAILED %s\n", names[j]); return 1; }
      if (rep > 0) { t[j].push_back(t1 - t0); printf("raw,%s,%d,%zu,%llu,%d,%s,%.4f\n", tag, R, n, (unsigned long long)seed, rep, names[j], t1 - t0); }
    }
  }
  for (int j = 0; j < M; ++j) {
    auto v = t[j]; std::sort(v.begin(), v.end());
    printf("median,%s,%d,%zu,%llu,%s,%.3f,min,%.3f\n", tag, R, n, (unsigned long long)seed, names[j], v[v.size() / 2], v[0]);
  }
  fflush(stdout);
  return 0;
}

int main(int argc, char** argv) {
  cpu_set_t cs; CPU_ZERO(&cs); CPU_SET(2, &cs); sched_setaffinity(0, sizeof(cs), &cs);
  int R = atoi(argv[1]); size_t n = strtoull(argv[2], 0, 10); uint64_t seed = strtoull(argv[3], 0, 10);
  int reps = argc > 4 ? atoi(argv[4]) : 5; const char* tag = argc > 5 ? argv[5] : "dev";
  if (R == 64) return run<64>(n, seed, reps, tag);
  if (R == 128) return run<128>(n, seed, reps, tag);
  return 2;
}
