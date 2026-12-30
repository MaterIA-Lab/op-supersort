// Carry-window sort against replacement selection (and the decision-run references).
// Protocol: runs/2026-12-30-replacement-selection/protocol.md
// Derived from prototypes/agents/nearly-sorted-decision/decide.cpp (same inputs and timing).
// author: agent:claude-opus-5-5
//
// Usage: ./decide <32|64> <n> <seed> <reps> <inputs,comma,separated> [methods,comma,separated]
// Output CSV: raw,<bits>,<n>,<seed>,<input>,<round>,<method>,<ms>
//
// The Cook-Kim functions come unchanged from prototypes/agents/simd-nearly-sorted/nsort.cpp,
// which is included with its main() renamed. Its Rust references are not used here, so the
// Rust symbols it declares are stubbed.
#define main nsort_main_unused
#include "../simd-nearly-sorted/nsort.cpp"
#undef main
extern "C" {
void rust_sort_u32(uint32_t*, size_t) { abort(); }
void rust_sort_u64(uint64_t*, size_t) { abort(); }
void rust_sort_unstable_u32(uint32_t*, size_t) { abort(); }
void rust_sort_unstable_u64(uint64_t*, size_t) { abort(); }
}
#include "hwy/contrib/sort/vqsort.h"
#include "gfx/timsort.hpp"
#include "../avx512-roofline/cws.hpp"
#include "../dblock-timestamps/dblock2.hpp"
#include "rs.hpp"

static std::vector<std::string> split(const std::string& x) {
  std::vector<std::string> v; std::string c;
  for (char ch : x + ",") { if (ch == ',') { if (!c.empty()) v.push_back(c); c.clear(); } else c += ch; }
  return v;
}

// uint32 inputs: keys 4i + offset keep displacement in ranks (protocol table).
static void make32(const std::string& d, uint32_t* a, size_t n, uint64_t seed) {
  uint64_t s = seed;
  auto jit = [&](uint64_t span) { for (size_t i = 0; i < n; i++) a[i] = (uint32_t)(4 * i + splitmix(s) % span); };
  if (d == "jitter16") return jit(64);
  if (d == "jitter256") return jit(1024);
  if (d == "ts100") return jit(400);
  if (d == "ts1000") return jit(4000);
  if (d == "tsheavy" || d == "tslate") {
    for (size_t i = 0; i < n; i++) {
      uint64_t r = splitmix(s), r2 = splitmix(s);
      uint64_t off = (r % 100 == 0) ? (r2 % 400000) : (r2 % 400);
      a[i] = d == "tsheavy" ? (uint32_t)(4 * i + off) : (uint32_t)(4 * i + 400000 - off);
    }
    return;
  }
  for (size_t i = 0; i < n; i++) a[i] = (uint32_t)splitmix(s);
  if (d == "random") return;
  hwy::VQSort(a, n, hwy::SortAscending());
  if (d == "sorted") return;
  size_t k = d == "swaps100" ? n / 100 : d == "swaps1000" ? n / 1000 : 0;
  if (k) { for (size_t t = 0; t < k; t++) { size_t i = splitmix(s) % n, j = splitmix(s) % n; std::swap(a[i], a[j]); } return; }
  if (d == "tail100") { for (size_t i = n - n / 100; i < n; i++) a[i] = (uint32_t)splitmix(s); return; }
  fprintf(stderr, "unknown input %s\n", d.c_str()); exit(1);
}

// uint64 inputs: the original 17 December generators (dblock-timestamps/bench.cpp).
static void make64(const std::string& d, uint64_t* a, size_t n, uint64_t seed) {
  uint64_t s = seed;
  for (size_t i = 0; i < n; i++) {
    uint64_t r = splitmix(s);
    if (d == "ts") a[i] = (uint64_t)i * 1000 + (r % 100000);
    else if (d == "ts6") a[i] = (uint64_t)i * 1000 + (r % 1000000);
    else if (d == "tsheavy") { uint64_t r2 = splitmix(s); a[i] = (uint64_t)i * 1000 + ((r % 100 == 0) ? (r2 % 100000000) : (r2 % 100000)); }
    else if (d == "tslate") { uint64_t r2 = splitmix(s); uint64_t b = (uint64_t)i * 1000 + 100000000; a[i] = b - ((r % 100 == 0) ? (r2 % 100000000) : (r2 % 100000)); }
    else if (d == "random") a[i] = r;
    else { fprintf(stderr, "unknown input %s\n", d.c_str()); exit(1); }
  }
}

