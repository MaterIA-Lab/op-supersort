// Include the archived implementation without editing the measured source file.
#define main rolling_rank_chunks_archive_main
#include "../rolling-rank-chunks/bench.cpp"
#undef main

#include <cassert>
#include <fstream>

namespace {

template <std::size_t Width>
Positions index_positions(const Index* order, const Key* window, Index expired) {
    const auto sign = _mm256_set1_epi32(std::numeric_limits<int>::min());
    const auto incoming = _mm256_set1_epi32(std::bit_cast<int>(window[Width - 1] ^ 0x80000000u));
    const auto old_index = _mm256_set1_epi32(std::bit_cast<int>(expired));
    std::uint64_t expired_mask = 0;
    std::uint64_t greater_mask = 0;
    for (std::size_t offset = 0; offset < Width; offset += group_width) {
        const auto indices = _mm256_load_si256(reinterpret_cast<const __m256i*>(order + offset));
        const auto keys = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(window + offset));
        const auto equal = _mm256_cmpeq_epi32(indices, old_index);
        const auto greater = _mm256_cmpgt_epi32(_mm256_xor_si256(keys, sign), incoming);
        expired_mask |= std::uint64_t(_mm256_movemask_ps(_mm256_castsi256_ps(equal))) << offset;
        greater_mask |= std::uint64_t(_mm256_movemask_ps(_mm256_castsi256_ps(greater))) << offset;
    }
    assert(std::has_single_bit(expired_mask));
    // Count the new index last among equal keys. The window includes the new index.
    return {static_cast<std::size_t>(std::countr_zero(expired_mask)), Width - std::popcount(greater_mask) - 1};
}

template <std::size_t Width, bool Stream>
void blend_replacement(const Index* order, Index* next, Index* output, Positions positions, Index incoming) {
    const auto [expired, insert] = positions;
    const auto low = _mm256_set1_epi32(static_cast<int>(std::min(expired, insert)) - 1);
    const auto high = _mm256_set1_epi32(static_cast<int>(std::max(expired, insert)) + 1);
    const auto insertion = _mm256_set1_epi32(static_cast<int>(insert));
    const auto newest = _mm256_set1_epi32(std::bit_cast<int>(incoming));
    const auto lane = _mm256_setr_epi32(0, 1, 2, 3, 4, 5, 6, 7);
    const int direction = expired < insert ? 1 : -1;
    for (std::size_t offset = 0; offset < Width; offset += group_width) {
        const auto ranks = _mm256_add_epi32(lane, _mm256_set1_epi32(static_cast<int>(offset)));
        const auto between = _mm256_and_si256(_mm256_cmpgt_epi32(ranks, low), _mm256_cmpgt_epi32(high, ranks));
        const auto unchanged = _mm256_load_si256(reinterpret_cast<const __m256i*>(order + offset));
        const auto shifted = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(order + offset + direction));
        const auto retained = _mm256_blendv_epi8(unchanged, shifted, between);
        const auto result = _mm256_blendv_epi8(retained, newest, _mm256_cmpeq_epi32(ranks, insertion));
        _mm256_store_si256(reinterpret_cast<__m256i*>(next + offset), result);
        if constexpr (Stream) _mm256_stream_si256(reinterpret_cast<__m256i*>(output + offset), result);
        else _mm256_store_si256(reinterpret_cast<__m256i*>(output + offset), result);
    }
}

template <std::size_t Width, bool Stream>
void write_indices(const Index* indices, Index* output) {
    if constexpr (Stream) stream_row<Width>(indices, output);
    else std::memcpy(output, indices, Width * sizeof(Index));
}

template <std::size_t Width, bool Blend, bool Stream>
void rolling_indices(const Key* keys, std::size_t windows, Index* output) {
    if (windows == 0) return;

    alignas(32) Tag tags[Width];
    // Padding lets any adjacent-vector load straddle the first or last rank.
    alignas(32) Index first[Width + 2 * group_width]{};
    alignas(32) Index second[Width + 2 * group_width]{};
    Index* order = first + group_width;
    Index* next = second + group_width;
    sort_tags(keys, 0, Width, tags);
    for (std::size_t rank = 0; rank < Width; ++rank) order[rank] = static_cast<Index>(tags[rank]);
    write_indices<Width, Stream>(order, output);
    for (std::size_t window = 1; window < windows; ++window) {
        const auto incoming = static_cast<Index>(window + Width - 1);
        const auto positions = index_positions<Width>(order, keys + window, static_cast<Index>(window - 1));
        auto* row = output + window * Width;
        if constexpr (Blend) {
            blend_replacement<Width, Stream>(order, next, row, positions, incoming);
            std::swap(order, next);
        } else {
            replace_in_order(order, positions.expired, positions.incoming, incoming);
            write_indices<Width, Stream>(order, row);
        }
    }
    if constexpr (Stream) _mm_sfence();
}

