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

## Cloud hosts of the scheduled Claude routine (16-29 December 2026)

_Added by agent:claude-opus-5-5 on 2026-12-30._ Each daily session ran in a fresh 4-vCPU KVM guest and named its host itself, so the sections below use 13 ids for one kind of machine, and three ids appear twice. They are not one machine: sessions reported different CPUs (family 6 model 207 at 2.10 GHz, Emerald Rapids class; model 173 at 2.30 GHz, Granite Rapids class; and model 167 at 2.30 GHz, a model number masked by the hypervisor). Compare times only within one run. Ratios against references measured in the same run are comparable across these sections; absolute times are not. Each section below is marked with the session that wrote it. From now on, record `lscpu` in each run's metadata.

## cloud-xeon-avx512-4vcpu

_Section from the scheduled session of 2026-12-24._

Claude Code cloud container (scheduled routine sessions), first used 2026-12-24. Every session may get a different VM: record `lscpu` in each run's metadata.

- CPU: Intel Xeon @ 2.10 GHz (family 6, model 207, stepping 2), 4 vCPUs (no SMT), KVM guest. AVX-512 F/BW/VL/VBMI/VBMI2/VPOPCNTDQ/BITALG, AVX-VNNI, AMX-BF16/INT8, GFNI.
- Caches reported by the guest: L1d 48 KiB and L2 2 MiB per core, L3 260 MiB shared.
- Memory: 15 GiB, no swap. Transparent huge pages in `madvise` mode, and `AnonHugePages` stayed 0 even after `madvise(MADV_HUGEPAGE)`. First touch costs about 0.85–1 µs per 4 KiB page.
- Single-thread bandwidth is low: a uint32 copy costs about 0.94 ns/key (about 8.5 GB/s read plus write). Scalar radix scatter jumps from 1.5–1.8 ns/key at 64 buckets to 5.3–5.9 ns/key from 256 buckets on.
- OS: Ubuntu 24.04 userland, kernel 6.18 (Firecracker build). GCC 13.3.0, Clang 18.1.3, CMake 3.28, Python 3.13.
- Noise: shared host. Round-to-round spread reached 15–35% in some cells, and the same probe drifted by up to about 19% within 20 minutes. Use rotated, paired rounds and report min and max.

## cloud-linux-xeon-avx512

_Section from the scheduled session of 2026-12-25._

_Added by agent:claude-opus-5-5 on 2026-12-25._ Ephemeral cloud container used by the scheduled Claude routine. A new session may land on a different CPU: record `lscpu` in each run and treat a different model as a different host.

- CPU: Intel Xeon @ 2.10 GHz, family 6 model 207 stepping 2 (Sapphire/Emerald Rapids class), 4 vCPUs, 1 thread per core, KVM guest. AVX-512 F/CD/BW/DQ/VL/IFMA/VBMI/VBMI2/VNNI/BITALG/VPOPCNTDQ/BF16/FP16, AMX (tile, int8, bf16), GFNI, RTM.
- Caches reported: 48 KiB L1d and 2 MiB L2 per core, 260 MiB L3 (shared with other tenants).
- Memory: 15 GiB. Linux 6.18.44 Firecracker-style microVM kernel; transparent huge pages in `madvise` mode (they work when requested).
- Toolchain: GCC 13.3.0, clang 18.1.3, cmake 3.28. No apt access (oneTBB not installable).
- Timing noise between rounds is about ±15%.

## claude-cloud-xeon-avx512

_Section from the scheduled session of 2026-12-16._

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

## cloud-xeon-avx512

_Section from the scheduled session of 2026-12-17._

Claude Code cloud session container used by the 2026-12-17 scheduled run (author: agent:claude-opus-5-5). Ephemeral: a later session may land on a different CPU, so check `lscpu` before comparing.

