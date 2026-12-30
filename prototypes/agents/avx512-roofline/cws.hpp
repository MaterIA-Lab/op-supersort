// Idea 38: carry-window sort for locally disordered uint32 keys. Exactly sorted output for any input.
// Protocol: runs/2026-12-27-carry-window-sort/protocol.md
// author: agent:claude-opus-5-5
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>
#include "hwy/contrib/sort/vqsort.h"
#include "x86simdsort-static-incl.h"
#include "bitonic512.hpp"

namespace cws {

struct Stats { size_t repairs = 0, moved = 0, final_w = 0; bool fallback = false; };

// Branchless two-way merge of sorted A[0,na) and B[0,nb) into M.
static inline void merge(const uint32_t *A, size_t na, const uint32_t *B, size_t nb, uint32_t *M) {
  size_t ia = 0, ib = 0, k = 0;
  while (ia < na && ib < nb) {
    uint32_t a = A[ia], b = B[ib];
    bool ta = a <= b;
    M[k++] = ta ? a : b;
    ia += ta; ib += !ta;
  }
  while (ia < na) M[k++] = A[ia++];
  while (ib < nb) M[k++] = B[ib++];
}

static void sort_small(uint32_t *p, size_t m) { x86simdsortStatic::qsort(p, m); }


// Register fast path: window of V registers (16*V keys). Processes whole blocks while emissions stay ordered.
// Returns the number of keys consumed from a (rd) and emitted (wr); the carry is left in carry[].
template <int V>
inline bool fast_path(uint32_t *a, size_t n, size_t &rd, size_t &wr, uint32_t *carry, size_t &nc) {
  const bn::Tables &t = bn::tables();
  constexpr size_t W = 16 * V;
  __m512i c[V], b[V];
  for (int i = 0; i < V; i++) c[i] = _mm512_loadu_si512(a + 16 * i);
  bn::sort_regs<V>(c, t);
  rd = W; wr = 0;
  uint32_t last = 0;
  bool first = true;
  while (rd + W <= n) {
    for (int i = 0; i < V; i++) b[i] = _mm512_loadu_si512(a + rd + 16 * i);
    bn::sort_regs<V>(b, t);
    bn::merge_carry<V>(c, b, t);  // c = lowest W (to emit), b = highest W (new carry)
    uint32_t lo = (uint32_t)_mm_cvtsi128_si32(_mm512_castsi512_si128(c[0]));
    if (!first && lo < last) {  // violation: hand state back to the general path
      for (int i = 0; i < V; i++) { _mm512_storeu_si512(carry + 16 * i, c[i]); _mm512_storeu_si512(carry + W + 16 * i, b[i]); }
      nc = 2 * W; rd += W; return false;
    }
    first = false;
    for (int i = 0; i < V; i++) _mm512_storeu_si512(a + wr + 16 * i, c[i]);
    wr += W; rd += W;
    last = (uint32_t)_mm_extract_epi32(_mm512_extracti32x4_epi32(c[V - 1], 3), 3);
    for (int i = 0; i < V; i++) c[i] = b[i];
  }
  for (int i = 0; i < V; i++) _mm512_storeu_si512(carry + 16 * i, c[i]);
  nc = W; return true;
}

inline Stats general(uint32_t *a, size_t n, size_t W0, size_t Wmax, Stats st,
                     size_t rd0 = 0, size_t wr0 = 0, const uint32_t *c0 = nullptr, size_t nc0 = 0) {
  if (n <= 2 * Wmax) {
    if (c0) memcpy(a + wr0, c0, nc0 * 4);  // resumed state: put the carry back before sorting everything
    hwy::VQSort(a, n, hwy::SortAscending()); st.fallback = true; return st;
  }
  std::vector<uint32_t> C(2 * Wmax), X(Wmax), M(3 * Wmax), T;
  size_t W = W0;
  size_t nc, rd, wr;  // carry size, next unread position, next output position (wr + nc == rd)
  if (c0) { nc = nc0; memcpy(C.data(), c0, nc * 4); rd = rd0; wr = wr0; }
  else { nc = W; memcpy(C.data(), a, W * 4); sort_small(C.data(), nc); rd = W; wr = 0; }
  const size_t budget = n / 8;
  while (rd < n) {
    size_t nb = std::min(W, n - rd);
    memcpy(X.data(), a + rd, nb * 4); rd += nb;
    sort_small(X.data(), nb);
    merge(C.data(), nc, X.data(), nb, M.data());
    size_t tot = nc + nb, keep = std::min(W, tot), emit = tot - keep;
    if (emit) {
      memcpy(a + wr, M.data(), emit * 4);
      if (wr > 0 && a[wr] < a[wr - 1]) {
        // Repair: merge the new sorted segment [wr, wr+emit) backwards into the sorted prefix [0, wr).
        size_t q = std::upper_bound(a, a + wr, a[wr]) - a;  // first prefix position greater than a[wr]
        size_t len = wr - q;
        if (st.moved + len > budget) {
          // Give up before repairing: restore the carry into consumed positions and sort everything with vqsort.
          memcpy(a + wr + emit, M.data() + emit, keep * 4);
          hwy::VQSort(a, n, hwy::SortAscending()); st.fallback = true; st.final_w = W; return st;
        }
        st.repairs++; st.moved += len;
        T.resize(len); memcpy(T.data(), a + q, len * 4);
        // merge T (prefix tail) with segment into a[q, wr + emit), right to left
        size_t i = len, j = emit, k = wr + emit;
        const uint32_t *S = M.data();
        while (i && j) { if (T[i - 1] > S[j - 1]) a[--k] = T[--i]; else a[--k] = S[--j]; }
        while (i) a[--k] = T[--i];
        while (j) a[--k] = S[--j];
        if (len > W && W < Wmax) W = std::min(Wmax, W * 4);
      }
      wr += emit;
    }
    memcpy(C.data(), M.data() + emit, keep * 4); nc = keep;
  }
  // Emit the final carry.
  memcpy(a + wr, C.data(), nc * 4);
  if (wr > 0 && a[wr] < a[wr - 1]) {
    size_t q = std::upper_bound(a, a + wr, a[wr]) - a, len = wr - q;
    st.repairs++; st.moved += len;
    T.resize(len); memcpy(T.data(), a + q, len * 4);
    std::vector<uint32_t> S(a + wr, a + wr + nc);
    size_t i = len, j = nc, k = wr + nc;
    while (i && j) { if (T[i - 1] > S[j - 1]) a[--k] = T[--i]; else a[--k] = S[--j]; }
    while (i) a[--k] = T[--i];
    while (j) a[--k] = S[--j];
  }
  st.final_w = W;
  return st;
}

// Emit sorted S[0,m) at a[wr..wr+m) and repair against the sorted prefix a[0,wr).
inline void emit_repair(uint32_t *a, size_t wr, const uint32_t *S, size_t m, Stats &st) {
  memcpy(a + wr, S, m * 4);
  if (wr == 0 || m == 0 || a[wr] >= a[wr - 1]) return;
  size_t q = std::upper_bound(a, a + wr, a[wr]) - a, len = wr - q;
  st.repairs++; st.moved += len;
  std::vector<uint32_t> T(a + q, a + wr), U(S, S + m);
  size_t i = len, j = m, k = wr + m;
  while (i && j) { if (T[i - 1] > U[j - 1]) a[--k] = T[--i]; else a[--k] = U[--j]; }
  while (i) a[--k] = T[--i];
  while (j) a[--k] = U[--j];
}

struct Resume { size_t rd = 0, wr = 0, nc = 0; std::vector<uint32_t> carry; };
template <int V>
inline bool try_fast(uint32_t *a, size_t n, Stats &st, Resume &rs) {
  constexpr size_t W = 16 * V;
  alignas(64) uint32_t carry[2 * W];
  size_t rd, wr, nc;
  bool ok = fast_path<V>(a, n, rd, wr, carry, nc);
  if (!ok) { rs.rd = rd; rs.wr = wr; rs.nc = nc; rs.carry.assign(carry, carry + nc); return false; }
  // tail: fewer than W unread keys
  size_t tl = n - rd;
  std::vector<uint32_t> X(a + rd, a + n), M(nc + tl);
  if (tl) sort_small(X.data(), tl);
  merge(carry, nc, X.data(), tl, M.data());
  emit_repair(a, wr, M.data(), nc + tl, st);
  st.final_w = W;
  return true;
}

inline Stats sort(uint32_t *a, size_t n) {
  Stats st;
  if (n < 1024) { hwy::VQSort(a, n, hwy::SortAscending()); st.fallback = true; return st; }
  Resume rs;
  if (try_fast<4>(a, n, st, rs)) return st;  // window 64
  // A violation late in the array: keep the sorted prefix and continue with the general path.
  if (rs.wr >= n / 16) return general(a, n, 256, 4096, st, rs.rd, rs.wr, rs.carry.data(), rs.nc);
  memcpy(a + rs.wr, rs.carry.data(), rs.nc * 4);  // early violation: the array is again a permutation; restart wider
  if (try_fast<16>(a, n, st, rs)) return st;  // window 256
  if (rs.wr >= n / 16) return general(a, n, 1024, 4096, st, rs.rd, rs.wr, rs.carry.data(), rs.nc);
  memcpy(a + rs.wr, rs.carry.data(), rs.nc * 4);
  return general(a, n, 1024, 4096, st);
}
}  // namespace cws
