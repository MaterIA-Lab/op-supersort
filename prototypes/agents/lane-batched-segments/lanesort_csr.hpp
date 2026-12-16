// Variable-length CSR row sort with lane-batched networks.
// Rows are binned on the fly into length classes 4/8/16/32; each class keeps a
// pending queue and sorts a full batch (one segment per lane) when it fills.
// Rows longer than 32 fall back to x86-simd-sort per row.
// author: agent:claude-opus-5-5
#pragma once
#include "lanesort.hpp"
#include "x86simdsort-static-incl.h"

namespace lanesort {

static uint32_t dummy_row[64];

static inline __mmask16 lowmask16(uint32_t n) { return (__mmask16)((1u << n) - 1u); }

// ---------------- keys ----------------
template <int L> constexpr int batch_rows_keys() { return L <= 16 ? 256 / L : 16; }

template <int L, int NL = L>
static inline void batch_keys(uint32_t *const *P, const uint32_t *N) {
  const __m512i MAX = _mm512_set1_epi32(-1);
  if constexpr (L <= 16) {
    constexpr int R = 16 / L;
    __m512i r[16];
    for (int i = 0; i < 16; ++i) {
      __m512i z = MAX;
      for (int q = 0; q < R; ++q) {
        int row = i * R + q;
        z = _mm512_mask_loadu_epi32(z, (__mmask16)(lowmask16(N[row]) << (q * L)), P[row] - q * L);
      }
      r[i] = z;
    }
    transpose16(r);
    for (int g = 0; g < R; ++g) network_keys<NL>(r + g * L);
    transpose16(r);
    for (int i = 0; i < 16; ++i)
      for (int q = 0; q < R; ++q) {
        int row = i * R + q;
        _mm512_mask_storeu_epi32(P[row] - q * L, (__mmask16)(lowmask16(N[row]) << (q * L)), r[i]);
      }
  } else {
    static_assert(L == 32 && NL <= 32);
    __m512i v[32];
    for (int h = 0; h < 2; ++h) {
      __m512i r[16];
      for (int i = 0; i < 16; ++i) {
        uint32_t n = N[i]; uint32_t c = h ? (n > 16 ? n - 16 : 0) : (n < 16 ? n : 16);
        r[i] = _mm512_mask_loadu_epi32(MAX, lowmask16(c), P[i] + 16 * h);
      }
      transpose16(r);
      for (int i = 0; i < 16; ++i) v[16 * h + i] = r[i];
    }
    network_keys<NL>(v);
    for (int h = 0; h < 2; ++h) {
      __m512i r[16];
      for (int i = 0; i < 16; ++i) r[i] = v[16 * h + i];
      transpose16(r);
      for (int i = 0; i < 16; ++i) {
        uint32_t n = N[i]; uint32_t c = h ? (n > 16 ? n - 16 : 0) : (n < 16 ? n : 16);
        _mm512_mask_storeu_epi32(P[i] + 16 * h, lowmask16(c), r[i]);
      }
    }
  }
}

template <int L, int NL = L>
struct QueueK {
  static constexpr int B = batch_rows_keys<L>();
  uint32_t *P[B]; uint32_t N[B]; int cnt = 0;
  inline void push(uint32_t *p, uint32_t n) { P[cnt] = p; N[cnt] = n; if (++cnt == B) { batch_keys<L, NL>(P, N); cnt = 0; } }
  inline void flush() { if (!cnt) return; for (int i = cnt; i < B; ++i) { P[i] = dummy_row + 32; N[i] = 0; } batch_keys<L, NL>(P, N); cnt = 0; }
};

template <typename IdxT, bool MID = true>
void sort_csr_keys(const IdxT *row_ptr, size_t nrows, uint32_t *cols) {
  QueueK<4> q4; QueueK<8> q8; QueueK<16, 12> q12; QueueK<16> q16; QueueK<32, 24> q24; QueueK<32> q32;
  for (size_t r = 0; r < nrows; ++r) {
    size_t b = row_ptr[r], n = row_ptr[r + 1] - b;
    uint32_t *p = cols + b;
    if (n <= 1) continue;
    if (n <= 4) q4.push(p, n);
    else if (n <= 8) q8.push(p, n);
    else if (MID && n <= 12) q12.push(p, n);
    else if (n <= 16) q16.push(p, n);
    else if (MID && n <= 24) q24.push(p, n);
    else if (n <= 32) q32.push(p, n);
    else x86simdsortStatic::qsort(p, n);
  }
  q4.flush(); q8.flush(); q12.flush(); q16.flush(); q24.flush(); q32.flush();
}

// ---------------- key/value packed as u64 (key<<32 | value) ----------------
// Interleave 8 keys and 8 values (lanes 0..7 of k and v) into 8 u64.
static inline __m512i pack_lo8(__m512i k, __m512i v) {
  const __m512i idx = _mm512_set_epi32(23, 7, 22, 6, 21, 5, 20, 4, 19, 3, 18, 2, 17, 1, 16, 0);
  return _mm512_permutex2var_epi32(v, idx, k);
}
static inline __m512i pack_hi8(__m512i k, __m512i v) {
  const __m512i idx = _mm512_set_epi32(31, 15, 30, 14, 29, 13, 28, 12, 27, 11, 26, 10, 25, 9, 24, 8);
  return _mm512_permutex2var_epi32(v, idx, k);
}
// Inverse: two packed zmm (16 pairs) -> 16 keys, 16 values.
static inline void unpack16(__m512i a, __m512i b, __m512i &k, __m512i &v) {
  const __m512i ik = _mm512_set_epi32(31, 29, 27, 25, 23, 21, 19, 17, 15, 13, 11, 9, 7, 5, 3, 1);
  const __m512i iv = _mm512_set_epi32(30, 28, 26, 24, 22, 20, 18, 16, 14, 12, 10, 8, 6, 4, 2, 0);
  k = _mm512_permutex2var_epi32(a, ik, b);
  v = _mm512_permutex2var_epi32(a, iv, b);
}

// Rows of class L (L in 4,8,16,32): each row occupies L u64 lanes = L/8 zmm (L>=8)
// or shares a zmm with 8/L-1 others (L=4). We load keys/values for 16 lanes at a
// time (two zmm worth of pairs) and pack.
template <int L> constexpr int batch_rows_kv() { return L <= 8 ? 64 / L : 8; }

template <int L, int NL = L>
static inline void batch_kv(uint32_t *const *PK, uint32_t *const *PV, const uint32_t *N) {
  const __m512i MAX = _mm512_set1_epi32(-1);
  constexpr int LANES = 16;               // 32-bit lanes loaded per step = 2 packed zmm
  constexpr int ROWS_PER_STEP = L <= 16 ? LANES / L : 1;
  constexpr int STEPS_PER_ROW = L <= 16 ? 1 : L / 16;
  constexpr int NZ = 8 * L / 8 * 1;       // total packed zmm = 8 rows*L lanes/8 (L>=8) or 8 (L=4)
  constexpr int TOTZ = L <= 8 ? 8 : L;    // packed zmm count in the batch
  (void)NZ;
  __m512i z[TOTZ];
  // load
  if constexpr (L <= 16) {
    constexpr int STEPS = TOTZ / 2;
    for (int s = 0; s < STEPS; ++s) {
      __m512i k = MAX, v = MAX;
      for (int q = 0; q < ROWS_PER_STEP; ++q) {
        int row = s * ROWS_PER_STEP + q;
        __mmask16 m = (__mmask16)(lowmask16(N[row]) << (q * L));
        k = _mm512_mask_loadu_epi32(k, m, PK[row] - q * L);
        v = _mm512_mask_loadu_epi32(v, m, PV[row] - q * L);
      }
      z[2 * s] = pack_lo8(k, v); z[2 * s + 1] = pack_hi8(k, v);
    }
  } else {
    for (int row = 0; row < 8; ++row)
      for (int h = 0; h < STEPS_PER_ROW; ++h) {
        uint32_t n = N[row]; uint32_t c = n > 16u * h ? (n - 16u * h < 16u ? n - 16u * h : 16u) : 0u;
        __mmask16 m = lowmask16(c);
        __m512i k = _mm512_mask_loadu_epi32(MAX, m, PK[row] + 16 * h);
        __m512i v = _mm512_mask_loadu_epi32(MAX, m, PV[row] + 16 * h);
        z[row * (L / 8) + 2 * h] = pack_lo8(k, v); z[row * (L / 8) + 2 * h + 1] = pack_hi8(k, v);
      }
  }
  // z currently: row-major. For L<=8, zmm i holds 8/L rows; transpose 8x8 -> vector c has
  // element c%L of row-group c/L. For L>=8, row r occupies zmm r*(L/8) + j (j < L/8):
  // transpose each set {r*(L/8)+j : r} for fixed j.
  if constexpr (L <= 8) {
    transpose8x8_64(z);
    for (int g = 0; g < 8 / L; ++g) network_u64<NL>(z + g * L);
    transpose8x8_64(z);
  } else {
    constexpr int H = L / 8;
    __m512i w[L];
    for (int j = 0; j < H; ++j) {
      __m512i t[8];
      for (int r = 0; r < 8; ++r) t[r] = z[r * H + j];
      transpose8x8_64(t);
      for (int r = 0; r < 8; ++r) w[8 * j + r] = t[r];
    }
    network_u64<NL>(w);
    for (int j = 0; j < H; ++j) {
      __m512i t[8];
      for (int r = 0; r < 8; ++r) t[r] = w[8 * j + r];
      transpose8x8_64(t);
      for (int r = 0; r < 8; ++r) z[r * H + j] = t[r];
    }
  }
  // store
  if constexpr (L <= 16) {
    constexpr int STEPS = TOTZ / 2;
    for (int s = 0; s < STEPS; ++s) {
      __m512i k, v; unpack16(z[2 * s], z[2 * s + 1], k, v);
      for (int q = 0; q < ROWS_PER_STEP; ++q) {
        int row = s * ROWS_PER_STEP + q;
        __mmask16 m = (__mmask16)(lowmask16(N[row]) << (q * L));
        _mm512_mask_storeu_epi32(PK[row] - q * L, m, k);
        _mm512_mask_storeu_epi32(PV[row] - q * L, m, v);
      }
    }
  } else {
    for (int row = 0; row < 8; ++row)
      for (int h = 0; h < STEPS_PER_ROW; ++h) {
        uint32_t n = N[row]; uint32_t c = n > 16u * h ? (n - 16u * h < 16u ? n - 16u * h : 16u) : 0u;
        __mmask16 m = lowmask16(c);
        __m512i k, v; unpack16(z[row * (L / 8) + 2 * h], z[row * (L / 8) + 2 * h + 1], k, v);
        _mm512_mask_storeu_epi32(PK[row] + 16 * h, m, k);
        _mm512_mask_storeu_epi32(PV[row] + 16 * h, m, v);
      }
  }
}

template <int L, int NL = L>
struct QueueKV {
  static constexpr int B = batch_rows_kv<L>();
  uint32_t *PK[B]; uint32_t *PV[B]; uint32_t N[B]; int cnt = 0;
  inline void push(uint32_t *k, uint32_t *v, uint32_t n) { PK[cnt] = k; PV[cnt] = v; N[cnt] = n; if (++cnt == B) { batch_kv<L, NL>(PK, PV, N); cnt = 0; } }
  inline void flush() { if (!cnt) return; for (int i = cnt; i < B; ++i) { PK[i] = PV[i] = dummy_row + 32; N[i] = 0; } batch_kv<L, NL>(PK, PV, N); cnt = 0; }
};

template <typename IdxT, bool MID = true>
void sort_csr_kv(const IdxT *row_ptr, size_t nrows, uint32_t *cols, uint32_t *vals) {
  QueueKV<4> q4; QueueKV<8> q8; QueueKV<16, 12> q12; QueueKV<16> q16; QueueKV<32, 24> q24; QueueKV<32> q32;
  for (size_t r = 0; r < nrows; ++r) {
    size_t b = row_ptr[r], n = row_ptr[r + 1] - b;
    uint32_t *k = cols + b, *v = vals + b;
    if (n <= 1) continue;
    if (n <= 4) q4.push(k, v, n);
    else if (n <= 8) q8.push(k, v, n);
    else if (MID && n <= 12) q12.push(k, v, n);
    else if (n <= 16) q16.push(k, v, n);
    else if (MID && n <= 24) q24.push(k, v, n);
    else if (n <= 32) q32.push(k, v, n);
    else x86simdsortStatic::keyvalue_qsort(k, v, n);
  }
  q4.flush(); q8.flush(); q12.flush(); q16.flush(); q24.flush(); q32.flush();
}

// ---------------- branch-free class dispatch ----------------
// Each row is appended to the queue of its length class chosen by table lookup;
// the only data-dependent branch is "queue full", taken once per batch.
// Classes: 0 = skip (n<=1), 1..K = lane-batched classes, K+1 = long rows (per-row sort).
template <bool KV, bool MID, bool PF = false>
struct Dispatch {
  static constexpr int NC = MID ? 8 : 6;
  static constexpr int CAP = 64;
  uint32_t *PK[NC][CAP]; uint32_t *PV[NC][CAP]; uint32_t N[NC][CAP]; int cnt[NC] = {0};
  int bsz[NC]; uint8_t tbl[33];
  Dispatch() {
    // class ids
    for (int n = 0; n <= 32; ++n) {
      int c;
      if (n <= 1) c = 0; else if (n <= 4) c = 1; else if (n <= 8) c = 2;
      else if (MID && n <= 12) c = 3; else if (n <= 16) c = MID ? 4 : 3;
      else if (MID && n <= 24) c = 5; else c = MID ? 6 : 4;
      tbl[n] = (uint8_t)c;
    }
    const int LONG = NC - 1;
    for (int c = 0; c < NC; ++c) bsz[c] = CAP;
    if constexpr (KV) {
      bsz[1] = batch_rows_kv<4>(); bsz[2] = batch_rows_kv<8>();
      if (MID) { bsz[3] = batch_rows_kv<16>(); bsz[4] = batch_rows_kv<16>(); bsz[5] = batch_rows_kv<32>(); bsz[6] = batch_rows_kv<32>(); }
      else { bsz[3] = batch_rows_kv<16>(); bsz[4] = batch_rows_kv<32>(); }
    } else {
      bsz[1] = batch_rows_keys<4>(); bsz[2] = batch_rows_keys<8>();
      if (MID) { bsz[3] = batch_rows_keys<16>(); bsz[4] = batch_rows_keys<16>(); bsz[5] = batch_rows_keys<32>(); bsz[6] = batch_rows_keys<32>(); }
      else { bsz[3] = batch_rows_keys<16>(); bsz[4] = batch_rows_keys<32>(); }
    }
    (void)LONG;
  }
  void run(int c) {
    const int LONG = NC - 1;
    if (c == 0) return;
    if (c == LONG) {
      for (int i = 0; i < cnt[c]; ++i) {
        if constexpr (KV) x86simdsortStatic::keyvalue_qsort(PK[c][i], PV[c][i], (size_t)N[c][i]);
        else x86simdsortStatic::qsort(PK[c][i], (size_t)N[c][i]);
      }
      return;
    }
    for (int i = cnt[c]; i < bsz[c]; ++i) { PK[c][i] = PV[c][i] = dummy_row + 32; N[c][i] = 0; }
    if constexpr (KV) {
      if constexpr (MID) {
        switch (c) { case 1: batch_kv<4>(PK[c], PV[c], N[c]); break; case 2: batch_kv<8>(PK[c], PV[c], N[c]); break;
          case 3: batch_kv<16, 12>(PK[c], PV[c], N[c]); break; case 4: batch_kv<16>(PK[c], PV[c], N[c]); break;
          case 5: batch_kv<32, 24>(PK[c], PV[c], N[c]); break; case 6: batch_kv<32>(PK[c], PV[c], N[c]); break; }
      } else {
        switch (c) { case 1: batch_kv<4>(PK[c], PV[c], N[c]); break; case 2: batch_kv<8>(PK[c], PV[c], N[c]); break;
          case 3: batch_kv<16>(PK[c], PV[c], N[c]); break; case 4: batch_kv<32>(PK[c], PV[c], N[c]); break; }
      }
    } else {
      if constexpr (MID) {
        switch (c) { case 1: batch_keys<4>(PK[c], N[c]); break; case 2: batch_keys<8>(PK[c], N[c]); break;
          case 3: batch_keys<16, 12>(PK[c], N[c]); break; case 4: batch_keys<16>(PK[c], N[c]); break;
          case 5: batch_keys<32, 24>(PK[c], N[c]); break; case 6: batch_keys<32>(PK[c], N[c]); break; }
      } else {
        switch (c) { case 1: batch_keys<4>(PK[c], N[c]); break; case 2: batch_keys<8>(PK[c], N[c]); break;
          case 3: batch_keys<16>(PK[c], N[c]); break; case 4: batch_keys<32>(PK[c], N[c]); break; }
      }
    }
  }
  inline void push(uint32_t *k, uint32_t *v, size_t n) {
    int c = n <= 32 ? tbl[n] : NC - 1;
    if constexpr (PF) { _mm_prefetch((const char *)k, _MM_HINT_T0); if constexpr (KV) _mm_prefetch((const char *)v, _MM_HINT_T0); }
    int i = cnt[c];
    PK[c][i] = k; if constexpr (KV) PV[c][i] = v; N[c][i] = (uint32_t)n;
    ++i;
    if (__builtin_expect(i == bsz[c], 0)) { cnt[c] = i; run(c); i = 0; }
    cnt[c] = i;
  }
  void finish() { for (int c = 1; c < NC; ++c) if (cnt[c]) { run(c); cnt[c] = 0; } }
};

template <typename IdxT, bool MID = false>
void sort_csr_keys_bf(const IdxT *row_ptr, size_t nrows, uint32_t *cols) {
  static thread_local Dispatch<false, MID> d;
  for (size_t r = 0; r < nrows; ++r) { size_t b = row_ptr[r]; d.push(cols + b, nullptr, row_ptr[r + 1] - b); }
  d.finish();
}
template <typename IdxT, bool MID = false>
void sort_csr_kv_bf(const IdxT *row_ptr, size_t nrows, uint32_t *cols, uint32_t *vals) {
  static thread_local Dispatch<true, MID> d;
  for (size_t r = 0; r < nrows; ++r) { size_t b = row_ptr[r]; d.push(cols + b, vals + b, row_ptr[r + 1] - b); }
  d.finish();
}

template <typename IdxT>
void sort_csr_keys_pf(const IdxT *row_ptr, size_t nrows, uint32_t *cols) {
  static thread_local Dispatch<false, false, true> d;
  for (size_t r = 0; r < nrows; ++r) { size_t b = row_ptr[r]; d.push(cols + b, nullptr, row_ptr[r + 1] - b); }
  d.finish();
}
template <typename IdxT>
void sort_csr_kv_pf(const IdxT *row_ptr, size_t nrows, uint32_t *cols, uint32_t *vals) {
  static thread_local Dispatch<true, false, true> d;
  for (size_t r = 0; r < nrows; ++r) { size_t b = row_ptr[r]; d.push(cols + b, vals + b, row_ptr[r + 1] - b); }
  d.finish();
}

}  // namespace lanesort
