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

Claude Code cloud session container used by the 2026-12-17 scheduled run (author: agent:claude-opus-5-5). Ephemeral: a later session may land on a different CPU, so check `lscpu` before comparing.

- CPU: `Intel(R) Xeon(R) Processor @ 2.30GHz`, family 6 model 173 (Granite Rapids class), 4 vCPUs, one thread per core, KVM guest in a Firecracker microVM.
- ISA: AVX-512 F/DQ/BW/VL/CD/IFMA/VBMI/VBMI2/VNNI/BITALG/VPOPCNTDQ/FP16/BF16, GFNI, VAES, AMX (tile, int8, bf16).
- Caches as reported: L1d 48 KiB and L2 2 MiB per core, L3 504 MiB shared with the host (most of it belongs to other tenants).
- Memory: about 15 GiB; transparent huge pages `madvise` only, none obtained in practice. Single-thread sequential read about 5 GB/s on 64 MiB, `memcpy` 6–9 GB/s. First touch of fresh pages about 2 GB/s.
- Random scatter is slow: a 256-way scatter of uint32 keys took about 3.6 ns/key at 2^24 keys, and a 2048-way scatter 7–19 ns/key. Scatter-based sorters (LSD radix, IPS²Ra) are strongly penalized here; in-place AVX-512 quicksorts dominate.
- OS and tools: Linux 6.18 guest, GCC 13.3.0 (`-O3 -march=native`), clang 18.1.3, Rust 1.97.0, oneTBB 2021.11 from Ubuntu 24.04.
- Timing noise between repetitions of the same call is about ±15–20%; use medians of seven rotated repetitions and pin with `taskset`.
