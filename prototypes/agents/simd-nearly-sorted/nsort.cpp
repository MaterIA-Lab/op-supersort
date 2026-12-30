// Nearly sorted arrays: AVX-512 Cook-Kim extraction + merge against adaptive references.
// author: agent:claude-opus-5-5
// Build (repo root, after `cargo build --release` in rustsort/ with RUSTFLAGS="-C target-cpu=native"):
//   g++ -O3 -march=native -std=c++20 -Ilab/ext/ips4o/include -Ilab/ext/x86-simd-sort/src -Ilab/ext/highway \
//     -Ilab/ext/pdqsort prototypes/agents/simd-nearly-sorted/nsort.cpp lab/ext/highway/hwy/os_rng.cc \
//     prototypes/agents/simd-nearly-sorted/rustsort/target/release/librustsort.a -o nsort -latomic -lpthread -ldl
// Usage: DIST=<swaps1000|swaps100|sorted|random|tail100> ./nsort <32|64> <n> <seed> <reps> <tag>
#include <immintrin.h>
#include <sched.h>
#include <sys/mman.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "hwy/contrib/sort/vqsort-inl.h"
#include "ips4o.hpp"
#include "pdqsort.h"
#include "x86simdsort-static-incl.h"

extern "C" {
void rust_sort_u32(uint32_t*, size_t);
void rust_sort_unstable_u32(uint32_t*, size_t);
void rust_sort_u64(uint64_t*, size_t);
void rust_sort_unstable_u64(uint64_t*, size_t);
}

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

// ---------------- AVX-512 helpers per key width ----------------
template <class T> struct V;
template <> struct V<uint32_t> {
  static constexpr int L = 16; using M = __mmask16;
  static __m512i load(const uint32_t* p) { return _mm512_loadu_si512(p); }
  static M gt(__m512i a, __m512i b) { return _mm512_cmpgt_epu32_mask(a, b); }
  static void cstore(uint32_t* p, M m, __m512i v) { _mm512_storeu_si512(p, _mm512_maskz_compress_epi32(m, v)); }
  static int pop(M m) { return __builtin_popcount((unsigned)m); }
};
template <> struct V<uint64_t> {
  static constexpr int L = 8; using M = __mmask8;
  static __m512i load(const uint64_t* p) { return _mm512_loadu_si512(p); }
  static M gt(__m512i a, __m512i b) { return _mm512_cmpgt_epu64_mask(a, b); }
  static void cstore(uint64_t* p, M m, __m512i v) { _mm512_storeu_si512(p, _mm512_maskz_compress_epi64(m, v)); }
  static int pop(M m) { return __builtin_popcount((unsigned)m); }
};

