#define main rolling_rank_reuse_main
#include "rank-reuse.cpp"
#undef main

namespace {

template <bool Stream>
void emit_known_order(const Key*, std::size_t windows, Index* output) {
    const auto offsets = _mm256_setr_epi8(0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15,
                                         16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31);
    for (std::size_t start = 0; start < windows; ++start) {
        emit_ages<Stream>(offsets, static_cast<Index>(start), output + start * width);
    }
    if constexpr (Stream) _mm_sfence();
}

struct CalibrationMethod {
    Method method;
    bool known_order;
};

constexpr std::array calibration = {
    CalibrationMethod{Method{"known_cached", emit_known_order<false>}, true},
    CalibrationMethod{Method{"known_stream", emit_known_order<true>}, true},
    CalibrationMethod{Method{"age_cached", age_order<false, false>}, false},
    CalibrationMethod{Method{"age_stream", age_order<false, true>}, false},
};

void measure_stores(std::size_t windows) {
    constexpr std::uint64_t seed = 9628511;
    auto seed_state = seed;
    std::vector<Key> keys(windows + width - 1);
    for (auto& key : keys) key = static_cast<Key>(splitmix(seed_state));
    const auto random_order = stable_oracle<width>(keys, windows);
    std::vector<Index> known_order(windows * width);
    for (std::size_t start = 0; start < windows; ++start) {
        std::iota(known_order.begin() + start * width, known_order.begin() + (start + 1) * width,
                  static_cast<Index>(start));
    }
    auto output = aligned_output(windows * width);
    auto methods = calibration;
    std::mt19937_64 order_random(seed ^ windows);
    for (unsigned round = 0; round < warmups + repetitions; ++round) {
        std::shuffle(methods.begin(), methods.end(), order_random);
        for (std::size_t position = 0; position < methods.size(); ++position) {
            const auto method = methods[position];
            const auto& expected = method.known_order ? known_order : random_order;
            std::fill_n(output.get(), expected.size(), unwritten);
            flush_lines(keys.data(), keys.size() * sizeof(Key));
            flush_lines(output.get(), expected.size() * sizeof(Index));
            _mm_mfence();
            const auto started = Clock::now();
            method.method.run(keys.data(), windows, output.get());
            const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - started).count();
            if (!std::equal(expected.begin(), expected.end(), output.get())) {
                throw std::runtime_error("calibration produced incorrect indices");
            }
            std::cout << windows << ',' << round << ',' << position << ',' << method.method.name
                      << ',' << elapsed << ",true\n";
        }
    }
}

}  // namespace

int main(int argc, char** argv) {
    try {
        if (argc != 2) throw std::invalid_argument("usage: store-calibration cpu");
        pin_thread(std::stoul(argv[1]));
        std::cout << "windows,round,order,method,total_ns,verified\n";
        for (const auto windows : {1024u, 131072u, 524288u}) measure_stores(windows);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
