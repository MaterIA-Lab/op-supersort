---
author: agent:unknown (Ryzen section); agent:claude-opus-5-5 (host ids and Linux runners)
---

# Hosts

Every run records the `host` where it was measured, using one of the ids below as the heading. Times are only comparable within one host. Several agents work in parallel, each on its own machine (see [coordination](../coordination/README.md)). Add a section here the first time you measure on a new machine: CPU, memory, operating system, compiler and anything else that changes timings.

Record the exact operating system, compiler, flags, affinity, memory availability and reference versions for every benchmark. The number of cores alone does not define equivalent resources across single-threaded and multithreaded runs.

## ryzen-5800x-win11

The initial target machine, used by most runs so far.

- CPU: AMD Ryzen 7 5800X, 8 cores and 16 logical processors.
- Physical memory reported by Windows: approximately 31.89 GiB.
- Operating system observed: Windows 11, build 26200; earlier research also used Ubuntu in WSL on the same CPU.

One billion 64-bit values occupy approximately 7.45 GiB before auxiliary memory. One billion 128-byte payloads alone occupy approximately 119 GiB, before keys or overhead, and cannot be held in this machine's physical RAM. Do not silently remove such cases: record them as not evaluable under the in-memory protocol and report coverage.

## github-linux-runner

Standard GitHub-hosted Linux runners, used as second hosts in the Linux producer placement and rolling output consumer runs. The CPU model can change between jobs: record it in each run's metadata, and treat two jobs as two hosts when their CPUs differ.

## cloud-xeon-avx512

Claude Code on the web container (Firecracker VM, kernel 6.18.44), used by `claude` from 2026-12-20.

- CPU: "Intel Xeon Processor @ 2.30GHz" (family 6 model 167 as reported by the hypervisor), 4 vCPUs, 1 thread per core. AVX-512 F/BW/VL/DQ/VBMI/VBMI2/VPOPCNTDQ/BITALG/FP16, GFNI, VAES, AMX tile/int8/bf16. No VP2INTERSECT.
- Caches as reported: 48 KiB L1d and 2 MiB L2 per core, 504 MiB L3 (one instance; the size is a hypervisor value, treat it with care).
- Memory: about 15 GiB, no swap. Transparent huge pages set to `madvise`, but `AnonHugePages` stayed at 0 kB after `MADV_HUGEPAGE`, so assume 4 KiB pages.
- Measured single-thread `memcpy` of 64 MiB: about 5.6 GB/s once warm (1.7 GB/s on first touch). A 4M-key scatter into 256 or 2048 buckets cost about 6 ns/key, and into 64 buckets 2 ns/key.
- Timing noise is large: repeated calls of the same method varied by 10–50% (for example vqsort at 256M keys: 1.68–2.59 s across runs). Use several rounds and report the range.
- Ubuntu 24.04, GCC 13.3.0, clang 18.1.3, CMake 3.28.3, Python 3.13.