// One extraction pass: every element in an adjacent inversion goes to `side`, the rest to `kept`.
// kept needs m + L slots, side needs room for its capacity + L. Returns false on side overflow.
template <class T>
static bool extract(const T* in, size_t m, T* kept, size_t& kc, T* side, size_t& sc, size_t cap) {
  using W = V<T>; constexpr int L = W::L;
  kc = 0;
  auto scalar = [&](size_t i) {
    bool r = (i + 1 < m && in[i] > in[i + 1]) || (i > 0 && in[i - 1] > in[i]);
    if (r) side[sc++] = in[i]; else kept[kc++] = in[i];
  };
  size_t i = 0;
  if (m < 2 * L + 2) { for (; i < m; ++i) scalar(i); return sc <= cap; }
  scalar(0); i = 1;
  for (; i + L + 1 <= m; i += L) {
    __m512i v = W::load(in + i), vn = W::load(in + i + 1), vp = W::load(in + i - 1);
    typename W::M rem = W::gt(v, vn) | W::gt(vp, v);
    if (rem == 0) { _mm512_storeu_si512(kept + kc, v); kc += L; continue; }
    W::cstore(kept + kc, (typename W::M)~rem, v); kc += L - W::pop(rem);
    W::cstore(side + sc, rem, v); sc += W::pop(rem);
    if (sc > cap) return false;
  }
  for (; i < m; ++i) scalar(i);
  return sc <= cap;
}
// Ablation: the same rule with a plain scalar loop (Cook and Kim's extraction without SIMD).
template <class T>
static bool extract_scalar(const T* in, size_t m, T* kept, size_t& kc, T* side, size_t& sc, size_t cap) {
  kc = 0;
  for (size_t i = 0; i < m; ++i) {
    bool r = (i + 1 < m && in[i] > in[i + 1]) || (i > 0 && in[i - 1] > in[i]);
    if (r) { side[sc++] = in[i]; if (sc > cap) return false; } else kept[kc++] = in[i];
  }
  return true;
}
template <class T>
static bool is_sorted_scalar(const T* p, size_t m) {
  for (size_t i = 0; i + 1 < m; ++i) if (p[i] > p[i + 1]) return false;
  return true;
}
template <class T>
static bool is_sorted_simd(const T* p, size_t m) {
  using W = V<T>; constexpr int L = W::L;
  size_t i = 0;
  for (; i + L + 1 <= m; i += L) if (W::gt(W::load(p + i), W::load(p + i + 1))) return false;
  for (; i + 1 < m; ++i) if (p[i] > p[i + 1]) return false;
  return true;
}
// Forward merge of sorted kept (src) and sorted side into dst by copying runs.
template <class T>
static void merge_runs(const T* kept, size_t K, const T* side, size_t S, T* dst) {
  size_t p = 0, o = 0;
  for (size_t j = 0; j < S; ++j) {
    T s = side[j];
    // exponential then binary search for the first kept element > s, starting at p
    size_t start = p, lo = p, step = 1, hi = p;
    while (hi < K && kept[hi] <= s) { lo = hi + 1; hi = lo + step; step <<= 1; }
    if (hi > K) hi = K;
    size_t q = std::upper_bound(kept + lo, kept + hi, s) - kept;
    memcpy(dst + o, kept + start, (q - start) * sizeof(T)); o += q - start; p = q;
    dst[o++] = s;
  }
  memcpy(dst + o, kept + p, (K - p) * sizeof(T));
}
// Backward in-place merge when kept already sits at the front of dst.
template <class T>
static void merge_back(T* a, size_t K, const T* side, size_t S) {
  size_t end = K;  // kept occupies a[0, end)
  for (size_t j = S; j-- > 0;) {
    T s = side[j];
    size_t q = std::upper_bound(a, a + end, s) - a;   // kept elements > s move right by j+1
    memmove(a + q + j + 1, a + q, (end - q) * sizeof(T));
    a[q + j] = s; end = q;
  }
}
template <class T, bool SIMD>
static void cookkim(T* a, size_t n, T* scratch, T* side) {
  const size_t cap = n / 8;
  size_t sc = 0, kc = 0;
  auto sorted = [](const T* p, size_t m) { return SIMD ? is_sorted_simd(p, m) : is_sorted_scalar(p, m); };
  auto ext = [](const T* in, size_t m, T* k, size_t& kc, T* sd, size_t& sc, size_t cap) {
    return SIMD ? extract(in, m, k, kc, sd, sc, cap) : extract_scalar(in, m, k, kc, sd, sc, cap); };
  if (sorted(a, n)) return;
  if (!ext(a, n, scratch, kc, side, sc, cap)) { x86simdsortStatic::qsort(a, n); return; }
  T* cur = scratch; T* other = a; size_t m = kc;
  while (!sorted(cur, m)) {
    size_t sc0 = sc;
    if (!ext(cur, m, other, kc, side, sc, cap)) {
      // Overflow: the full multiset is cur[0, m) plus side[0, sc0). Rebuild it in a and sort it.
      if (cur != a) memcpy(a, cur, m * sizeof(T));
      memcpy(a + m, side, sc0 * sizeof(T));
      x86simdsortStatic::qsort(a, n);
      return;
    }
    std::swap(cur, other); m = kc;
  }
  x86simdsortStatic::qsort(side, sc);
  if (cur == a) merge_back(a, m, side, sc); else merge_runs(cur, m, side, sc, a);
}

// Version 2: one pass with Cook and Kim's pair rule, so the kept part is always sorted.
// Fast path: a block of L keys with no adjacent inversion (including the next key) that starts at or
// above the top kept key is appended with one store. Otherwise the block is processed by the scalar
// rule: a key smaller than the top kept key removes itself and that kept key.
template <class T>
static bool extract_v2(const T* in, size_t m, T* kept, size_t& kc, T* side, size_t& sc, size_t cap) {
  using W = V<T>; constexpr int L = W::L;
  kc = 0;
  auto one = [&](T x) {
    if (kc > 0 && x < kept[kc - 1]) { side[sc++] = kept[--kc]; side[sc++] = x; }
    else kept[kc++] = x;
  };
  size_t i = 0;
  for (; i + L + 1 <= m; i += L) {
    __m512i v = W::load(in + i), vn = W::load(in + i + 1);
    if (W::gt(v, vn) == 0 && (kc == 0 || in[i] >= kept[kc - 1])) { _mm512_storeu_si512(kept + kc, v); kc += L; continue; }
    for (int l = 0; l < L; ++l) one(in[i + l]);
    if (sc > cap) return false;
  }
  for (; i < m; ++i) one(in[i]);
  return sc <= cap;
}
// Ablation: the same single-pass pair rule without the vector fast path or vector sortedness check.
template <class T>
static bool extract_v2_scalar(const T* in, size_t m, T* kept, size_t& kc, T* side, size_t& sc, size_t cap) {
  kc = 0;
  for (size_t i = 0; i < m; ++i) {
    T x = in[i];
    if (kc > 0 && x < kept[kc - 1]) { side[sc++] = kept[--kc]; side[sc++] = x; if (sc > cap) return false; }
    else kept[kc++] = x;
  }
  return true;
}
template <class T, bool SIMD = true>
static void cookkim_v2(T* a, size_t n, T* scratch, T* side) {
  const size_t cap = n / 8;
  size_t sc = 0, kc = 0;
  if (SIMD ? is_sorted_simd(a, n) : is_sorted_scalar(a, n)) return;
  if (!(SIMD ? extract_v2(a, n, scratch, kc, side, sc, cap) : extract_v2_scalar(a, n, scratch, kc, side, sc, cap))) {
    x86simdsortStatic::qsort(a, n); return; }
  x86simdsortStatic::qsort(side, sc);
  merge_runs(scratch, kc, side, sc, a);
}