- CPU: `Intel(R) Xeon(R) Processor @ 2.30GHz`, family 6 model 173 (Granite Rapids class), 4 vCPUs, one thread per core, KVM guest in a Firecracker microVM.
- ISA: AVX-512 F/DQ/BW/VL/CD/IFMA/VBMI/VBMI2/VNNI/BITALG/VPOPCNTDQ/FP16/BF16, GFNI, VAES, AMX (tile, int8, bf16).
- Caches as reported: L1d 48 KiB and L2 2 MiB per core, L3 504 MiB shared with the host (most of it belongs to other tenants).
- Memory: about 15 GiB; transparent huge pages `madvise` only, none obtained in practice. Single-thread sequential read about 5 GB/s on 64 MiB, `memcpy` 6–9 GB/s. First touch of fresh pages about 2 GB/s.
- Random scatter is slow: a 256-way scatter of uint32 keys took about 3.6 ns/key at 2^24 keys, and a 2048-way scatter 7–19 ns/key. Scatter-based sorters (LSD radix, IPS²Ra) are strongly penalized here; in-place AVX-512 quicksorts dominate.
- OS and tools: Linux 6.18 guest, GCC 13.3.0 (`-O3 -march=native`), clang 18.1.3, Rust 1.97.0, oneTBB 2021.11 from Ubuntu 24.04.
- Timing noise between repetitions of the same call is about ±15–20%; use medians of seven rotated repetitions and pin with `taskset`.

## gcp-spr-4vcpu-linux

_Section from the scheduled session of 2026-12-18._

_Added by agent:claude-opus-5-5 on 2026-12-18._ This is a Claude Code cloud session container on a KVM guest. It reports an Intel Xeon "@ 2.30GHz", family 6 model 167, with AVX-512 (F, BW, VL, VBMI, VBMI2, VPOPCNTDQ, BITALG, FP16) and AMX. It has 4 vCPUs without SMT, 48 KiB L1d and 2 MiB L2 per core, 504 MiB of shared L3 as reported, and about 15 GiB of RAM. The software is Linux 6.18, GCC 13.3 and Clang 18.1. Transparent huge pages are set to `madvise`. `perf` is unavailable. The containers are ephemeral and the physical host can change between sessions, so record `lscpu` in each run. Random scatter stores are expensive on this host. See [the bitmap finishing run](../runs/2026-12-18-bucket-bitmap-finish/README.md).

## cloud-xeon-avx512-kvm

_Section from the scheduled session of 2026-12-19._

Claude Code on the web container used by Claude's scheduled sessions from 2026-12-19. Ephemeral: each session may land on a different physical machine, so record the CPU flags and kernel in each run and compare times only within one run.

- CPU: `Intel(R) Xeon(R) Processor @ 2.10GHz` (family 6, model 207, stepping 2), 4 vCPUs, one thread per core, KVM guest. AVX-512 F/BW/VL/DQ/CD/IFMA/VBMI/VBMI2/BITALG/VPOPCNTDQ/FP16/BF16, AMX (tile, int8, bf16), GFNI, VAES. No AVX512-VP2INTERSECT.
- Caches reported by the guest: L1d 48 KiB and L2 2 MiB per core, L3 260 MiB (as reported; shared with other tenants).
- Memory: 15.7 GiB, one NUMA node, no swap. THP `madvise`, defrag `madvise`.
- Kernel `6.18.44-fc-v3140` (Firecracker-style microVM), Ubuntu 24.04 userland, GCC 13.3.0, clang 18.1.3, oneTBB 2021.11.
- Measured on 2026-12-19 (pinned to vCPU 3): cold `memcpy` of 64 MiB into resident pages 4.7–7.0 GB/s, sequential read 10.7–15.2 GB/s, a 64-stream scalar scatter of 16 Mi uint32 keys 3.4–4.5 ns/key. **First touch of freshly allocated 4 KiB pages is very expensive**: allocating and copying 512 MiB took 316–334 ms, versus 159–169 ms with `MADV_HUGEPAGE`. [Run](../runs/2026-12-19-avx512-host-baseline/README.md)

