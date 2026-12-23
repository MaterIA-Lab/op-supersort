// SuperSort AVX-512 reference frontier harness (agent: claude, 2026-12-23).
// Usage: bench <u32|u64|kv> <uniform|dense16|almost|fewdist> <n> <threads> <seed> <reps> [methods,comma]
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <vector>
#include <thread>
#include <parallel/algorithm>
#include "hwy/contrib/sort/vqsort.h"
#include "x86simdsort-static-incl.h"
#include "ips4o.hpp"
#include "ips2ra.hpp"
#include "lsd.hpp"
#include "kvtag.hpp"
#include "lanedescent.hpp"
#include "kvaos.hpp"

struct KV { uint64_t k, v; };  // AoS record, sorted by k (unstable contract)

static inline uint64_t splitmix(uint64_t& s) {
  uint64_t z = (s += 0x9E3779B97F4A7C15ull);
  z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
  z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
  return z ^ (z >> 31);
}

static uint64_t g_seed = 0;
static uint64_t seed_base() { uint64_t s = g_seed ^ 0x5EED; return splitmix(s) >> 1; }
template <class K> K gen_key(const std::string& d, uint64_t& s, size_t i, size_t n) {
  uint64_t r = splitmix(s);
  if (d == "uniform") return (K)r;
  if (d == "dense16") return (K)(r & 0xFFFF);
  if (d == "fewdist") return (K)((splitmix(s) % 256) * 0x9E3779B97F4A7C15ull);
  if (d == "almost") return (K)i;  // fixed up below
  if (d.rfind("span", 0) == 0) { int S = atoi(d.c_str() + 4); uint64_t s0 = seed_base(); return (K)(s0 + (r >> (64 - S))); }
  fprintf(stderr, "bad dist\n"); exit(2);
}

template <class K> void make_keys(std::vector<K>& a, const std::string& d, uint64_t seed) {
  uint64_t s = seed; size_t n = a.size();
  for (size_t i = 0; i < n; i++) a[i] = gen_key<K>(d, s, i, n);
  if (d == "almost") {  // sorted with 1% of positions replaced by random keys
    if constexpr (sizeof(K) == 4) for (size_t i = 0; i < n; i++) a[i] = (K)((uint64_t)i * (0xFFFFFFFFull / n));
    else for (size_t i = 0; i < n; i++) a[i] = (K)((uint64_t)i * (~0ull / n));
    for (size_t j = 0; j < n / 100; j++) { size_t p = splitmix(s) % n; a[p] = (K)splitmix(s); }
  }
}

static std::vector<char> evict_buf;
static void evict() {
  if (evict_buf.empty()) evict_buf.assign(768ull << 20, 1);
  volatile char sink = 0; char acc = 0;
  for (size_t i = 0; i < evict_buf.size(); i += 64) { evict_buf[i]++; acc ^= evict_buf[i]; }
  sink = acc; (void)sink;
}

static double now() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

static int g_threads = 1;
template <class T> struct HVec { T* p; size_t n; HVec(size_t n_):n(n_){ p=huge_alloc<T>(n); if(!getenv("WORK_HUGE")) madvise(p,n*sizeof(T),MADV_NOHUGEPAGE); memset((void*)p,0,n*sizeof(T)); } ~HVec(){free(p);} T* data(){return p;} T& operator[](size_t i){return p[i];} size_t size() const {return n;} };

template <class K> bool run_method(const std::string& m, K* a, size_t n) {
  if (m == "std") std::sort(a, a + n);
  else if (m == "vqsort") hwy::VQSort(a, n, hwy::SortAscending());
  else if (m == "xss") x86simdsortStatic::qsort(a, n);
  else if (m == "ips4o") ips4o::sort(a, a + n);
  else if (m == "ips2ra") ips2ra::sort(a, a + n);
  else if (m == "lsd") lsd_sort(a, n);
  else if (m == "lanedesc") { if constexpr (sizeof(K) == 8) lanedesc::sort((uint64_t*)a, n); else return false; }
  else if (m == "ips4o_par") ips4o::parallel::sort(a, a + n, std::less<>(), g_threads);
  else if (m == "ips2ra_par") ips2ra::parallel::sort(a, a + n, ips2ra::Config<>::identity{}, g_threads);
  else if (m == "gnu_par") __gnu_parallel::sort(a, a + n);
  else if (m == "memcpy") { std::unique_ptr<K[]> t(new K[n]); memcpy(t.get(), a, n * sizeof(K)); memcpy(a, t.get(), n * sizeof(K)); }
  else return false;
  return true;
}

