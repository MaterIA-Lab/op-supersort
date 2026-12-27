// Correctness fuzz for cws::sort against std::sort. author: agent:claude-opus-5-5
#include <algorithm>
#include <cstdio>
#include <cstdint>
#include <vector>
#include "cws.hpp"
static uint64_t sm(uint64_t &s) { uint64_t z = (s += 0x9e3779b97f4a7c15ULL); z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL; z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL; return z ^ (z >> 31); }
int main() {
  uint64_t s = 1; size_t cases = 0; size_t paths[4] = {0, 0, 0, 0};
  const size_t sizes[] = {0, 1, 2, 15, 16, 17, 63, 64, 65, 127, 128, 129, 255, 256, 257, 1000, 1023, 1024, 1025, 1088, 2047, 2048, 4095, 4096, 4097,
                          8191, 8192, 8193, 9000, 16384, 16385, 65536, 65537, 100003, 262145, 1000003};
  for (size_t n : sizes) for (int shape = 0; shape < 14; shape++) for (int rep = 0; rep < 3; rep++) {
    std::vector<uint32_t> a(n);
    for (size_t i = 0; i < n; i++) {
      uint64_t r = sm(s);
      switch (shape) {
        case 0: a[i] = (uint32_t)r; break;                                  // uniform
        case 1: a[i] = (uint32_t)i; break;                                  // sorted
        case 2: a[i] = (uint32_t)(n - i); break;                            // reverse
        case 3: a[i] = (uint32_t)(4 * i + r % 64); break;                   // jitter16
        case 4: a[i] = (uint32_t)(4 * i + r % 1024); break;                 // jitter256
        case 5: a[i] = (uint32_t)(4 * i + r % 16384); break;                // jitter4096
        case 6: a[i] = (uint32_t)(r % 3); break;                            // heavy duplicates
        case 7: a[i] = (r & 1) ? 0u : 0xffffffffu; break;                   // extremes only
        case 8: a[i] = (uint32_t)(i / 7); break;                            // sorted with duplicates
        case 9: a[i] = (uint32_t)(4 * i + r % 64); if (r % 1000 == 0) a[i] = (uint32_t)sm(s); break;  // jitter + rare far keys
        case 10: a[i] = 0xffffffffu - (uint32_t)(r % 64) - (uint32_t)((n - i)); break;               // near-top values, reversed trend
        case 11: a[i] = (uint32_t)(4 * i + r % 64); if (i > n / 2) a[i] = (uint32_t)(r % 1000); break; // late violation (hand-off path)
        case 12: a[i] = (uint32_t)(4 * i + r % 64); if (i > n - n / 50) a[i] = (uint32_t)r; break;   // appended random tail
        case 13: a[i] = (uint32_t)((i % 4096) * 1000 + r % 4000); break;                              // sawtooth runs
      }
    }
    std::vector<uint32_t> ref = a; std::sort(ref.begin(), ref.end());
    cws::Stats st = cws::sort(a.data(), n);
    if (a != ref) { printf("FAIL n=%zu shape=%d rep=%d\n", n, shape, rep); return 1; }
    cases++; paths[st.fallback ? 3 : (st.repairs ? 2 : (st.final_w == 64 ? 0 : 1))]++;
  }
  printf("cws fuzz: %zu cases passed (no-repair W64 %zu, no-repair wider %zu, repaired %zu, fallback or small %zu)\n", cases, paths[0], paths[1], paths[2], paths[3]);
}
