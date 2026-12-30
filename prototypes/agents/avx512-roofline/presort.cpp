// Diagnostic: how much do the strongest uint32 sorters exploit presortedness on an AVX-512 VM?
// author: agent:claude-opus-5-5
#include <algorithm>
#include <cmath>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <sys/mman.h>
#include <immintrin.h>
#include "hwy/contrib/sort/vqsort.h"
#include "x86simdsort-static-incl.h"
#include "pdqsort.h"
#include "timsort.hpp"
#include "cws.hpp"
#ifdef WITH_RUST
extern "C" { void rust_sort_stable_u32(uint32_t *, size_t); void rust_sort_unstable_u32(uint32_t *, size_t); void rust_glidesort_u32(uint32_t *, size_t); }
#endif
static uint64_t sm(uint64_t &s) { uint64_t z = (s += 0x9e3779b97f4a7c15ULL); z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL; z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL; return z ^ (z >> 31); }
static double now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
static void flush(const void *p, size_t b) { const char *c = (const char *)p; for (size_t i = 0; i < b; i += 64) _mm_clflushopt((void *)(c + i)); _mm_mfence(); }

static void make(const std::string &d, uint32_t *a, size_t n, uint64_t seed) {
  uint64_t s = seed;
  if (d == "uniform") { for (size_t i = 0; i < n; i++) a[i] = (uint32_t)sm(s); return; }
  if (d.rfind("jitter", 0) == 0) {  // a[i] = 4i + U[0, 4d): each element ends within about d ranks of its position
    size_t dd = strtoull(d.c_str() + 6, 0, 10);
    for (size_t i = 0; i < n; i++) a[i] = (uint32_t)(4 * i + sm(s) % (4 * dd)); return; }
  if (d.rfind("delayexp", 0) == 0) {  // event times with exponential delays (mean in ranks) in arrival order
    double mean = strtod(d.c_str() + 8, 0);
    for (size_t i = 0; i < n; i++) { double u = ((sm(s) >> 11) + 0.5) * (1.0 / 9007199254740992.0); double x = -mean * std::log(u);
      a[i] = (uint32_t)(64.0 * i + 67108864.0 - std::floor(64.0 * x)); }
    return; }
  if (d == "tail01") {  // jitter16 plus 0.1% of positions displaced by up to 65,536 ranks
    for (size_t i = 0; i < n; i++) a[i] = (uint32_t)(4 * i + sm(s) % 64);
    for (size_t j = 0; j < n / 1000; j++) { size_t i = sm(s) % n; int64_t off = (int64_t)(sm(s) % 131073) - 65536; int64_t t = (int64_t)i + off; if (t < 0) t = 0; if (t >= (int64_t)n) t = n - 1; a[i] = (uint32_t)(4 * t + sm(s) % 64); }
    return; }
  if (d.rfind("runs", 0) == 0) {  // k sorted runs of uniform keys, concatenated
    size_t k = strtoull(d.c_str() + 4, 0, 10);
    for (size_t i = 0; i < n; i++) a[i] = (uint32_t)sm(s);
    for (size_t r = 0; r < k; r++) hwy::VQSort(a + n * r / k, n * (r + 1) / k - n * r / k, hwy::SortAscending()); return; }
  for (size_t i = 0; i < n; i++) a[i] = (uint32_t)sm(s);
  hwy::VQSort(a, n, hwy::SortAscending());
  if (d == "sorted") return;
  if (d == "reverse") { std::reverse(a, a + n); return; }
  if (d == "swaps1pct") { for (size_t j = 0; j < n / 200; j++) std::swap(a[sm(s) % n], a[sm(s) % n]); return; }
  if (d == "append1pct") { for (size_t i = n - n / 100; i < n; i++) a[i] = (uint32_t)sm(s); return; }
  fprintf(stderr, "unknown dist %s\n", d.c_str()); exit(1);
}

static void insertion(uint32_t *a, size_t n) { for (size_t i = 1; i < n; i++) { uint32_t v = a[i]; size_t j = i; while (j > 0 && a[j - 1] > v) { a[j] = a[j - 1]; j--; } a[j] = v; } }

int main(int argc, char **argv) {
  size_t n = strtoull(argv[1], 0, 10); uint64_t seed = strtoull(argv[2], 0, 10); int reps = atoi(argv[3]);
  std::vector<std::string> dists = {"uniform", "sorted", "reverse", "swaps1pct", "append1pct", "jitter16", "jitter256", "jitter4096", "runs16"};
  std::vector<std::string> ms = {"vqsort", "xss", "pdqsort", "std_sort", "stable_sort", "timsort"};
  if (getenv("DISTS")) { dists.clear(); std::string x = getenv("DISTS"), c; for (char ch : x + ",") { if (ch == ',') { if (!c.empty()) dists.push_back(c); c.clear(); } else c += ch; } }
  if (getenv("INSERTION")) ms.push_back("insertion");
  if (getenv("METHODS")) { ms.clear(); std::string x = getenv("METHODS"), c; for (char ch : x + ",") { if (ch == ',') { if (!c.empty()) ms.push_back(c); c.clear(); } else c += ch; } }
  size_t bytes = n * 4;
  auto mp = [](size_t b) { return (uint32_t *)mmap(0, b, 3, MAP_PRIVATE | MAP_ANONYMOUS | MAP_POPULATE, -1, 0); };
  uint32_t *src = mp(bytes), *w = mp(bytes), *ref = mp(bytes);
  for (auto &d : dists) {
    make(d, src, n, seed); memcpy(ref, src, bytes); hwy::VQSort(ref, n, hwy::SortAscending());
    for (int r = -1; r < reps; r++) for (size_t mi = 0; mi < ms.size(); mi++) {
      const std::string &m = ms[(mi + r + 1) % ms.size()];
      memcpy(w, src, bytes); flush(w, bytes); flush(src, bytes); flush(ref, bytes);
      double t0 = now();
      if (m == "vqsort") hwy::VQSort(w, n, hwy::SortAscending());
      else if (m == "xss") x86simdsortStatic::qsort(w, n);
      else if (m == "pdqsort") pdqsort_branchless(w, w + n);
      else if (m == "std_sort") std::sort(w, w + n);
      else if (m == "stable_sort") std::stable_sort(w, w + n);
      else if (m == "timsort") gfx::timsort(w, w + n);
      else if (m == "insertion") insertion(w, n);
#ifdef WITH_RUST
      else if (m == "rust_stable") rust_sort_stable_u32(w, n);
      else if (m == "rust_unstable") rust_sort_unstable_u32(w, n);
      else if (m == "glidesort") rust_glidesort_u32(w, n);
#endif
      else if (m == "cws_scalar") { cws::Stats z; cws::general(w, n, 64, 4096, z); }
      else if (m == "cws") { auto stt = cws::sort(w, n); if (getenv("CWS_STATS") && r == 0) fprintf(stderr, "cws %s: repairs %zu moved %zu W %zu fallback %d\n", d.c_str(), stt.repairs, stt.moved, stt.final_w, (int)stt.fallback); }
      double t1 = now();
      if (memcmp(w, ref, bytes)) { fprintf(stderr, "VERIFY FAIL %s %s\n", m.c_str(), d.c_str()); return 2; }
      if (r >= 0) printf("%zu,%llu,%s,%d,%s,%.4f,%.4f\n", n, (unsigned long long)seed, d.c_str(), r, m.c_str(), (t1 - t0) * 1e3, (t1 - t0) * 1e9 / n);
      fflush(stdout);
    }
  }
}
