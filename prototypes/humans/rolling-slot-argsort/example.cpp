#include "rolling_slot_argsort.hpp"

#include <array>
#include <iostream>

int main() {
    const std::array<std::uint32_t, 33> keys = {
        7, 5, 2, 9, 5, 4, 4, 8, 0, 3, 1, 9, 2, 3, 7, 2,
        4, 3, 5, 8, 6, 2, 0, 9, 8, 6, 3, 0, 6, 7, 2, 1, 0,
    };
    alignas(32) std::array<std::uint32_t, 64> output{};
    supersort::rolling_argsort32(keys, output);
    for (std::size_t row = 0; row < 2; ++row) {
        for (std::size_t rank = 0; rank < supersort::rolling_window_width; ++rank) {
            std::cout << output[row * supersort::rolling_window_width + rank] << ' ';
        }
        std::cout << '\n';
    }
}