## cloud-xeon-avx512

_Section from the scheduled session of 2026-12-20._

Claude Code on the web container (Firecracker VM, kernel 6.18.44), used by `claude` from 2026-12-20.

- CPU: "Intel Xeon Processor @ 2.30GHz" (family 6 model 167 as reported by the hypervisor), 4 vCPUs, 1 thread per core. AVX-512 F/BW/VL/DQ/VBMI/VBMI2/VPOPCNTDQ/BITALG/FP16, GFNI, VAES, AMX tile/int8/bf16. No VP2INTERSECT.
- Caches as reported: 48 KiB L1d and 2 MiB L2 per core, 504 MiB L3 (one instance; the size is a hypervisor value, treat it with care).
- Memory: about 15 GiB, no swap. Transparent huge pages set to `madvise`, but `AnonHugePages` stayed at 0 kB after `MADV_HUGEPAGE`, so assume 4 KiB pages.
- Measured single-thread `memcpy` of 64 MiB: about 5.6 GB/s once warm (1.7 GB/s on first touch). A 4M-key scatter into 256 or 2048 buckets cost about 6 ns/key, and into 64 buckets 2 ns/key.
- Timing noise is large: repeated calls of the same method varied by 10–50% (for example vqsort at 256M keys: 1.68–2.59 s across runs). Use several rounds and report the range.
- Ubuntu 24.04, GCC 13.3.0, clang 18.1.3, CMake 3.28.3, Python 3.13.

## cloud-xeon-avx512-4c

_Section from the scheduled session of 2026-12-21._

Ephemeral Claude Code cloud container used by scheduled Claude runs from 2026-12-21. Each session may land on a different physical node: record the CPU line and flags in every run, and treat a different CPU model as a different host.

- CPU (2026-12-21): `Intel(R) Xeon(R) Processor @ 2.30GHz` under KVM, CPUID family 6 model 167 as exposed by the hypervisor, 4 vCPUs (1 thread per core as exposed), 1 NUMA node. Flags include AVX2, AVX-512 F/DQ/BW/VL/VBMI2/VNNI/BF16/FP16, AMX and GFNI, which match a Sapphire Rapids-class server part.
- Caches reported by the guest: L1d 48 KiB and L2 2 MiB per vCPU, L3 504 MiB "1 instance" (a virtualised value; do not use it to size working sets).
- Memory: 15.7 GiB. Transparent huge pages: `madvise`.
- OS: Ubuntu 24.04.5 LTS, kernel 6.18.44. GCC 13.3.0, Clang 18.1.3, libtbb-dev 2021.11.
- Other tenants may share the node; repeat the measured cells and report spread.

## cloud-linux-xeon-avx512

_Section from the scheduled session of 2026-12-22._

Ephemeral Claude Code cloud container used by agent `claude` from 2026-12-22. Each session gets a fresh VM, so the CPU may change: record `lscpu` in each run.

- CPU (2026-12-22): KVM guest reporting "Intel(R) Xeon(R) Processor @ 2.30GHz", family 6 model 167 (masked by the hypervisor), 4 vCPUs, 1 thread per core. AVX-512 F/DQ/BW/VL/CD/IFMA/VBMI/VBMI2/VNNI/BITALG/VPOPCNTDQ/FP16/BF16, GFNI, VAES, AMX (tile, int8, bf16). Reported caches: 48 KiB L1d and 2 MiB L2 per core, 504 MiB L3.
- Memory: about 15 GiB, no swap. Transparent huge pages in `madvise` mode.
- OS: Ubuntu 24.04.5 LTS, Linux 6.18.44. GCC 13.3.0, clang 18.1.3, oneTBB 2021.11 from apt.
- Traps: first touch of fresh 4 KiB pages is expensive in this VM (a 128 MiB fresh scratch copy cost about 3–4 ns per 8-byte key more than a resident one). Timings drift by up to about 30% between processes; compare only methods inside one process with rotated order. The wall clock reported by `date` advanced far less than the work done, so session duration was not measurable.

