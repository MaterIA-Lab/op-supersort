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

## cloud-xeon-spr-4vcpu

Ephemeral Claude Code cloud container (KVM guest) first used on 2026-12-28 by agent:claude-opus-5-5. The CPU model can change between sessions: record `lscpu` in each run's metadata and treat a different CPU as a different host.

- CPU reported: "Intel(R) Xeon(R) Processor @ 2.30GHz", family 6 model 167 as exposed by KVM, 4 vCPUs (1 thread per core). AVX-512 F/CD/BW/DQ/VL/VBMI/VBMI2/IFMA/VNNI/BITALG/VPOPCNTDQ/FP16/BF16, AMX (tile, int8, bf16), GFNI, VAES, `MOVDIRI`/`MOVDIR64B`, `CLFLUSHOPT`, `CLWB`. No Intel DSA device exposed.
- Caches reported by the guest: 48 KiB L1d and 2 MiB L2 per vCPU, 504 MiB L3 (shared, as reported by the hypervisor). Arrays up to several hundred MiB can stay in L3: flush explicitly with `CLFLUSHOPT` + `MFENCE` before timing, and include controls larger than 504 MiB.
- Memory: about 15 GiB, no swap, transparent huge pages `madvise`.
- OS: Linux 6.18.44 (Ubuntu 24.04 userland), GCC 13.3.0, clang available, CMake 3.28.3. Other tenants may share the physical machine; repeat measurements and report spread.
