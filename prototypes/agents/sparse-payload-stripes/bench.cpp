#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <immintrin.h>
#include <iostream>
#include <limits>
#include <numeric>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#define VQSORT_ONLY_STATIC 1
#define HWY_COMPILE_ONLY_STATIC 1
#include <hwy/contrib/sort/vqsort-inl.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <sched.h>
#endif

namespace {

using Tag = std::uint64_t;
using Index = std::uint32_t;
using Clock = std::chrono::steady_clock;
constexpr unsigned stripes = 4;
constexpr Index visited = Index{1} << 31;
constexpr std::size_t lookahead = 32;
constexpr unsigned warmups = 1;
constexpr unsigned rounds = 5;

struct alignas(64) Line {
    std::array<std::uint64_t, 8> words;
};

struct Row {
    std::array<Line, stripes> lines;
};

struct Patch {
    Line value;
    Index source;
    unsigned stripe;
};

static_assert(sizeof(Line) == 64 && sizeof(Row) == 256 && alignof(Row) == 64);

struct Workspace {
    std::vector<Tag> tags;
    std::vector<Tag> alternate_tags;
    std::vector<Row> rows;
    std::vector<Line> packed;
    std::vector<Patch> patches;
    std::vector<Index> offsets;
    std::vector<Index> inverse;

