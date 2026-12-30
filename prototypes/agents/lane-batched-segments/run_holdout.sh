#!/bin/sh
# Registered holdout measurement. Usage: run_holdout.sh <bench binary> <out.csv>
# author: agent:claude-opus-5-5
BIN=$1; OUT=$2
M="xss_per_row xss_net_direct hybrid_ins8_net vqsort_per_row std_sort_per_row insertion_per_row double_transpose global_vqsort lane_bf_pow2 diag_stream_touch"
echo "workload,seed,kv,method,nnz,median_ms,min_ms,raw_ms" > "$OUT"
for seed in 7919 104723; do
  for w in U32 U16 P RMAT; do
    for kv in 0 1; do
      "$BIN" $w $seed $kv 7 "$M" >> "$OUT" 2>> "$OUT.meta" || echo "FAILED $w $seed $kv" >> "$OUT.meta"
    done
  done
done
