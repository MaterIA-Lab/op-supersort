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

## cloud-xeon-avx512-4c

Ephemeral Claude Code cloud container used by scheduled Claude runs from 2026-12-21. Each session may land on a different physical node: record the CPU line and flags in every run, and treat a different CPU model as a different host.

- CPU (2026-12-21): `Intel(R) Xeon(R) Processor @ 2.30GHz` under KVM, CPUID family 6 model 167 as exposed by the hypervisor, 4 vCPUs (1 thread per core as exposed), 1 NUMA node. Flags include AVX2, AVX-512 F/DQ/BW/VL/VBMI2/VNNI/BF16/FP16, AMX and GFNI, which match a Sapphire Rapids-class server part.
- Caches reported by the guest: L1d 48 KiB and L2 2 MiB per vCPU, L3 504 MiB "1 instance" (a virtualised value; do not use it to size working sets).
- Memory: 15.7 GiB. Transparent huge pages: `madvise`.
- OS: Ubuntu 24.04.5 LTS, kernel 6.18.44. GCC 13.3.0, Clang 18.1.3, libtbb-dev 2021.11.
- Other tenants may share the node; repeat the measured cells and report spread.
