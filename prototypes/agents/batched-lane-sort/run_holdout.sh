#!/bin/bash
# Usage: run_holdout.sh <bench-binary> <out.csv>   (author: agent:claude-opus-5-5)
B=$1; OUT=$2; : > $OUT
for seed in 104729 130363; do
 for cell in "134217728 32" "134217728 8" "33554432 32"; do
  set -- $cell; bytes=$1; kb=$2
  for n in 16 32 64; do
   for cfg in "0 2048" "0 8192" "1 8192" "1 32768"; do
    set -- $cfg
    PF_HINT=$1 PF_BYTES=$2 $B $n $bytes $seed 7 2 $kb >> $OUT || echo "FAIL $n $bytes $seed" >> $OUT
   done
  done
 done
done
