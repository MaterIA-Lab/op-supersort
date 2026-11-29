#include "../../humans/rolling-slot-argsort/rolling_slot_argsort.hpp"

#define main rolling_rank_chunks_archive_main
#include "../rolling-rank-chunks/bench.cpp"
#undef main

#include <cassert>
#include <fstream>

namespace {

#include "index-reference.inc"

constexpr std::size_t width = supersort::rolling_window_width;

void run_library(const Key* keys, std::size_t windows, Index* output) {
    supersort::rolling_argsort32(std::span(keys, windows + width - 1), std::span(output, windows * width));
}

void check_edges() {
    unsigned checked = 0;
    for (const auto length : {0u, 1u, 31u, 32u, 33u, 62u, 63u, 64u, 65u, 130u, 257u}) {
        for (const std::string_view shape : {"equal", "ascending", "descending", "uniform", "ties"}) {
            std::vector<Key> keys(length);
            std::uint64_t seed = length;
            for (std::size_t i = 0; i < length; ++i) {
                if (shape == "equal") keys[i] = unwritten;
                else if (shape == "ascending") keys[i] = static_cast<Key>(i);
                else if (shape == "descending") keys[i] = static_cast<Key>(length - i);
                else if (shape == "uniform") keys[i] = static_cast<Key>(splitmix(seed));
                else keys[i] = static_cast<Key>(splitmix(seed) & 15);
            }
            const auto windows = length >= width ? length - width + 1 : 0;
            const auto expected = stable_oracle<width>(keys, windows);
            auto output = aligned_output(expected.size() + 2);
            for (const auto offset : {0u, 1u}) {
                std::fill_n(output.get(), expected.size() + 2, unwritten);
                Index* row = output.get() + offset;
                supersort::rolling_argsort32(keys, std::span(row, expected.size()));
                if (!std::equal(expected.begin(), expected.end(), row) || row[expected.size()] != unwritten ||
                    (offset == 1 && output[0] != unwritten)) throw std::logic_error("library output mismatch");
                ++checked;
            }
        }
    }

    unsigned rejected = 0;
    std::array<Index, 64> storage{};
    try {
        supersort::rolling_argsort32(std::span(storage).first(33), storage);
    } catch (const std::invalid_argument&) {
        ++rejected;
    }
    try {
        supersort::rolling_argsort32(std::span(storage).first(32), std::span<Index>());
    } catch (const std::invalid_argument&) {
        ++rejected;
    }
    try {
        supersort::rolling_argsort32_output_size(std::numeric_limits<std::size_t>::max());
    } catch (const std::length_error&) {
        ++rejected;
    }
    if (rejected != 3 || std::any_of(storage.begin(), storage.end(), [](Index index) { return index != 0; })) {
        throw std::logic_error("library input validation mismatch");
    }
    std::cout << "Verified " << checked << " library fixture calls and " << rejected << " input rejections.\n";
}

void check_flight(const char* path, unsigned start_row) {
    constexpr std::size_t windows = 131072;
    std::vector<Key> keys(windows + width - 1);
    std::ifstream input(path, std::ios::binary);
    if (!input.read(reinterpret_cast<char*>(keys.data()), keys.size() * sizeof(Key)) ||
        input.peek() != std::char_traits<char>::eof()) throw std::runtime_error("unexpected flight key file size");
    auto output = aligned_output(windows * width + 1);
    const auto expected = stable_oracle<width>(keys, windows);
    run_library(keys.data(), windows, output.get() + 1);
    if (!std::equal(expected.begin(), expected.end(), output.get() + 1)) throw std::logic_error("unaligned flight output mismatch");

    std::array methods = {Method{"library", run_library}, index_references<width>[3]};
    std::mt19937_64 random(start_row);
    for (unsigned round = 0; round < warmups + repetitions; ++round) {
        std::shuffle(methods.begin(), methods.end(), random);
        for (std::size_t position = 0; position < methods.size(); ++position) {
            const auto method = methods[position];
            std::fill_n(output.get(), expected.size(), unwritten);
            flush_lines(keys.data(), keys.size() * sizeof(Key));
            flush_lines(output.get(), expected.size() * sizeof(Index));
            _mm_mfence();
            const auto begin = Clock::now();
            method.run(keys.data(), windows, output.get());
            const auto nanos = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - begin).count();
            if (!std::equal(expected.begin(), expected.end(), output.get())) throw std::logic_error("library benchmark mismatch");
            std::cout << start_row << ',' << round << ',' << position << ',' << method.name << ',' << nanos << ",true\n";
        }
    }
}

}  // namespace

int main(int argc, char** argv) {
    try {
        if (argc == 2 && std::string_view(argv[1]) == "--verify") {
            check_edges();
            return 0;
        }
        if (argc != 4) throw std::invalid_argument("usage: library-check cpu first_flight_keys second_flight_keys");
        pin(std::stoul(argv[1]));
        std::cout << "input,round,order,method,total_ns,verified\n";
        check_flight(argv[2], 131135);
        check_flight(argv[3], 262270);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
