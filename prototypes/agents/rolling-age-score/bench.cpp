// Copy of prototypes/agents/rolling-output-consumer/bench.cpp with compact age-tag methods added (see marker below).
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

using Index = std::uint32_t;
using Key = std::uint32_t;
using Score = std::uint32_t;
using Tag = std::uint64_t;
using Clock = std::chrono::steady_clock;
constexpr std::size_t width = supersort::rolling_window_width;
constexpr std::size_t group_width = 8;
constexpr unsigned warmups = 2;
constexpr unsigned repetitions = 7;
constexpr auto unwritten = std::numeric_limits<Index>::max();
constexpr Score rank_twice_squares = (width - 1) * width * (2 * width - 1) / 3;
constexpr Score rank_sum = (width - 1) * width / 2;

struct Positions {
    std::size_t expired;
    std::size_t incoming;
};

struct Method {
    std::string_view name;
    void (*run)(const Key*, std::size_t, Index*);
};

void sort_tags(const Key* keys, std::size_t start, std::size_t count, Tag* tags) {
    for (std::size_t i = 0; i < count; ++i) tags[i] = (Tag{keys[start + i]} << 32) | (start + i);
    std::sort(tags, tags + count);
}

template <std::size_t Width>
void stream_row(const Index* source, Index* output) {
    for (std::size_t i = 0; i < Width; i += group_width) {
        const auto chunk = _mm256_load_si256(reinterpret_cast<const __m256i*>(source + i));
        _mm256_stream_si256(reinterpret_cast<__m256i*>(output + i), chunk);
    }
}

void replace_in_order(Index* row, std::size_t expired, std::size_t incoming, Index value) {
    if (expired < incoming) {
        std::memmove(row + expired, row + expired + 1, (incoming - expired) * sizeof(value));
    } else if (incoming < expired) {
        std::memmove(row + incoming + 1, row + incoming, (expired - incoming) * sizeof(value));
    }
    row[incoming] = value;
}

#include "index-reference.inc"

Score sum_lanes(const __m256i& vector) {
    auto partial = _mm_add_epi32(_mm256_castsi256_si128(vector), _mm256_extracti128_si256(vector, 1));
    partial = _mm_add_epi32(partial, _mm_shuffle_epi32(partial, _MM_SHUFFLE(1, 0, 3, 2)));
    return static_cast<Score>(_mm_cvtsi128_si32(_mm_add_epi32(partial, _mm_shuffle_epi32(partial, _MM_SHUFFLE(2, 3, 0, 1)))));
}

Score score_from_absolute_dot(const __m256i& dot, Index start) {
    const Score relative_dot = sum_lanes(dot) - rank_sum * start;
    return rank_twice_squares - 2 * relative_dot;
}

Score score_row(const Index* row, Index start) {
    auto dot = _mm256_setzero_si256();
    const auto lanes = _mm256_setr_epi32(0, 1, 2, 3, 4, 5, 6, 7);
    for (std::size_t offset = 0; offset < width; offset += group_width) {
        const auto ranks = _mm256_add_epi32(lanes, _mm256_set1_epi32(static_cast<int>(offset)));
        const auto indices = _mm256_load_si256(reinterpret_cast<const __m256i*>(row + offset));
        dot = _mm256_add_epi32(dot, _mm256_mullo_epi32(indices, ranks));
    }
    return score_from_absolute_dot(dot, start);
}

template <bool Slots, bool Stream, bool Scan>
void separate(const Key* keys, std::size_t windows, Index* output, Score* scores) {
    if constexpr (Slots) supersort::detail::argsort32<Stream>(keys, windows, output);
    else rolling_indices<width, true, Stream>(keys, windows, output);
    if constexpr (Scan) {
        for (std::size_t start = 0; start < windows; ++start) {
            scores[start] = score_row(output + start * width, static_cast<Index>(start));
        }
    }
}