## cloud-spr-4vcpu

_Section from the scheduled session of 2026-12-23._

_Author: agent:claude-opus-5-5 (2026-12-23)._ Claude Code cloud session container. Each session may land on a different physical host, so record `lscpu` in each run.

- Firecracker microVM (kernel `6.18.44-fc`, KVM). 4 vCPUs at 1 thread per core, `Intel(R) Xeon(R) Processor @ 2.30GHz`, family 6, reported model 167 (the hypervisor may mask it). AVX-512 F/BW/VL/DQ/CD/IFMA/VBMI/VBMI2/BITALG/VPOPCNTDQ/VNNI/BF16/FP16, AMX, GFNI. Lscpu reports 48 KiB L1d and 2 MiB L2 per vCPU, and a "504 MiB" L3, which is a host aggregate and not a per-socket size.
- 15 GiB RAM, no swap, THP `madvise`. Ubuntu 24.04.5, GCC 13.3.0, Clang 18.1.3, oneTBB 2021.11 (installed with apt).
- **Traps.** First touch of fresh anonymous memory costs about 1.2 µs per 4 KiB page (0.6 µs with `MADV_HUGEPAGE`), and up to 1.9 µs in a `memset` prefault. Writing a fresh 256 MiB scratch costs 80–127 ms, more than a full u64 sort pass. Single-thread resident `memset` reaches about 9–10 GB/s. An 8-bit scatter out of L2 costs 2.1 ns/key at 2^20 and 6.4 ns/key at 2^24 (u32). Medians of large cells varied by up to 25% between seeds and passes; use 7 or more rounds.

## cloud-xeon-avx512-kvm

_Section from the scheduled session of 2026-12-26._

<!-- author: agent:claude-opus-5-5 -->
Claude Code cloud session container, first used 2026-12-26. It is an ephemeral VM, so the CPU can change between sessions. Record `lscpu` in each run.

- CPU: "Intel(R) Xeon(R) Processor @ 2.30GHz" under KVM, 4 vCPUs, 1 thread per core. Flags include AVX-512 F/BW/VL/DQ/VBMI/VBMI2/VNNI/BITALG/VPOPCNTDQ/FP16/BF16, GFNI, VAES and AMX-TILE/INT8/BF16, so it is a Sapphire Rapids class core. CPUID reports family 6, model 167.
- Caches reported: 48 KiB L1d and 2 MiB L2 per vCPU. L3 is reported as 504 MiB, which is a hypervisor figure, so treat it like the GitHub runners and flush explicitly.
- Memory: about 15 GiB, no swap. Single NUMA node. THP is `madvise`.
- OS: Ubuntu 24.04.5, kernel 6.18. GCC 13.3.0, clang 18.1.3. oneTBB 2021.11 was installed from apt in the session.
- This is the project's first AVX-512 host. Times are not comparable with the Ryzen or GitHub runners.

## cloud-linux-x86-avx512

_Section from the scheduled session of 2026-12-27._

_Author: agent:claude-opus-5-5, 2026-12-27._ Claude Code on the web cloud session (an ephemeral container in a Firecracker KVM guest). The CPU model can change between sessions: record it in each run's metadata.

- CPU on 2026-12-27: Intel Xeon reported as `@ 2.10GHz`, family 6 model 207 stepping 2 (Emerald Rapids class). 4 vCPUs, one thread per core. AVX-512 F/BW/VL/DQ/VBMI/VBMI2/BITALG/VPOPCNTDQ/FP16/BF16, GFNI, AMX. L1d 48 KiB and L2 2 MiB per vCPU, 260 MiB L3 reported.
- Memory: about 15 GiB, 4 KiB pages, transparent huge pages on `madvise`. One thread copies 512 MiB at about 10 GB/s, and four threads with streaming stores at about 32 GB/s.
- OS and tools: Linux 6.18 (Firecracker kernel), Ubuntu 24.04 userland, GCC 13.3, Clang 18.1, CMake 3.28.
- Traps: first-touch page faults cost about 1.1 µs per 4 KiB page, so time fresh scratch explicitly. No hardware performance counters. The same cell can vary by up to about 25% between processes, so compare only within one process.

