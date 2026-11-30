#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#define PSAPI_VERSION 1
#include <psapi.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <immintrin.h>
#include <iostream>
#include <limits>
#include <memory>
#include <new>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>

namespace {

constexpr std::size_t page_bytes = 4096;
using Clock = std::chrono::steady_clock;

struct FreeRegion {
    void operator()(std::byte* data) const { VirtualFree(data, 0, MEM_RELEASE); }
};

auto allocate(std::size_t bytes, bool tracked) {
    const DWORD flags = MEM_RESERVE | MEM_COMMIT | (tracked ? MEM_WRITE_WATCH : 0);
    auto* data = static_cast<std::byte*>(VirtualAlloc(nullptr, bytes, flags, PAGE_READWRITE));
    if (data == nullptr) throw std::runtime_error("could not allocate the probe region");
    for (std::size_t offset = 0; offset < bytes; offset += page_bytes) {
        ::new (data + offset) std::uint64_t(0);
    }
    return std::unique_ptr<std::byte, FreeRegion>(data);
}

void write_pages(std::byte* data, std::size_t bytes, std::uint64_t value) {
    for (std::size_t offset = 0; offset < bytes; offset += page_bytes) {
        *reinterpret_cast<volatile std::uint64_t*>(data + offset) = value;
    }
    _mm_mfence();
}

DWORD faults() {
    PROCESS_MEMORY_COUNTERS counters{};
    counters.cb = sizeof(counters);
    if (!GetProcessMemoryInfo(GetCurrentProcess(), &counters, counters.cb)) throw std::runtime_error("could not read page faults");
    return counters.PageFaultCount;
}

void probe(std::size_t bytes) {
    auto ordinary = allocate(bytes, false);
    auto watched = allocate(bytes, true);
    std::array<std::string_view, 3> methods{"ordinary", "watch_first", "watch_later"};
    std::mt19937_64 shuffle(bytes ^ 7137u);
    for (unsigned round = 0; round < 6; ++round) {
        std::shuffle(methods.begin(), methods.end(), shuffle);
        for (std::size_t order = 0; order < methods.size(); ++order) {
            const auto name = methods[order];
            const bool tracked = name != "ordinary";
            auto* data = tracked ? watched.get() : ordinary.get();
            write_pages(data, bytes, 0);
            if (tracked && ResetWriteWatch(data, bytes) != 0) throw std::runtime_error("could not reset probe tracking");
            if (name == "watch_later") write_pages(data, bytes, 0);
            for (std::size_t offset = 0; offset < bytes; offset += page_bytes) _mm_clflushopt(data + offset);
            _mm_mfence();
            const auto before = faults();
            const auto started = Clock::now();
            write_pages(data, bytes, 42 + round);
            const auto finished = Clock::now();
            const auto fault_count = faults() - before;
            for (std::size_t offset = 0; offset < bytes; offset += page_bytes) {
                if (*reinterpret_cast<const volatile std::uint64_t*>(data + offset) != 42 + round) {
                    throw std::runtime_error("probe page contains an incorrect value");
                }
            }
            const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(finished - started).count();
            std::cout << bytes / page_bytes << ',' << round << ',' << order << ',' << name
                      << ',' << elapsed << ',' << fault_count << ",true\n";
        }
    }
}

}  // namespace

int main(int argc, char** argv) {
    try {
        if (argc != 2) throw std::invalid_argument("usage: fault-probe cpu");
        const auto cpu = std::stoul(argv[1]);
        SYSTEM_INFO system;
        GetSystemInfo(&system);
        if (cpu >= std::numeric_limits<DWORD_PTR>::digits || system.dwPageSize != page_bytes ||
            !SetThreadAffinityMask(GetCurrentThread(), DWORD_PTR{1} << cpu)) {
            throw std::runtime_error("unsupported processor or page size");
        }
        std::cout << "pages,round,order,method,total_ns,page_faults,verified\n";
        probe(32u << 20);
        probe(128u << 20);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
