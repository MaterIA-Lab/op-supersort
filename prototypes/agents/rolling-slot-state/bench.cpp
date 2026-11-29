// Reuse the first benchmark's helpers without changing its archived source.
#define main rolling_rank_chunks_archive_main
#include "../rolling-rank-chunks/bench.cpp"
#undef main

#include <cassert>
#include <fstream>

namespace {

#include "index-reference.inc"

constexpr std::size_t slots_per_vector = 32;

template <std::size_t Width>
std::size_t arrival_rank(const Key* window) {
    const auto sign = _mm256_set1_epi32(std::numeric_limits<int>::min());
    const auto incoming = _mm256_set1_epi32(std::bit_cast<int>(window[Width - 1] ^ 0x80000000u));
    std::uint64_t greater = 0;
    for (std::size_t i = 0; i < Width; i += group_width) {
        const auto keys = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(window + i));
        const auto mask = _mm256_cmpgt_epi32(_mm256_xor_si256(keys, sign), incoming);
        greater |= std::uint64_t(_mm256_movemask_ps(_mm256_castsi256_ps(mask))) << i;
    }
    // The arriving key comes after every other equal key in this window.
    return Width - std::popcount(greater) - 1;
}

const __m256i lane_ranks = _mm256_setr_epi8(0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15,
                                           16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31);

template <std::size_t Width>
struct SlotOrder {
    static_assert(Width == 32 || Width == 64);
    static constexpr std::size_t vectors = Width / slots_per_vector;
    __m256i order[vectors];

    static SlotOrder initialize(const Key* keys) {
        alignas(32) Tag tags[Width];
        alignas(32) std::uint8_t slots[Width];
        sort_tags(keys, 0, Width, tags);
        for (std::size_t i = 0; i < Width; ++i) slots[i] = static_cast<std::uint8_t>(tags[i]);
        SlotOrder result;
        for (std::size_t i = 0; i < vectors; ++i) {
            result.order[i] = _mm256_load_si256(reinterpret_cast<const __m256i*>(slots + i * slots_per_vector));
        }
        return result;
    }

    void move(std::size_t slot, std::size_t incoming) {
        const auto slot_id = _mm256_set1_epi8(static_cast<char>(slot));
        std::uint64_t match = 0;
        for (std::size_t i = 0; i < vectors; ++i) {
            const auto equal = _mm256_cmpeq_epi8(order[i], slot_id);
            match |= std::uint64_t(static_cast<std::uint32_t>(_mm256_movemask_epi8(equal))) << (i * slots_per_vector);
        }
        assert(std::has_single_bit(match));
        const auto expired = static_cast<std::size_t>(std::countr_zero(match));
        const auto low = _mm256_set1_epi8(static_cast<char>(static_cast<int>(std::min(expired, incoming)) - 1));
        const auto high = _mm256_set1_epi8(static_cast<char>(std::max(expired, incoming) + 1));
        const auto insert = _mm256_set1_epi8(static_cast<char>(incoming));
        const auto shift_right = _mm256_set1_epi8(static_cast<char>(-(expired > incoming)));
        const SlotOrder before = *this;
        for (std::size_t i = 0; i < vectors; ++i) {
            const auto current = before.order[i];
            const auto next = before.order[(i + 1) % vectors];
            const auto previous = before.order[(i + vectors - 1) % vectors];
            const auto right_cross = _mm256_permute2x128_si256(previous, current, 0x21);
            const auto left_cross = _mm256_permute2x128_si256(current, next, 0x21);
            const auto left = _mm256_alignr_epi8(left_cross, current, 1);
            const auto right = _mm256_alignr_epi8(current, right_cross, 15);
            const auto shifted = _mm256_blendv_epi8(left, right, shift_right);
            const auto ranks = _mm256_add_epi8(lane_ranks, _mm256_set1_epi8(static_cast<char>(i * slots_per_vector)));
            const auto interval = _mm256_and_si256(_mm256_cmpgt_epi8(ranks, low), _mm256_cmpgt_epi8(high, ranks));
            const auto retained = _mm256_blendv_epi8(current, shifted, interval);
            order[i] = _mm256_blendv_epi8(retained, slot_id, _mm256_cmpeq_epi8(ranks, insert));
        }
    }
};

template <bool Stream>
void write_eight(Index* output, __m128i slots, __m256i start) {
    const auto indices = _mm256_add_epi32(start, _mm256_cvtepu8_epi32(slots));
    if constexpr (Stream) _mm256_stream_si256(reinterpret_cast<__m256i*>(output), indices);
    else _mm256_store_si256(reinterpret_cast<__m256i*>(output), indices);
}