template <bool Stream>
void emit_slots_and_score(const __m256i& order, Index start, Index* output, Score& score) {
    const auto ranks = _mm256_setr_epi8(0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15,
                                        16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31);
    const auto phase = _mm256_set1_epi8(static_cast<char>(start & (width - 1)));
    const auto mask = _mm256_set1_epi8(static_cast<char>(width - 1));
    const auto offsets = _mm256_and_si256(_mm256_sub_epi8(order, phase), mask);
    const auto pairs = _mm256_maddubs_epi16(offsets, ranks);
    const auto dot = _mm256_madd_epi16(pairs, _mm256_set1_epi16(1));
    score = rank_twice_squares - 2 * sum_lanes(dot);

    const auto low = _mm256_castsi256_si128(offsets);
    const auto high = _mm256_extracti128_si256(offsets, 1);
    const auto base = _mm256_set1_epi32(std::bit_cast<int>(start));
    supersort::detail::write_eight<Stream>(output, low, base);
    supersort::detail::write_eight<Stream>(output + 8, _mm_srli_si128(low, 8), base);
    supersort::detail::write_eight<Stream>(output + 16, high, base);
    supersort::detail::write_eight<Stream>(output + 24, _mm_srli_si128(high, 8), base);
}

template <bool Stream>
void fused_slots(const Key* keys, std::size_t windows, Index* output, Score* scores) {
    alignas(32) __m256i state;
    supersort::detail::first_order(keys, state);
    emit_slots_and_score<Stream>(state, 0, output, scores[0]);
    for (std::size_t window = 1; window < windows; ++window) {
        const auto slot = static_cast<unsigned>((window - 1) & (width - 1));
        supersort::detail::move_slot(state, slot, supersort::detail::arriving_rank(keys + window));
        emit_slots_and_score<Stream>(state, static_cast<Index>(window), output + window * width, scores[window]);
    }
    if constexpr (Stream) _mm_sfence();
}

template <bool Stream>
void blend_and_score(const Index* order, Index* next, Index* output, Positions positions, Index incoming,
                     Index window, Score& score) {
    const auto [expired, insert] = positions;
    const auto low = _mm256_set1_epi32(static_cast<int>(std::min(expired, insert)) - 1);
    const auto high = _mm256_set1_epi32(static_cast<int>(std::max(expired, insert)) + 1);
    const auto insertion = _mm256_set1_epi32(static_cast<int>(insert));
    const auto newest = _mm256_set1_epi32(std::bit_cast<int>(incoming));
    const auto lane = _mm256_setr_epi32(0, 1, 2, 3, 4, 5, 6, 7);
    const int direction = expired < insert ? 1 : -1;
    auto dot = _mm256_setzero_si256();
    for (std::size_t offset = 0; offset < width; offset += group_width) {
        const auto ranks = _mm256_add_epi32(lane, _mm256_set1_epi32(static_cast<int>(offset)));
        const auto between = _mm256_and_si256(_mm256_cmpgt_epi32(ranks, low), _mm256_cmpgt_epi32(high, ranks));
        const auto unchanged = _mm256_load_si256(reinterpret_cast<const __m256i*>(order + offset));
        const auto shifted = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(order + offset + direction));
        const auto retained = _mm256_blendv_epi8(unchanged, shifted, between);
        const auto result = _mm256_blendv_epi8(retained, newest, _mm256_cmpeq_epi32(ranks, insertion));
        dot = _mm256_add_epi32(dot, _mm256_mullo_epi32(result, ranks));
        _mm256_store_si256(reinterpret_cast<__m256i*>(next + offset), result);
        if constexpr (Stream) _mm256_stream_si256(reinterpret_cast<__m256i*>(output + offset), result);
        else _mm256_store_si256(reinterpret_cast<__m256i*>(output + offset), result);
    }
    score = score_from_absolute_dot(dot, window);
}

