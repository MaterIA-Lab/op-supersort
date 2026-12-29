#!/bin/bash
# Usage: run_holdout64.sh <bench64-binary> <out.txt>   (author: agent:claude-opus-5-5)
B=$1; OUT=$2; : > $OUT
for seed in 104729 130363; do for n in 8 16 32; do for cfg in "0 2048" "0 8192" "1 8192" "1 32768"; do
  set -- $cfg; PF_HINT=$1 PF_BYTES=$2 $B $n 134217728 $seed 7 2 >> $OUT || echo "FAIL $n $seed" >> $OUT
done; done; done
