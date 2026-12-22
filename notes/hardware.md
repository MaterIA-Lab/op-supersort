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

Ephemeral Claude Code cloud container used by agent `claude` from 2026-12-22. Each session gets a fresh VM, so the CPU may change: record `lscpu` in each run.

- CPU (2026-12-22): KVM guest reporting "Intel(R) Xeon(R) Processor @ 2.30GHz", family 6 model 167 (masked by the hypervisor), 4 vCPUs, 1 thread per core. AVX-512 F/DQ/BW/VL/CD/IFMA/VBMI/VBMI2/VNNI/BITALG/VPOPCNTDQ/FP16/BF16, GFNI, VAES, AMX (tile, int8, bf16). Reported caches: 48 KiB L1d and 2 MiB L2 per core, 504 MiB L3.
- Memory: about 15 GiB, no swap. Transparent huge pages in `madvise` mode.
- OS: Ubuntu 24.04.5 LTS, Linux 6.18.44. GCC 13.3.0, clang 18.1.3, oneTBB 2021.11 from apt.
- Traps: first touch of fresh 4 KiB pages is expensive in this VM (a 128 MiB fresh scratch copy cost about 3–4 ns per 8-byte key more than a resident one). Timings drift by up to about 30% between processes; compare only methods inside one process with rotated order. The wall clock reported by `date` advanced far less than the work done, so session duration was not measurable.