template <class T>
static bool call(const std::string& m, T* a, size_t n, T* scratch, T* side, T* dbuf, std::vector<T>& exc) {
  if (m == "vqsort") hwy::VQSort(a, n, hwy::SortAscending());
  else if (m == "xss") x86simdsortStatic::qsort(a, n);
  else if (m == "pdqsort") pdqsort_branchless(a, a + n);
  else if (m == "timsort") gfx::timsort(a, a + n);
  else if (m == "std_sort") std::sort(a, a + n);
  else if (m == "stable_sort") std::stable_sort(a, a + n);
  else if (m == "ck_scalar") cookkim_v2<T, false>(a, n, scratch, side);
  else if (m == "ck1_scalar") cookkim<T, false>(a, n, scratch, side);
  else if (m == "p3_style") p3_style<T>(a, n, scratch);
  else if (m == "ck_simd") cookkim_v2<T, true>(a, n, scratch, side);
  else if (m == "dblock2") dblock2_sort(a, n, 2048, 2048, 16, [](T* p, size_t k) { hwy::VQSort(p, k, hwy::SortAscending()); }, dbuf, exc);
  else if (m.rfind("rs", 0) == 0) {  // rs<D>[b]_<W>, e.g. rs4b_1024 (b = branchless bottom-up)
    int D = m[2] - '0'; bool bu = m[3] == 'b'; size_t W = strtoull(m.c_str() + m.find('_') + 1, 0, 10);
    static std::vector<T> heap; heap.assign(W + 16, T(0));
    auto vq = [](T* p, size_t k) { hwy::VQSort(p, k, hwy::SortAscending()); };
    using F = decltype(vq);
    if (D == 2 && bu) rs::sort<2, T, F, true>(a, n, W, heap.data(), exc, vq);
    else if (D == 4 && bu) rs::sort<4, T, F, true>(a, n, W, heap.data(), exc, vq);
    else if (D == 2) rs::sort<2, T, F, false>(a, n, W, heap.data(), exc, vq);
    else if (D == 4) rs::sort<4, T, F, false>(a, n, W, heap.data(), exc, vq);
    else return false;
  }
  else if (m == "cws") { if constexpr (sizeof(T) == 4) cws::sort(a, n); else return false; }
  else return false;
  return true;
}

template <class T>
static int run(size_t n, uint64_t seed, int reps, const std::vector<std::string>& inputs, std::vector<std::string> ms) {
  size_t bytes = n * sizeof(T);
  T* src = (T*)big(bytes + 64); T* w = (T*)big(bytes + 64); T* ref = (T*)big(bytes + 64);
  T* scratch = (T*)big(bytes + 64); T* side = (T*)big(n / 8 * sizeof(T) + 128);
  T* dbuf = (T*)malloc(2048 * sizeof(T)); std::vector<T> exc;
  for (auto& d : inputs) {
    if constexpr (sizeof(T) == 4) make32(d, src, n, seed); else make64(d, src, n, seed);
    memcpy(ref, src, bytes); hwy::VQSort(ref, n, hwy::SortAscending());
    for (int r = -1; r < reps; r++)
      for (size_t mi = 0; mi < ms.size(); mi++) {
        const std::string& m = ms[(mi + (size_t)(r + 1)) % ms.size()];
        memcpy(w, src, bytes);
        flush(w, bytes); flush(src, bytes); flush(ref, bytes); flush(scratch, bytes); flush(side, n / 8 * sizeof(T));
        double t0 = now_ms();
        if (!call<T>(m, w, n, scratch, side, dbuf, exc)) { fprintf(stderr, "unknown method %s\n", m.c_str()); return 1; }
        double t1 = now_ms();
        if (memcmp(w, ref, bytes)) { fprintf(stderr, "VERIFY FAIL %s %s seed %llu\n", m.c_str(), d.c_str(), (unsigned long long)seed); return 2; }
        if (r >= 0) printf("raw,%zu,%zu,%llu,%s,%d,%s,%.4f\n", sizeof(T) * 8, n, (unsigned long long)seed, d.c_str(), r, m.c_str(), t1 - t0);
        fflush(stdout);
      }
  }
  return 0;
}

int main(int argc, char** argv) {
  if (argc < 6) { fprintf(stderr, "usage: decide <32|64> <n> <seed> <reps> <inputs> [methods]\n"); return 1; }
  int bits = atoi(argv[1]); size_t n = strtoull(argv[2], 0, 10); uint64_t seed = strtoull(argv[3], 0, 10); int reps = atoi(argv[4]);
  auto inputs = split(argv[5]);
  std::vector<std::string> ms = argc > 6 ? split(argv[6])
    : std::vector<std::string>{"vqsort", "xss", "timsort", "ck_scalar", "dblock2", "cws",
                               "rs2_256", "rs2_1024", "rs2_4096", "rs4_256", "rs4_1024", "rs4_4096"};
  if (bits == 64) ms.erase(std::remove(ms.begin(), ms.end(), std::string("cws")), ms.end());
  return bits == 32 ? run<uint32_t>(n, seed, reps, inputs, ms) : run<uint64_t>(n, seed, reps, inputs, ms);
}
