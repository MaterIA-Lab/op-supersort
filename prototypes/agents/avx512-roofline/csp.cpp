// Idea 20: chunk-staged sample partition (csp) vs vqsort, xss and MSD radix + vqsort.
// Protocol: runs/2026-12-27-staged-partition/protocol.md
// author: agent:claude-opus-5-5
#include <algorithm>
#include <chrono>
#include <cmath>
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

static uint64_t sm(uint64_t &s) {
  uint64_t z = (s += 0x9e3779b97f4a7c15ULL);
  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
  z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
  return z ^ (z >> 31);
}
static double now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
static void flush(const void *p, size_t b) { const char *c = (const char *)p; for (size_t i = 0; i < b; i += 64) _mm_clflushopt((void *)(c + i)); _mm_mfence(); }
static uint32_t *map(size_t bytes, bool populate) {
  void *p = mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | (populate ? MAP_POPULATE : 0), -1, 0);
  if (p == MAP_FAILED) { perror("mmap"); exit(1); }
  return (uint32_t *)p;
}

// Out-of-place split of src[0,len) into dst[0,len): keys < p ascending from 0, others descending from len.
static inline size_t split(const uint32_t *__restrict src, uint32_t *__restrict dst, size_t len, uint32_t p) {
  const __m512i P = _mm512_set1_epi32((int)p);
  size_t l = 0, r = len, i = 0;
  for (; i + 16 <= len; i += 16) {
    __m512i v = _mm512_loadu_si512(src + i);
    __mmask16 m = _mm512_cmplt_epu32_mask(v, P);
    unsigned cl = _mm_popcnt_u32(m);
    _mm512_mask_compressstoreu_epi32(dst + l, m, v);
    l += cl; r -= 16 - cl;
    _mm512_mask_compressstoreu_epi32(dst + r, (__mmask16)~m, v);
  }
  if (i < len) {
    __mmask16 t = (__mmask16)((1u << (len - i)) - 1);
    __m512i v = _mm512_maskz_loadu_epi32(t, src + i);
    __mmask16 m = _mm512_cmplt_epu32_mask(v, P) & t, nm = (__mmask16)(~m) & t;
    _mm512_mask_compressstoreu_epi32(dst + l, m, v);
    l += _mm_popcnt_u32(m); r -= _mm_popcnt_u32(nm);
    _mm512_mask_compressstoreu_epi32(dst + r, nm, v);
  }
  return l;
}

