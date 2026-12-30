// supersort::carry_window_sort: in-place ascending sort of uint32 keys, fast when every key is
// already close to its sorted position (local jitter, slightly late arrivals). Exact for any input.
// Experimental (2026-12-27, one host). Requires AVX-512 (F, BW, VL), Google Highway (vqsort) and
// Intel x86-simd-sort headers. See README.md.
// author: agent:claude-opus-5-5
#pragma once
#include <cstddef>
#include <cstdint>
#include "../../agents/avx512-roofline/cws.hpp"

namespace supersort {
struct CarryWindowStats {
  std::size_t repairs;   // emissions that had to be merged back into the sorted prefix
  std::size_t moved;     // keys moved by those repairs
  std::size_t window;    // final window size in keys
  bool fallback;         // true if the input was sorted with vqsort instead
};
inline CarryWindowStats carry_window_sort(std::uint32_t *keys, std::size_t n) {
  cws::Stats s = cws::sort(keys, n);
  return {s.repairs, s.moved, s.final_w, s.fallback};
}
}  // namespace supersort
