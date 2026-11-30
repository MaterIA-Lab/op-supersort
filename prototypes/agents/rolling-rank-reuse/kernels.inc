// Included inside the archived index-audit harness.

struct RankPair {
    std::uint8_t departing;
    std::uint8_t arriving;
};

static_assert(width == 32 && sizeof(RankPair) == 2);

__m256i pack_compare_bytes(const __m256i (&masks)[4]) {
    return _mm256_packs_epi16(_mm256_packs_epi32(masks[0], masks[1]),
                              _mm256_packs_epi32(masks[2], masks[3]));
}

unsigned insertion_rank(__m256i packed) {
    return width - 1 - std::popcount(static_cast<std::uint32_t>(_mm256_movemask_epi8(packed)));
}

struct CompareBytes {
    __m256i above_arriving;
    __m256i below_departing;
};

template <bool Both>
CompareBytes compare_boundaries(const Key* keys) {
    const auto sign = _mm256_set1_epi32(std::numeric_limits<std::int32_t>::min());
    const auto newest = _mm256_set1_epi32(std::bit_cast<int>(keys[width - 1] ^ 0x80000000u));
    __m256i oldest;
    if constexpr (Both) oldest = _mm256_set1_epi32(std::bit_cast<int>(keys[-1] ^ 0x80000000u));
    __m256i above[4];
    __m256i below[4];
    for (unsigned block = 0; block < 4; ++block) {
        const auto values = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(keys + block * group_width));
        const auto signed_keys = _mm256_xor_si256(values, sign);
        above[block] = _mm256_cmpgt_epi32(signed_keys, newest);
        if constexpr (Both) below[block] = _mm256_cmpgt_epi32(oldest, signed_keys);
    }
    CompareBytes result{pack_compare_bytes(above), _mm256_setzero_si256()};
    if constexpr (Both) result.below_departing = pack_compare_bytes(below);
    return result;
}

__m256i initial_counts(__m256i sorted_offsets) {
    alignas(32) std::uint8_t offsets[width];
    alignas(32) std::uint8_t counts[width];
    _mm256_store_si256(reinterpret_cast<__m256i*>(offsets), sorted_offsets);
    std::uint32_t seen = 0;
    for (const auto offset : offsets) {
        // A newer offset already seen in stable order has a strictly smaller key.
        counts[offset] = static_cast<std::uint8_t>(std::popcount(seen >> offset));
        seen |= std::uint32_t{1} << offset;
    }
    return _mm256_load_si256(reinterpret_cast<const __m256i*>(counts));
}

__m256i in_arrival_order(__m256i packed) {
    // Packing groups of four permutes them into 0, 2, 4, 6, 1, 3, 5, 7.
    return _mm256_permutevar8x32_epi32(packed, _mm256_setr_epi32(0, 4, 1, 5, 2, 6, 3, 7));
}

unsigned first_count(__m128i counts) {
    return static_cast<unsigned>(_mm_cvtsi128_si32(counts)) & 0xffu;
}

struct VectorCounts {
    __m256i counts;

    unsigned oldest() const { return first_count(_mm256_castsi256_si128(counts)); }

    void advance(__m256i increments) {
        const auto high_then_zero = _mm256_permute2x128_si256(counts, counts, 0x81);
        const auto survivors = _mm256_alignr_epi8(high_then_zero, counts, 1);
        counts = _mm256_sub_epi8(survivors, increments);
    }
};

struct SplitCounts {
    __m128i low;
    __m128i high;

    explicit SplitCounts(__m256i counts)
        : low(_mm256_castsi256_si128(counts)), high(_mm256_extracti128_si256(counts, 1)) {}

    unsigned oldest() const { return first_count(low); }

    void advance(__m256i increments) {
        low = _mm_sub_epi8(_mm_alignr_epi8(high, low, 1), _mm256_castsi256_si128(increments));
        high = _mm_sub_epi8(_mm_srli_si128(high, 1), _mm256_extracti128_si256(increments, 1));
    }
};