template <bool Stream>
void fused_blend(const Key* keys, std::size_t windows, Index* output, Score* scores) {
    alignas(32) Tag tags[width];
    alignas(32) Index first[width + 2 * group_width]{};
    alignas(32) Index second[width + 2 * group_width]{};
    Index* order = first + group_width;
    Index* next = second + group_width;
    sort_tags(keys, 0, width, tags);
    for (std::size_t rank = 0; rank < width; ++rank) order[rank] = static_cast<Index>(tags[rank]);
    write_indices<width, Stream>(order, output);
    scores[0] = score_row(order, 0);
    for (std::size_t window = 1; window < windows; ++window) {
        const auto incoming = static_cast<Index>(window + width - 1);
        const auto positions = index_positions<width>(order, keys + window, static_cast<Index>(window - 1));
        blend_and_score<Stream>(order, next, output + window * width, positions, incoming,
                                static_cast<Index>(window), scores[window]);
        std::swap(order, next);
    }
    if constexpr (Stream) _mm_sfence();
}


// ---- Added 2026-12-27 (agent:claude-opus-5-5): compact age tags, copied verbatim from rolling-slot-audit/bench.cpp,
// ---- with a fused score computed in the emit step exactly as emit_slots_and_score does.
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
    order = _mm256_blendv_epi8(aged, _mm256_set1_epi8(static_cast<char>(width - 1)), inserted);
}

template <bool Stream, bool Score_>
void emit_ages(const __m256i& offsets, Index start, Index* row, Score* score) {
    if constexpr (Score_) {
        const auto ranks = _mm256_setr_epi8(0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15,
                                            16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31);
        const auto pairs = _mm256_maddubs_epi16(offsets, ranks);
        const auto dot = _mm256_madd_epi16(pairs, _mm256_set1_epi16(1));
        *score = rank_twice_squares - 2 * sum_lanes(dot);
    }
    const auto low = _mm256_castsi256_si128(offsets);
    const auto high = _mm256_extracti128_si256(offsets, 1);
    const auto base = _mm256_set1_epi32(std::bit_cast<int>(start));
    supersort::detail::write_eight<Stream>(row, low, base);
    supersort::detail::write_eight<Stream>(row + 8, _mm_srli_si128(low, 8), base);
    supersort::detail::write_eight<Stream>(row + 16, high, base);
    supersort::detail::write_eight<Stream>(row + 24, _mm_srli_si128(high, 8), base);
}

// Task 0 = sort only, 1 = sort then scan, 2 = fused.
template <bool Before, bool Stream, int Task>
void age_task(const Key* keys, std::size_t windows, Index* output, Score* scores) {
    if (windows == 0) return;
    alignas(32) __m256i order;
    supersort::detail::first_order(keys, order);
    emit_ages<Stream, Task == 2>(order, 0, output, scores);
    for (std::size_t window = 1; window < windows; ++window) {
        update_ages<Before>(order, supersort::detail::arriving_rank(keys + window));
        emit_ages<Stream, Task == 2>(order, static_cast<Index>(window), output + window * width, scores + window);
    }
    if constexpr (Stream) _mm_sfence();
    if constexpr (Task == 1) {
        for (std::size_t start = 0; start < windows; ++start) scores[start] = score_row(output + start * width, static_cast<Index>(start));
    }
}

struct Entry {
    std::string_view name;
    void (*run)(const Key*, std::size_t, Index*, Score*);
    bool scores;
};