    explicit Workspace(std::size_t size)
        : tags(size), alternate_tags(size), rows(size), packed(size),
          patches(std::min((stripes - 1) * size, size / 8 + 64)),
          offsets(size + 1), inverse(size) {}
};

enum class Plan { full, radix, cycle, project, gather, inverse, marked, search };

struct Sample {
    std::int64_t inspect_ns;
    std::int64_t sort_ns;
    std::int64_t move_ns;
    std::int64_t total_ns;
    std::size_t exceptions;
    bool fallback;
    std::int64_t tail_stores;
};

Index key(const Line& line) { return static_cast<Index>(line.words[0]); }
Tag make_tag(const Line& line, Index source) { return (Tag{key(line)} << 32) | source; }
Index source_index(Tag value) { return static_cast<Index>(value); }

bool equal(const Line& left, const Line& right) {
    const auto* a = reinterpret_cast<const __m256i*>(left.words.data());
    const auto* b = reinterpret_cast<const __m256i*>(right.words.data());
    const auto low = _mm256_xor_si256(_mm256_load_si256(a), _mm256_load_si256(b));
    const auto high = _mm256_xor_si256(_mm256_load_si256(a + 1), _mm256_load_si256(b + 1));
    const auto difference = _mm256_or_si256(low, high);
    return _mm256_testz_si256(difference, difference) != 0;
}

template <bool Stream>
void copy_line(Line& destination, const Line& source) {
    if constexpr (Stream) {
        auto* output = reinterpret_cast<__m256i*>(destination.words.data());
        const auto* input = reinterpret_cast<const __m256i*>(source.words.data());
        _mm256_stream_si256(output, _mm256_load_si256(input));
        _mm256_stream_si256(output + 1, _mm256_load_si256(input + 1));
    } else {
        destination = source;
    }
}

std::array<Line, stripes> choose_templates(const Row* rows, std::size_t size) {
    auto chosen = rows[0].lines;
    for (unsigned lane = 1; lane < stripes; ++lane) {
        const auto& middle = rows[size / 2].lines[lane];
        const auto& last = rows[size - 1].lines[lane];
        if (equal(middle, last)) chosen[lane] = middle;
    }
    return chosen;
}

void extract_tags(const Row* rows, std::size_t size, Tag* tags) {
    for (std::size_t i = 0; i < size; ++i) tags[i] = make_tag(rows[i].lines[0], static_cast<Index>(i));
}

unsigned variable_stripes(const Row* rows, std::size_t size) {
    unsigned variable = 1;
    constexpr unsigned all_stripes = (1u << stripes) - 1;
    for (std::size_t i = 1; i < size && variable != all_stripes; ++i) {
        for (unsigned lane = 1; lane < stripes; ++lane) {
            const unsigned bit = 1u << lane;
            if ((variable & bit) == 0 && !equal(rows[0].lines[lane], rows[i].lines[lane])) variable |= bit;
        }
    }
    return variable;
}

template <bool NeedOffsets>
bool collect_patches(const Row* rows, std::size_t size, const std::array<Line, stripes>& defaults,
                     Workspace& work, std::size_t& count) {
    for (std::size_t i = 0; i < size; ++i) {
        if constexpr (NeedOffsets) work.offsets[i] = static_cast<Index>(count);
        const auto& row = rows[i];
        work.packed[i] = row.lines[0];
        work.tags[i] = make_tag(row.lines[0], static_cast<Index>(i));
        for (unsigned lane = 1; lane < stripes; ++lane) {
            if (equal(row.lines[lane], defaults[lane])) continue;
            if (count == work.patches.size()) return false;
            auto& patch = work.patches[count++];
            patch.value = row.lines[lane];
            patch.source = static_cast<Index>(i);
            patch.stripe = lane;
        }
    }
    if constexpr (NeedOffsets) work.offsets[size] = static_cast<Index>(count);
    return true;
}

void radix_tags(Workspace& work, std::size_t size) {
    std::array<std::array<Index, 256>, 4> counts{};
    for (std::size_t i = 0; i < size; ++i) {
        const auto value = static_cast<Index>(work.tags[i] >> 32);
        for (unsigned digit = 0; digit < 4; ++digit) ++counts[digit][(value >> (8 * digit)) & 255];
    }
    auto* source = work.tags.data();
    auto* output = work.alternate_tags.data();
    for (unsigned digit = 0; digit < 4; ++digit) {
        auto& positions = counts[digit];
        Index offset = 0;
        for (auto& count : positions) {
            const auto next = offset + count;
            count = offset;
            offset = next;
        }
        const unsigned shift = 32 + 8 * digit;
        for (std::size_t i = 0; i < size; ++i) output[positions[(source[i] >> shift) & 255]++] = source[i];
        std::swap(source, output);
    }
}

template <bool Stream>
void full_move(Row* rows, std::size_t size, Workspace& work) {
    for (std::size_t i = 0; i < size; ++i) {
        if (i + lookahead < size) {
            const auto& future = rows[source_index(work.tags[i + lookahead])];
            for (const auto& line : future.lines) _mm_prefetch(reinterpret_cast<const char*>(&line), _MM_HINT_T0);
        }
        const auto& source = rows[source_index(work.tags[i])];
        for (unsigned lane = 0; lane < stripes; ++lane) copy_line<Stream>(work.rows[i].lines[lane], source.lines[lane]);
    }
    if constexpr (Stream) {
        _mm_sfence();
        for (std::size_t i = 0; i < size; ++i) {
            for (unsigned lane = 0; lane < stripes; ++lane) copy_line<true>(rows[i].lines[lane], work.rows[i].lines[lane]);
        }
        _mm_sfence();
    } else {
        std::memcpy(rows, work.rows.data(), size * sizeof(Row));
    }
}

void cycle_move(Row* rows, std::size_t size, Tag* tags) {
    for (Index start = 0; start < size; ++start) {
        const Index first = source_index(tags[start]);
        if ((first & visited) != 0 || first == start) continue;
        const Row saved = rows[start];
        Index destination = start;
        for (;;) {
            const Index source = source_index(tags[destination]);
            const auto& row = source == start ? saved : rows[source];
            for (unsigned lane = 0; lane < stripes; ++lane) {
                if (!equal(rows[destination].lines[lane], row.lines[lane])) rows[destination].lines[lane] = row.lines[lane];
            }
            tags[destination] |= visited;
            if (source == start) break;
            destination = source;
        }
    }
}

void prefetch_packed(std::size_t destination, std::size_t size, const Workspace& work) {
    if (destination + lookahead < size) {
        const auto& next = work.packed[source_index(work.tags[destination + lookahead])];
        _mm_prefetch(reinterpret_cast<const char*>(&next), _MM_HINT_T0);
    }
}

void project_move(Row* rows, std::size_t size, Workspace& work, unsigned variable) {
    for (unsigned lane = 0; lane < stripes; ++lane) {
        if ((variable & (1u << lane)) == 0) continue;
        for (std::size_t i = 0; i < size; ++i) work.packed[i] = rows[i].lines[lane];
        for (std::size_t i = 0; i < size; ++i) {
            prefetch_packed(i, size, work);
            copy_line<true>(rows[i].lines[lane], work.packed[source_index(work.tags[i])]);
        }
    }
    _mm_sfence();
}

template <Plan Method, bool Stream>
void patch_move(Row* rows, std::size_t size, Workspace& work, const std::array<Line, stripes>& defaults,
                std::size_t count) {
    for (std::size_t i = 0; i < size; ++i) {
        prefetch_packed(i, size, work);
        const Index source = source_index(work.tags[i]);
        copy_line<Stream>(rows[i].lines[0], work.packed[source]);
        if constexpr (Method == Plan::inverse) work.inverse[source] = static_cast<Index>(i);
        if constexpr (Method == Plan::marked) {
            if (work.offsets[source] != work.offsets[source + 1]) work.inverse[source] = static_cast<Index>(i);
        }
        if constexpr (Method == Plan::gather) {
            for (Index p = work.offsets[i]; p < work.offsets[i + 1]; ++p) {
                const auto lane = work.patches[p].stripe;
                rows[i].lines[lane] = defaults[lane];
            }
            for (Index p = work.offsets[source]; p < work.offsets[source + 1]; ++p) {
                const auto& patch = work.patches[p];
                rows[i].lines[patch.stripe] = patch.value;
            }
        }
    }
    if constexpr (Method != Plan::gather) {
        for (std::size_t i = 0; i < count; ++i) {
            const auto& patch = work.patches[i];
            rows[patch.source].lines[patch.stripe] = defaults[patch.stripe];
        }
        for (std::size_t i = 0; i < count;) {
            const auto source = work.patches[i].source;
            std::size_t destination;
            if constexpr (Method == Plan::search) {
                const auto tag = make_tag(work.packed[source], source);
                destination = std::lower_bound(work.tags.begin(), work.tags.end(), tag) - work.tags.begin();
            } else {
                destination = work.inverse[source];
            }
            do {
                const auto& patch = work.patches[i++];
                rows[destination].lines[patch.stripe] = patch.value;
            } while (i < count && work.patches[i].source == source);
        }
    }
    if constexpr (Stream) _mm_sfence();
}

constexpr bool sparse(Plan plan) {
    return plan == Plan::gather || plan == Plan::inverse || plan == Plan::marked || plan == Plan::search;
}

std::int64_t nanoseconds(Clock::time_point start, Clock::time_point finish) {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(finish - start).count();
}

template <Plan Method, bool Stream>
Sample sort_rows(Row* rows, std::size_t size, Workspace& work) {
    if (size < 2) return {};
    const auto started = Clock::now();
    std::array<Line, stripes> defaults;
    constexpr unsigned all_stripes = (1u << stripes) - 1;
    unsigned variable = all_stripes;
    std::size_t exceptions = 0;
    bool fallback = false;
    if constexpr (sparse(Method)) {
        defaults = choose_templates(rows, size);
        fallback = !collect_patches<Method == Plan::gather || Method == Plan::marked>(rows, size, defaults, work, exceptions);
        if (fallback) extract_tags(rows, size, work.tags.data());
    } else {
        if constexpr (Method == Plan::project) variable = variable_stripes(rows, size);
        extract_tags(rows, size, work.tags.data());
    }
    const auto inspected = Clock::now();
    if constexpr (Method == Plan::radix) radix_tags(work, size);
    else hwy::HWY_NAMESPACE::VQSortStatic(work.tags.data(), size, hwy::SortAscending());
    const auto ordered = Clock::now();
    std::int64_t tail_stores = static_cast<std::int64_t>((stripes - 1) * size);
    if constexpr (Method == Plan::cycle) {
        cycle_move(rows, size, work.tags.data());
        tail_stores = -1;
    } else if constexpr (Method == Plan::project) {
        if (variable == all_stripes) full_move<true>(rows, size, work);
        else {
            project_move(rows, size, work, variable);
            tail_stores = static_cast<std::int64_t>((std::popcount(variable) - 1) * size);
        }
    } else if constexpr (sparse(Method)) {
        if (fallback) full_move<true>(rows, size, work);
        else {
            patch_move<Method, Stream>(rows, size, work, defaults, exceptions);
            tail_stores = static_cast<std::int64_t>(2 * exceptions);
        }
    } else {
        full_move<Stream>(rows, size, work);
    }
    const auto finished = Clock::now();
    return {nanoseconds(started, inspected), nanoseconds(inspected, ordered), nanoseconds(ordered, finished),
            nanoseconds(started, finished), exceptions, fallback, tail_stores};
}

struct Method {
    std::string_view name;
    Sample (*run)(Row*, std::size_t, Workspace&);
};

constexpr std::array methods = {
    Method{"full_cached", sort_rows<Plan::full, false>},
    Method{"full_stream", sort_rows<Plan::full, true>},
    Method{"radix_stream", sort_rows<Plan::radix, true>},
    Method{"cycle_equal", sort_rows<Plan::cycle, false>},
    Method{"constant_projection", sort_rows<Plan::project, true>},
    Method{"sparse_gather_cached", sort_rows<Plan::gather, false>},
    Method{"sparse_gather_stream", sort_rows<Plan::gather, true>},
    Method{"sparse_inverse_cached", sort_rows<Plan::inverse, false>},
    Method{"sparse_inverse_stream", sort_rows<Plan::inverse, true>},
    Method{"sparse_marked_cached", sort_rows<Plan::marked, false>},
    Method{"sparse_marked_stream", sort_rows<Plan::marked, true>},
    Method{"sparse_search_cached", sort_rows<Plan::search, false>},
    Method{"sparse_search_stream", sort_rows<Plan::search, true>},
};

std::uint64_t splitmix(std::uint64_t& state) {
    auto value = (state += 0x9e3779b97f4a7c15ull);
    value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9ull;
    value = (value ^ (value >> 27)) * 0x94d049bb133111ebull;
    return value ^ (value >> 31);
}

void random_line(Line& line, std::uint64_t& state) {
    for (auto& word : line.words) word = splitmix(state);
}

std::vector<Row> generate(std::size_t size, std::string_view shape, std::uint64_t seed) {
    if (shape != "sparse" && shape != "dense" && shape != "constant") throw std::invalid_argument("unknown input shape");
    std::array<Line, stripes> common{};
    for (unsigned lane = 1; lane < stripes; ++lane) random_line(common[lane], seed);
    std::vector<Row> rows(size);
    for (std::size_t i = 0; i < size; ++i) {
        auto& record = rows[i];
        record.lines = common;
        random_line(record.lines[0], seed);
        const auto value = key(record.lines[0]) & (shape == "constant" ? 65535u : 0xffffffffu);
        record.lines[0].words[0] = (Tag{i} << 32) | value;
        for (unsigned lane = 1; lane < stripes; ++lane) {
            const auto choice = splitmix(seed);
            if (shape == "dense" || (shape == "sparse" && (choice & 255u) == 0)) random_line(record.lines[lane], seed);
        }
    }
    return rows;
}

std::vector<Index> stable_order(const std::vector<Row>& rows) {
    std::vector<Index> order(rows.size());
    std::iota(order.begin(), order.end(), Index{0});
    std::stable_sort(order.begin(), order.end(), [&rows](Index left, Index right) {
        return key(rows[left].lines[0]) < key(rows[right].lines[0]);
    });
    return order;
}

void verify(const std::vector<Row>& rows, const std::vector<Row>& original,
            const std::vector<Index>& expected, std::string_view method) {
    for (std::size_t i = 0; i < rows.size(); ++i) {
        if (std::memcmp(&rows[i], &original[expected[i]], sizeof(Row)) != 0) {
            throw std::runtime_error("incorrect row at " + std::to_string(i) + " in " + std::string(method));
        }
    }
}

void fixtures() {
    unsigned calls = 0;
    for (const auto size : {0u, 1u, 2u, 3u, 15u, 31u, 33u, 65u, 129u, 257u, 1031u}) {
        for (const std::string_view shape : {"sparse", "dense", "constant", "sampled_exceptions"}) {
            auto original = generate(size, shape == "sampled_exceptions" ? "constant" : shape, 5701 + size);
            if (shape == "sampled_exceptions" && size != 0) {
                std::uint64_t state = 2909;
                for (const auto i : {0u, size / 2, size - 1}) {
                    for (unsigned lane = 1; lane < stripes; ++lane) random_line(original[i].lines[lane], state);
                }
            }
            const auto expected = stable_order(original);
            Workspace work(size);
            for (const auto method : methods) {
                auto rows = original;
                const auto sample = method.run(rows.data(), size, work);
                verify(rows, original, expected, method.name);
                if (size >= 257 && shape == "dense" && method.name.starts_with("sparse_") && !sample.fallback) {
                    throw std::logic_error("dense fixture did not exercise fallback");
                }
                ++calls;
            }
        }
    }
    std::cout << "Verified " << calls << " fixture calls, including ties, arbitrary lengths and dense fallback.\n";
}

template <class T>
void flush(const std::vector<T>& buffer) {
    const auto* bytes = reinterpret_cast<const char*>(buffer.data());
    const auto length = buffer.size() * sizeof(T);
    for (std::size_t i = 0; i < length; i += 64) _mm_clflushopt(const_cast<char*>(bytes + i));
    if (length != 0) _mm_clflushopt(const_cast<char*>(bytes + length - 1));
}

void pin_thread(unsigned cpu) {
#ifdef _WIN32
    if (cpu >= std::numeric_limits<DWORD_PTR>::digits ||
        !SetThreadAffinityMask(GetCurrentThread(), DWORD_PTR{1} << cpu)) throw std::runtime_error("could not pin CPU");
#else
    if (cpu >= CPU_SETSIZE) throw std::invalid_argument("invalid CPU number");
    cpu_set_t mask;
    CPU_ZERO(&mask);
    CPU_SET(cpu, &mask);
    if (sched_setaffinity(0, sizeof(mask), &mask) != 0) throw std::runtime_error("could not pin CPU");
#endif
}

void measure(std::size_t size, std::string_view shape, std::uint64_t seed) {
    if (size < 2 || size >= visited) throw std::invalid_argument("unsupported benchmark row count");
    const auto original = generate(size, shape, seed);
    const auto expected = stable_order(original);
    std::vector<Row> working(size);
    Workspace work(size);
    std::mt19937_64 random(seed ^ size);
    auto order = methods;
    std::cout << "rows,shape,seed,round,order,method,inspect_ns,sort_ns,move_ns,total_ns,exceptions,fallback,tail_stores,verified\n";
    for (unsigned round = 0; round < warmups + rounds; ++round) {
        std::shuffle(order.begin(), order.end(), random);
        for (std::size_t position = 0; position < order.size(); ++position) {
            const auto method = order[position];
            std::memcpy(working.data(), original.data(), size * sizeof(Row));
            flush(working);
            flush(work.tags);
            flush(work.alternate_tags);
            flush(work.rows);
            flush(work.packed);
            flush(work.patches);
            flush(work.offsets);
            flush(work.inverse);
            _mm_mfence();
            const auto sample = method.run(working.data(), size, work);
            verify(working, original, expected, method.name);
            std::cout << size << ',' << shape << ',' << seed << ',' << round << ',' << position << ',' << method.name
                      << ',' << sample.inspect_ns << ',' << sample.sort_ns << ',' << sample.move_ns << ',' << sample.total_ns
                      << ',' << sample.exceptions << ',' << sample.fallback << ',' << sample.tail_stores << ",true\n";
        }
    }
}

}  // namespace

int main(int argc, char** argv) {
    try {
        if (argc == 2 && std::string_view(argv[1]) == "--verify") {
            fixtures();
            return 0;
        }
        if (argc != 5) throw std::invalid_argument("usage: bench rows shape seed cpu");
        pin_thread(std::stoul(argv[4]));
        measure(std::stoull(argv[1]), argv[2], std::stoull(argv[3]));
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
