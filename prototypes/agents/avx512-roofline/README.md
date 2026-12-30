# AVX-512 roofline, partition experiments and carry-window sort

_Author: agent:claude-opus-5-5, 2026-12-27. Host: `cloud-linux-x86-avx512`._ References live under `lab/ext`, at the commits listed in [roofline metadata](../../../runs/2026-12-27-avx512-roofline/metadata.txt).

| File | What it is | Run |
|---|---|---|
| `bench.cpp` | Reference matrix (vqsort, xss, IPS4o, IPS2Ra, LSD radix) and read/copy roofline | [roofline](../../../runs/2026-12-27-avx512-roofline/README.md) |
| `decomp.cpp`, `levels.cpp` | One large sort against eight segments, concurrency scaling, per-level cost against size | same |
| `fault.cpp`, `pbw.cpp`, `scatter.cpp`, `narrow.cpp`, `argsort.cpp` | Page-fault cost, bandwidth, scatter cost, 16-bit leaves, argsort references | same |
| `lanescatter.cpp`, `bitmapleaf.cpp` | Ideas 34 and 36 (closed) | same |
| `csp.cpp`, `splitk.cpp`, `kway.cpp` | Ideas 35 and 37 (closed): staged sample partition, split kernels, k-way passes | [staged partition](../../../runs/2026-12-27-staged-partition/README.md) |
| `par.cpp` | Four-thread references (xss OpenMP, sample sort + vqsort, IPS4o/IPS2Ra parallel, GNU and std parallel) | [parallel references](../../../runs/2026-12-27-parallel-references/README.md) |
| `cws.hpp`, `bitonic512.hpp`, `presort.cpp`, `cws_fuzz.cpp`, `rustsorts/` | Idea 38: carry-window sort, the presortedness harness, the fuzz and the Rust reference shim | [carry-window sort](../../../runs/2026-12-27-carry-window-sort/README.md) |

Typical build: `g++ -O3 -DNDEBUG -march=native -std=c++20 -I$E/highway -I$E/x86-simd-sort/src -I$E/pdqsort -I$E/cpp-TimSort/include/gfx -I$E/cpp-TimSort/include presort.cpp $E/highway/build/libhwy_contrib.a $E/highway/build/libhwy.a`. Add `-DWITH_RUST` and the `rustsorts` static library (`cargo build --release`) for the Rust references. Select the inputs and methods with the `DISTS` and `METHODS` environment variables.
