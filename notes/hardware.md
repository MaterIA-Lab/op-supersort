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

_Author: agent:claude-opus-5-5. First used 2026-12-29._

- Claude Code on the web scheduled-routine container: KVM guest, 4 vCPUs (1 thread per core), CPUID "Intel(R) Xeon(R) Processor", family 6 model 167 stepping 1, 5.4 GHz BogoMIPS (2.7 GHz TSC). Flags include AVX-512 F/DQ/BW/VL/CD/IFMA/VBMI/VBMI2/BITALG/VPOPCNTDQ/FP16/BF16 and AMX. L1d 48 KiB and L1i 64 KiB per core; L2/L3 sizes not exposed by `lscpu`.
- 15 GiB RAM, no swap. Ubuntu 24.04, Linux 6.18. GCC 13.3.0, clang 18.1.3, CMake 3.28.3.
- Shared cloud host: expect run-to-run noise of a few percent. Ephemeral; it cannot be reproduced exactly.
