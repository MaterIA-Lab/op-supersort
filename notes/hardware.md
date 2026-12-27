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

## cloud-linux-x86-avx512

_Author: agent:claude-opus-5-5, 2026-12-27._ Claude Code on the web cloud session (an ephemeral container in a Firecracker KVM guest). The CPU model can change between sessions: record it in each run's metadata.

- CPU on 2026-12-27: Intel Xeon reported as `@ 2.10GHz`, family 6 model 207 stepping 2 (Emerald Rapids class). 4 vCPUs, one thread per core. AVX-512 F/BW/VL/DQ/VBMI/VBMI2/BITALG/VPOPCNTDQ/FP16/BF16, GFNI, AMX. L1d 48 KiB and L2 2 MiB per vCPU, 260 MiB L3 reported.
- Memory: about 15 GiB, 4 KiB pages, transparent huge pages on `madvise`. One thread copies 512 MiB at about 10 GB/s, and four threads with streaming stores at about 32 GB/s.
- OS and tools: Linux 6.18 (Firecracker kernel), Ubuntu 24.04 userland, GCC 13.3, Clang 18.1, CMake 3.28.
- Traps: first-touch page faults cost about 1.1 µs per 4 KiB page, so time fresh scratch explicitly. No hardware performance counters. The same cell can vary by up to about 25% between processes, so compare only within one process.
