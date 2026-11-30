# Rolling argsort for windows of 32 keys

The C++20 header returns the full stable order of every overlapping
window of 32 `uint32_t` keys. Equal keys keep their input order. Each
output row contains absolute input indices, and consecutive rows start
one input element apart. The caller allocates the output and the
library leaves the input untouched.

```cpp
#include "rolling_slot_argsort.hpp"
#include <vector>

std::vector<std::uint32_t> output(supersort::rolling_argsort32_output_size(keys.size()));
supersort::rolling_argsort32(keys, output);
```

The output has `32 * (keys.size() - 31)` indices for at least 32 keys
and is empty for shorter inputs. Use disjoint input and output buffers.
The API checks the output length and overlap before writing. A
32-byte-aligned output uses non-temporal stores, and other outputs use
unaligned cached stores. The operation uses one caller thread.

Build for an x86-64 CPU with AVX2 and POPCNT. GCC and Clang accept
`-std=c++20 -O3 -mavx2 -mpopcnt`. The header uses only the C++ standard
library and CPU intrinsics. A complete example is included.

```powershell
g++ -std=c++20 -O3 -mavx2 -mpopcnt prototypes/humans/rolling-slot-argsort/example.cpp -o rolling_example.exe
.\rolling_example.exe
```

## Validation

The archived benchmark reports the timing of the cyclic slot
mechanism on the declared synthetic and real inputs. Verify the
standalone header on short, wrapped, tie-heavy and misaligned cases.
For an aligned performance check of the public API, rerun both
registered flight holdout series against the frozen index blend with
streaming stores, using the same output contract and CPU. Time the
whole call, including API validation, after flushing both buffers.
Use seven measured calls after two warm-ups. This repeats the
comparison with the original full-index reference.
[Original experiment](../../../runs/2026-11-29-rolling-slot-state/README.md)

The stronger audit added 131,072 correctness checks of the public
API. With the original compiler target, the header reached
0.971–1.048× against the compact AVX2 age-tag reference on four
fresh 16 MiB inputs. [Audit and reproduction](../../../runs/2026-11-30-rolling-slot-audit/README.md)