static bool run_kv(const std::string& m, KV* a, size_t n) {
  auto lessk = [](const KV& x, const KV& y) { return x.k < y.k; };
  auto ext = [](const KV& x) { return x.k; };
  if (m == "std") std::sort(a, a + n, lessk);
  else if (m == "vqsort") {  // hwy::K64V64 is {value, key}: swap layout costs are charged
    static_assert(sizeof(hwy::K64V64) == 16);
    std::unique_ptr<hwy::K64V64[]> t(new hwy::K64V64[n]);
    for (size_t i = 0; i < n; i++) { t[i].key = a[i].k; t[i].value = a[i].v; }
    hwy::VQSort(t.get(), n, hwy::SortAscending());
    for (size_t i = 0; i < n; i++) { a[i].k = t[i].key; a[i].v = t[i].value; }
  }
  else if (m == "vqsort_swapped") {  // same bytes reinterpreted: valid only when caller already stores {v,k}
    // Here we emulate a caller whose record layout matches K64V64: swap outside timing is NOT done,
    // so this method is only used with the 'kvswap' type where input is stored {v,k}.
    hwy::VQSort(reinterpret_cast<hwy::K64V64*>(a), n, hwy::SortAscending());
  }
  else if (m == "xss_soa") {  // split into SoA, xss keyvalue sort, interleave back (conversion charged)
    std::unique_ptr<uint64_t[]> k(new uint64_t[n]), v(new uint64_t[n]);
    for (size_t i = 0; i < n; i++) { k[i] = a[i].k; v[i] = a[i].v; }
    x86simdsortStatic::keyvalue_qsort(k.get(), v.get(), n);
    for (size_t i = 0; i < n; i++) { a[i].k = k[i]; a[i].v = v[i]; }
  }
  else if (m == "ips4o") ips4o::sort(a, a + n, lessk);
  else if (m == "ips2ra") ips2ra::sort(a, a + n, ext);
  else if (m == "lsd") lsd_sort_kv(a, n);
  else if (m == "tag_gather") kvtag::tag_gather(a, n);
  else if (m == "msd_tag") kvtag::msd_tag(a, n);
  else if (m == "kvaos") kvaos::sort(a, n);
  else if (m == "kvaos8k") kvaos::sort(a, n, 8192);
  else if (m == "kvaos128k") kvaos::sort(a, n, 131072);
  else if (m == "ips4o_par") ips4o::parallel::sort(a, a + n, lessk, g_threads);
  else if (m == "ips2ra_par") ips2ra::parallel::sort(a, a + n, ext, g_threads);
  else if (m == "gnu_par") __gnu_parallel::sort(a, a + n, lessk);
  else if (m == "memcpy") { std::unique_ptr<KV[]> t(new KV[n]); memcpy(t.get(), a, n * sizeof(KV)); memcpy(a, t.get(), n * sizeof(KV)); }
  else return false;
  return true;
}

static uint64_t mixkv(uint64_t k, uint64_t v) { uint64_t s = k * 0x9E3779B97F4A7C15ull ^ v; return splitmix(s); }

std::vector<std::string> split(const std::string& s) {
  std::vector<std::string> r; size_t p = 0;
  while (true) { size_t q = s.find(',', p); r.push_back(s.substr(p, q - p)); if (q == std::string::npos) break; p = q + 1; }
  return r;
}

