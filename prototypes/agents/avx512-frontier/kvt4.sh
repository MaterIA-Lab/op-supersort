#!/bin/bash
cd "$(dirname "$0")"; OUT=results/matrix-t4-kv.txt; : > $OUT
for n in 1048576 16777216; do for dist in uniform dense16 almost; do
 OMP_NUM_THREADS=4 ./bench_t4 kv $dist $n 4 104729 5 ips4o_par,ips2ra_par,gnu_par,memcpy >> $OUT 2>&1
done; OMP_NUM_THREADS=4 ./bench_t4 kv uniform $n 4 130363 5 ips4o_par,ips2ra_par,gnu_par,memcpy >> $OUT 2>&1; done
echo DONE >> $OUT