// Reference in the style of P3 sort (Chandramouli and Goldstein, SIGMOD 2014), written here from the
// paper's description (no public code): patience run generation that first tries the run used for the
// previous key and otherwise binary-searches the run tails (decreasing across runs), then size-balanced
// merging of the runs, smallest two first, with a branchless two-way merge; the last merge writes into a.
template <class T>
static void merge2(const T* x, size_t nx, const T* y, size_t ny, T* out) {
  size_t i = 0, j = 0, o = 0;
  while (i < nx && j < ny) { bool t = y[j] < x[i]; out[o++] = t ? y[j] : x[i]; j += t; i += !t; }
  memcpy(out + o, x + i, (nx - i) * sizeof(T)); o += nx - i;
  memcpy(out + o, y + j, (ny - j) * sizeof(T));
}
template <class T>
static void p3_style(T* a, size_t n, T* scratch) {
  if (n < 2) return;
  std::vector<std::vector<T>> runs;
  std::vector<T> tails;            // tails[r] = last key of run r; non-increasing in r
  runs.emplace_back(); runs[0].reserve(n);
  size_t last = 0;
  for (size_t i = 0; i < n; ++i) {
    T x = a[i];
    if (!runs[last].empty() && runs[last].back() <= x && (last == 0 || tails[last - 1] > x)) { runs[last].push_back(x); tails[last] = x; continue; }
    // first run whose tail <= x
    size_t r = std::upper_bound(tails.begin(), tails.end(), x, [](T v, T t) { return v >= t; }) - tails.begin();
    if (runs[0].empty()) r = 0;
    if (r == tails.size()) { if (r != 0 || !runs[0].empty()) { runs.emplace_back(); tails.push_back(x); } else tails.push_back(x); }
    runs[r].push_back(x); tails[r] = x; last = r;
  }
  if (runs.size() == 1) { memcpy(a, runs[0].data(), n * sizeof(T)); return; }
  // size-balanced merging: repeatedly merge the two smallest runs
  using R = std::vector<T>;
  auto cmp = [](const R* p, const R* q) { return p->size() > q->size(); };
  std::vector<R*> heap; std::vector<R> pool; pool.reserve(2 * runs.size());
  for (auto& r : runs) heap.push_back(&r);
  std::make_heap(heap.begin(), heap.end(), cmp);
  while (heap.size() > 2) {
    std::pop_heap(heap.begin(), heap.end(), cmp); R* x = heap.back(); heap.pop_back();
    std::pop_heap(heap.begin(), heap.end(), cmp); R* y = heap.back(); heap.pop_back();
    pool.emplace_back(x->size() + y->size());
    merge2(x->data(), x->size(), y->data(), y->size(), pool.back().data());
    R().swap(*x); R().swap(*y);
    heap.push_back(&pool.back()); std::push_heap(heap.begin(), heap.end(), cmp);
  }
  merge2(heap[0]->data(), heap[0]->size(), heap[1]->data(), heap[1]->size(), a);
  (void)scratch;
}