template <std::size_t Width>
constexpr std::array index_references = {
    Method{"index_shift_cached", rolling_indices<Width, false, false>},
    Method{"index_shift_stream", rolling_indices<Width, false, true>},
    Method{"index_blend_cached", rolling_indices<Width, true, false>},
    Method{"index_blend_stream", rolling_indices<Width, true, true>},
};

template <std::size_t Width>
constexpr std::array validation_methods = {
    methods<Width>[0], methods<Width>[1], methods<Width>[2], methods<Width>[3],
    methods<Width>[4], methods<Width>[5], methods<Width>[6],
    index_references<Width>[0], index_references<Width>[1],
    index_references<Width>[2], index_references<Width>[3],
};

template <std::size_t Width>
unsigned verify_index_references() {
    unsigned calls = 0;
    constexpr Key edges[] = {0, 0xffffffffu, 0x80000000u, 0x7fffffffu, 0x80000001u, 0};
    for (const auto windows : {0u, 1u, 2u, 31u, 32u, 33u, 65u}) {
        for (const auto shape : {"equal", "ascending", "descending", "edge", "shuffled"}) {
            const std::string_view kind(shape);
            std::vector<Key> keys(windows + Width - 1);
            std::uint64_t state = windows;
            for (std::size_t i = 0; i < keys.size(); ++i) {
                if (kind == "equal") keys[i] = 0xffffffffu;
                else if (kind == "ascending") keys[i] = static_cast<Key>(i);
                else if (kind == "descending") keys[i] = static_cast<Key>(keys.size() - i);
                else if (kind == "edge") keys[i] = edges[i % std::size(edges)];
                else keys[i] = static_cast<Key>(splitmix(state));
            }
            const auto expected = stable_oracle<Width>(keys, windows);
            auto output = aligned_output(expected.size() + group_width);
            for (const auto method : index_references<Width>) {
                std::fill_n(output.get(), expected.size() + group_width, unwritten);
                method.run(keys.data(), windows, output.get());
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

std::vector<Key> make_keys(std::size_t count, std::string_view shape, std::uint64_t seed, const char* path) {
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
void measure_validation(std::size_t windows, std::string_view shape, std::uint64_t seed, const char* path) {
    if (windows == 0 || windows > std::numeric_limits<Index>::max() - Width) {
        throw std::invalid_argument("invalid window count");
    }
    const auto keys = make_keys(windows + Width - 1, shape, seed, path);
    const auto expected = stable_oracle<Width>(keys, windows);
    auto output = aligned_output(expected.size());
    auto order = validation_methods<Width>;
    std::mt19937_64 random(seed ^ (Width << 16) ^ windows);
    std::cout << "windows,width,shape,seed,round,order,method,total_ns,verified\n";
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
                throw std::runtime_error("wrong rolling order from " + std::string(method.name));
            }
            std::cout << windows << ',' << Width << ',' << shape << ',' << seed << ',' << round << ',' << position
                      << ',' << method.name << ',' << elapsed << ",true\n";
        }
    }
}

}  // namespace

int main(int argc, char** argv) {
    try {
        if (argc == 2 && std::string_view(argv[1]) == "--verify") {
            const unsigned archive = verify_fixtures<32>() + verify_fixtures<64>();
            const unsigned added = verify_index_references<32>() + verify_index_references<64>();
            std::cout << "Verified " << archive << " archived and " << added << " new fixture calls.\n";
            return 0;
        }
        if (argc != 6 && argc != 7) throw std::invalid_argument("usage: bench windows width shape seed cpu [keys]");
        pin(std::stoul(argv[5]));
        const auto windows = std::stoull(argv[1]);
        const auto width = std::stoul(argv[2]);
        const auto seed = std::stoull(argv[4]);
        const char* path = argc == 7 ? argv[6] : nullptr;
        if (width == 32) measure_validation<32>(windows, argv[3], seed, path);
        else if (width == 64) measure_validation<64>(windows, argv[3], seed, path);
        else throw std::invalid_argument("width must be 32 or 64");
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
