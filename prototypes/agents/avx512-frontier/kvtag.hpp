// KV (AoS {u64 key, u64 value}) strong composite references, agent: claude 2026-12-23.
// tag_gather: global (normalized key prefix | row index) u64 tags, xss sort, prefetched gather, exact tie repair.
// msd_tag:    min/max pass, fine 2^16-bin histogram of normalized keys, equi-depth bucket LUT,
//             one scatter pass of whole records into scratch, then per bucket an in-cache
//             (bucket-relative prefix | local index) tag sort and gather straight into the caller array.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <vector>
#include <sys/mman.h>
#include "x86simdsort-static-incl.h"
#include <chrono>
#include <cstdio>
static inline double kv_now(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}

namespace kvtag {

template <class R> static inline uint64_t K(const R& r) { return r.k; }

static inline int bits_for(uint64_t x) { return x ? 64 - __builtin_clzll(x) : 0; }

template <class T> struct Buf {
  T* p = nullptr; size_t bytes = 0;
  explicit Buf(size_t n) {
    bytes = (n * sizeof(T) + (2u << 20) - 1) & ~size_t((2u << 20) - 1);
    p = (T*)aligned_alloc(2u << 20, bytes ? bytes : (2u << 20));
    if (getenv("KV_HUGE")) madvise(p, bytes, MADV_HUGEPAGE);
  }
  ~Buf() { free(p); }
  T& operator[](size_t i) { return p[i]; }
};

// Sort records out[0..n) whose tags (prefix<<ib | idx) were sorted: runs with equal prefix may hold
// different full keys; repair them exactly by a small std::sort on the run.
template <class R> static void repair(R* out, const uint64_t* tags, size_t n, int ib) {
  size_t i = 0;
  while (i < n) {
    size_t j = i + 1; uint64_t p = tags[i] >> ib;
    while (j < n && (tags[j] >> ib) == p) j++;
    if (j - i > 1) {
      bool need = false; for (size_t t = i + 1; t < j; t++) if (out[t].k != out[i].k) { need = true; break; }
      if (need) std::sort(out + i, out + j, [](const R& a, const R& b) { return a.k < b.k; });
    }
    i = j;
  }
}

template <class R> void tag_gather(R* a, size_t n) {
  if (n < 2) return;
  uint64_t mn = ~0ull, mx = 0;
  for (size_t i = 0; i < n; i++) { mn = std::min(mn, a[i].k); mx = std::max(mx, a[i].k); }
  int ib = std::max(1, bits_for(n - 1));
  int rb = bits_for(mx - mn); int pb = 64 - ib; int sh = rb > pb ? rb - pb : 0;
  Buf<uint64_t> tags(n);
  for (size_t i = 0; i < n; i++) tags[i] = (((a[i].k - mn) >> sh) << ib) | i;
  x86simdsortStatic::qsort(tags.p, n);
  Buf<R> out(n); const uint64_t msk = (ib == 64) ? ~0ull : ((1ull << ib) - 1);
  constexpr size_t PF = 32;
  for (size_t i = 0; i < n; i++) {
    if (i + PF < n) __builtin_prefetch(&a[tags[i + PF] & msk]);
    out[i] = a[tags[i] & msk];
  }
  if (sh) repair(out.p, tags.p, n, ib);
  memcpy(a, out.p, n * sizeof(R));
}

template <class R> void msd_tag(R* a, size_t n) {
  if (n < 4096) { tag_gather(a, n); return; }
  uint64_t mn = ~0ull, mx = 0;
  for (size_t i = 0; i < n; i++) { mn = std::min(mn, a[i].k); mx = std::max(mx, a[i].k); }
  if (mn == mx) return;
  double T0 = kv_now();
  int rb = bits_for(mx - mn); int fs = rb > 16 ? rb - 16 : 0;  // fine bin = (k-mn)>>fs < 2^16
  std::vector<uint32_t> fine(1u << 16, 0);
  for (size_t i = 0; i < n; i++) fine[(a[i].k - mn) >> fs]++;
  // equi-depth buckets over fine bins, target ~32K records (512 KiB) per bucket
  const size_t target = 32768;
  std::vector<uint16_t> lut(1u << 16);
  std::vector<size_t> bstart; bstart.reserve(4096); bstart.push_back(0);
  size_t acc = 0, nb = 0;
  for (uint32_t f = 0; f < (1u << 16); f++) {
    if (acc >= target && nb < 65534) { nb++; bstart.push_back(bstart.back() + acc); acc = 0; }
    lut[f] = (uint16_t)nb; acc += fine[f];
  }
  nb++; bstart.push_back(bstart.back() + acc);  // bstart[nb] == n
  std::vector<size_t> off(bstart.begin(), bstart.end() - 1);
  double T1 = kv_now();
  Buf<R> s(n);
  if (getenv("KV_PREFAULT")) memset((void*)s.p, 0, n * sizeof(R));
  double T2 = kv_now();
  for (size_t i = 0; i < n; i++) { const R r = a[i]; s[off[lut[(r.k - mn) >> fs]]++] = r; }
  double T3 = kv_now(); double tt = 0, ts = 0, tg = 0;
  // per bucket: in-cache tag sort + gather back into a
  size_t maxb = 0; for (size_t b = 0; b < nb; b++) maxb = std::max(maxb, bstart[b + 1] - bstart[b]);
  Buf<uint64_t> tags(maxb);
  for (size_t b = 0; b < nb; b++) {
    size_t lo = bstart[b], m = bstart[b + 1] - lo; if (!m) continue;
    R* src = s.p + lo; R* dst = a + lo;
    if (m == 1) { dst[0] = src[0]; continue; }
    uint64_t bmn = ~0ull, bmx = 0;
    for (size_t i = 0; i < m; i++) { bmn = std::min(bmn, src[i].k); bmx = std::max(bmx, src[i].k); }
    int ib = std::max(1, bits_for(m - 1)); int brb = bits_for(bmx - bmn); int pb = 64 - ib; int sh = brb > pb ? brb - pb : 0;
    double a0 = kv_now();
    for (size_t i = 0; i < m; i++) tags[i] = (((src[i].k - bmn) >> sh) << ib) | i;
    double a1 = kv_now();
    x86simdsortStatic::qsort(tags.p, m);
    double a2 = kv_now();
    const uint64_t msk = (1ull << ib) - 1;
    for (size_t i = 0; i < m; i++) dst[i] = src[tags[i] & msk];
    if (sh) repair(dst, tags.p, m, ib);
    double a3 = kv_now(); tt += a1 - a0; ts += a2 - a1; tg += a3 - a2;
  }
  if (getenv("KV_PHASES")) fprintf(stderr, "msd_tag n=%zu nb=%zu: hist+lut %.2f ms, alloc %.2f, scatter %.2f, tags %.2f, tagsort %.2f, gather %.2f\n", n, nb, (T1-T0)*1e3, (T2-T1)*1e3, (T3-T2)*1e3, tt*1e3, ts*1e3, tg*1e3);
}

}  // namespace kvtag