template <class K> int bench_keys(const std::string& dist, size_t n, uint64_t seed, int reps, std::vector<std::string> methods) {
  std::vector<K> in(n), ref; HVec<K> work(n);
  make_keys(in, dist, seed);
  ref = in; std::sort(ref.begin(), ref.end());
  std::vector<std::vector<double>> t(methods.size());
  for (int r = -1; r < reps; r++) {
    for (size_t j = 0; j < methods.size(); j++) {
      size_t mi = (j + (r < 0 ? 0 : r)) % methods.size();
      memcpy(work.data(), in.data(), n * sizeof(K));
      evict();
      double t0 = now();
      if (!run_method<K>(methods[mi], work.data(), n)) { fprintf(stderr, "unknown method %s\n", methods[mi].c_str()); return 2; }
      double t1 = now();
      if (methods[mi] != "memcpy" && memcmp(work.data(), ref.data(), n * sizeof(K)) != 0) { fprintf(stderr, "VERIFY FAIL %s\n", methods[mi].c_str()); return 3; }
      if (r >= 0) t[mi].push_back((t1 - t0) * 1e3);
    }
  }
  for (size_t mi = 0; mi < methods.size(); mi++) {
    auto v = t[mi]; std::sort(v.begin(), v.end());
    printf("RESULT type=%s dist=%s n=%zu threads=%d seed=%llu method=%s median_ms=%.4f min_ms=%.4f ns_per_key=%.3f raw=", sizeof(K) == 4 ? "u32" : "u64", dist.c_str(), n, g_threads, (unsigned long long)seed, methods[mi].c_str(), v[v.size() / 2], v[0], v[v.size() / 2] * 1e6 / n);
    for (double x : t[mi]) printf("%.4f;", x);
    printf("\n");
  }
  return 0;
}

int bench_kv(const std::string& dist, size_t n, uint64_t seed, int reps, std::vector<std::string> methods) {
  std::vector<uint64_t> keys(n); make_keys(keys, dist, seed);
  std::vector<KV> in(n); HVec<KV> work(n); uint64_t s2 = seed ^ 0xABCDEF; uint64_t h0 = 0;
  for (size_t i = 0; i < n; i++) { in[i] = {keys[i], splitmix(s2)}; h0 += mixkv(in[i].k, in[i].v); }
  std::vector<uint64_t> refk = keys; std::sort(refk.begin(), refk.end());
  std::vector<std::vector<double>> t(methods.size());
  for (int r = -1; r < reps; r++) {
    for (size_t j = 0; j < methods.size(); j++) {
      size_t mi = (j + (r < 0 ? 0 : r)) % methods.size();
      memcpy(work.data(), in.data(), n * sizeof(KV));
      evict();
      double t0 = now();
      if (!run_kv(methods[mi], work.data(), n)) { fprintf(stderr, "unknown method %s\n", methods[mi].c_str()); return 2; }
      double t1 = now();
      if (methods[mi] != "memcpy") {
        uint64_t h = 0; bool ok = true;
        for (size_t i = 0; i < n; i++) { h += mixkv(work[i].k, work[i].v); if (work[i].k != refk[i]) { ok = false; break; } }
        if (!ok || h != h0) { fprintf(stderr, "VERIFY FAIL %s\n", methods[mi].c_str()); return 3; }
      }
      if (r >= 0) t[mi].push_back((t1 - t0) * 1e3);
    }
  }
  for (size_t mi = 0; mi < methods.size(); mi++) {
    auto v = t[mi]; std::sort(v.begin(), v.end());
    printf("RESULT type=kv dist=%s n=%zu threads=%d seed=%llu method=%s median_ms=%.4f min_ms=%.4f ns_per_key=%.3f raw=", dist.c_str(), n, g_threads, (unsigned long long)seed, methods[mi].c_str(), v[v.size() / 2], v[0], v[v.size() / 2] * 1e6 / n);
    for (double x : t[mi]) printf("%.4f;", x);
    printf("\n");
  }
  return 0;
}

int main(int argc, char** argv) {
  if (argc < 7) { fprintf(stderr, "usage\n"); return 1; }
  std::string type = argv[1], dist = argv[2];
  size_t n = strtoull(argv[3], 0, 10); g_threads = atoi(argv[4]);
  uint64_t seed = strtoull(argv[5], 0, 10); int reps = atoi(argv[6]); g_seed = seed;
  std::string ms = argc > 7 ? argv[7] : (g_threads > 1 ? "ips4o_par,ips2ra_par,gnu_par,xss,vqsort,memcpy" : "std,vqsort,xss,ips4o,ips2ra,lsd,memcpy");
  if (type == "kv" && argc <= 7) ms = g_threads > 1 ? "ips4o_par,ips2ra_par,gnu_par,xss,vqsort,memcpy" : "std,vqsort,xss_soa,ips4o,ips2ra,lsd,memcpy";
  auto methods = split(ms);
  if (type == "u32") return bench_keys<uint32_t>(dist, n, seed, reps, methods);
  if (type == "u64") return bench_keys<uint64_t>(dist, n, seed, reps, methods);
  if (type == "kv") return bench_kv(dist, n, seed, reps, methods);
  return 1;
}
