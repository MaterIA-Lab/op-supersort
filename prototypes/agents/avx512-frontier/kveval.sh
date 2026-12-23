#!/bin/bash
# Preregistered KV composite evaluation (protocol section 3). Fresh seeds 524287, 6700417.
cd "$(dirname "$0")"; OUT=results/kv-eval.txt; : > $OUT
M=xss_soa,ips2ra,ips4o,vqsort,tag_gather,msd_tag
for n in 1048576 16777216; do
 for s in 524287 6700417; do taskset -c 2 ./bench_t1 kv uniform $n 1 $s 7 $M >> $OUT 2>&1; done
 for d in dense16 almost fewdist; do taskset -c 2 ./bench_t1 kv $d $n 1 524287 7 $M >> $OUT 2>&1; done
done; echo DONE >> $OUT
