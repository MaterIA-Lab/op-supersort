#include "../../humans/rolling-slot-argsort/rolling_slot_argsort.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <chrono>
#include <cstring>
#include <fstream>
#include <iostream>
#include <memory>
#include <new>
#include <numeric>
#include <random>
#include <string>
#include <string_view>
#include <vector>

#define HWY_COMPILE_ONLY_STATIC 1
#define VQSORT_ONLY_STATIC 1
#include <hwy/contrib/sort/vqsort-inl.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <sched.h>
#endif

namespace {

#include "audit-archived.inc"

constexpr std::size_t width = supersort::rolling_window_width;

template <bool Before>
void update_ages(__m256i& order, unsigned incoming) {
    const auto zero = _mm256_setzero_si256();
    const auto expired_mask = static_cast<std::uint32_t>(_mm256_movemask_epi8(_mm256_cmpeq_epi8(order, zero)));
    assert(std::has_single_bit(expired_mask));
    const auto expired = static_cast<unsigned>(std::countr_zero(expired_mask));
    const auto first = _mm256_set1_epi8(static_cast<char>(static_cast<int>(std::min(expired, incoming)) - 1));
    const auto last = _mm256_set1_epi8(static_cast<char>(std::max(expired, incoming) + 1));
    const auto ranks = _mm256_setr_epi8(0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15,
                                       16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31);
    const auto ones = _mm256_set1_epi8(1);
    const auto source = Before ? _mm256_sub_epi8(order, ones) : order;
    const auto halves = _mm256_permute2x128_si256(source, source, 0x21);
    const auto left = _mm256_alignr_epi8(halves, source, 1);
    const auto right = _mm256_alignr_epi8(source, halves, 15);
    const auto direction = _mm256_set1_epi8(static_cast<char>(-(expired > incoming)));
    const auto shifted = _mm256_blendv_epi8(left, right, direction);
    const auto interval = _mm256_and_si256(_mm256_cmpgt_epi8(ranks, first), _mm256_cmpgt_epi8(last, ranks));
    const auto moved = _mm256_blendv_epi8(source, shifted, interval);
    const auto aged = Before ? moved : _mm256_sub_epi8(moved, ones);
    const auto inserted = _mm256_cmpeq_epi8(ranks, _mm256_set1_epi8(static_cast<char>(incoming)));
    // The expired lane is discarded. Each surviving byte remains in the range 0 to 30.
    order = _mm256_blendv_epi8(aged, _mm256_set1_epi8(static_cast<char>(width - 1)), inserted);
}

template <bool Stream>
void emit_ages(const __m256i& offsets, Index start, Index* row) {
    const auto low = _mm256_castsi256_si128(offsets);
    const auto high = _mm256_extracti128_si256(offsets, 1);
    const auto base = _mm256_set1_epi32(std::bit_cast<int>(start));
    supersort::detail::write_eight<Stream>(row, low, base);
    supersort::detail::write_eight<Stream>(row + 8, _mm_srli_si128(low, 8), base);
    supersort::detail::write_eight<Stream>(row + 16, high, base);
    supersort::detail::write_eight<Stream>(row + 24, _mm_srli_si128(high, 8), base);
}

template <bool Before, bool Stream>
void age_order(const Key* keys, std::size_t windows, Index* output) {
    if (windows == 0) return;
    alignas(32) __m256i order;
    supersort::detail::first_order(keys, order);
    emit_ages<Stream>(order, 0, output);
    for (std::size_t window = 1; window < windows; ++window) {
        update_ages<Before>(order, supersort::detail::arriving_rank(keys + window));
        emit_ages<Stream>(order, static_cast<Index>(window), output + window * width);
    }
    if constexpr (Stream) _mm_sfence();
}

void public_slots(const Key* keys, std::size_t windows, Index* output) {
    supersort::rolling_argsort32(std::span(keys, windows + width - 1), std::span(output, windows * width));
}

void cached_slots(const Key* keys, std::size_t windows, Index* output) {
    if (windows != 0) supersort::detail::argsort32<false>(keys, windows, output);
}

constexpr std::array audit_methods = {
    Method{"slots_frozen_stream", sort_slots<width, true>},
    Method{"slots_public_stream", public_slots},
    Method{"slots_public_cached", cached_slots},
    Method{"age_before_cached", age_order<true, false>},
    Method{"age_before_stream", age_order<true, true>},
    Method{"age_after_cached", age_order<false, false>},
    Method{"age_after_stream", age_order<false, true>},
    index_references<width>[0], index_references<width>[1],
    index_references<width>[2], index_references<width>[3],
    methods<width>[0], methods<width>[3], methods<width>[6],
};

void verify_audit() {
    unsigned calls = 0;
    constexpr Key edges[] = {0, 0xffffffffu, 0x80000000u, 0x7fffffffu, 0x80000001u, 0};
    for (const auto windows : {0u, 1u, 2u, 31u, 32u, 33u, 65u, 131u, 257u}) {
        for (const std::string_view shape : {"equal", "ascending", "descending", "edges", "uniform"}) {
            std::vector<Key> keys(windows + width - 1);
            std::uint64_t seed = windows;
            for (std::size_t i = 0; i < keys.size(); ++i) {
                if (shape == "equal") keys[i] = 0xffffffffu;
                else if (shape == "ascending") keys[i] = static_cast<Key>(i);
                else if (shape == "descending") keys[i] = static_cast<Key>(keys.size() - i);
                else if (shape == "edges") keys[i] = edges[i % std::size(edges)];
                else keys[i] = static_cast<Key>(splitmix(seed));
            }
            const auto expected = stable_oracle<width>(keys, windows);
            auto output = aligned_output(expected.size() + group_width);
            for (const auto method : audit_methods) {
                std::fill_n(output.get(), expected.size() + group_width, unwritten);
                method.run(keys.data(), windows, output.get());
                if (!std::equal(expected.begin(), expected.end(), output.get()) ||
                    !std::all_of(output.get() + expected.size(), output.get() + expected.size() + group_width,
                                 [](Index value) { return value == unwritten; })) {
                    throw std::logic_error("fixture output failed for " + std::string(method.name));
                }
                ++calls;
            }
        }
    }
    std::cout << "Verified " << calls << " fixture calls and the output boundary.\n";
}

void pin_thread(unsigned cpu) {
#ifdef _WIN32
    if (cpu >= std::numeric_limits<DWORD_PTR>::digits ||
        !SetThreadAffinityMask(GetCurrentThread(), DWORD_PTR{1} << cpu)) throw std::runtime_error("could not pin CPU");
#else
    if (cpu >= CPU_SETSIZE) throw std::invalid_argument("invalid CPU number");
    cpu_set_t mask;
    CPU_ZERO(&mask);
    CPU_SET(cpu, &mask);
    if (sched_setaffinity(0, sizeof(mask), &mask) != 0) throw std::runtime_error("could not pin CPU");
#endif
}

void measure_audit(std::size_t windows, std::string_view shape, std::uint64_t seed, const char* path) {
    if (windows == 0 || windows > std::numeric_limits<Index>::max() - width) throw std::invalid_argument("invalid window count");
    std::vector<Key> keys(windows + width - 1);
    if (path != nullptr) {
        std::ifstream file(path, std::ios::binary);
        if (!file.read(reinterpret_cast<char*>(keys.data()), keys.size() * sizeof(Key)) ||
            file.peek() != std::char_traits<char>::eof()) throw std::runtime_error("invalid key file size");
    } else {
        if (shape != "uniform" && shape != "keys16") throw std::invalid_argument("unknown shape");
        auto state = seed;
        for (auto& key : keys) {
            key = static_cast<Key>(splitmix(state));
            if (shape == "keys16") key &= 15;
        }
    }
    const auto expected = stable_oracle<width>(keys, windows);
    auto output = aligned_output(expected.size());
    auto order = audit_methods;
    std::mt19937_64 random(seed ^ windows);
    std::cout << "windows,shape,seed,round,order,method,total_ns,verified\n";
    for (unsigned round = 0; round < warmups + repetitions; ++round) {
        std::shuffle(order.begin(), order.end(), random);
        for (std::size_t position = 0; position < order.size(); ++position) {
            const auto method = order[position];
            std::fill_n(output.get(), expected.size(), unwritten);
            flush_lines(keys.data(), keys.size() * sizeof(Key));
            flush_lines(output.get(), expected.size() * sizeof(Index));
            _mm_mfence();
            const auto start = Clock::now();
            method.run(keys.data(), windows, output.get());
            const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start).count();
            if (!std::equal(expected.begin(), expected.end(), output.get())) {
                throw std::runtime_error("incorrect output for " + std::string(method.name));
            }
            std::cout << windows << ',' << shape << ',' << seed << ',' << round << ',' << position << ',' << method.name
                      << ',' << elapsed << ",true\n";
        }
    }
}

}  // namespace

int main(int argc, char** argv) {
    try {
        if (argc == 2 && std::string_view(argv[1]) == "--verify") {
            verify_audit();
            return 0;
        }
        if (argc != 5 && argc != 6) throw std::invalid_argument("usage: bench windows shape seed cpu [input]");
        pin_thread(std::stoul(argv[4]));
        measure_audit(std::stoull(argv[1]), argv[2], std::stoull(argv[3]), argc == 6 ? argv[5] : nullptr);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