constexpr std::array methods = {
    Entry{"sort_slots_cached", separate<true, false, false>, false},
    Entry{"sort_slots_stream", separate<true, true, false>, false},
    Entry{"sort_blend_cached", separate<false, false, false>, false},
    Entry{"sort_blend_stream", separate<false, true, false>, false},
    Entry{"scan_slots_cached", separate<true, false, true>, true},
    Entry{"scan_slots_stream", separate<true, true, true>, true},
    Entry{"scan_blend_cached", separate<false, false, true>, true},
    Entry{"scan_blend_stream", separate<false, true, true>, true},
    Entry{"fused_slots_cached", fused_slots<false>, true},
    Entry{"fused_slots_stream", fused_slots<true>, true},
    Entry{"fused_blend_cached", fused_blend<false>, true},
    Entry{"fused_blend_stream", fused_blend<true>, true},
    Entry{"sort_agebefore_cached", age_task<true, false, 0>, false},
    Entry{"sort_agebefore_stream", age_task<true, true, 0>, false},
    Entry{"sort_ageafter_cached", age_task<false, false, 0>, false},
    Entry{"sort_ageafter_stream", age_task<false, true, 0>, false},
    Entry{"scan_agebefore_cached", age_task<true, false, 1>, true},
    Entry{"scan_agebefore_stream", age_task<true, true, 1>, true},
    Entry{"scan_ageafter_cached", age_task<false, false, 1>, true},
    Entry{"scan_ageafter_stream", age_task<false, true, 1>, true},
    Entry{"fused_agebefore_cached", age_task<true, false, 2>, true},
    Entry{"fused_agebefore_stream", age_task<true, true, 2>, true},
    Entry{"fused_ageafter_cached", age_task<false, false, 2>, true},
    Entry{"fused_ageafter_stream", age_task<false, true, 2>, true},
};

std::uint64_t splitmix(std::uint64_t& state) {
    auto value = (state += 0x9e3779b97f4a7c15ull);
    value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9ull;
    value = (value ^ (value >> 27)) * 0x94d049bb133111ebull;
    return value ^ (value >> 31);
}

struct Expected {
    std::vector<Index> indices;
    std::vector<Score> scores;
};

Expected stable_oracle(const std::vector<Key>& keys, std::size_t windows) {
    Expected result{std::vector<Index>(windows * width), std::vector<Score>(windows)};
    for (std::size_t start = 0; start < windows; ++start) {
        auto* row = result.indices.data() + start * width;
        std::iota(row, row + width, static_cast<Index>(start));
        std::stable_sort(row, row + width, [&keys](Index a, Index b) { return keys[a] < keys[b]; });
        for (std::size_t rank = 0; rank < width; ++rank) {
            const int difference = static_cast<int>(rank) - static_cast<int>(row[rank] - start);
            result.scores[start] += static_cast<Score>(difference * difference);
        }
    }
    return result;
}

auto aligned_buffer(std::size_t count) {
    auto* buffer = static_cast<Index*>(::operator new[](count * sizeof(Index), std::align_val_t{64}));
    auto release = [](Index* ptr) { ::operator delete[](ptr, std::align_val_t{64}); };
    return std::unique_ptr<Index[], decltype(release)>(buffer, release);
}

void verify(Entry method, const Expected& oracle, const Index* output, const Score* scores) {
    if (!std::equal(oracle.indices.begin(), oracle.indices.end(), output) ||
        (method.scores && !std::equal(oracle.scores.begin(), oracle.scores.end(), scores))) {
        throw std::runtime_error("verification failed for " + std::string(method.name));
    }
}

void fixtures() {
    unsigned calls = 0;
    constexpr Key edges[] = {0, 0xffffffffu, 0x80000000u, 0x7fffffffu, 0x80000001u, 0};
    for (const auto windows : {1u, 2u, 31u, 32u, 33u, 65u, 257u}) {
        for (const std::string_view shape : {"equal", "ascending", "descending", "edges", "uniform"}) {
            std::vector<Key> keys(windows + width - 1);
            std::uint64_t seed = windows;
            for (std::size_t i = 0; i < keys.size(); ++i) {
                if (shape == "equal") keys[i] = unwritten;
                else if (shape == "ascending") keys[i] = static_cast<Key>(i);
                else if (shape == "descending") keys[i] = static_cast<Key>(keys.size() - i);
                else if (shape == "edges") keys[i] = edges[i % std::size(edges)];
                else keys[i] = static_cast<Key>(splitmix(seed));
            }
            const auto oracle = stable_oracle(keys, windows);
            auto output = aligned_buffer(oracle.indices.size() + 1);
            auto scores = aligned_buffer(windows + 1);
            for (const auto method : methods) {
                std::fill_n(output.get(), oracle.indices.size() + 1, unwritten);
                std::fill_n(scores.get(), windows + 1, unwritten);
                method.run(keys.data(), windows, output.get(), scores.get());
                verify(method, oracle, output.get(), scores.get());
                if (output[oracle.indices.size()] != unwritten || scores[windows] != unwritten) {
                    throw std::logic_error("output boundary changed");
                }
                ++calls;
            }
        }
    }
    std::cout << "Verified " << calls << " fixture calls, indices, scores and output boundaries.\n";
}

