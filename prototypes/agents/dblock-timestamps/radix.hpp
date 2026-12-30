// Plain LSD radix references (classic; not a candidate mechanism).
#pragma once
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

template <class T> static inline uint64_t rkey(const T& x) { return (uint64_t)x; }

// LSD radix with digit width B, scratch allocated inside the call (charged).
// Histograms for all digits computed in one read pass; constant digits skipped.
template <int B, class T, class KeyF>
static void lsd_radix(T* a, size_t n, int keybits, KeyF key) {
  constexpr size_t R = size_t(1) << B;
  const int P = (keybits + B - 1) / B;
  std::vector<uint32_t> hist(R * P, 0);  // n < 2^32 assumed
  for (size_t i = 0; i < n; i++) {
    uint64_t k = key(a[i]);
    for (int p = 0; p < P; p++) hist[p * R + ((k >> (p * B)) & (R - 1))]++;
  }
  T* buf = (T*)malloc(n * sizeof(T));
  T* src = a; T* dst = buf;
  for (int p = 0; p < P; p++) {
    uint32_t* h = &hist[p * R];
    bool trivial = false;
    for (size_t d = 0; d < R; d++) if (h[d] == n) { trivial = true; break; }
    if (trivial) continue;
    uint32_t sum = 0;
    for (size_t d = 0; d < R; d++) { uint32_t c = h[d]; h[d] = sum; sum += c; }
    const int sh = p * B;
    for (size_t i = 0; i < n; i++) {
      T x = src[i];
      dst[h[(key(x) >> sh) & (R - 1)]++] = x;
    }
    T* t = src; src = dst; dst = t;
  }
  if (src != a) memcpy(a, src, n * sizeof(T));
  free(buf);
}
