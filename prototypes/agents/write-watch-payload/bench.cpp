#define main sparse_payload_stripes_main
#include "../sparse-payload-stripes/bench.cpp"
#undef main

#include <memory>
#include <type_traits>

#ifndef _WIN32
#error This benchmark requires Windows write-watch support.
#endif

namespace {

constexpr std::size_t page_bytes = 4096;
constexpr std::size_t rows_per_page = page_bytes / sizeof(Row);
static_assert(page_bytes % sizeof(Row) == 0 && std::is_trivial_v<Row>);

enum class Tracker { plain, watch, protect, logged };

std::size_t page_count(std::size_t size) {
    return (size + rows_per_page - 1) / rows_per_page;
}

class Region {
public:
    Region(std::size_t size, bool watch) : bytes(page_count(size) * page_bytes) {
        const DWORD flags = MEM_RESERVE | MEM_COMMIT | (watch ? MEM_WRITE_WATCH : 0);
        rows = static_cast<Row*>(VirtualAlloc(nullptr, bytes, flags, PAGE_READWRITE));
        if (rows == nullptr) throw std::runtime_error("could not allocate the record region");
        std::uninitialized_default_construct_n(rows, size);
    }

    ~Region() { VirtualFree(rows, 0, MEM_RELEASE); }
    Region(const Region&) = delete;
    Region& operator=(const Region&) = delete;

    Row* rows = nullptr;
    const std::size_t bytes;
};

struct ProtectedPages {
    std::uintptr_t base;
    std::size_t bytes;
    std::uint8_t* written;
};

thread_local ProtectedPages* active_protection = nullptr;

LONG CALLBACK note_first_write(EXCEPTION_POINTERS* pointers) noexcept {
    const auto* fault = pointers->ExceptionRecord;
    const auto* pages = active_protection;
    if (pages == nullptr || fault->ExceptionCode != EXCEPTION_ACCESS_VIOLATION ||
        fault->NumberParameters < 2 || fault->ExceptionInformation[0] != 1) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    const auto address = fault->ExceptionInformation[1];
    if (address < pages->base || address - pages->base >= pages->bytes) return EXCEPTION_CONTINUE_SEARCH;
    const auto page = (address - pages->base) / page_bytes;
    auto* start = reinterpret_cast<void*>(pages->base + page * page_bytes);
    DWORD previous;
    if (!VirtualProtect(start, page_bytes, PAGE_READWRITE, &previous)) return EXCEPTION_CONTINUE_SEARCH;
    pages->written[page] = 1;
    return EXCEPTION_CONTINUE_EXECUTION;
}

class ProtectionHandler {
public:
    ProtectionHandler() {
        handle = AddVectoredExceptionHandler(1, note_first_write);
        if (handle == nullptr) throw std::runtime_error("could not register page protection handler");
    }
    ~ProtectionHandler() { RemoveVectoredExceptionHandler(handle); }
    ProtectionHandler(const ProtectionHandler&) = delete;
    ProtectionHandler& operator=(const ProtectionHandler&) = delete;

private:
    void* handle;
};

class ProtectionEpoch {
public:
    void arm(Region& region, std::uint8_t* written) {
        DWORD previous;
        if (!VirtualProtect(region.rows, region.bytes, PAGE_READONLY, &previous)) {
            throw std::runtime_error("could not arm read-only page tracking");
        }
        pages = {reinterpret_cast<std::uintptr_t>(region.rows), region.bytes, written};
        active_protection = &pages;
        armed = true;
    }

    void finish() {
        active_protection = nullptr;
        DWORD previous;
        if (!VirtualProtect(reinterpret_cast<void*>(pages.base), pages.bytes, PAGE_READWRITE, &previous)) {
            throw std::runtime_error("could not restore writable record pages");
        }
        armed = false;
    }