void flush_lines(const void* data, std::size_t bytes) {
    const auto* start = static_cast<const unsigned char*>(data);
    for (std::size_t offset = 0; offset < bytes; offset += 64) _mm_clflushopt(const_cast<unsigned char*>(start + offset));
    if (bytes != 0) _mm_clflushopt(const_cast<unsigned char*>(start + bytes - 1));
}

void pin(unsigned cpu) {
#ifdef _WIN32
    if (cpu >= std::numeric_limits<DWORD_PTR>::digits ||
        !SetThreadAffinityMask(GetCurrentThread(), DWORD_PTR{1} << cpu)) throw std::runtime_error("could not pin CPU");
#else
    if (cpu >= CPU_SETSIZE) throw std::invalid_argument("CPU number outside affinity mask");
    cpu_set_t mask;
    CPU_ZERO(&mask);
    CPU_SET(cpu, &mask);
    if (sched_setaffinity(0, sizeof(mask), &mask) != 0) throw std::runtime_error("could not pin CPU");
#endif
}

void measure(std::size_t windows, std::uint64_t seed, const char* path) {
    if (windows == 0 || windows > std::numeric_limits<Index>::max() - width) throw std::invalid_argument("invalid window count");
    std::vector<Key> keys(windows + width - 1);
    if (path != nullptr) {
        std::ifstream file(path, std::ios::binary);
        if (!file.read(reinterpret_cast<char*>(keys.data()), keys.size() * sizeof(Key)) || file.peek() != std::char_traits<char>::eof()) {
            throw std::runtime_error("incorrect flight key file size");
        }
    } else {
        auto state = seed;
        for (auto& key : keys) key = static_cast<Key>(splitmix(state));
    }

    const auto oracle = stable_oracle(keys, windows);
    auto output = aligned_buffer(oracle.indices.size());
    auto scores = aligned_buffer(windows);
    auto order = methods;
    std::mt19937_64 random(seed ^ windows);
    std::cout << "windows,shape,seed,round,order,method,total_ns,verified\n";
    for (unsigned round = 0; round < warmups + repetitions; ++round) {
        std::shuffle(order.begin(), order.end(), random);
        for (std::size_t pos = 0; pos < order.size(); ++pos) {
            const auto method = order[pos];
            std::fill_n(output.get(), oracle.indices.size(), unwritten);
            std::fill_n(scores.get(), windows, unwritten);
            flush_lines(keys.data(), keys.size() * sizeof(Key));
            flush_lines(output.get(), oracle.indices.size() * sizeof(Index));
            flush_lines(scores.get(), windows * sizeof(Score));
            _mm_mfence();
            const auto started = Clock::now();
            method.run(keys.data(), windows, output.get(), scores.get());
            const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - started).count();
            verify(method, oracle, output.get(), scores.get());
            std::cout << windows << ',' << (path ? "flight_duration" : "uniform") << ',' << seed << ',' << round << ','
                      << pos << ',' << method.name << ',' << elapsed << ",true\n";
        }
    }
}

}  // namespace

int main(int argc, char** argv) {
    try {
        if (argc == 2 && std::string_view(argv[1]) == "--verify") {
            fixtures();
            return 0;
        }
        if (argc != 4 && argc != 5) throw std::invalid_argument("usage: bench windows seed cpu [keys]");
        pin(std::stoul(argv[3]));
        measure(std::stoull(argv[1]), std::stoull(argv[2]), argc == 5 ? argv[4] : nullptr);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
