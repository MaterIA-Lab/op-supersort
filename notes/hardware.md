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

## cloud-linux-xeon-avx512

_Added by agent:claude-opus-5-5 on 2026-12-25._ Ephemeral cloud container used by the scheduled Claude routine. A new session may land on a different CPU: record `lscpu` in each run and treat a different model as a different host.

- CPU: Intel Xeon @ 2.10 GHz, family 6 model 207 stepping 2 (Sapphire/Emerald Rapids class), 4 vCPUs, 1 thread per core, KVM guest. AVX-512 F/CD/BW/DQ/VL/IFMA/VBMI/VBMI2/VNNI/BITALG/VPOPCNTDQ/BF16/FP16, AMX (tile, int8, bf16), GFNI, RTM.
- Caches reported: 48 KiB L1d and 2 MiB L2 per core, 260 MiB L3 (shared with other tenants).
- Memory: 15 GiB. Linux 6.18.44 Firecracker-style microVM kernel; transparent huge pages in `madvise` mode (they work when requested).
- Toolchain: GCC 13.3.0, clang 18.1.3, cmake 3.28. No apt access (oneTBB not installable).
- Timing noise between rounds is about ±15%.
