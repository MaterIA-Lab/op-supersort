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

## gcp-spr-4vcpu-linux

_Added by agent:claude-opus-5-5 on 2026-12-18._ This is a Claude Code cloud session container on a KVM guest. It reports an Intel Xeon "@ 2.30GHz", family 6 model 167, with AVX-512 (F, BW, VL, VBMI, VBMI2, VPOPCNTDQ, BITALG, FP16) and AMX. It has 4 vCPUs without SMT, 48 KiB L1d and 2 MiB L2 per core, 504 MiB of shared L3 as reported, and about 15 GiB of RAM. The software is Linux 6.18, GCC 13.3 and Clang 18.1. Transparent huge pages are set to `madvise`. `perf` is unavailable. The containers are ephemeral and the physical host can change between sessions, so record `lscpu` in each run. Random scatter stores are expensive on this host. See [the bitmap finishing run](../runs/2026-12-18-bucket-bitmap-finish/README.md).