double g_phase[4];
// Copy with non-temporal stores (no read-for-ownership): scalar head and tail up to 64-byte alignment of dst.
static void nt_copy(uint32_t *dst, const uint32_t *src, size_t n) {
  size_t i = 0;
  while (i < n && ((uintptr_t)(dst + i) & 63)) { dst[i] = src[i]; i++; }
  for (; i + 16 <= n; i += 16) _mm512_stream_si512((__m512i *)(dst + i), _mm512_loadu_si512(src + i));
  for (; i < n; i++) dst[i] = src[i];
}
struct CSP {
  bool nt = false;
  static constexpr size_t CHUNK = 131072;  // keys per chunk (512 KiB)
  size_t n, B, L, nchunks;
  std::vector<uint32_t> spl;      // spl[k], k = 1..B-1: lower bound of bucket k
  std::vector<uint32_t> gstart;   // gstart[c*(B+1) + b]: start of bucket b's group in chunk c (absolute index); b = B is the chunk end
  uint32_t *bufA, *bufB; uint32_t *bbuf = nullptr; size_t bbuf_cap = 0;
  explicit CSP(size_t n_) : n(n_) {
    size_t want = std::max<size_t>(1, (n + 65535) / 131072);
    B = 1; while (B * 2 <= want * 1.4142) B *= 2;  // nearest power of two to n/128K (geometric)
    L = 0; while ((size_t(1) << L) < B) L++;
    nchunks = (n + CHUNK - 1) / CHUNK;
    spl.assign(B, 0);
    gstart.assign(nchunks * (B + 1), 0);
    bufA = (uint32_t *)aligned_alloc(64, CHUNK * 4);
    bufB = (uint32_t *)aligned_alloc(64, CHUNK * 4);
    memset(bufA, 0, CHUNK * 4); memset(bufB, 0, CHUNK * 4);
  }
  ~CSP() { free(bufA); free(bufB); }
  void sort(uint32_t *a, uint32_t *scratch) {
    if (B == 1) { hwy::VQSort(a, n, hwy::SortAscending()); return; }
    double p0 = now();
    // 1. Splitters from a sorted sample of 16*B keys.
    size_t S = 16 * B; std::vector<uint32_t> smp(S); uint64_t s = 0x5eed ^ n;
    for (size_t i = 0; i < S; i++) smp[i] = a[sm(s) % n];
    hwy::VQSort(smp.data(), S, hwy::SortAscending());
    for (size_t k = 1; k < B; k++) spl[k] = smp[k * 16];
    double p1 = now();
    // 2. Pass 1: partition every chunk by the splitter tree in L2, last level into scratch.
    std::vector<uint32_t> lo(B + 1), lo2(B + 1);
    for (size_t c = 0; c < nchunks; c++) {
      size_t base = c * CHUNK, len = std::min(CHUNK, n - base);
      lo[0] = 0; lo[1] = (uint32_t)len;  // 1 subrange
      const uint32_t *src = a + base;
      for (size_t lev = 0; lev < L; lev++) {
        size_t parts = size_t(1) << lev, width = B >> lev;
        uint32_t *dst = (lev + 1 == L && !nt) ? scratch + base : ((lev & 1) ? bufB : bufA);
        for (size_t j = 0; j < parts; j++) {
          size_t l0 = lo[j], l1 = lo[j + 1];
          size_t mid = j * width + width / 2;
          size_t cl = split(src + l0, dst + l0, l1 - l0, spl[mid]);
          lo2[2 * j] = (uint32_t)l0; lo2[2 * j + 1] = (uint32_t)(l0 + cl);
        }
        lo2[2 * parts] = (uint32_t)len;
        std::swap(lo, lo2);
        src = dst;
      }
      if (nt) nt_copy(scratch + base, src, len);
      uint32_t *g = &gstart[c * (B + 1)];
      for (size_t b = 0; b <= B; b++) g[b] = (uint32_t)(base + lo[b]);
    }
    double p2 = now(); double tg = 0, ts = 0;
    if (nt && bbuf_cap < 4 * CHUNK) { free(bbuf); bbuf_cap = 4 * CHUNK; bbuf = (uint32_t *)aligned_alloc(64, bbuf_cap * 4); }
    // 3. Pass 2: gather each bucket into its final range of a, sort there while it is in L2.
    size_t pos = 0;
    for (size_t b = 0; b < B; b++) {
      size_t start = pos; double q0 = now();
      size_t sz = 0;
      for (size_t c = 0; c < nchunks; c++) { const uint32_t *g = &gstart[c * (B + 1)]; sz += g[b + 1] - g[b]; }
      bool viabuf = nt && sz <= bbuf_cap;  // oversized buckets (skew, duplicates) take the direct path
      for (size_t c = 0; c < nchunks; c++) {
        const uint32_t *g = &gstart[c * (B + 1)];
        size_t len = g[b + 1] - g[b];
        memcpy((viabuf ? bbuf + (pos - start) : a + pos), scratch + g[b], len * 4);
        pos += len;
      }
      double q1 = now();
      if (viabuf) { hwy::VQSort(bbuf, pos - start, hwy::SortAscending()); nt_copy(a + start, bbuf, pos - start); }
      else hwy::VQSort(a + start, pos - start, hwy::SortAscending());
      double q2 = now(); tg += q1 - q0; ts += q2 - q1;
    }
    g_phase[0] += p1 - p0; g_phase[1] += p2 - p1; g_phase[2] += tg; g_phase[3] += ts;
  }
};

// Known combination: MSD radix on the top L bits into scratch, then vqsort per bucket in its final range.
static void msd_vq(uint32_t *a, uint32_t *scratch, size_t n, size_t L) {
  if (L == 0) { hwy::VQSort(a, n, hwy::SortAscending()); return; }
  size_t R = size_t(1) << L; int sh = 32 - (int)L;
  std::vector<size_t> h(R * 4, 0);
  size_t i = 0;
  for (; i + 4 <= n; i += 4) { h[(a[i] >> sh)]++; h[R + (a[i + 1] >> sh)]++; h[2 * R + (a[i + 2] >> sh)]++; h[3 * R + (a[i + 3] >> sh)]++; }
  for (; i < n; i++) h[a[i] >> sh]++;
  std::vector<size_t> off(R + 1); size_t acc = 0;
  for (size_t d = 0; d < R; d++) { off[d] = acc; acc += h[d] + h[R + d] + h[2 * R + d] + h[3 * R + d]; }
  off[R] = acc;
  std::vector<size_t> cur(off.begin(), off.end() - 1);
  for (i = 0; i < n; i++) { uint32_t v = a[i]; scratch[cur[v >> sh]++] = v; }
  for (size_t d = 0; d < R; d++) {
    size_t len = off[d + 1] - off[d];
    memcpy(a + off[d], scratch + off[d], len * 4);
    hwy::VQSort(a + off[d], len, hwy::SortAscending());
  }
}

