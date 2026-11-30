#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <limits>
#include <numeric>
#include <span>

#include "../../humans/rolling-slot-argsort/rolling_slot_argsort.hpp"

namespace {

constexpr unsigned width = static_cast<unsigned>(supersort::rolling_window_width);
constexpr std::uint32_t guard = std::numeric_limits<std::uint32_t>::max();

std::array<std::uint32_t, width> reference_row(
    std::span<const std::uint32_t> keys, unsigned start) {
    std::array<std::uint32_t, width> order;
    std::iota(order.begin(), order.end(), start);
    std::stable_sort(order.begin(), order.end(), [&](auto a, auto b) { return keys[a] < keys[b]; });
    return order;
}

bool verify_transition(unsigned phase, unsigned expired_rank, unsigned arriving_rank, bool tie) {
    constexpr std::array<std::uint32_t, 4> bases = {0, 0x7fffffc0u, 0x80000000u, 0xffffff00u};
    const auto base = bases[phase % bases.size()];
    std::array<std::uint32_t, 2 * width> keys;
    for (unsigned i = 0; i < phase; ++i) keys[i] = i % 2 == 0 ? 0 : guard;

    keys[phase] = base + 4 * (expired_rank + 1);
    unsigned next = phase + 1;
    for (unsigned rank = 0; rank < width; ++rank) {
        if (rank != expired_rank) keys[next++] = base + 4 * (rank + 1);
    }
    // A newest key tied with a survivor appears after it in a stable sort.
    keys[phase + width] = arriving_rank == 0 ? 0 : keys[phase + arriving_rank] + (tie ? 0 : 1);

    const std::span<const std::uint32_t> input(keys.data(), phase + width + 1);
    const auto before = reference_row(input, phase);
    const auto after = reference_row(input, phase + 1);
    if (before[expired_rank] != phase || after[arriving_rank] != phase + width) return false;

    constexpr std::size_t alignment = 64;
    constexpr std::size_t padding = alignment / sizeof(std::uint32_t);
    alignas(alignment) std::array<std::uint32_t, padding + (width + 1) * width + 2> output;
    const auto count = supersort::rolling_argsort32_output_size(input.size());
    for (std::size_t offset : {padding, padding + 1}) {
        output.fill(guard);
        auto rows = std::span(output).subspan(offset, count);
        supersort::rolling_argsort32(input, rows);
        if (!std::ranges::equal(before, rows.subspan(phase * width, width)) ||
            !std::ranges::equal(after, rows.subspan((phase + 1) * width, width)) ||
            output[offset - 1] != guard || output[offset + count] != guard) {
            return false;
        }
    }
    return true;
}

}  // namespace

int main() {
    std::size_t calls = 0;
    for (unsigned phase = 0; phase < width; ++phase) {
        for (unsigned expired = 0; expired < width; ++expired) {
            for (unsigned arriving = 0; arriving < width; ++arriving) {
                for (bool tie : {false, true}) {
                    if (!verify_transition(phase, expired, arriving, tie)) {
                        std::cerr << "Verification failed at phase " << phase << ", expired rank "
                                  << expired << ", arriving rank " << arriving << ", tie " << tie << '\n';
                        return 1;
                    }
                    calls += 2;
                }
            }
        }
    }
    std::cout << "Verified " << calls << " public argsort calls with every phase, outgoing rank, "
              << "and incoming rank. Checked distinct and tied arrivals where possible, aligned "
              << "and unaligned outputs, the two rows around each transition, and adjacent canaries.\n";
}
