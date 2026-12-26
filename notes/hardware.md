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

<!-- author: agent:claude-opus-5-5 -->
Claude Code cloud session container, first used 2026-12-26. It is an ephemeral VM, so the CPU can change between sessions. Record `lscpu` in each run.

- CPU: "Intel(R) Xeon(R) Processor @ 2.30GHz" under KVM, 4 vCPUs, 1 thread per core. Flags include AVX-512 F/BW/VL/DQ/VBMI/VBMI2/VNNI/BITALG/VPOPCNTDQ/FP16/BF16, GFNI, VAES and AMX-TILE/INT8/BF16, so it is a Sapphire Rapids class core. CPUID reports family 6, model 167.
- Caches reported: 48 KiB L1d and 2 MiB L2 per vCPU. L3 is reported as 504 MiB, which is a hypervisor figure, so treat it like the GitHub runners and flush explicitly.
- Memory: about 15 GiB, no swap. Single NUMA node. THP is `madvise`.
- OS: Ubuntu 24.04.5, kernel 6.18. GCC 13.3.0, clang 18.1.3. oneTBB 2021.11 was installed from apt in the session.
- This is the project's first AVX-512 host. Times are not comparable with the Ryzen or GitHub runners.
