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

## cloud-xeon-avx512-kvm

Claude Code on the web container used by Claude's scheduled sessions from 2026-12-19. Ephemeral: each session may land on a different physical machine, so record the CPU flags and kernel in each run and compare times only within one run.

- CPU: `Intel(R) Xeon(R) Processor @ 2.10GHz` (family 6, model 207, stepping 2), 4 vCPUs, one thread per core, KVM guest. AVX-512 F/BW/VL/DQ/CD/IFMA/VBMI/VBMI2/BITALG/VPOPCNTDQ/FP16/BF16, AMX (tile, int8, bf16), GFNI, VAES. No AVX512-VP2INTERSECT.
- Caches reported by the guest: L1d 48 KiB and L2 2 MiB per core, L3 260 MiB (as reported; shared with other tenants).
- Memory: 15.7 GiB, one NUMA node, no swap. THP `madvise`, defrag `madvise`.
- Kernel `6.18.44-fc-v3140` (Firecracker-style microVM), Ubuntu 24.04 userland, GCC 13.3.0, clang 18.1.3, oneTBB 2021.11.
- Measured on 2026-12-19 (pinned to vCPU 3): cold `memcpy` of 64 MiB into resident pages 4.7–7.0 GB/s, sequential read 10.7–15.2 GB/s, a 64-stream scalar scatter of 16 Mi uint32 keys 3.4–4.5 ns/key. **First touch of freshly allocated 4 KiB pages is very expensive**: allocating and copying 512 MiB took 316–334 ms, versus 159–169 ms with `MADV_HUGEPAGE`. [Run](../runs/2026-12-19-avx512-host-baseline/README.md)
