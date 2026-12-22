// Multithreaded out-of-place uint64/uint32 sort references on the AVX-512 host.
// Contract: immutable input, output allocated (MADV_HUGEPAGE) inside the timer, T threads.
#define XSS_USE_OPENMP 1
#include <omp.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>
#include <sys/mman.h>
#include "hwy/contrib/sort/vqsort.h"
#include "x86simdsort-static-incl.h"
#include "ips4o.hpp"
#include "ips2ra.hpp"
#include <immintrin.h>

static inline uint64_t splitmix(uint64_t& s) {
  uint64_t z = (s += 0x9E3779B97F4A7C15ull);
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
  return z ^ (z >> 31);
}
static double now() {
  return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
template <class T> static T* alloc_out(size_t n) {
  size_t by = ((n * sizeof(T) + (2 << 20) - 1) >> 21) << 21;
  T* p = (T*)aligned_alloc(2 << 20, by);
  madvise(p, by, MADV_HUGEPAGE);
  return p;
}
static int T = 4;
template <class F> static void par_for(F f) {
  std::vector<std::thread> th;
  for (int t = 1; t < T; t++) th.emplace_back(f, t);
  f(0);
  for (auto& x : th) x.join();
}
template <class T_> static void par_copy(T_* d, const T_* s, size_t n) {
  par_for([&](int t) { size_t a = n * t / T, b = n * (t + 1) / T; memcpy(d + a, s + a, (b - a) * sizeof(T_)); });
}

// Parallel partition by top S bits + VQSort per bucket (the known combination).
template <class K>
static void part_vq(const K* in, K* out, size_t n, int S) {
  const size_t B = size_t(1) << S;
  const int sh = 8 * sizeof(K) - S;
  std::vector<std::vector<size_t>> cnt(T, std::vector<size_t>(B, 0));
  par_for([&](int t) {
    size_t a = n * t / T, b = n * (t + 1) / T;
    auto& c = cnt[t];
    for (size_t i = a; i < b; i++) c[in[i] >> sh]++;
  });
  std::vector<size_t> start(B + 1, 0);
  std::vector<std::vector<size_t>> pos(T, std::vector<size_t>(B));
  size_t s = 0;
  for (size_t b = 0; b < B; b++) {
    start[b] = s;
    for (int t = 0; t < T; t++) { pos[t][b] = s; s += cnt[t][b]; }
  }
  start[B] = s;
  constexpr int L = 64 / sizeof(K);
  par_for([&](int t) {
    size_t a = n * t / T, e = n * (t + 1) / T;
    auto& p = pos[t];
    std::vector<size_t> lo(p);  // this thread's region start in each bucket
    K* buf = (K*)aligned_alloc(64, B * 64);
    for (size_t i = a; i < e; i++) {
      K k = in[i];
      size_t b = k >> sh;
      size_t q = p[b];
      buf[b * L + (q & (L - 1))] = k;
      p[b] = ++q;
      if ((q & (L - 1)) == 0) {
        size_t line = q - L;
        __m512i v = _mm512_load_si512(buf + b * L);
        if (line >= lo[b]) _mm512_stream_si512((__m512i*)(out + line), v);
        else for (size_t j = lo[b]; j < q; j++) out[j] = buf[b * L + (j & (L - 1))];
      }
    }
    for (size_t b = 0; b < B; b++) {
      size_t q = p[b];
      size_t line = q & ~(size_t)(L - 1);
      size_t from = std::max(line, lo[b]);
      for (size_t j = from; j < q; j++) out[j] = buf[b * L + (j & (L - 1))];
    }
    _mm_sfence();
    free(buf);
  });
  std::atomic<size_t> next{0};
  par_for([&](int) {
    for (;;) {
      size_t b = next.fetch_add(1);
      if (b >= B) break;
      size_t m = start[b + 1] - start[b];
      if (m > 1) hwy::VQSort(out + start[b], m, hwy::SortAscending());
    }
  });
}

template <class K>
static void run(size_t n, uint64_t seed, int reps, int S) {
  std::vector<K> in(n), ref;
  uint64_t s = seed;
  for (size_t i = 0; i < n; i++) in[i] = (K)splitmix(s);
  ref = in; hwy::VQSort(ref.data(), n, hwy::SortAscending());
  const char* names[] = {"vqsort_1t_copy", "xss_omp_copy", "ips4o_par_copy", "ips2ra_par_copy", "part_vq_par", "copy_only"};
  const int M = 6;
  for (int rep = -1; rep < reps; rep++)
    for (int k = 0; k < M; k++) {
      int mth = (k + (rep < 0 ? 0 : rep)) % M;
      double t0 = now();
      K* out = alloc_out<K>(n);
      switch (mth) {
        case 0: par_copy(out, in.data(), n); hwy::VQSort(out, n, hwy::SortAscending()); break;
        case 1: par_copy(out, in.data(), n); avx512_qsort<K>(out, n); break;
        case 2: par_copy(out, in.data(), n); ips4o::parallel::sort(out, out + n, std::less<K>(), T); break;
        case 3: par_copy(out, in.data(), n); ips2ra::parallel::sort(out, out + n, [](K x){return x;}, T); break;
        case 4: part_vq<K>(in.data(), out, n, S); break;
        case 5: par_copy(out, in.data(), n); break;
      }
      double t1 = now();
      bool ok = mth == 5 ? true : memcmp(out, ref.data(), n * sizeof(K)) == 0;
      free(out);
      if (rep >= 0) printf("%d,%zu,%llu,%d,%d,%d,%s,%.3f,%.3f,%d\n", (int)(8 * sizeof(K)), n, (unsigned long long)seed, T, S,
                           rep, names[mth], (t1 - t0) * 1e3, (t1 - t0) * 1e9 / n, ok);
      fflush(stdout);
    }
}

int main(int argc, char** argv) {
  int bits = atoi(argv[1]); size_t n = strtoull(argv[2], 0, 10); uint64_t seed = strtoull(argv[3], 0, 10);
  int reps = atoi(argv[4]); int S = atoi(argv[5]); T = argc > 6 ? atoi(argv[6]) : 4;
  omp_set_num_threads(T);
  if (bits == 32) run<uint32_t>(n, seed, reps, S); else run<uint64_t>(n, seed, reps, S);
}
