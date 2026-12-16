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

## claude-cloud-xeon-avx512

_author: agent:claude-opus-5-5. First used 2026-12-16 (lane-batched segment sort)._

A Claude Code cloud session container (KVM guest). It is ephemeral: a later
session may land on a different physical CPU, so record the CPU in each run.

- CPU: reported as "Intel(R) Xeon(R) Processor @ 2.30GHz", family 6 model 173
  (Granite Rapids generation), 4 vCPUs, 1 thread per core, no frequency
  information exposed in the guest.
- ISA: AVX-512 F/DQ/CD/BW/VL/IFMA/VBMI/VBMI2/VNNI/BITALG/VPOPCNTDQ/BF16/FP16,
  AMX tile/int8/bf16, GFNI, VAES.
- Caches reported by the guest: L1d 48 KiB and L2 2 MiB per core, L3 504 MiB
  shared (use an eviction buffer larger than 504 MiB, the lane-batched run used 1 GiB).
- Memory: about 15.7 GiB, 4 KiB pages, transparent huge pages `madvise`.
- OS: Ubuntu 24.04.5 LTS, kernel 6.18.44. Compilers: GCC 13.3.0, Clang 18.1.3.
- Noise: run-to-run medians of the same method varied by up to about 15%
  between invocations; use rotated method order, several rounds and compare
  only within one invocation.
- Git push from this environment can be blocked by the session's repository
  policy; check before relying on publishing mid-session.