// ---------------- harness ----------------
template <class T>
static int run(size_t n, uint64_t seed, int reps, const char* tag, const std::string& dist) {
  T* a = (T*)big(n * sizeof(T) + 64); T* orig = (T*)big(n * sizeof(T)); T* scratch = (T*)big(n * sizeof(T) + 64);
  T* side = (T*)big(n / 8 * sizeof(T) + 128);
  uint64_t s = seed;
  for (size_t i = 0; i < n; ++i) orig[i] = (T)splitmix(s);
  if (dist != "random") std::sort(orig, orig + n);
  size_t k = dist == "swaps1000" ? n / 1000 : dist == "swaps100" ? n / 100 : 0;
  for (size_t t = 0; t < k; ++t) std::swap(orig[splitmix(s) % n], orig[splitmix(s) % n]);
  if (dist == "tail100") for (size_t i = n - n / 100; i < n; ++i) orig[i] = (T)splitmix(s);
  std::vector<T> ref(orig, orig + n); std::sort(ref.begin(), ref.end());
  std::vector<std::string> names = {"xss_avx512", "vqsort_static", "ips4o", "pdqsort", "std_sort", "std_stable_sort",
                                    "rust_sort", "rust_sort_unstable", "cookkim_simd", "copy"};
  if (getenv("ABLATION")) names = {"xss_avx512", "cookkim_simd", "cookkim_scalar"};
  if (getenv("V2")) names.push_back("cookkim_v2");
  if (getenv("V2ABL")) names = {"xss_avx512", "pdqsort", "rust_sort", "cookkim_v2", "cookkim_v2_scalar", "p3_style"};
  std::vector<std::vector<double>> tm(names.size());
  for (int rep = 0; rep <= reps; ++rep)
    for (size_t j0 = 0; j0 < names.size(); ++j0) {
      size_t j = (j0 + rep) % names.size();
      memcpy(a, orig, n * sizeof(T));
      flush(a, n * sizeof(T)); flush(orig, n * sizeof(T)); flush(scratch, n * sizeof(T)); flush(side, n / 8 * sizeof(T));
      double t0 = now_ms();
      int kind = j;
      if (names.size() == 3) kind = j == 0 ? 0 : j == 1 ? 8 : 10;
      if (names[j] == "cookkim_v2") kind = 11;
      if (names[j] == "cookkim_v2_scalar") kind = 12;
      if (names[j] == "p3_style") kind = 13;
      if (getenv("V2ABL")) { if (names[j] == "xss_avx512") kind = 0; if (names[j] == "pdqsort") kind = 3; if (names[j] == "rust_sort") kind = 6; }
      switch (kind) {
        case 0: x86simdsortStatic::qsort(a, n); break;
        case 1: hwy::HWY_NAMESPACE::VQSortStatic(a, n, hwy::SortAscending()); break;
        case 2: ips4o::sort(a, a + n); break;
        case 3: pdqsort(a, a + n); break;
        case 4: std::sort(a, a + n); break;
        case 5: std::stable_sort(a, a + n); break;
        case 6: if constexpr (sizeof(T) == 4) rust_sort_u32(a, n); else rust_sort_u64(a, n); break;
        case 7: if constexpr (sizeof(T) == 4) rust_sort_unstable_u32(a, n); else rust_sort_unstable_u64(a, n); break;
        case 8: cookkim<T, true>(a, n, scratch, side); break;
        case 9: memcpy(scratch, a, n * sizeof(T)); break;
        case 10: cookkim<T, false>(a, n, scratch, side); break;
        case 11: cookkim_v2<T>(a, n, scratch, side); break;
        case 12: cookkim_v2<T, false>(a, n, scratch, side); break;
        case 13: p3_style<T>(a, n, scratch); break;
      }
      double t1 = now_ms();
      if (kind != 9 && memcmp(a, ref.data(), n * sizeof(T))) { fprintf(stderr, "VERIFY FAILED %s\n", names[j].c_str()); return 1; }
      if (rep > 0) { tm[j].push_back(t1 - t0); printf("raw,%s,%s,u%zu,%zu,%llu,%d,%s,%.4f\n", tag, dist.c_str(), sizeof(T) * 8, n, (unsigned long long)seed, rep, names[j].c_str(), t1 - t0); }
    }
  for (size_t j = 0; j < names.size(); ++j) { auto v = tm[j]; std::sort(v.begin(), v.end());
    printf("median,%s,%s,u%zu,%zu,%llu,%s,%.3f,min,%.3f\n", tag, dist.c_str(), sizeof(T) * 8, n, (unsigned long long)seed, names[j].c_str(), v[v.size() / 2], v[0]); }
  fflush(stdout);
  return 0;
}
int main(int argc, char** argv) {
  cpu_set_t cs; CPU_ZERO(&cs); CPU_SET(2, &cs); sched_setaffinity(0, sizeof(cs), &cs);
  int bits = atoi(argv[1]); size_t n = strtoull(argv[2], 0, 10); uint64_t seed = strtoull(argv[3], 0, 10);
  int reps = atoi(argv[4]); const char* tag = argv[5];
  std::string dist = getenv("DIST") ? getenv("DIST") : "swaps100";
  return bits == 32 ? run<uint32_t>(n, seed, reps, tag, dist) : run<uint64_t>(n, seed, reps, tag, dist);
}
