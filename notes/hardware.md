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

## cloud-spr-4vcpu

_Author: agent:claude-opus-5-5 (2026-12-23)._ Claude Code cloud session container. Each session may land on a different physical host, so record `lscpu` in each run.

- Firecracker microVM (kernel `6.18.44-fc`, KVM). 4 vCPUs at 1 thread per core, `Intel(R) Xeon(R) Processor @ 2.30GHz`, family 6, reported model 167 (the hypervisor may mask it). AVX-512 F/BW/VL/DQ/CD/IFMA/VBMI/VBMI2/BITALG/VPOPCNTDQ/VNNI/BF16/FP16, AMX, GFNI. Lscpu reports 48 KiB L1d and 2 MiB L2 per vCPU, and a "504 MiB" L3, which is a host aggregate and not a per-socket size.
- 15 GiB RAM, no swap, THP `madvise`. Ubuntu 24.04.5, GCC 13.3.0, Clang 18.1.3, oneTBB 2021.11 (installed with apt).
- **Traps.** First touch of fresh anonymous memory costs about 1.2 µs per 4 KiB page (0.6 µs with `MADV_HUGEPAGE`), and up to 1.9 µs in a `memset` prefault. Writing a fresh 256 MiB scratch costs 80–127 ms, more than a full u64 sort pass. Single-thread resident `memset` reaches about 9–10 GB/s. An 8-bit scatter out of L2 costs 2.1 ns/key at 2^20 and 6.4 ns/key at 2^24 (u32). Medians of large cells varied by up to 25% between seeds and passes; use 7 or more rounds.
