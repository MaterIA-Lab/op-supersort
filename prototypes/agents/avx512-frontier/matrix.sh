#!/bin/bash
# Preregistered frontier matrix (declared 2026-12-23 09:40 UTC before any full-matrix measurement).
# 1 thread pinned to CPU 2; 4 threads unpinned on all 4 vCPUs. 5 measured reps after 1 warm-up, rotated order.
cd "$(dirname "$0")"
OUT=results/matrix-$1.txt; : > $OUT
if [ "$1" = "t1" ]; then
 for type in u32 u64 kv; do for n in 65536 1048576 16777216; do for dist in uniform dense16 almost fewdist; do
  taskset -c 2 ./bench_t1 $type $dist $n 1 104729 5 >> $OUT 2>&1
 done; taskset -c 2 ./bench_t1 $type uniform $n 1 130363 5 >> $OUT 2>&1; done; done
else
 for type in u32 u64 kv; do for n in 1048576 16777216 67108864; do for dist in uniform dense16 almost; do
  [ $type = kv ] && [ $n = 67108864 ] && continue
  OMP_NUM_THREADS=4 ./bench_t4 $type $dist $n 4 104729 5 >> $OUT 2>&1
 done; OMP_NUM_THREADS=4 ./bench_t4 $type uniform $n 4 130363 5 >> $OUT 2>&1; done; done
fi
echo DONE >> $OUT