int main(int argc, char **argv) {
  if (argc < 7) { fprintf(stderr, "usage: csp n seed reps dist contract methods\n  dist: uniform|exp|dup1k|sorted  contract: resident|fresh\n"); return 1; }
  size_t n = strtoull(argv[1], 0, 10); uint64_t seed = strtoull(argv[2], 0, 10); int reps = atoi(argv[3]);
  std::string dist = argv[4], contract = argv[5];
  std::vector<std::string> ms; { std::string cur; for (char *c = argv[6];; c++) { if (*c == ',' || !*c) { if (!cur.empty()) ms.push_back(cur); cur.clear(); if (!*c) break; } else cur += *c; } }
  bool fresh = contract == "fresh";
  size_t bytes = n * 4;
  uint32_t *src = map(bytes, true), *work = map(bytes, true), *ref = map(bytes, true);
  uint32_t *scr = fresh ? nullptr : map(bytes, true);
  uint64_t s = seed;
  if (dist == "dup1k") { uint32_t vals[1024]; for (auto &v : vals) v = (uint32_t)sm(s); for (size_t i = 0; i < n; i++) src[i] = vals[sm(s) & 1023]; }
  else for (size_t i = 0; i < n; i++) {
    uint64_t r = sm(s);
    if (dist == "exp") { double u = (r >> 11) * (1.0 / 9007199254740992.0); src[i] = (uint32_t)(std::pow(u, 4.0) * 4294967295.0); }
    else src[i] = (uint32_t)r;
  }
  if (dist == "sorted") hwy::VQSort(src, n, hwy::SortAscending());
  memcpy(ref, src, bytes); std::sort(ref, ref + n);
  CSP csp(n);
  size_t L = csp.L;
  for (int r = -1; r < reps; r++) {
    for (size_t mi = 0; mi < ms.size(); mi++) {
      const std::string &m = ms[(mi + (size_t)(r + 1)) % ms.size()];
      memcpy(work, src, bytes);
      flush(work, bytes); flush(src, bytes); flush(ref, bytes); if (scr) flush(scr, bytes);
      double t0 = now();
      uint32_t *sc = scr;
      bool need = (m == "csp" || m == "csp_nt" || m == "msd_vq");
      if (fresh && need) sc = map(bytes, false);
      if (m == "vqsort") hwy::VQSort(work, n, hwy::SortAscending());
      else if (m == "xss") x86simdsortStatic::qsort(work, n);
      else if (m == "msd_vq") msd_vq(work, sc, n, L);
      else if (m == "csp") { csp.nt = false; csp.sort(work, sc); }
      else if (m == "csp_nt") { csp.nt = true; csp.sort(work, sc); }
      else { fprintf(stderr, "unknown %s\n", m.c_str()); return 1; }
      if (fresh && need) munmap(sc, bytes);
      double t1 = now();
      if (memcmp(work, ref, bytes)) { fprintf(stderr, "VERIFY FAIL %s n=%zu dist=%s\n", m.c_str(), n, dist.c_str()); return 2; }
      if (r >= 0 && m.rfind("csp", 0) == 0 && getenv("CSP_PHASES")) fprintf(stderr, "phases ns/key: sample %.3f pass1 %.3f gather %.3f bucket-sort %.3f\n", g_phase[0]*1e9/n, g_phase[1]*1e9/n, g_phase[2]*1e9/n, g_phase[3]*1e9/n);
      memset(g_phase, 0, sizeof g_phase);
      if (r >= 0) printf("%zu,%llu,%s,%s,%d,%s,%zu,%.4f,%.4f\n", n, (unsigned long long)seed, dist.c_str(), contract.c_str(), r, m.c_str(), csp.B, (t1 - t0) * 1e3, (t1 - t0) * 1e9 / n);
      fflush(stdout);
    }
  }
}
