#!/bin/bash
# Usage: run_holdout_var.sh <bench_var-binary> <out.txt>   (author: agent:claude-opus-5-5)
B=$1; OUT=$2; : > $OUT
for seed in 104729 130363; do
 for d in u64 geo16 r16 deg; do
  for cfg in "0 2048" "0 8192" "1 8192" "1 32768"; do
   set -- $cfg
   INS_MAX=8 PF_ROWS=16 PF_HINT=$1 PF_BYTES=$2 $B $d 134217728 $seed 7 2 >> $OUT || echo "FAIL $d $seed" >> $OUT
  done
 done
done
