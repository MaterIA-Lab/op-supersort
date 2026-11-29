#ifndef SUPERSORT_ROLLING_SLOT_ARGSORT_HPP
#define SUPERSORT_ROLLING_SLOT_ARGSORT_HPP

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <immintrin.h>
#include <limits>
#include <span>
#include <stdexcept>

namespace supersort {

inline constexpr std::size_t rolling_window_width = 32;

inline std::size_t rolling_argsort32_output_size(std::size_t key_count) {
    if (key_count < rolling_window_width) return 0;
    const auto windows = key_count - rolling_window_width + 1;
    if (key_count - 1 > std::numeric_limits<std::uint32_t>::max() ||
        windows > std::numeric_limits<std::size_t>::max() / rolling_window_width) {
        throw std::length_error("rolling argsort input is too large");
    }
    return windows * rolling_window_width;
}

namespace detail {

inline void first_order(const std::uint32_t* keys, __m256i& order) {
    std::array<std::uint64_t, rolling_window_width> tags;
    for (std::size_t i = 0; i < tags.size(); ++i) tags[i] = (std::uint64_t{keys[i]} << 32) | i;
    std::sort(tags.begin(), tags.end());
    alignas(32) std::array<std::uint8_t, rolling_window_width> slots;
    for (std::size_t i = 0; i < slots.size(); ++i) slots[i] = static_cast<std::uint8_t>(tags[i]);
    order = _mm256_load_si256(reinterpret_cast<const __m256i*>(slots.data()));
}

inline unsigned arriving_rank(const std::uint32_t* keys) {
    const auto sign = _mm256_set1_epi32(std::numeric_limits<std::int32_t>::min());
    const auto newest = _mm256_set1_epi32(std::bit_cast<std::int32_t>(keys[rolling_window_width - 1] ^ 0x80000000u));
    std::uint32_t greater = 0;
    for (unsigned i = 0; i < rolling_window_width; i += 8) {
        const auto values = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(keys + i));
        const auto mask = _mm256_cmpgt_epi32(_mm256_xor_si256(values, sign), newest);
        greater |= static_cast<std::uint32_t>(_mm256_movemask_ps(_mm256_castsi256_ps(mask))) << i;
    }
    // The new sample follows the other samples with the same key.
    return static_cast<unsigned>(rolling_window_width - 1) - std::popcount(greater);
}

inline void move_slot(__m256i& order, unsigned slot, unsigned insert) {
    const auto slot_id = _mm256_set1_epi8(static_cast<char>(slot));
    const auto matches = _mm256_movemask_epi8(_mm256_cmpeq_epi8(order, slot_id));
    const auto expired = static_cast<unsigned>(std::countr_zero(static_cast<std::uint32_t>(matches)));
    const auto low = _mm256_set1_epi8(static_cast<char>(static_cast<int>(std::min(expired, insert)) - 1));
    const auto high = _mm256_set1_epi8(static_cast<char>(std::max(expired, insert) + 1));
    const auto ranks = _mm256_setr_epi8(0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15,
                                       16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31);
    const auto halves = _mm256_permute2x128_si256(order, order, 0x21);
    const auto left = _mm256_alignr_epi8(halves, order, 1);
    const auto right = _mm256_alignr_epi8(order, halves, 15);
    const auto direction = _mm256_set1_epi8(static_cast<char>(-(expired > insert)));
    const auto shifted = _mm256_blendv_epi8(left, right, direction);
    const auto interval = _mm256_and_si256(_mm256_cmpgt_epi8(ranks, low), _mm256_cmpgt_epi8(high, ranks));
    const auto kept = _mm256_blendv_epi8(order, shifted, interval);
    order = _mm256_blendv_epi8(kept, slot_id, _mm256_cmpeq_epi8(ranks, _mm256_set1_epi8(static_cast<char>(insert))));
}

template <bool Stream>
inline void write_eight(std::uint32_t* output, __m128i offsets, const __m256i& base) {
    const auto indices = _mm256_add_epi32(base, _mm256_cvtepu8_epi32(offsets));
    if constexpr (Stream) _mm256_stream_si256(reinterpret_cast<__m256i*>(output), indices);
    else _mm256_storeu_si256(reinterpret_cast<__m256i*>(output), indices);
}

template <bool Stream>
inline void emit_row(const __m256i& order, std::uint32_t start, std::uint32_t* output) {
    const auto phase = _mm256_set1_epi8(static_cast<char>(start & (rolling_window_width - 1)));
    const auto mask = _mm256_set1_epi8(static_cast<char>(rolling_window_width - 1));
    const auto offsets = _mm256_and_si256(_mm256_sub_epi8(order, phase), mask);
    const auto low = _mm256_castsi256_si128(offsets);
    const auto high = _mm256_extracti128_si256(offsets, 1);
    const auto base = _mm256_set1_epi32(std::bit_cast<std::int32_t>(start));
    write_eight<Stream>(output, low, base);
    write_eight<Stream>(output + 8, _mm_srli_si128(low, 8), base);
    write_eight<Stream>(output + 16, high, base);
    write_eight<Stream>(output + 24, _mm_srli_si128(high, 8), base);
}

template <bool Stream>
inline void argsort32(const std::uint32_t* keys, std::size_t windows, std::uint32_t* output) {
    alignas(32) __m256i state;
    first_order(keys, state);
    emit_row<Stream>(state, 0, output);
    for (std::size_t start = 1; start < windows; ++start) {
        // The entering and expiring absolute indices differ by the window width.
        const auto slot = static_cast<unsigned>((start - 1) & (rolling_window_width - 1));
        move_slot(state, slot, arriving_rank(keys + start));
        emit_row<Stream>(state, static_cast<std::uint32_t>(start), output + start * rolling_window_width);
    }
    if constexpr (Stream) _mm_sfence();
}

}  // namespace detail

// Emit a stable row of absolute indices for each stride-one window of 32 keys.
inline void rolling_argsort32(std::span<const std::uint32_t> keys, std::span<std::uint32_t> output) {
    const auto size = rolling_argsort32_output_size(keys.size());
    if (output.size() != size) throw std::invalid_argument("wrong rolling argsort output size");
    if (size == 0) return;
    const std::less<const std::uint32_t*> before;
    if (before(keys.data(), output.data() + output.size()) && before(output.data(), keys.data() + keys.size())) {
        throw std::invalid_argument("rolling argsort buffers overlap");
    }

    const auto windows = size / rolling_window_width;
    const bool aligned = reinterpret_cast<std::uintptr_t>(output.data()) % 32 == 0;
    if (aligned) detail::argsort32<true>(keys.data(), windows, output.data());
    else detail::argsort32<false>(keys.data(), windows, output.data());
}

}  // namespace supersort

#endif