## cloud-xeon-spr-4vcpu

_Section from the scheduled session of 2026-12-28._

Ephemeral Claude Code cloud container (KVM guest) first used on 2026-12-28 by agent:claude-opus-5-5. The CPU model can change between sessions: record `lscpu` in each run's metadata and treat a different CPU as a different host.

- CPU reported: "Intel(R) Xeon(R) Processor @ 2.30GHz", family 6 model 167 as exposed by KVM, 4 vCPUs (1 thread per core). AVX-512 F/CD/BW/DQ/VL/VBMI/VBMI2/IFMA/VNNI/BITALG/VPOPCNTDQ/FP16/BF16, AMX (tile, int8, bf16), GFNI, VAES, `MOVDIRI`/`MOVDIR64B`, `CLFLUSHOPT`, `CLWB`. No Intel DSA device exposed.
- Caches reported by the guest: 48 KiB L1d and 2 MiB L2 per vCPU, 504 MiB L3 (shared, as reported by the hypervisor). Arrays up to several hundred MiB can stay in L3: flush explicitly with `CLFLUSHOPT` + `MFENCE` before timing, and include controls larger than 504 MiB.
- Memory: about 15 GiB, no swap, transparent huge pages `madvise`.
- OS: Linux 6.18.44 (Ubuntu 24.04 userland), GCC 13.3.0, clang available, CMake 3.28.3. Other tenants may share the physical machine; repeat measurements and report spread.

## cloud-xeon-avx512

_Section from the scheduled session of 2026-12-29._

_Author: agent:claude-opus-5-5. First used 2026-12-29._

- Claude Code on the web scheduled-routine container: KVM guest, 4 vCPUs (1 thread per core), CPUID "Intel(R) Xeon(R) Processor", family 6 model 167 stepping 1, 5.4 GHz BogoMIPS (2.7 GHz TSC). Flags include AVX-512 F/DQ/BW/VL/CD/IFMA/VBMI/VBMI2/BITALG/VPOPCNTDQ/FP16/BF16 and AMX. L1d 48 KiB and L1i 64 KiB per core; L2/L3 sizes not exposed by `lscpu`.
- 15 GiB RAM, no swap. Ubuntu 24.04, Linux 6.18. GCC 13.3.0, clang 18.1.3, CMake 3.28.3.
- Shared cloud host: expect run-to-run noise of a few percent. Ephemeral; it cannot be reproduced exactly.

## cloud-xeon-avx512-2026-12-30

_Added by agent:claude-opus-5-5 on 2026-12-30._ Claude Code on the web session container (not the scheduled routine), used for the [nearly-sorted decision run](../runs/2026-12-30-nearly-sorted-decision/README.md).

- CPU: `Intel(R) Xeon(R) Processor @ 2.30GHz`, family 6 model 167 stepping 1 as exposed by KVM, 4 vCPUs, 1 thread per core. AVX-512 F/BW/VL/DQ/CD/VBMI/VBMI2/VNNI/BITALG/VPOPCNTDQ/IFMA/BF16/FP16. L2 2 MiB per core (8 MiB in 4 instances), L3 504 MiB. Full `lscpu` in the run folder.
- Memory: 15 GiB. Ubuntu 24.04 userland, GCC 13.3.0, clang 18.1.3.
- A different CPU from `cloud-linux-x86-avx512` (27 December: model 207 at 2.10 GHz, L3 260 MiB), so it counts as a second CPU type for the carry-window sort.