template <std::size_t Width, bool Stream>
void emit(const SlotOrder<Width>& state, std::size_t start, Index* row) {
    const auto phase = _mm256_set1_epi8(static_cast<char>(start & (Width - 1)));
    const auto mask = _mm256_set1_epi8(static_cast<char>(Width - 1));
    const auto base = _mm256_set1_epi32(std::bit_cast<int>(static_cast<Index>(start)));
    for (std::size_t i = 0; i < state.vectors; ++i) {
        const auto offsets = _mm256_and_si256(_mm256_sub_epi8(state.order[i], phase), mask);
        const auto low = _mm256_castsi256_si128(offsets);
        const auto high = _mm256_extracti128_si256(offsets, 1);
        auto* output = row + i * slots_per_vector;
        write_eight<Stream>(output, low, base);
        write_eight<Stream>(output + 8, _mm_srli_si128(low, 8), base);
        write_eight<Stream>(output + 16, high, base);
        write_eight<Stream>(output + 24, _mm_srli_si128(high, 8), base);
    }
}

template <std::size_t Width, bool Stream, bool Replay>
void process_slots(const Key* keys, std::size_t windows, Index* output, const std::uint8_t* ranks) {
    if (windows == 0) return;
    auto state = SlotOrder<Width>::initialize(keys);
    emit<Width, Stream>(state, 0, output);
    for (std::size_t window = 1; window < windows; ++window) {
        const auto incoming = Replay ? ranks[window] : arrival_rank<Width>(keys + window);
        state.move((window - 1) & (Width - 1), incoming);
        emit<Width, Stream>(state, window, output + window * Width);
    }
    if constexpr (Stream) _mm_sfence();
}

template <std::size_t Width, bool Stream>
void sort_slots(const Key* keys, std::size_t windows, Index* output) {
    process_slots<Width, Stream, false>(keys, windows, output, nullptr);
}

struct Entry {
    std::string_view name;
    decltype(Method::run) run;
    void (*replay)(const Key*, std::size_t, Index*, const std::uint8_t*);
};

constexpr Entry reference(Method method) {
    return {method.name, method.run, nullptr};
}

template <std::size_t Width>
constexpr std::array slot_methods = {
    reference(methods<Width>[0]), reference(methods<Width>[3]), reference(methods<Width>[6]),
    reference(index_references<Width>[0]), reference(index_references<Width>[1]),
    reference(index_references<Width>[2]), reference(index_references<Width>[3]),
    Entry{"slots_cached", sort_slots<Width, false>, nullptr},
    Entry{"slots_stream", sort_slots<Width, true>, nullptr},
    Entry{"replay_cached", nullptr, process_slots<Width, false, true>},
    Entry{"replay_stream", nullptr, process_slots<Width, true, true>},
};

template <std::size_t Width>
std::vector<std::uint8_t> prepared_ranks(const std::vector<Index>& expected, std::size_t windows) {
    std::vector<std::uint8_t> result(windows);
    for (std::size_t window = 1; window < windows; ++window) {
        const auto first = expected.begin() + window * Width;
        const auto found = std::find(first, first + Width, static_cast<Index>(window + Width - 1));
        if (found == first + Width) throw std::logic_error("arrival missing from oracle");
        result[window] = static_cast<std::uint8_t>(found - first);
    }
    return result;
}

void invoke(Entry method, const std::vector<Key>& keys, std::size_t windows, Index* output,
            const std::vector<std::uint8_t>& ranks) {
    if (method.run != nullptr) method.run(keys.data(), windows, output);
    else method.replay(keys.data(), windows, output, ranks.data());
}