    ~ProtectionEpoch() {
        if (armed) {
            active_protection = nullptr;
            DWORD previous;
            VirtualProtect(reinterpret_cast<void*>(pages.base), pages.bytes, PAGE_READWRITE, &previous);
        }
    }

private:
    ProtectedPages pages{};
    bool armed = false;
};

struct Edit {
    Line value;
    Index row;
    unsigned stripe;
};

struct EpochInput {
    std::vector<Row> initial;
    std::array<Line, stripes> templates;
    std::vector<Edit> edits;
};

EpochInput make_input(std::size_t size, std::string_view shape, std::uint64_t seed) {
    if (shape != "sparse" && shape != "clean" && shape != "headers") throw std::invalid_argument("unknown callback shape");
    EpochInput input{generate(size, "constant", seed), {}, {}};
    input.templates = input.initial.front().lines;
    auto key_state = seed ^ 0x6b40749bdb7c3a61ull;
    auto edit_state = seed ^ 0x9bf1362d02fe7bd1ull;
    for (std::size_t i = 0; i < size; ++i) {
        auto& header = input.initial[i].lines[0];
        header.words[0] = (Tag{i} << 32) | static_cast<Index>(splitmix(key_state));
        if (shape == "headers" && i % rows_per_page == 0) {
            auto modified = header;
            modified.words[0] = (Tag{i} << 32) | static_cast<Index>(splitmix(edit_state));
            input.edits.push_back({modified, static_cast<Index>(i), 0});
        }
        if (shape == "clean") continue;
        for (unsigned stripe = 1; stripe < stripes; ++stripe) {
            if ((splitmix(edit_state) & 255) != 0) continue;
            Line value;
            random_line(value, edit_state);
            input.edits.push_back({value, static_cast<Index>(i), stripe});
        }
    }
    return input;
}

template <bool LogPages>
void replay_edits(Row* rows, const std::vector<Edit>& edits, std::uint8_t* written = nullptr) {
    for (const auto& edit : edits) {
        rows[edit.row].lines[edit.stripe] = edit.value;
        if constexpr (LogPages) written[edit.row / rows_per_page] = 1;
    }
}

struct PageScratch {
    std::vector<std::uint8_t> written;
    std::vector<void*> addresses;

