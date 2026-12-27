// AVX-512 bitonic networks over V registers of 16 uint32 (ascending). author: agent:claude-opus-5-5
#pragma once
#include <immintrin.h>
#include <cstdint>
namespace bn {
struct Stage { __m512i perm; __mmask16 take_hi; };
// Intra-register stage for distance j (1,2,4,8) in a merge where every lane block of size 2j is ascending.
inline Stage merge_stage(int j) {
  alignas(64) int32_t p[16]; __mmask16 m = 0;
  for (int i = 0; i < 16; i++) { p[i] = i ^ j; if (i & j) m |= (1u << i); }
  return {_mm512_load_si512(p), m};
}
// Stage of the full 16-lane bitonic sort network (k = 2..16, j = k/2..1).
inline Stage sort_stage(int k, int j) {
  alignas(64) int32_t p[16]; __mmask16 m = 0;
  for (int i = 0; i < 16; i++) { int q = i ^ j; p[i] = q; bool asc = (i & k) == 0; bool lower = i < q; if (lower != asc) m |= (1u << i); }
  return {_mm512_load_si512(p), m};
}
struct Tables { Stage sort[10]; Stage merge[4]; __m512i rev; };
inline const Tables &tables() {
  static Tables t = [] { Tables x; int s = 0; for (int k = 2; k <= 16; k <<= 1) for (int j = k / 2; j >= 1; j >>= 1) x.sort[s++] = sort_stage(k, j);
    x.merge[0] = merge_stage(8); x.merge[1] = merge_stage(4); x.merge[2] = merge_stage(2); x.merge[3] = merge_stage(1);
    alignas(64) int32_t r[16]; for (int i = 0; i < 16; i++) r[i] = 15 - i; x.rev = _mm512_load_si512(r); return x; }();
  return t;
}
static inline __m512i cx(__m512i v, const Stage &s) {
  __m512i w = _mm512_permutexvar_epi32(s.perm, v);
  return _mm512_mask_blend_epi32(s.take_hi, _mm512_min_epu32(v, w), _mm512_max_epu32(v, w));
}
static inline __m512i sort16(__m512i v, const Tables &t) { for (int s = 0; s < 10; s++) v = cx(v, t.sort[s]); return v; }
// v[0..2H) is bitonic across registers in register order (first half ascending, second half descending);
// after this, the 2H*16 keys are ascending.
template <int N>
static inline void bitonic_merge(__m512i *v, const Tables &t) {
  for (int d = N / 2; d >= 1; d >>= 1)
    for (int i = 0; i < N; i++) if ((i & d) == 0) { __m512i a = v[i], b = v[i + d]; v[i] = _mm512_min_epu32(a, b); v[i + d] = _mm512_max_epu32(a, b); }
  for (int i = 0; i < N; i++) { __m512i x = v[i]; for (int s = 0; s < 4; s++) x = cx(x, t.merge[s]); v[i] = x; }
}
// Reverse the order of the second half (registers and lanes) so that v[0..N) becomes bitonic.
template <int N>
static inline void reverse_second_half(__m512i *v, const Tables &t) {
  constexpr int H = N / 2;
  for (int i = 0; i < H / 2; i++) { __m512i x = v[H + i]; v[H + i] = v[N - 1 - i]; v[N - 1 - i] = x; }
  for (int i = H; i < N; i++) v[i] = _mm512_permutexvar_epi32(t.rev, v[i]);
}
// Sort V registers (power of two) ascending as one sequence of 16*V keys.
template <int V>
static inline void sort_regs(__m512i *v, const Tables &t) {
  if constexpr (V == 1) { v[0] = sort16(v[0], t); }
  else { sort_regs<V / 2>(v, t); sort_regs<V / 2>(v + V / 2, t); reverse_second_half<V>(v, t); bitonic_merge<V>(v, t); }
}
// Merge an ascending carry c[0..V) with an ascending block b[0..V): result in c (low half) and b (high half).
template <int V>
static inline void merge_carry(__m512i *c, __m512i *b, const Tables &t) {
  __m512i x[2 * V];
  for (int i = 0; i < V; i++) { x[i] = c[i]; x[2 * V - 1 - i] = _mm512_permutexvar_epi32(t.rev, b[i]); }
  bitonic_merge<2 * V>(x, t);
  for (int i = 0; i < V; i++) { c[i] = x[i]; b[i] = x[V + i]; }
}
}  // namespace bn
