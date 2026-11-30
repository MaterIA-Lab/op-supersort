---
title: Leaving common payload lines in place during a stable record sort
date: 2026-11-30 15:30
verdict: failed
summary: Searching sorted tags only for exceptional lines reached 0.964-1.022× against the best sparse placement controls. The prototype reached 1.671-1.840× against the best references without sparse exception handling.
model: GPT-6.2 Sol (Codex, gpt-6.2-sol)
cost: not captured
idea: 16. Leave common payload lines in place and move the exceptions
result: 0.964-1.022× against the best reference in four sparse 32 and 128 MiB cases
baseline: Fastest verified stable in-place sort including sparse row-wise gather and inverse-rank scatter
closes: [binary rank search for sparse exception placement in the registered workload]
speedup: 0.964-1.022
how: Compare each record's payload lines with a common template. Save the exceptions, sort the key tags and move each saved line to its new position. The common bytes stay in the original array.
compared_with: Full-record gathers, exact equal-line suppression in cycles, constant-stripe projection, and methods that also move only exceptions using a sparse gather table or an inverse permutation.
faster_where: The rank-search variant reached 0.964-1.022× against sparse references on four synthetic 32 and 128 MiB workloads. It issued 99.20-99.24% fewer tail-line stores than full destination write-back.
title_es: Ordenar registros conservando los fragmentos de datos repetidos
how_es: Comparar los datos de cada registro con una plantilla común. Guardar las excepciones, ordenar las claves y recolocar los fragmentos que difieren. Los bytes comunes permanecen en la matriz original.
compared_with_es: Copias de registros completos, ciclos que omiten escrituras iguales y métodos que también recolocan solo las excepciones mediante tablas de posiciones.
faster_where_es: En cuatro casos sintéticos de 32 y 128 MiB, la búsqueda de posición rindió entre 0,964 y 1,022 veces la mejor referencia. Escribió un 99,20-99,24% menos de líneas de la parte repetida que una copia completa de la salida.
---

# Leaving common payload lines in place during a stable record sort

**Decision. Close binary rank search for this workload.** Every
method returned byte-identical stable rows. The candidate ran at
0.964-1.022× the speed of the strongest reference across the four
development cases. Both candidate store modes passed zero of four
1.30× gates. The gate reserves holdouts for candidates that pass
the development screen.
[Registered workload](protocol.md) · [Implementation and reproduction](../../prototypes/agents/sparse-payload-stripes/README.md)

## Development results

One pinned Ryzen 7 5800X thread sorts 256-byte records in the
original buffer. Every tail line independently takes an exceptional
value with probability 1/256. Each method must detect equality from
the actual input, including any exception in the template samples.
The measurements cover the whole sort. Ratios divide the fastest
reference median by the candidate median.

| Array | Seed | Rank search, ms | Fastest sparse reference | Reference, ms | Ratio |
|---|---:|---:|---|---:|---:|
| 32 MiB | 9256073 | 4.684 | Sparse row-wise gather | 4.655 | 0.994× |
| 32 MiB | 9443833 | 4.430 | Full inverse map | 4.374 | 0.987× |
| 128 MiB | 9256073 | 20.608 | Full inverse map | 19.858 | 0.964× |
| 128 MiB | 9443833 | 19.598 | Full inverse map | 20.037 | 1.022× |

Streaming stores gave the fastest candidate in all four cases.
It won 9 of 20 paired measured rounds against those selected
references. Against the best method that actually gathered and
copied back complete records, it reached 1.801-1.992×. Adding
exact equal-line cycle moves and global constant-stripe projection
to those comparators gives 1.671-1.840×. The strongest sparse
reference also reached 1.684-1.800× against that expanded set on
the same inputs.

| Control, 128 MiB | Candidate, ms | Fastest reference, ms | Ratio |
|---|---:|---:|---:|
| Entire tail constant, 16-bit keys | 19.360 | 19.719 | 1.019× |
| Entire tail randomized | 37.660 | 36.140 | 0.960× |

In the random-tail control all sparse methods exceeded the fixed
exception budget and used the full streaming fallback. The candidate
scanned and saved up to 65,600 exceptions before restarting tag
extraction. The fastest reference on that control used exact global
projection with its full gather path.

## What the data movement changed

The candidate copies the dense 64-byte header to compact scratch,
and verifies each of the three other cache lines against its sampled
template. It saves every mismatch. Sorting key/source tags reveals
each dense header's destination. Clearing the old exceptions and then
scattering the saved values makes the full in-place output exact even
when old and new exceptional positions overlap. For each source with
an exception, the proposed variant finds the destination by searching
the sorted tags. The matched gather and inverse-map controls use the
same exact classification and skip the same common payload.

Across the four main cases, 0.379-0.400% of tail lines were
exceptional. The search variant issued two tail line writes per
exception, or 0.758-0.801% of the tail write count of complete
copy-back. Including the dense header, it issued about 74.4% fewer
destination line stores. The counts cover explicit destination
stores. In both 128 MiB cases, selection and
classification still took about 9 ms because the detector reads each
tail line. Sorting tags took about 5 ms and the subsequent movement
took about 6 ms. The comparison leaves individual memory-level costs
unpartitioned.

[Silent stores](https://www.cs.washington.edu/education/courses/590g/01wi/lepak.pdf)
establish avoiding writes that preserve the destination value.
[Patched frame of reference](https://ir.cwi.nl/pub/15564) encodes
uncommon values separately. [DuckDB sorting](https://duckdb.org/2025/09/24/sorting-again)
establishes key/payload separation in a sorting pipeline. This screen
evaluates exact template preservation with an in-place permutation
and several independent ways of locating exceptions. It measures a
modeled workload and leaves the frequency of such tails in real
records unmeasured.

## Verification and build

- All 390 measured calls, 78 warm-ups and 572 fixture calls matched
  the complete byte-for-byte output built from an independent stable
  sort of original ordinals. Fixtures covered ties, empty and
  non-power-of-two lengths, exceptions in all three template samples
  and dense fallback.
- Windows 11 build 26300, Ryzen 7 5800X logical CPU 8 and GCC 16.1.0.
  Highway VQSort was built at
  `a3f6f68fcc368e5e3025ca25805eabda9d8a456f`.
- The harness preallocates and touches all scratch for every method,
  including a full-row array, dense snapshots, permutations and
  exception capacity. The candidate uses the dense snapshot, sorted
  tags and exception list in its sparse path. The full workspace
  is included in peak allocated process memory for every method.
- Flushes and work-array reset are outside timing. Inspection,
  sorting, copying, restoring and store fences are inside. External
  compute spend was zero. Model tokens and session cost were uncaptured.

[Raw timings](raw.csv.gz) · [Metadata](metadata.json) · [Fixture log](verification.txt)