template <typename Counts, bool Stream>
void reuse_arrival(const Key* keys, std::size_t windows, Index* output, const RankPair*) {
    if (windows == 0) return;
    __m256i order;
    supersort::detail::first_order(keys, order);
    Counts later{initial_counts(order)};
    emit_ages<Stream>(order, 0, output);
    for (std::size_t start = 1; start < windows; ++start) {
        const auto bytes = compare_boundaries<false>(keys + start).above_arriving;
        const auto departing = later.oldest();
        const auto arriving = insertion_rank(bytes);
        // True comparisons are -1, so byte subtraction increments the survivors.
        later.advance(in_arrival_order(bytes));
        move_ages<false>(order, departing, arriving);
        emit_ages<Stream>(order, static_cast<Index>(start), output + start * width);
    }
    if constexpr (Stream) _mm_sfence();
}

template <bool Both, bool Stream>
void packed_ages(const Key* keys, std::size_t windows, Index* output, const RankPair*) {
    if (windows == 0) return;
    __m256i order;
    supersort::detail::first_order(keys, order);
    emit_ages<Stream>(order, 0, output);
    for (std::size_t start = 1; start < windows; ++start) {
        const auto comparisons = compare_boundaries<Both>(keys + start);
        const auto arriving = insertion_rank(comparisons.above_arriving);
        if constexpr (Both) {
            // The last bit refers to the incoming key, which was outside the old window.
            const auto mask = static_cast<std::uint32_t>(_mm256_movemask_epi8(comparisons.below_departing));
            move_ages<false>(order, std::popcount(mask & 0x7fffffffu), arriving);
        } else {
            update_ages<false>(order, arriving);
        }
        emit_ages<Stream>(order, static_cast<Index>(start), output + start * width);
    }
    if constexpr (Stream) _mm_sfence();
}

template <bool Stream>
void replay_ranks(const Key* keys, std::size_t windows, Index* output, const RankPair* ranks) {
    if (windows == 0) return;
    __m256i order;
    supersort::detail::first_order(keys, order);
    emit_ages<Stream>(order, 0, output);
    for (std::size_t start = 1; start < windows; ++start) {
        move_ages<false>(order, ranks[start].departing, ranks[start].arriving);
        emit_ages<Stream>(order, static_cast<Index>(start), output + start * width);
    }
    if constexpr (Stream) _mm_sfence();
}

std::vector<RankPair> prepare_ranks(std::span<const Index> oracle) {
    std::vector<RankPair> ranks(oracle.size() / width);
    for (std::size_t start = 1; start < ranks.size(); ++start) {
        const auto next = oracle.begin() + start * width;
        const auto previous = next - width;
        const auto departing = std::find(previous, next, static_cast<Index>(start - 1)) - previous;
        const auto arriving = std::find(next, next + width, static_cast<Index>(start + width - 1)) - next;
        if (departing == static_cast<std::ptrdiff_t>(width) || arriving == static_cast<std::ptrdiff_t>(width)) {
            throw std::logic_error("oracle missed a transition endpoint");
        }
        ranks[start] = {static_cast<std::uint8_t>(departing), static_cast<std::uint8_t>(arriving)};
    }
    return ranks;
}

struct Trial {
    std::string_view name;
    void (*run)(const Key*, std::size_t, Index*, const RankPair*);
};

template <std::size_t Position>
void archived_trial(const Key* keys, std::size_t windows, Index* output, const RankPair*) {
    audit_methods[Position].run(keys, windows, output);
}

template <std::size_t... Positions>
constexpr auto extended_trials(std::index_sequence<Positions...>) {
    return std::array{
        Trial{audit_methods[Positions].name, archived_trial<Positions>}...,
        Trial{"age_packed_cached", packed_ages<false, false>},
        Trial{"age_packed_stream", packed_ages<false, true>},
        Trial{"age_paired_cached", packed_ages<true, false>},
        Trial{"age_paired_stream", packed_ages<true, true>},
        Trial{"reuse_vector_cached", reuse_arrival<VectorCounts, false>},
        Trial{"reuse_vector_stream", reuse_arrival<VectorCounts, true>},
        Trial{"reuse_split_cached", reuse_arrival<SplitCounts, false>},
        Trial{"reuse_split_stream", reuse_arrival<SplitCounts, true>},
        Trial{"replay_cached", replay_ranks<false>},
        Trial{"replay_stream", replay_ranks<true>},
    };
}

constexpr auto trial_methods = extended_trials(std::make_index_sequence<audit_methods.size()>{});
