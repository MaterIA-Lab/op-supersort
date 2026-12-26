// Reference landscape on an AVX-512 host: keys and 128-byte records.
// Author: agent:claude-opus-5-5. See runs/2026-12-26-avx512-reference-landscape.
//
// Usage:
//   bench keys32  N seed rounds threads
//   bench keys64  N seed rounds threads
//   bench rec128  N seed rounds threads
//   bench radixsplit N seed rounds          (diagnostic: LSD radix phase shares)
// Emits CSV: mode,method,threads,n,seed,round,ns,ok
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <immintrin.h>
#include <random>
#include <sched.h>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#define VQSORT_ONLY_STATIC 1
#define HWY_COMPILE_ONLY_STATIC 1
#include <hwy/contrib/sort/vqsort-inl.h>
#include <pdqsort.h>
#include <x86simdsort-static-incl.h>
#include <ips4o.hpp>
#include <ips2ra.hpp>

using Clock = std::chrono::steady_clock;
static uint64_t ns_since(Clock::time_point t0) {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - t0).count();
}
static void pin(int cpu) {
    cpu_set_t s; CPU_ZERO(&s); CPU_SET(cpu, &s);
    if (sched_setaffinity(0, sizeof s, &s)) throw std::runtime_error("pin");
}
static void unpin() {
    cpu_set_t s; CPU_ZERO(&s);
    for (int c = 0; c < (int)std::thread::hardware_concurrency(); ++c) CPU_SET(c, &s);
    sched_setaffinity(0, sizeof s, &s);
}
static void flush(const void* p, size_t bytes) {
    auto c = (const char*)p;
    for (size_t i = 0; i < bytes; i += 64) _mm_clflushopt((void*)(c + i));
    _mm_mfence();
}
static uint64_t splitmix(uint64_t& x) {
    uint64_t z = (x += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}
template <class F>
static void parallel_for(int threads, size_t n, F f) {
    if (threads <= 1) { f(0, n); return; }
    std::vector<std::thread> ts;
    for (int t = 0; t < threads; ++t) {
        size_t b = n * t / threads, e = n * (t + 1) / threads;
        ts.emplace_back([=] { f(b, e); });
    }
    for (auto& t : ts) t.join();
}

// ---------------- LSD radix (reference and diagnostic) ----------------
template <class T, int BITS>
static void lsd_radix(T* a, size_t n, uint64_t* split_ns = nullptr) {
    constexpr int PASSES = (sizeof(T) * 8 + BITS - 1) / BITS;
    constexpr size_t R = size_t(1) << BITS;
    auto t0 = Clock::now();
    std::vector<uint32_t> hist(PASSES * R, 0);
    T* buf = (T*)std::aligned_alloc(64, ((n * sizeof(T) + 63) / 64) * 64);
    for (size_t i = 0; i < n; ++i) {
        T k = a[i];
        for (int p = 0; p < PASSES; ++p) hist[p * R + ((k >> (p * BITS)) & (R - 1))]++;
    }
    if (split_ns) split_ns[0] += ns_since(t0);
    auto t1 = Clock::now();
    T *src = a, *dst = buf;
    for (int p = 0; p < PASSES; ++p) {
        uint32_t* h = &hist[p * R];
        if (h[(src[0] >> (p * BITS)) & (R - 1)] == n) continue;  // skip constant digit
        uint32_t sum = 0;
        for (size_t d = 0; d < R; ++d) { uint32_t c = h[d]; h[d] = sum; sum += c; }
        for (size_t i = 0; i < n; ++i) {
            T k = src[i];
            dst[h[(k >> (p * BITS)) & (R - 1)]++] = k;
        }
        std::swap(src, dst);
    }
    if (src != a) std::memcpy(a, src, n * sizeof(T));
    if (split_ns) split_ns[1] += ns_since(t1);
    std::free(buf);
}

// ---------------- keys ----------------
template <class T>
struct KeyMethod { const char* name; bool parallel; std::function<void(T*, size_t, int)> run; };

template <class T>
static std::vector<KeyMethod<T>> key_methods(int threads) {
    std::vector<KeyMethod<T>> m;
    if (threads == 1) {
        m.push_back({"std_sort", false, [](T* a, size_t n, int) { std::sort(a, a + n); }});
        m.push_back({"pdqsort_branchless", false, [](T* a, size_t n, int) { pdqsort_branchless(a, a + n); }});
        m.push_back({"vqsort", false, [](T* a, size_t n, int) { hwy::HWY_NAMESPACE::VQSortStatic(a, n, hwy::SortAscending()); }});
        m.push_back({"x86simdsort", false, [](T* a, size_t n, int) { x86simdsortStatic::qsort(a, n); }});
        m.push_back({"ips4o", false, [](T* a, size_t n, int) { ips4o::sort(a, a + n); }});
        m.push_back({"ips2ra", false, [](T* a, size_t n, int) { ips2ra::sort(a, a + n); }});
        m.push_back({"lsd8", false, [](T* a, size_t n, int) { lsd_radix<T, 8>(a, n); }});
        m.push_back({"lsd11", false, [](T* a, size_t n, int) { lsd_radix<T, 11>(a, n); }});
    } else {
        m.push_back({"ips4o_par", true, [](T* a, size_t n, int t) { ips4o::parallel::sort(a, a + n, std::less<T>{}, t); }});
#ifdef XSS_USE_OPENMP
        m.push_back({"x86simdsort_omp", true, [](T* a, size_t n, int) { x86simdsortStatic::qsort(a, n); }});
#endif
        m.push_back({"ips2ra_par", true, [](T* a, size_t n, int t) { ips2ra::parallel::sort(a, a + n, ips2ra::Config<>::identity{}, t); }});
        // Chunked vqsort followed by a k-way merge is not a library; skip. Plain sample-split:
        // the obvious strong solution: each thread vqsorts a contiguous quarter, then a parallel
        // multiway merge would be needed; we report only library parallel sorters here.
    }
    return m;
}

template <class T>
static int run_keys(const char* mode, size_t n, uint64_t seed, int rounds, int threads) {
    std::vector<T> input(n), expect, work(n);
    uint64_t s = seed;
    for (auto& v : input) v = (T)splitmix(s);
    expect = input; std::sort(expect.begin(), expect.end());
    auto methods = key_methods<T>(threads);
    if (threads == 1) pin(3); else unpin();
    for (int r = 0; r <= rounds; ++r) {
        for (size_t j = 0; j < methods.size(); ++j) {
            auto& m = methods[(j + r) % methods.size()];
            std::memcpy(work.data(), input.data(), n * sizeof(T));
            flush(work.data(), n * sizeof(T));
            auto t0 = Clock::now();
            m.run(work.data(), n, threads);
            uint64_t t = ns_since(t0);
            bool ok = std::memcmp(work.data(), expect.data(), n * sizeof(T)) == 0;
            std::printf("%s,%s,%d,%zu,%llu,%d,%llu,%d\n", mode, m.name, threads, n,
                        (unsigned long long)seed, r, (unsigned long long)t, ok);
            std::fflush(stdout);
            if (!ok) return 2;
        }
    }
    return 0;
}

// ---------------- 128-byte records ----------------
struct alignas(64) Row { uint32_t key; uint32_t id; uint8_t pad[120]; };
static_assert(sizeof(Row) == 128);
struct RowLess { bool operator()(const Row& a, const Row& b) const {
    return a.key != b.key ? a.key < b.key : a.id < b.id; } };
struct RowExtract { uint64_t operator()(const Row& r) const { return (uint64_t(r.key) << 32) | r.id; } };

static void gather(const Row* in, const uint64_t* tags, Row* out, size_t b, size_t e, bool nt) {
    constexpr size_t D = 32;
    for (size_t i = b; i < e; ++i) {
        if (i + D < e) {
            const char* p = (const char*)&in[(uint32_t)tags[i + D]];
            _mm_prefetch(p, _MM_HINT_T0); _mm_prefetch(p + 64, _MM_HINT_T0);
        }
        const __m512i* src = (const __m512i*)&in[(uint32_t)tags[i]];
        __m512i x0 = _mm512_load_si512(src), x1 = _mm512_load_si512(src + 1);
        if (nt) { _mm512_stream_si512((__m512i*)&out[i], x0); _mm512_stream_si512((__m512i*)&out[i] + 1, x1); }
        else { _mm512_store_si512((__m512i*)&out[i], x0); _mm512_store_si512((__m512i*)&out[i] + 1, x1); }
    }
    if (nt) _mm_sfence();
}
static uint64_t* make_tags(const Row* in, size_t n, int threads) {
    uint64_t* tags = (uint64_t*)std::aligned_alloc(64, ((n * 8 + 63) / 64) * 64);
    parallel_for(threads, n, [&](size_t b, size_t e) {
        for (size_t i = b; i < e; ++i) tags[i] = (uint64_t(in[i].key) << 32) | i; });
    return tags;
}
using RecFn = std::function<Row*(const Row*, size_t, int)>;
struct RecMethod { const char* name; RecFn run; };
static Row* alloc_rows(size_t n) { return (Row*)std::aligned_alloc(64, n * sizeof(Row)); }

static std::vector<RecMethod> rec_methods(int threads) {
    std::vector<RecMethod> m;
    auto tags_then_gather = [](int which, bool nt) {
        return [which, nt](const Row* in, size_t n, int t) {
            uint64_t* tags = make_tags(in, n, t);
            if (which == 0) hwy::HWY_NAMESPACE::VQSortStatic(tags, n, hwy::SortAscending());
            else if (which == 1) x86simdsortStatic::qsort(tags, n);
            else if (which == 2) ips2ra::sort(tags, tags + n);
            else ips2ra::parallel::sort(tags, tags + n, ips2ra::Config<>::identity{}, t);
            Row* out = alloc_rows(n);
            parallel_for(t, n, [&](size_t b, size_t e) { gather(in, tags, out, b, e, nt); });
            std::free(tags);
            return out;
        };
    };
    if (threads == 1) {
        m.push_back({"vqsort_tags_gather", tags_then_gather(0, false)});
        m.push_back({"vqsort_tags_gather_nt", tags_then_gather(0, true)});
        m.push_back({"x86simd_tags_gather_nt", tags_then_gather(1, true)});
        m.push_back({"ips2ra_tags_gather_nt", tags_then_gather(2, true)});
        m.push_back({"ips4o_rows", [](const Row* in, size_t n, int) {
            Row* out = alloc_rows(n); std::memcpy(out, in, n * sizeof(Row));
            ips4o::sort(out, out + n, RowLess{}); return out; }});
        m.push_back({"ips2ra_rows", [](const Row* in, size_t n, int) {
            Row* out = alloc_rows(n); std::memcpy(out, in, n * sizeof(Row));
            ips2ra::sort(out, out + n, RowExtract{}); return out; }});
    } else {
        m.push_back({"ips2ra_par_tags_gather", tags_then_gather(3, false)});
        m.push_back({"ips2ra_par_tags_gather_nt", tags_then_gather(3, true)});
        m.push_back({"ips4o_par_rows", [](const Row* in, size_t n, int t) {
            Row* out = alloc_rows(n);
            parallel_for(t, n, [&](size_t b, size_t e) { std::memcpy(out + b, in + b, (e - b) * sizeof(Row)); });
            ips4o::parallel::sort(out, out + n, RowLess{}, t); return out; }});
        m.push_back({"ips2ra_par_rows", [](const Row* in, size_t n, int t) {
            Row* out = alloc_rows(n);
            parallel_for(t, n, [&](size_t b, size_t e) { std::memcpy(out + b, in + b, (e - b) * sizeof(Row)); });
            ips2ra::parallel::sort(out, out + n, RowExtract{}, t); return out; }});
    }
    return m;
}

static bool verify_rows(const Row* in, const Row* out, size_t n) {
    std::vector<uint8_t> seen(n, 0);
    for (size_t i = 0; i < n; ++i) {
        uint32_t id = out[i].id;
        if (id >= n || seen[id]) return false;
        seen[id] = 1;
        if (std::memcmp(&out[i], &in[id], sizeof(Row))) return false;
        if (i && RowLess{}(out[i], out[i - 1])) return false;
    }
    return true;
}

static int run_rec(size_t n, uint64_t seed, int rounds, int threads) {
    Row* in = alloc_rows(n);
    uint64_t s = seed;
    for (size_t i = 0; i < n; ++i) {
        in[i].key = (uint32_t)splitmix(s); in[i].id = (uint32_t)i;
        for (int j = 0; j < 120; j += 8) { uint64_t v = splitmix(s); std::memcpy(in[i].pad + j, &v, 8); }
    }
    auto methods = rec_methods(threads);
    if (threads == 1) pin(3); else unpin();
    for (int r = 0; r <= rounds; ++r) {
        for (size_t j = 0; j < methods.size(); ++j) {
            auto& m = methods[(j + r) % methods.size()];
            flush(in, n * sizeof(Row));
            auto t0 = Clock::now();
            Row* out = m.run(in, n, threads);
            uint64_t t = ns_since(t0);
            bool ok = verify_rows(in, out, n);
            std::free(out);
            std::printf("rec128,%s,%d,%zu,%llu,%d,%llu,%d\n", m.name, threads, n,
                        (unsigned long long)seed, r, (unsigned long long)t, ok);
            std::fflush(stdout);
            if (!ok) return 2;
        }
    }
    std::free(in);
    return 0;
}

static int run_radixsplit(size_t n, uint64_t seed, int rounds) {
    std::vector<uint32_t> input(n), work(n), expect;
    uint64_t s = seed;
    for (auto& v : input) v = (uint32_t)splitmix(s);
    expect = input; std::sort(expect.begin(), expect.end());
    pin(3);
    for (int r = 0; r <= rounds; ++r) {
        for (int bits : {8, 11}) {
            std::memcpy(work.data(), input.data(), n * 4);
            flush(work.data(), n * 4);
            uint64_t split[2] = {0, 0};
            auto t0 = Clock::now();
            if (bits == 8) lsd_radix<uint32_t, 8>(work.data(), n, split);
            else lsd_radix<uint32_t, 11>(work.data(), n, split);
            uint64_t t = ns_since(t0);
            bool ok = work == expect;
            std::printf("radixsplit,lsd%d,1,%zu,%llu,%d,%llu,%d,hist_ns=%llu,scatter_ns=%llu\n", bits, n,
                        (unsigned long long)seed, r, (unsigned long long)t, ok,
                        (unsigned long long)split[0], (unsigned long long)split[1]);
        }
    }
    return 0;
}

int main(int argc, char** argv) {
    if (argc < 5) { std::fprintf(stderr, "usage: bench mode N seed rounds [threads]\n"); return 1; }
    std::string mode = argv[1];
    size_t n = std::strtoull(argv[2], nullptr, 10);
    uint64_t seed = std::strtoull(argv[3], nullptr, 10);
    int rounds = std::atoi(argv[4]);
    int threads = argc > 5 ? std::atoi(argv[5]) : 1;
    if (mode == "keys32") return run_keys<uint32_t>("keys32", n, seed, rounds, threads);
    if (mode == "keys64") return run_keys<uint64_t>("keys64", n, seed, rounds, threads);
    if (mode == "rec128") return run_rec(n, seed, rounds, threads);
    if (mode == "radixsplit") return run_radixsplit(n, seed, rounds);
    return 1;
}