    explicit PageScratch(std::size_t size) : written(page_count(size)), addresses(page_count(size)) {}
};

void get_written_pages(const Region& region, PageScratch& pages) {
    ULONG_PTR count = pages.addresses.size();
    DWORD granularity = 0;
    const auto status = GetWriteWatch(0, region.rows, region.bytes, pages.addresses.data(), &count, &granularity);
    if (status != 0 || granularity != page_bytes || count > pages.addresses.size()) {
        throw std::runtime_error("write-watch query failed or returned an unsupported granularity");
    }
    const auto base = reinterpret_cast<std::uintptr_t>(region.rows);
    for (std::size_t i = 0; i < count; ++i) {
        const auto found = reinterpret_cast<std::uintptr_t>(pages.addresses[i]);
        if (found < base || found - base >= region.bytes || (found - base) % page_bytes != 0) {
            throw std::runtime_error("write watch reported an invalid address");
        }
        pages.written[(found - base) / page_bytes] = 1;
    }
}

template <bool InspectTail>
bool inspect_page(const Row* rows, std::size_t begin, std::size_t end,
                  const std::array<Line, stripes>& templates, Workspace& work, std::size_t& exceptions) {
    for (std::size_t i = begin; i < end; ++i) {
        const auto& row = rows[i];
        work.packed[i] = row.lines[0];
        work.tags[i] = make_tag(row.lines[0], static_cast<Index>(i));
        if constexpr (InspectTail) {
            for (unsigned stripe = 1; stripe < stripes; ++stripe) {
                if (equal(row.lines[stripe], templates[stripe])) continue;
                if (exceptions == work.patches.size()) return false;
                auto& patch = work.patches[exceptions++];
                patch.value = row.lines[stripe];
                patch.source = static_cast<Index>(i);
                patch.stripe = stripe;
            }
        }
    }
    return true;
}

bool inspect_written(const Row* rows, std::size_t size, const std::array<Line, stripes>& templates,
                     const PageScratch& pages, Workspace& work, std::size_t& exceptions) {
    for (std::size_t page = 0; page < pages.written.size(); ++page) {
        const auto start = page * rows_per_page;
        const auto end = std::min(size, start + rows_per_page);
        const bool finished = pages.written[page] != 0
            ? inspect_page<true>(rows, start, end, templates, work, exceptions)
            : inspect_page<false>(rows, start, end, templates, work, exceptions);
        if (!finished) return false;
    }
    return true;
}

struct EpochSample {
    std::array<std::int64_t, 6> phases;
    std::int64_t total_ns;
    std::int64_t dirty_pages;
    std::size_t selected_tail_lines;
    std::size_t exceptions;
    bool fallback;
};

template <Tracker Track, bool Selective, Plan Placement, bool Stream>
EpochSample run_epoch(Region& region, const EpochInput& input, Workspace& work, PageScratch& pages) {
    auto* rows = region.rows;
    const auto size = input.initial.size();
    ProtectionEpoch protection;
    const auto started = Clock::now();
    if constexpr (Track != Tracker::plain) std::fill(pages.written.begin(), pages.written.end(), 0);
    if constexpr (Track == Tracker::watch) {
        if (ResetWriteWatch(rows, region.bytes) != 0) throw std::runtime_error("could not reset write watch");
    } else if constexpr (Track == Tracker::protect) {
        protection.arm(region, pages.written.data());
    }
    const auto armed = Clock::now();
    replay_edits<Track == Tracker::logged>(rows, input.edits, pages.written.data());
    const auto edited = Clock::now();
    if constexpr (Track == Tracker::watch) get_written_pages(region, pages);
    else if constexpr (Track == Tracker::protect) protection.finish();
    std::int64_t dirty = -1;
    std::size_t selected = Placement == Plan::full ? 0 : size * (stripes - 1);
    if constexpr (Track != Tracker::plain) {
        dirty = std::count(pages.written.begin(), pages.written.end(), std::uint8_t{1});
    }
    if constexpr (Selective) {
        const auto covered_rows = static_cast<std::size_t>(dirty) * rows_per_page;
        const auto edge = pages.written.back() != 0 ? pages.written.size() * rows_per_page - size : 0;
        selected = (covered_rows - edge) * (stripes - 1);
    }
    const auto queried = Clock::now();
    std::size_t exceptions = 0;
    bool fallback = false;
    if constexpr (Placement == Plan::full) {
        extract_tags(rows, size, work.tags.data());
    } else {
        if constexpr (Selective) {
            fallback = !inspect_written(rows, size, input.templates, pages, work, exceptions);
        } else {
            fallback = !collect_patches<Placement == Plan::gather>(rows, size, input.templates, work, exceptions);
        }
        if (fallback) extract_tags(rows, size, work.tags.data());
    }
    const auto inspected = Clock::now();
    hwy::HWY_NAMESPACE::VQSortStatic(work.tags.data(), size, hwy::SortAscending());
    const auto sorted = Clock::now();
    if constexpr (Placement == Plan::full) {
        full_move<Stream>(rows, size, work);
    } else {
        if (fallback) full_move<true>(rows, size, work);
        else patch_move<Placement, Stream>(rows, size, work, input.templates, exceptions);
    }
    const auto finished = Clock::now();
    return {{nanoseconds(started, armed), nanoseconds(armed, edited), nanoseconds(edited, queried),
             nanoseconds(queried, inspected), nanoseconds(inspected, sorted), nanoseconds(sorted, finished)},
            nanoseconds(started, finished), dirty, selected, exceptions, fallback};
}

struct EpochMethod {
    std::string_view name;
    Tracker tracking;
    EpochSample (*run)(Region&, const EpochInput&, Workspace&, PageScratch&);
};

constexpr std::array epoch_methods = {
    EpochMethod{"full_rows_stream", Tracker::plain, run_epoch<Tracker::plain, false, Plan::full, true>},
    EpochMethod{"scan_inverse_cached", Tracker::plain, run_epoch<Tracker::plain, false, Plan::inverse, false>},
    EpochMethod{"scan_inverse_stream", Tracker::plain, run_epoch<Tracker::plain, false, Plan::inverse, true>},
    EpochMethod{"scan_gather_cached", Tracker::plain, run_epoch<Tracker::plain, false, Plan::gather, false>},
    EpochMethod{"scan_gather_stream", Tracker::plain, run_epoch<Tracker::plain, false, Plan::gather, true>},
    EpochMethod{"protect_pages_cached", Tracker::protect, run_epoch<Tracker::protect, true, Plan::inverse, false>},
    EpochMethod{"protect_pages_stream", Tracker::protect, run_epoch<Tracker::protect, true, Plan::inverse, true>},
    EpochMethod{"logged_pages_cached", Tracker::logged, run_epoch<Tracker::logged, true, Plan::inverse, false>},
    EpochMethod{"logged_pages_stream", Tracker::logged, run_epoch<Tracker::logged, true, Plan::inverse, true>},
    EpochMethod{"watch_full_stream", Tracker::watch, run_epoch<Tracker::watch, false, Plan::inverse, true>},
    EpochMethod{"watch_pages_cached", Tracker::watch, run_epoch<Tracker::watch, true, Plan::inverse, false>},
    EpochMethod{"watch_pages_stream", Tracker::watch, run_epoch<Tracker::watch, true, Plan::inverse, true>},
};

struct Expected {
    std::vector<Row> rows;
    std::vector<Index> order;
    std::vector<std::uint8_t> written;
};

Expected expected_output(const EpochInput& input) {
    auto copy = input.initial;
    replay_edits<false>(copy.data(), input.edits);
    std::vector<std::uint8_t> written(page_count(copy.size()));
    for (const auto& edit : input.edits) written[edit.row / rows_per_page] = 1;
    auto order = stable_order(copy);
    return {std::move(copy), std::move(order), std::move(written)};
}

void verify_epoch(const Region& region, const Expected& expected, const PageScratch& pages, EpochMethod method) {
    for (std::size_t i = 0; i < expected.order.size(); ++i) {
        if (std::memcmp(&region.rows[i], &expected.rows[expected.order[i]], sizeof(Row)) != 0) {
            throw std::runtime_error("incorrect row at " + std::to_string(i) + " in " + std::string(method.name));
        }
    }
    if (method.tracking != Tracker::plain) {
        for (std::size_t i = 0; i < expected.written.size(); ++i) {
            if (expected.written[i] != 0 && pages.written[i] == 0) {
                throw std::runtime_error("write tracking missed a page in " + std::string(method.name));
            }
        }
    }
}

void reset_region(Region& region, const EpochInput& input) {
    std::memcpy(region.rows, input.initial.data(), input.initial.size() * sizeof(Row));
}

void fixture_epoch() {
    unsigned calls = 0;
    for (const auto size : {1u, 3u, 17u, 129u, 257u}) {
        for (const std::string_view shape : {"clean", "sparse", "headers", "revert", "limit"}) {
            auto input = make_input(size, shape == "headers" || shape == "sparse" ? shape : "clean", 12511 + size);
            for (auto& row : input.initial) row.lines[0].words[0] &= 0xffffffff00000007ull;
            if (shape == "revert") {
                auto tail = input.templates[1];
                tail.words[3] ^= 1u;
                input.edits.push_back({tail, size - 1, 1});
                input.edits.push_back({input.templates[1], size - 1, 1});
            } else if (shape == "limit") {
                for (Index row = 0; row < size; ++row) {
                    for (unsigned stripe = 1; stripe < stripes; ++stripe) {
                        auto tail = input.templates[stripe];
                        tail.words[0] ^= row + 1;
                        input.edits.push_back({tail, row, stripe});
                    }
                }
            }
            const auto expected = expected_output(input);
            Workspace work(size);
            PageScratch pages(size);
            Region tracked(size, true);
            Region ordinary(size, false);
            for (const auto method : epoch_methods) {
                auto& region = method.tracking == Tracker::watch ? tracked : ordinary;
                reset_region(region, input);
                const auto sample = method.run(region, input, work, pages);
                verify_epoch(region, expected, pages, method);
                if (shape == "limit" && size >= 129 && method.name != "full_rows_stream" && !sample.fallback) {
                    throw std::logic_error("fixture failed to exercise the sparse-limit fallback");
                }
                ++calls;
            }
        }
    }
    std::cout << "Verified " << calls << " epoch fixture calls with exact rows and page coverage.\n";
}

void flush_region(const Region& region, const Workspace& work, const PageScratch& pages) {
    for (std::size_t offset = 0; offset < region.bytes; offset += sizeof(Line)) {
        _mm_clflushopt(reinterpret_cast<char*>(region.rows) + offset);
    }
    flush(work.tags);
    flush(work.rows);
    flush(work.packed);
    flush(work.patches);
    flush(work.offsets);
    flush(work.inverse);
    flush(pages.written);
    flush(pages.addresses);
    _mm_mfence();
}

void measure_epoch(std::size_t size, std::string_view shape, std::uint64_t seed) {
    if (size < 2 || size >= visited) throw std::invalid_argument("unsupported benchmark row count");
    const auto input = make_input(size, shape, seed);
    const auto expected = expected_output(input);
    const auto expected_pages = std::count(expected.written.begin(), expected.written.end(), std::uint8_t{1});
    Region tracked(size, true);
    Region ordinary(size, false);
    Workspace work(size);
    PageScratch pages(size);
    auto methods = epoch_methods;
    std::mt19937_64 shuffle(seed ^ size);
    std::cout << "rows,shape,seed,round,order,method,arm_ns,edit_ns,query_ns,inspect_ns,sort_ns,move_ns,total_ns,"
                 "edits,expected_pages,dirty_pages,selected_tail_lines,exceptions,fallback,verified\n";
    for (unsigned round = 0; round < warmups + rounds; ++round) {
        std::shuffle(methods.begin(), methods.end(), shuffle);
        for (std::size_t position = 0; position < methods.size(); ++position) {
            const auto method = methods[position];
            auto& region = method.tracking == Tracker::watch ? tracked : ordinary;
            reset_region(region, input);
            flush_region(region, work, pages);
            const auto sample = method.run(region, input, work, pages);
            verify_epoch(region, expected, pages, method);
            std::cout << size << ',' << shape << ',' << seed << ',' << round << ',' << position << ',' << method.name;
            for (const auto phase : sample.phases) std::cout << ',' << phase;
            std::cout << ',' << sample.total_ns << ',' << input.edits.size() << ',' << expected_pages
                      << ',' << sample.dirty_pages << ',' << sample.selected_tail_lines << ','
                      << sample.exceptions << ',' << sample.fallback << ",true\n";
        }
    }
}

}  // namespace

int main(int argc, char** argv) {
    try {
        SYSTEM_INFO info;
        GetSystemInfo(&info);
        if (info.dwPageSize != page_bytes) throw std::runtime_error("this calibration requires 4 KiB pages");
        const ProtectionHandler protect;
        if (argc == 2 && std::string_view(argv[1]) == "--verify") {
            fixture_epoch();
            return 0;
        }
        if (argc != 5) throw std::invalid_argument("usage: bench rows shape seed cpu");
        pin_thread(std::stoul(argv[4]));
        measure_epoch(std::stoull(argv[1]), argv[2], std::stoull(argv[3]));
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
