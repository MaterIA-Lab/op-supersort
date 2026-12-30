// Four-thread in-place sort of a resident uint32/uint64 array on cloud-xeon-avx512-kvm.
// References: IPS4o parallel (std::thread pool, per call and reused), IPS2Ra parallel,
// x86-simd-sort AVX-512 with its OpenMP task path, and an obvious composition written here:
// a sample-sort top level (255 sampled splitters, branchless tree classification,
// write-combined non-temporal scatter into scratch) followed by VQSort of each bucket
// while it sits in cache and a non-temporal copy back. All outputs verified.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <vector>
#include <immintrin.h>
#include <omp.h>
#include <sys/mman.h>

#include "hwy/contrib/sort/vqsort.h"
#include "x86simdsort-static-incl.h"
#include "ips4o.hpp"
#include "ips2ra.hpp"

static constexpr int T = 4;
static uint64_t sm_state;
static inline uint64_t splitmix() {
  uint64_t z = (sm_state += 0x9E3779B97F4A7C15ull);
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
  return z ^ (z >> 31);
}
static double now_ms() {
  return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
static std::vector<char> ev(size_t(512) << 20, 1);
static void evict() {
#pragma omp parallel for num_threads(T)
  for (size_t i = 0; i < ev.size(); i += 64) ev[i]++;
}
static bool g_huge = false;
static void* big_alloc(size_t bytes) {
  size_t sz = ((bytes + (2u << 20) - 1) >> 21) << 21;
  void* p = aligned_alloc(size_t(2) << 20, sz);
  if (g_huge) madvise(p, sz, MADV_HUGEPAGE);
  return p;
}

// ---- sample-sort top level + VQSort buckets -------------------------------------------
template <class K>
static void sample_vq(K* a, size_t n, K* tmp) {
  constexpr int LOGB = 8, B = 1 << LOGB;
  constexpr int L = 64 / sizeof(K);
  // splitters: 16x oversampling, deterministic sample positions
  std::vector<K> smp(B * 16);
  uint64_t st = 0x1234567ull ^ n;
  for (auto& x : smp) { st = st * 6364136223846793005ull + 1442695040888963407ull; x = a[(st >> 11) % n]; }
  std::sort(smp.begin(), smp.end());
  alignas(64) K tree[B];  // implicit binary tree, 1-based
  {
    std::vector<K> spl(B - 1);
    for (int i = 0; i < B - 1; i++) spl[i] = smp[(i + 1) * 16];
    std::function<void(int, int, int)> build = [&](int node, int lo, int hi) {
      if (node >= B) return;
      int mid = (lo + hi) / 2; tree[node] = spl[mid];
      build(2 * node, lo, mid); build(2 * node + 1, mid + 1, hi);
    };
    build(1, 0, B - 2);
  }
  std::vector<uint8_t> bid(n);
  static size_t hist[T][B];
  size_t bstart[B + 1];
  std::atomic<int> next{0};
#pragma omp parallel num_threads(T)
  {
    int t = omp_get_thread_num();
    size_t lo = n * t / T, hi = n * (t + 1) / T;
    size_t* h = hist[t];
    for (int b = 0; b < B; b++) h[b] = 0;
    size_t i = lo;
    for (; i + 4 <= hi; i += 4) {  // four independent descents for ILP
      size_t b0 = 1, b1 = 1, b2 = 1, b3 = 1;
      K k0 = a[i], k1 = a[i + 1], k2 = a[i + 2], k3 = a[i + 3];
      for (int l = 0; l < LOGB; l++) {
        b0 = 2 * b0 + (k0 > tree[b0]); b1 = 2 * b1 + (k1 > tree[b1]);
        b2 = 2 * b2 + (k2 > tree[b2]); b3 = 2 * b3 + (k3 > tree[b3]);
      }
      b0 -= B; b1 -= B; b2 -= B; b3 -= B;
      bid[i] = (uint8_t)b0; bid[i + 1] = (uint8_t)b1; bid[i + 2] = (uint8_t)b2; bid[i + 3] = (uint8_t)b3;
      h[b0]++; h[b1]++; h[b2]++; h[b3]++;
    }
    for (; i < hi; i++) {
      size_t b = 1; K k = a[i];
      for (int l = 0; l < LOGB; l++) b = 2 * b + (k > tree[b]);
      b -= B; bid[i] = (uint8_t)b; h[b]++;
    }
#pragma omp barrier
#pragma omp single
    {
      size_t s = 0;
      for (int b = 0; b < B; b++) { bstart[b] = s; for (int u = 0; u < T; u++) s += hist[u][b]; }
      bstart[B] = s;
    }
    // per-thread write offsets
    alignas(64) K buf[B][L];
    size_t line[B]; uint32_t fill[B], first[B];
    for (int b = 0; b < B; b++) {
      size_t s = bstart[b];
      for (int u = 0; u < t; u++) s += hist[u][b];
      line[b] = s & ~size_t(L - 1); fill[b] = first[b] = (uint32_t)(s & (L - 1));
    }
    // the first/last line of each thread's range in a bucket can be shared with a
    // neighbour: write those with masked stores (first) or scalars (tail); interior
    // full lines with NT stores.
    for (size_t j = lo; j < hi; j++) {
      unsigned b = bid[j]; uint32_t f = fill[b]; buf[b][f] = a[j]; f++;
      if (f == L) {
        K* out = tmp + line[b];
        __m512i v = _mm512_load_si512((const void*)buf[b]);
        if (first[b] == 0) _mm512_stream_si512((__m512i*)out, v);
        else {
          if constexpr (sizeof(K) == 4) _mm512_mask_storeu_epi32(out, (__mmask16)(0xFFFFu << first[b]), v);
          else _mm512_mask_storeu_epi64(out, (__mmask8)(0xFFu << first[b]), v);
          first[b] = 0;
        }
        line[b] += L; f = 0;
      }
      fill[b] = f;
    }
    for (int b = 0; b < B; b++)
      for (uint32_t j = first[b]; j < fill[b]; j++) tmp[line[b] + j] = buf[b][j];
    _mm_sfence();
#pragma omp barrier
    // sort buckets in cache, then stream them back
    for (;;) {
      int b = next.fetch_add(1);
      if (b >= B) break;
      size_t s = bstart[b], e = bstart[b + 1];
      if (e - s > 1) hwy::VQSort(tmp + s, e - s, hwy::SortAscending());
      size_t j = s;
      for (; j < e && ((uintptr_t)(a + j) & 63); j++) a[j] = tmp[j];
      for (; j + L <= e; j += L) _mm512_stream_si512((__m512i*)(a + j), _mm512_loadu_si512(tmp + j));
      for (; j < e; j++) a[j] = tmp[j];
    }
    _mm_sfence();
  }
}

template <class K> struct Method { std::string name; std::function<void(K*, size_t, K*)> f; };

template <class K> static std::vector<Method<K>> methods() {
  std::vector<Method<K>> m;
  m.push_back({"vqsort_1t", [](K* a, size_t n, K*) { hwy::VQSort(a, n, hwy::SortAscending()); }});
  m.push_back({"xss_omp4", [](K* a, size_t n, K*) { x86simdsortStatic::qsort(a, n); }});
  m.push_back({"ips4o_par4", [](K* a, size_t n, K*) { ips4o::parallel::sort(a, a + n, std::less<>(), T); }});
  m.push_back({"ips4o_par4_pool", [](K* a, size_t n, K*) {
    static auto sorter = ips4o::parallel::make_sorter<K*>(T);
    sorter(a, a + n); }});
  m.push_back({"ips2ra_par4", [](K* a, size_t n, K*) { ips2ra::parallel::sort(a, a + n, ips2ra::Config<>::identity{}, T); }});
  m.push_back({"samplevq_alloc", [](K* a, size_t n, K*) {
    K* t = (K*)big_alloc(n * sizeof(K)); sample_vq<K>(a, n, t); free(t); }});
  m.push_back({"samplevq_reuse", [](K* a, size_t n, K* s) { sample_vq<K>(a, n, s); }});
  if (const char* only = getenv("ONLY")) {
    std::string o = std::string(",") + only + ",";
    std::vector<Method<K>> f;
    for (auto& x : m) if (o.find("," + x.name + ",") != std::string::npos) f.push_back(x);
    m = f;
  }
  return m;
}

template <class K>
static void run(const char* type, const std::string& dist, size_t n, uint64_t seed, int reps) {
  K* in = (K*)big_alloc(n * sizeof(K)); K* work = (K*)big_alloc(n * sizeof(K)); K* scratch = (K*)big_alloc(n * sizeof(K));
  sm_state = seed;
  for (size_t i = 0; i < n; i++) { uint64_t r = splitmix(); in[i] = dist == "low12" ? (K)(r & 0xFFF) : (K)r; }
  std::vector<K> ref(in, in + n); std::sort(ref.begin(), ref.end());
  memset(work, 1, n * sizeof(K)); memset(scratch, 1, n * sizeof(K));
  auto ms = methods<K>();
  for (int r = -1; r < reps; r++) {
    for (size_t j = 0; j < ms.size(); j++) {
      auto& m = ms[(j + (size_t)(r + 1)) % ms.size()];
      memcpy(work, in, n * sizeof(K));
      evict();
      double t0 = now_ms();
      m.f(work, n, scratch);
      double t1 = now_ms();
      if (memcmp(work, ref.data(), n * sizeof(K)) != 0) { fprintf(stderr, "VERIFY FAIL %s\n", m.name.c_str()); exit(2); }
      if (r >= 0) printf("%s,%s,%zu,%llu,%s,%d,%.4f,1,%d\n", type, dist.c_str(), n, (unsigned long long)seed, m.name.c_str(), r, t1 - t0, g_huge);
    }
    fflush(stdout);
  }
}

int main(int argc, char** argv) {
  if (argc < 6) return 1;
  g_huge = getenv("HUGE") && atoi(getenv("HUGE")) == 1;
  std::string type = argv[1], dist = argv[2];
  size_t n = size_t(1) << atoi(argv[3]); uint64_t seed = strtoull(argv[4], 0, 10); int reps = atoi(argv[5]);
  if (type == "u32") run<uint32_t>("u32", dist, n, seed, reps); else run<uint64_t>("u64", dist, n, seed, reps);
}
