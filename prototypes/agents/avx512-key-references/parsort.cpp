// Four-thread key sorting references on the AVX-512 host.
// author: agent:claude-opus-5-5
// In-place sort of n uniform keys with T threads. Input restored and flushed before each call.
// Build (repo root):
//   g++ -O3 -march=native -std=c++20 -fopenmp -D_REENTRANT -Ilab/ext/ips4o/include -Ilab/ext/ips2ra/include \
//     -Ilab/ext/x86-simd-sort/src prototypes/agents/avx512-key-references/parsort.cpp -o parsort -ltbb -latomic -lpthread
#include <immintrin.h>
#include <pthread.h>
#include <sys/mman.h>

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

#include "ips2ra.hpp"
#include "ips4o.hpp"
#include "x86simdsort-static-incl.h"

static uint64_t splitmix(uint64_t& s) {
  uint64_t z = (s += 0x9E3779B97F4A7C15ull);
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
  return z ^ (z >> 31);
}
static void* big(size_t b) {
  void* p = mmap(nullptr, b, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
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
static void pin(int c) { cpu_set_t cs; CPU_ZERO(&cs); CPU_SET(c, &cs); pthread_setaffinity_np(pthread_self(), sizeof(cs), &cs); }

// Known parallel hybrid: per-thread histogram of the top B bits, stable per-thread scatter into
// scratch, then buckets handed out dynamically, each sorted with x86-simd-sort and copied back.
template <class T, int B>
static void par_msd_xss(T* a, T* s, size_t n, int Tn) {
  constexpr int SH = sizeof(T) * 8 - B; constexpr size_t NB = size_t(1) << B;
  std::vector<std::vector<size_t>> h(Tn, std::vector<size_t>(NB));
  std::vector<size_t> start(NB + 1);
  std::atomic<size_t> next{0};
  std::atomic<int> phase{0};
  auto worker = [&](int t) {
    pin(t);
    size_t lo = n * t / Tn, hi = n * (t + 1) / Tn;
    auto& c = h[t];
    for (size_t i = lo; i < hi; ++i) c[a[i] >> SH]++;
    phase.fetch_add(1); while (phase.load() < Tn) {}
    if (t == 0) {
      size_t sum = 0;
      for (size_t b = 0; b < NB; ++b) { start[b] = sum; for (int u = 0; u < Tn; ++u) { size_t x = h[u][b]; h[u][b] = sum; sum += x; } }
      start[NB] = sum;
      phase.fetch_add(1);
    }
    while (phase.load() < Tn + 1) {}
    for (size_t i = lo; i < hi; ++i) { T k = a[i]; s[c[k >> SH]++] = k; }
    phase.fetch_add(1); while (phase.load() < 2 * Tn + 1) {}
    for (;;) {
      size_t b = next.fetch_add(1);
      if (b >= NB) break;
      size_t l = start[b], m = start[b + 1] - l;
      x86simdsortStatic::qsort(s + l, m);
      memcpy(a + l, s + l, m * sizeof(T));
    }
  };
  std::vector<std::thread> th;
  for (int t = 1; t < Tn; ++t) th.emplace_back(worker, t);
  worker(0);
  for (auto& x : th) x.join();
}

template <class T>
static int run(size_t n, uint64_t seed, int reps, int Tn, const char* tag) {
  T* a = (T*)big(n * sizeof(T)); T* orig = (T*)big(n * sizeof(T)); T* scratch = (T*)big(n * sizeof(T));
  uint64_t s = seed;
  for (size_t i = 0; i < n; ++i) orig[i] = (T)splitmix(s);
  std::vector<T> ref(orig, orig + n); std::sort(ref.begin(), ref.end());
  const char* names[] = {"xss_1thread", "ips4o_par", "ips2ra_par", "par_msd8_xss", "par_msd11_xss"};
  const int M = 5;
  std::vector<std::vector<double>> tm(M);
  for (int rep = 0; rep <= reps; ++rep)
    for (int j0 = 0; j0 < M; ++j0) {
      int j = (j0 + rep) % M;
      memcpy(a, orig, n * sizeof(T)); flush(a, n * sizeof(T)); flush(orig, n * sizeof(T)); flush(scratch, n * sizeof(T));
      double t0 = now_ms();
      switch (j) {
        case 0: { std::thread th([&] { pin(0); x86simdsortStatic::qsort(a, n); }); th.join(); break; }
        case 1: ips4o::parallel::sort(a, a + n, std::less<T>(), Tn); break;
        case 2: ips2ra::parallel::sort(a, a + n, ips2ra::Config<>::identity{}, Tn); break;
        case 3: par_msd_xss<T, 8>(a, scratch, n, Tn); break;
        case 4: par_msd_xss<T, 11>(a, scratch, n, Tn); break;
      }
      double t1 = now_ms();
      if (memcmp(a, ref.data(), n * sizeof(T))) { fprintf(stderr, "VERIFY FAILED %s\n", names[j]); return 1; }
      if (rep > 0) { tm[j].push_back(t1 - t0); printf("raw,%s,u%zu,%zu,%llu,%d,%d,%s,%.4f\n", tag, sizeof(T) * 8, n, (unsigned long long)seed, Tn, rep, names[j], t1 - t0); }
    }
  for (int j = 0; j < M; ++j) { auto v = tm[j]; std::sort(v.begin(), v.end());
    printf("median,%s,u%zu,%zu,%llu,%d,%s,%.3f,min,%.3f\n", tag, sizeof(T) * 8, n, (unsigned long long)seed, Tn, names[j], v[v.size() / 2], v[0]); }
  fflush(stdout);
  return 0;
}

int main(int argc, char** argv) {
  int bits = atoi(argv[1]); size_t n = strtoull(argv[2], 0, 10); uint64_t seed = strtoull(argv[3], 0, 10);
  int reps = atoi(argv[4]); int Tn = atoi(argv[5]); const char* tag = argc > 6 ? argv[6] : "dev";
  return bits == 32 ? run<uint32_t>(n, seed, reps, Tn, tag) : run<uint64_t>(n, seed, reps, Tn, tag);
}
