// Large uint32 arrays: two MSD radix levels (11 + 10 bits) into ~16-key
// buckets, then a base case. The base case is either per-bucket (reference)
// or the batched lane sort over all buckets of one top-level bucket.
// author: agent:claude-opus-5-5
#pragma once
#include <cstring>
#include <cstdlib>
#include <vector>
#include "lane_sort_var.h"

namespace lanesort {

// LSD radix sort, P passes of D bits (P*D >= 32), ping-pong with buf; result in a.
template <int D>
void lsd_radix(uint32_t* a, uint32_t* buf, size_t N) {
  constexpr int P = (32 + D - 1) / D;
  constexpr size_t R = 1u << D;
  std::vector<size_t> h((size_t)P * R, 0);
  for (size_t i = 0; i < N; i++) { uint32_t x = a[i]; for (int p = 0; p < P; p++) h[p * R + ((x >> (p * D)) & (R - 1))]++; }
  uint32_t *src = a, *dst = buf;
  for (int p = 0; p < P; p++) {
    size_t* hp = &h[p * R]; size_t s = 0;
    for (size_t b = 0; b < R; b++) { size_t c = hp[b]; hp[b] = s; s += c; }
    for (size_t i = 0; i < N; i++) { uint32_t x = src[i]; dst[hp[(x >> (p * D)) & (R - 1)]++] = x; }
    std::swap(src, dst);
  }
  if (src != a) memcpy(a, src, N * 4);
}

// MSD: level 1 top 11 bits a -> buf, level 2 next 10 bits buf -> a (per top bucket, in cache),
// then base(a + bucket, offsets, nsub) on the 1024 sub-buckets.
template <class Base>
void msd2(uint32_t* a, uint32_t* buf, size_t N, Base base) {
  constexpr int B1 = 11, B2 = 10;
  constexpr size_t R1 = 1u << B1, R2 = 1u << B2;
  std::vector<size_t> h1(R1 + 1, 0);
  for (size_t i = 0; i < N; i++) h1[a[i] >> (32 - B1)]++;
  std::vector<size_t> st(R1 + 1); size_t s = 0;
  for (size_t b = 0; b < R1; b++) { st[b] = s; s += h1[b]; }
  st[R1] = N;
  std::vector<size_t> pos(st.begin(), st.end() - 1);
  for (size_t i = 0; i < N; i++) { uint32_t x = a[i]; buf[pos[x >> (32 - B1)]++] = x; }
  std::vector<uint64_t> off(R2 + 1);
  std::vector<uint64_t> p2(R2);
  for (size_t b = 0; b < R1; b++) {
    uint32_t* src = buf + st[b]; uint32_t* dst = a + st[b]; size_t n = st[b + 1] - st[b];
    std::fill(p2.begin(), p2.end(), 0);
    for (size_t i = 0; i < n; i++) p2[(src[i] >> (32 - B1 - B2)) & (R2 - 1)]++;
    uint64_t q = 0;
    for (size_t k = 0; k < R2; k++) { off[k] = q; q += p2[k]; p2[k] = off[k]; }
    off[R2] = n;
    for (size_t i = 0; i < n; i++) { uint32_t x = src[i]; dst[p2[(x >> (32 - B1 - B2)) & (R2 - 1)]++] = x; }
    base(dst, off.data(), R2);
  }
}

}  // namespace lanesort