template <std::size_t Width>
unsigned verify_slot_fixtures() {
    unsigned calls = 0;
    constexpr Key edges[] = {0, 0xffffffffu, 0x80000000u, 0x7fffffffu, 0x80000001u, 0};
    for (const auto windows : {0u, 1u, 2u, 31u, 32u, 33u, 63u, 64u, 65u, 127u, 129u, 193u}) {
        for (const std::string_view kind : {"equal", "ascending", "descending", "edge", "shuffled"}) {
            std::vector<Key> keys(windows + Width - 1);
            std::uint64_t seed = windows;
            for (std::size_t i = 0; i < keys.size(); ++i) {
                if (kind == "equal") keys[i] = 0xffffffffu;
                else if (kind == "ascending") keys[i] = static_cast<Key>(i);
                else if (kind == "descending") keys[i] = static_cast<Key>(keys.size() - i);
                else if (kind == "edge") keys[i] = edges[i % std::size(edges)];
                else keys[i] = static_cast<Key>(splitmix(seed));
            }
            const auto expected = stable_oracle<Width>(keys, windows);
            const auto ranks = prepared_ranks<Width>(expected, windows);
            auto output = aligned_output(expected.size() + group_width);
            for (const auto method : slot_methods<Width>) {
                std::fill_n(output.get(), expected.size() + group_width, unwritten);
                invoke(method, keys, windows, output.get(), ranks);
                if (!std::equal(expected.begin(), expected.end(), output.get()) ||
                    !std::all_of(output.get() + expected.size(), output.get() + expected.size() + group_width,
                                 [](Index value) { return value == unwritten; })) {
                    throw std::runtime_error("fixture failed for " + std::string(method.name));
                }
                ++calls;
            }
        }
    }
    return calls;
}

std::vector<Key> load_slot_keys(std::size_t count, std::string_view shape, std::uint64_t seed, const char* path) {
    std::vector<Key> keys(count);
    if (path != nullptr) {
        std::ifstream input(path, std::ios::binary);
        if (!input.read(reinterpret_cast<char*>(keys.data()), keys.size() * sizeof(Key))) {
            throw std::runtime_error("incomplete little-endian key file");
        }
    } else {
        if (shape != "uniform" && shape != "keys16") throw std::invalid_argument("unknown key generator");
        for (auto& key : keys) {
            key = static_cast<Key>(splitmix(seed));
            if (shape == "keys16") key &= 15;
        }
    }
    return keys;
}

template <std::size_t Width>
void measure_slots(std::size_t windows, std::string_view shape, std::uint64_t seed, const char* path) {
    if (windows == 0 || windows > std::numeric_limits<Index>::max() - Width) {
        throw std::invalid_argument("invalid window count");
    }
    const auto keys = load_slot_keys(windows + Width - 1, shape, seed, path);
    const auto expected = stable_oracle<Width>(keys, windows);
    const auto ranks = prepared_ranks<Width>(expected, windows);
    auto output = aligned_output(expected.size());
    auto methods_in_round = slot_methods<Width>;
    std::mt19937_64 random(seed ^ (Width << 16) ^ windows);
    std::cout << "windows,width,shape,seed,round,order,method,total_ns,verified\n";
    for (unsigned round = 0; round < warmups + repetitions; ++round) {
        std::shuffle(methods_in_round.begin(), methods_in_round.end(), random);
        for (std::size_t i = 0; i < methods_in_round.size(); ++i) {
            const auto method = methods_in_round[i];
            std::fill_n(output.get(), expected.size(), unwritten);
            flush_lines(keys.data(), keys.size() * sizeof(Key));
            flush_lines(output.get(), expected.size() * sizeof(Index));
            flush_lines(ranks.data(), ranks.size());
            _mm_mfence();
            const auto start = Clock::now();
            invoke(method, keys, windows, output.get(), ranks);
            const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start).count();
            if (!std::equal(expected.begin(), expected.end(), output.get())) {
                throw std::runtime_error("wrong rolling order from " + std::string(method.name));
            }
            std::cout << windows << ',' << Width << ',' << shape << ',' << seed << ',' << round << ',' << i << ','
                      << method.name << ',' << elapsed << ",true\n";
        }
    }
}

}  // namespace

int main(int argc, char** argv) {
    try {
        if (argc == 2 && std::string_view(argv[1]) == "--verify") {
            const unsigned calls = verify_slot_fixtures<32>() + verify_slot_fixtures<64>();
            std::cout << "Verified " << calls << " fixture calls and checked the output boundary.\n";
            return 0;
        }
        if (argc != 6 && argc != 7) throw std::invalid_argument("usage: bench windows width shape seed cpu [keys]");
        pin(std::stoul(argv[5]));
        const auto windows = std::stoull(argv[1]);
        const auto width = std::stoul(argv[2]);
        const auto seed = std::stoull(argv[4]);
        const char* path = argc == 7 ? argv[6] : nullptr;
        if (width == 32) measure_slots<32>(windows, argv[3], seed, path);
        else if (width == 64) measure_slots<64>(windows, argv[3], seed, path);
        else throw std::invalid_argument("width must be 32 or 64");
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
